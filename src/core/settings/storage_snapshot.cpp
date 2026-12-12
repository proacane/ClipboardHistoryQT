#include "storage_snapshot.h"

#include "app_settings.h"
#include "../history/history_repository.h"
#include "../history/image_store.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStorageInfo>
#include <QUuid>

#include <limits>

namespace ClipboardHistory::Core {
namespace {

const auto databaseName = QStringLiteral("history.sqlite3");
const auto configName = QStringLiteral("config.ini");
const auto imagesName = QStringLiteral("images");
const auto themesName = QStringLiteral(".clipboardhistory-themes");
const auto customThemeName = QStringLiteral("custom-theme.json");
const auto importedThemesName = QStringLiteral("themes");
const auto manifestName = QStringLiteral("manifest.json");
const auto lockName = QStringLiteral(".clipboardhistory-storage.lock");
const auto profileName = QStringLiteral(".clipboardhistory-profile");
const auto entries = QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;
constexpr qint64 spaceReserve = 8 * 1024 * 1024;
constexpr qint64 maxManifestBytes = 64 * 1024 * 1024;
constexpr qint64 maxThemeBytes = 64 * 1024;

bool isLink(const QFileInfo &info)
{
    return info.isSymLink() || info.isJunction();
}

bool isPresent(const QFileInfo &info)
{
    return info.exists() || isLink(info);
}

struct Inventory {
    QStringList directories;
    QMap<QString, QFileInfo> files;
};

bool isTemporaryFile(const QString &name)
{
    return name.startsWith(QStringLiteral(".clipboardhistory-ini-"))
        || name.startsWith(QStringLiteral(".clipboardhistory-stage-"))
        || name.startsWith(QStringLiteral(".clipboardhistory-write-test-"))
        || name.startsWith(QStringLiteral(".clipboardhistory-theme-"))
        || name.startsWith(QStringLiteral(".capture-"))
        || name == lockName
        || (name.startsWith(QStringLiteral("ClipboardHistory-"))
            && name.endsWith(QStringLiteral(".lock"), Qt::CaseInsensitive));
}

bool collectEntry(const QFileInfo &info, const QString &relativePath, Inventory &inventory, bool skipTemporary)
{
    if (skipTemporary && isTemporaryFile(info.fileName()))
        return true;
    if (isLink(info) || !info.isReadable())
        return false;
    if (info.isFile()) {
        inventory.files.insert(relativePath, info);
        return true;
    }
    if (!info.isDir())
        return false;
    inventory.directories.append(relativePath);
    for (const auto &child : QDir(info.filePath()).entryInfoList(entries, QDir::Name)) {
        if (!collectEntry(child, relativePath + '/' + child.fileName(), inventory, skipTemporary))
            return false;
    }
    return true;
}

bool collectThemes(const QString &themeRoot, Inventory &inventory)
{
    const QDir source(themeRoot);
    if (!isSafeStorageDirectory(source.path()))
        return false;
    inventory.directories.append(themesName);

    const QFileInfo custom(source.filePath(customThemeName));
    if (isPresent(custom)) {
        if (!custom.isFile() || !collectEntry(custom, themesName + '/' + customThemeName, inventory, false))
            return false;
    }
    const QDir imported(source.filePath(importedThemesName));
    const QFileInfo info(imported.path());
    if (!isPresent(info))
        return true;
    if (!isSafeStorageDirectory(imported.path()) || !info.isReadable())
        return false;
    const QString relative = themesName + '/' + importedThemesName;
    inventory.directories.append(relative);
    for (const auto &theme : imported.entryInfoList({QStringLiteral("*.json")}, entries, QDir::Name)) {
        if (!theme.isFile() || !collectEntry(theme, relative + '/' + theme.fileName(), inventory, false))
            return false;
    }
    return true;
}

bool collectProfile(const QDir &source, const QString &themeRoot, SnapshotType type, Inventory &inventory)
{
    if (!isSafeStorageDirectory(source.path()) || !QFileInfo(source.path()).isReadable())
        return false;

    for (const auto &name : {databaseName, configName}) {
        const QFileInfo info(source.filePath(name));
        if (!info.isFile() || !collectEntry(info, name, inventory, false))
            return false;
    }
    const QFileInfo images(source.filePath(imagesName));
    if (!images.isDir() || !collectEntry(images, imagesName, inventory, true))
        return false;

    for (const auto &suffix : {QStringLiteral("-wal"), QStringLiteral("-shm"), QStringLiteral("-journal")}) {
        const QString name = databaseName + suffix;
        const QFileInfo sidecar(source.filePath(name));
        if (!isPresent(sidecar))
            continue;
        if (!sidecar.isFile() || isLink(sidecar) || type == SnapshotType::Restore)
            return false;
        // SQLite reconstructs shared memory from the copied WAL.
        if (suffix != QStringLiteral("-shm"))
            inventory.files.insert(name, sidecar);
    }

    if (type == SnapshotType::Migration) {
        const QDir sourceThemes(snapshotThemesDirectory(source.path()));
        for (const auto &info : source.entryInfoList(entries, QDir::Name)) {
            const QString name = info.fileName();
            if (name == databaseName || name == configName || name == imagesName || name == profileName
                || name == manifestName || name.startsWith(databaseName + '-')
                || name.compare(QStringLiteral("cache"), Qt::CaseInsensitive) == 0)
                continue;
            if (name.compare(themesName, Qt::CaseInsensitive) == 0) {
                if (QDir(themeRoot) != sourceThemes)
                    return false;
                continue;
            }
            if (!collectEntry(info, name, inventory, true))
                return false;
        }
    }
    return collectThemes(themeRoot, inventory);
}

bool hasSpace(const QString &destination, const Inventory &inventory, SnapshotType type)
{
    const QStorageInfo storage(destination);
    if (!storage.isValid() || !storage.isReady() || storage.isReadOnly())
        return false;
    const qint64 available = storage.bytesAvailable();
    if (available < spaceReserve)
        return false;
    const qint64 block = qMax(4096, storage.blockSize());
    qint64 remaining = (available - spaceReserve) / block - inventory.directories.size()
        - inventory.files.size();
    for (auto it = inventory.files.cbegin(); it != inventory.files.cend(); ++it) {
        const qint64 bytes = it.value().size();
        const bool sqliteFile = it.key() == databaseName || it.key().startsWith(databaseName + '-');
        // Reserve room for SQLite's snapshot or checkpoint and a possible rollback journal.
        const qint64 copies = sqliteFile && type != SnapshotType::Restore ? 3 : 1;
        const qint64 blocks = bytes / block + (bytes % block != 0);
        if (remaining < 0 || bytes < 0 || blocks > remaining / copies)
            return false;
        remaining -= blocks * copies;
    }
    return remaining >= 0;
}

QByteArray fileHash(const QString &path)
{
    const QFileInfo info(path);
    QFile file(path);
    QCryptographicHash digest(QCryptographicHash::Sha256);
    if (!info.isFile() || isLink(info) || !file.open(QIODevice::ReadOnly) || !digest.addData(&file))
        return {};
    return digest.result().toHex();
}

bool copyAndCheck(const QFileInfo &info, const QString &destination)
{
    const QFileInfo current(info.filePath());
    QFile source(info.filePath());
    QSaveFile target(destination);
    if (!current.isFile() || isLink(current) || !source.open(QIODevice::ReadOnly)
        || isPresent(QFileInfo(destination)) || !target.open(QIODevice::WriteOnly))
        return false;

    QCryptographicHash digest(QCryptographicHash::Sha256);
    QByteArray buffer(256 * 1024, Qt::Uninitialized);
    qint64 bytes = 0;
    while (const auto count = source.read(buffer.data(), buffer.size())) {
        if (count < 0 || target.write(buffer.constData(), count) != count)
            return false;
        digest.addData(QByteArrayView(buffer.constData(), count));
        bytes += count;
    }
    if (bytes != info.size() || !target.commit())
        return false;
    return fileHash(destination) == digest.result().toHex();
}

bool isThemeJson(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray contents = file.read(maxThemeBytes + 1);
    return file.error() == QFileDevice::NoError && contents.size() <= maxThemeBytes
        && QJsonDocument::fromJson(contents).isObject();
}

template <typename Operation>
bool withDatabase(const QString &path, bool readOnly, Operation operation)
{
    const QString connection = QUuid::createUuid().toString(QUuid::WithoutBraces);
    bool ok = false;
    {
        auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        db.setConnectOptions(readOnly ? QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=0")
                                      : QStringLiteral("QSQLITE_BUSY_TIMEOUT=0"));
        db.setDatabaseName(path);
        if (QFileInfo(path).isFile() && db.open()) {
            QSqlQuery query(db);
            ok = query.exec(QStringLiteral("PRAGMA trusted_schema=OFF")) && operation(query);
        }
    }
    QSqlDatabase::removeDatabase(connection);
    return ok;
}

bool vacuumInto(const QString &source, const QString &destination)
{
    return withDatabase(source, true, [&](QSqlQuery &query) {
        if (!query.prepare(QStringLiteral("VACUUM INTO ?")))
            return false;
        query.addBindValue(destination);
        return query.exec();
    });
}

bool normalizeOfflineDatabase(const QString &path)
{
    return withDatabase(path, false, [](QSqlQuery &query) {
        return query.exec(QStringLiteral("PRAGMA journal_mode=DELETE"))
            && query.next() && query.value(0).toString() == QStringLiteral("delete");
    });
}

bool validateDatabase(const QDir &directory)
{
    const QString path = directory.filePath(databaseName);
    for (const auto &suffix : {QStringLiteral("-wal"), QStringLiteral("-shm"), QStringLiteral("-journal")}) {
        if (isPresent(QFileInfo(path + suffix)))
            return false;
    }

    return withDatabase(path, true, [&](QSqlQuery &query) {
        if (!query.exec(QStringLiteral("PRAGMA integrity_check")) || !query.next()
            || query.value(0).toString() != QStringLiteral("ok") || query.next()
            || query.lastError().isValid())
            return false;
        if (!query.exec(QStringLiteral("PRAGMA user_version")) || !query.next())
            return false;
        const int version = query.value(0).toInt();
        if (version < 1 || version > HistoryRepository::schemaVersion())
            return false;

        if (!query.exec(QStringLiteral("SELECT 1 FROM sqlite_schema "
                                       "WHERE name = 'history_entries' AND type = 'table'"))
            || !query.next())
            return false;

        QString columns = QStringLiteral("id, kind, content, image_ref, created_at_ms_utc");
        if (version >= 2)
            columns += QStringLiteral(", usage_count");
        if (version >= 3)
            columns += QStringLiteral(", content_hash");
        if (version >= 4)
            columns += QStringLiteral(", favorite");
        if (version >= 6)
            columns += QStringLiteral(", note");
        if (!query.exec(QStringLiteral("SELECT %1 FROM history_entries LIMIT 0").arg(columns))
            || !query.exec(QStringLiteral("SELECT DISTINCT image_ref FROM history_entries "
                                          "WHERE image_ref <> '' OR kind = 'image'")))
            return false;
        const QDir images(directory.filePath(imagesName));
        while (query.next()) {
            const QString reference = query.value(0).toString();
            if (!ImageStore::isValidReference(reference)
                || fileHash(images.filePath(reference + QStringLiteral(".png"))) != reference.toLatin1())
                return false;
        }
        return !query.lastError().isValid();
    });
}

QString validatePayload(const QString &directory)
{
    const QDir root(directory);
    const QString settingsError = AppSettings::validateExistingFile(root.filePath(configName));
    if (!settingsError.isEmpty())
        return settingsError;
    if (!isSafeStorageDirectory(root.filePath(imagesName)) || !validateDatabase(root))
        return QStringLiteral("数据库完整性、版本或图片引用校验失败。");
    Inventory themes;
    if (!collectThemes(snapshotThemesDirectory(directory), themes))
        return QStringLiteral("主题目录无法读取，或包含链接。");
    for (const auto &info : themes.files) {
        if (!isThemeJson(info.filePath()))
            return QStringLiteral("存在无效或超过 64 KB 的主题文件。");
    }
    return {};
}

QByteArray exportManifest(const QString &directory, bool preparedRestore = false)
{
    QJsonArray files;
    QJsonArray directories;
    Inventory inventory;
    const QDir root(directory);
    for (const auto &info : root.entryInfoList(entries, QDir::Name)) {
        const QString name = info.fileName();
        if (name == manifestName || (preparedRestore && (name == profileName || name == lockName)))
            continue;
        if (name != databaseName && name != configName && name != imagesName && name != themesName)
            return {};
        if (!collectEntry(info, name, inventory, false))
            return {};
    }
    for (const auto &name : inventory.directories)
        directories.append(name);
    for (auto it = inventory.files.cbegin(); it != inventory.files.cend(); ++it) {
        const QByteArray hash = fileHash(it.value().filePath());
        if (hash.isEmpty())
            return {};
        files.append(QJsonObject{{QStringLiteral("path"), it.key()},
                                 {QStringLiteral("bytes"), QString::number(it.value().size())},
                                 {QStringLiteral("sha256"), QString::fromLatin1(hash)}});
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("format"), QStringLiteral("ClipboardHistoryBackup")},
                                    {QStringLiteral("version"), 1},
                                    {QStringLiteral("directories"), directories},
                                    {QStringLiteral("files"), files}}).toJson(QJsonDocument::Compact);
}

} // namespace

QString snapshotThemesDirectory(const QString &root)
{
    return QDir(root).filePath(themesName);
}

QString snapshotManifestPath(const QString &root)
{
    return QDir(root).filePath(manifestName);
}

bool isSafeStorageDirectory(const QString &path)
{
    if (!QDir::isAbsolutePath(path) || !QFileInfo(path).isDir())
        return false;
    QDir directory(path);
    do {
        if (isLink(QFileInfo(directory.absolutePath())))
            return false;
    } while (!directory.isRoot() && directory.cdUp());
    return true;
}

QString writeStorageSnapshot(const QString &data, const QString &themes,
                             const QString &destination, SnapshotType type)
{
    const QDir root(destination);
    Inventory inventory;
    if (!isSafeStorageDirectory(destination) || !root.entryList(entries).isEmpty()
        || !collectProfile(QDir(data), themes, type, inventory))
        return QStringLiteral("数据、图片或主题无法读取，可能包含链接或不受支持的文件。");
    if (!hasSpace(destination, inventory, type))
        return QStringLiteral("无法确认目标磁盘的可用空间，或可用空间不足。");

    for (const QString &directory : inventory.directories) {
        if (!root.mkdir(directory))
            return QStringLiteral("无法在目标位置创建档案目录。");
    }
    for (auto it = inventory.files.cbegin(); it != inventory.files.cend(); ++it) {
        if (type == SnapshotType::Backup
            && (it.key() == databaseName || it.key().startsWith(databaseName + '-')))
            continue;
        if (!copyAndCheck(it.value(), root.filePath(it.key())))
            return QStringLiteral("复制文件失败，或复制前后内容校验不一致。");
    }

    const QString database = root.filePath(databaseName);
    if (type == SnapshotType::Backup && !vacuumInto(QDir(data).filePath(databaseName), database))
        return QStringLiteral("无法生成一致的 SQLite 备份。请检查数据库和磁盘状态。");
    if (type == SnapshotType::Migration && !normalizeOfflineDatabase(database))
        return QStringLiteral("无法在目标副本中恢复 SQLite 日志。");
    const QString error = validatePayload(destination);
    if (!error.isEmpty())
        return error;
    if (type == SnapshotType::Migration) {
        HistoryRepository repository(database, HistoryRepository::OpenMode::Existing);
        if (!repository.initialize())
            return QStringLiteral("无法打开或升级目标副本中的历史数据库。");
    }
    return {};
}

QString sealStorageSnapshot(const QString &directory)
{
    const QByteArray manifest = exportManifest(directory);
    const QFileInfo info(snapshotManifestPath(directory));
    if (isLink(info) || (info.exists() && !info.isFile()))
        return QStringLiteral("备份校验清单路径不可用。");
    QSaveFile file(info.filePath());
    if (manifest.isEmpty() || manifest.size() > maxManifestBytes || !file.open(QIODevice::WriteOnly)
        || file.write(manifest) != manifest.size() || !file.commit())
        return QStringLiteral("无法生成或保存备份校验清单。");
    return {};
}

static QByteArray readManifest(const QString &directory)
{
    if (!isSafeStorageDirectory(directory))
        return {};
    const QFileInfo info(snapshotManifestPath(directory));
    QFile file(info.filePath());
    if (!info.isFile() || isLink(info) || info.size() > maxManifestBytes || !file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray contents = file.read(maxManifestBytes + 1);
    return file.error() == QFileDevice::NoError && contents.size() <= maxManifestBytes ? contents : QByteArray();
}

static QString verifyManifest(const QString &directory, const QByteArray &expected, bool preparedRestore)
{
    if (expected.isEmpty())
        return QStringLiteral("缺少可用的备份校验清单。");
    if (!isSafeStorageDirectory(directory) || expected != exportManifest(directory, preparedRestore))
        return QStringLiteral("备份清单与实际内容不一致，可能存在遗漏、损坏或格式不受支持。");
    return {};
}

QString verifyStorageSnapshot(const QString &directory, bool preparedRestore)
{
    const QString error = verifyManifest(directory, readManifest(directory), preparedRestore);
    return error.isEmpty() ? validatePayload(directory) : error;
}

QString prepareStorageRestore(const QString &backup, const QString &destination)
{
    const QByteArray expected = readManifest(backup);
    QString error = verifyManifest(backup, expected, false);
    if (!error.isEmpty())
        return error;

    error = writeStorageSnapshot(backup, snapshotThemesDirectory(backup), destination, SnapshotType::Restore);
    if (!error.isEmpty())
        return error;
    error = verifyManifest(destination, expected, false);
    if (!error.isEmpty())
        return error;

    const QDir restored(destination);
    {
        HistoryRepository repository(restored.filePath(databaseName), HistoryRepository::OpenMode::Existing);
        if (!repository.initialize())
            return QStringLiteral("无法打开或升级恢复副本中的历史数据库。");
    }
    if (!AppSettings::useSafeRestoreDefaults(restored.filePath(configName)))
        return QStringLiteral("无法为恢复副本设置安全默认值。");
    return sealStorageSnapshot(destination);
}

} // namespace ClipboardHistory::Core
