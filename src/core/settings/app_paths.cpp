#include "app_paths.h"
#include "../history/storage_usage.h"

#include "ini_file.h"
#include "storage_snapshot.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTemporaryDir>
#include <QDateTime>
#include <QStorageInfo>
#include <QUuid>
#include <utility>

namespace ClipboardHistory::Core {
void AppPaths::setThumbnailCacheCallbacks(std::function<QVariantMap()> usage, std::function<bool()> clear)
{
    thumbnailUsage_ = std::move(usage); clearThumbnails_ = std::move(clear);
}
QVariantMap AppPaths::storageUsage() const
{
    if (dataDirectory_.isEmpty() || !QFileInfo::exists(databaseFilePath()))
        return {{QStringLiteral("ok"), false}};
    const auto usage = measureStorage(databaseFilePath(), imagesDirectory());
    QVariantMap result = thumbnailUsage_ ? thumbnailUsage_() : QVariantMap();
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("databaseBytes"), usage.databaseBytes);
    result.insert(QStringLiteral("imageBytes"), usage.imageBytes);
    result.insert(QStringLiteral("historyBytes"), usage.totalBytes());
    result.insert(QStringLiteral("availableBytes"), QStorageInfo(dataDirectory_).bytesAvailable());
    return result;
}
bool AppPaths::clearThumbnailCache()
{
    return clearThumbnails_ && clearThumbnails_();
}

namespace {

const auto bootstrapName = QStringLiteral("ClipboardHistory.ini");
const auto activeKey = QStringLiteral("Storage/dataDirectory");
const auto defaultKey = QStringLiteral("Storage/useDefaultDataDirectory");
const auto pendingKey = QStringLiteral("Storage/pendingDataDirectory");
const auto themesInDataKey = QStringLiteral("Storage/themesInDataDirectory");
const auto restoreKey = QStringLiteral("Storage/pendingRestore");
const auto profileKey = QStringLiteral("Storage/profile");
const auto profileFileName = QStringLiteral(".clipboardhistory-profile");
const auto registrationName = QStringLiteral(".clipboardhistory-registered");
const auto dataLockName = QStringLiteral(".clipboardhistory-storage.lock");
const auto directoryEntries = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System;
constexpr qint64 maxThemeBytes = 64 * 1024;

QString childPath(const QString &parent, const QString &name)
{
    return parent.isEmpty() ? QString() : QDir(parent).filePath(name);
}

bool isLink(const QFileInfo &info)
{
    return info.isSymLink() || info.isJunction();
}

bool present(const QFileInfo &info)
{
    return info.exists() || isLink(info);
}

QString absolutePath(const QString &path)
{
    const QString normalized = QDir::fromNativeSeparators(path);
#ifdef Q_OS_WIN
    if (!normalized.startsWith(QStringLiteral("//"))
        && (normalized.size() < 3 || normalized.at(1) != QLatin1Char(':')
            || normalized.at(2) != QLatin1Char('/')))
        return {};
#endif
    return QDir::isAbsolutePath(normalized) && !normalized.startsWith(QLatin1Char(':'))
        ? QDir::cleanPath(normalized) : QString();
}

QString modeName(AppPaths::Mode mode)
{
    switch (mode) {
    case AppPaths::Mode::Installed: return QStringLiteral("installed");
    case AppPaths::Mode::Portable: return QStringLiteral("portable");
    case AppPaths::Mode::Debug: return QStringLiteral("debug");
    case AppPaths::Mode::Test: return QStringLiteral("test");
    }
    return {};
}

QByteArray dataProfile(AppPaths::Mode mode)
{
    if (mode == AppPaths::Mode::Installed || mode == AppPaths::Mode::Portable)
        return QByteArrayLiteral("release\n");
    return modeName(mode).toLatin1() + '\n';
}

AppPaths::Mode applicationMode()
{
    if (QStandardPaths::isTestModeEnabled())
        return AppPaths::Mode::Test;
#if defined(CLIPBOARDHISTORY_TESTING)
    return AppPaths::Mode::Test;
#elif defined(CLIPBOARDHISTORY_DEV_STORAGE)
    return AppPaths::Mode::Debug;
#else
    const auto dir = QCoreApplication::applicationDirPath();
    return present(QFileInfo(childPath(dir, QStringLiteral("installed.mode"))))
        ? AppPaths::Mode::Installed : AppPaths::Mode::Portable;
#endif
}

bool samePath(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
    return a.compare(b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
}

bool isWithin(const QString &path, const QString &directory)
{
    return path.size() > directory.size() && samePath(path.left(directory.size()), directory)
        && (directory.endsWith(QLatin1Char('/')) || path.at(directory.size()) == QLatin1Char('/'));
}

bool checkExistingData(const QString &path)
{
    const QFileInfo root(path);
    const QFileInfo database(childPath(path, QStringLiteral("history.sqlite3")));
    const QFileInfo images(childPath(path, QStringLiteral("images")));
    const QFileInfo config(childPath(path, QStringLiteral("config.ini")));
    if (!root.isDir() || isLink(root) || !database.isFile() || isLink(database)
        || !images.isDir() || isLink(images) || !config.isFile() || isLink(config))
        return false;
    for (const QString &suffix : {QStringLiteral("-wal"), QStringLiteral("-shm"), QStringLiteral("-journal")}) {
        const QFileInfo sidecar(database.filePath() + suffix);
        if (present(sidecar) && (!sidecar.isFile() || isLink(sidecar)))
            return false;
    }
    QFile file(database.filePath());
    return file.open(QIODevice::ReadOnly) && file.read(16) == QByteArray("SQLite format 3\0", 16);
}

bool checkMarker(const QFileInfo &info, const QByteArray &expected, bool required)
{
    if (!present(info))
        return !required;
    QFile file(info.filePath());
    return info.isFile() && !isLink(info) && file.open(QIODevice::ReadOnly)
        && file.read(expected.size() + 1) == expected;
}

bool checkProfile(const QString &directory, const QByteArray &expected, bool required)
{
    return checkMarker(QFileInfo(childPath(directory, profileFileName)), expected, required);
}

bool writeFile(const QString &path, const QByteArray &contents)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size() && file.commit();
}

bool isWritableDirectory(const QString &path)
{
    QTemporaryFile probe(childPath(path, QStringLiteral(".clipboardhistory-write-test-XXXXXX")));
    return probe.open();
}

void rollbackCopiedFiles(const QStringList &files, const QStringList &directories)
{
    for (auto it = files.crbegin(); it != files.crend(); ++it)
        QFile::remove(*it);
    for (auto it = directories.crbegin(); it != directories.crend(); ++it)
        QDir().rmdir(*it);
}

std::unique_ptr<QLockFile> storageLock(const QString &path)
{
    const QFileInfo info(childPath(path, dataLockName));
    if (present(info) && (!info.isFile() || isLink(info)))
        return {};
    auto lock = std::make_unique<QLockFile>(info.filePath());
    // Only Qt's process checks can expire a lock held by a long-running instance.
    lock->setStaleLockTime(0);
    return lock->tryLock(0) ? std::move(lock) : nullptr;
}

bool emptyTransferTarget(const QString &directory)
{
    const QStringList entries = QDir(directory).entryList(directoryEntries);
    return entries.isEmpty() || entries == QStringList{dataLockName};
}

bool isRestoreDirectoryName(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\Arestored-[A-Za-z0-9]{6}\z)"));
    return pattern.match(name).hasMatch();
}

QVariantMap transferResult(const QString &error, const QString &path = {})
{
    return {{QStringLiteral("ok"), error.isEmpty()}, {QStringLiteral("error"), error},
            {QStringLiteral("path"), path}};
}

bool writeNewTheme(const QString &path, const QByteArray &contents)
{
    QTemporaryFile file(QFileInfo(path).dir().filePath(QStringLiteral(".clipboardhistory-theme-XXXXXX")));
    if (!file.open() || file.write(contents) != contents.size() || !file.flush())
        return false;
    file.close();
    if (!file.rename(path))
        return false;
    file.setAutoRemove(false);
    return true;
}

} // namespace

AppPaths::AppPaths()
    : AppPaths(applicationMode(), QCoreApplication::applicationDirPath(),
               applicationMode() == Mode::Installed
                   ? childPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation),
                               QStringLiteral("ClipboardHistory"))
                   : QString())
{
    // Application test builds require the explicit constructor with an isolated root.
    if (mode_ == Mode::Test)
        controlDirectory_.clear();
}

AppPaths::AppPaths(Mode mode, const QString &executableDirectory, const QString &installedDirectory)
    : mode_(mode), executableDirectory_(absolutePath(executableDirectory))
{
    switch (mode_) {
    case Mode::Installed: controlDirectory_ = absolutePath(installedDirectory); break;
    case Mode::Portable: controlDirectory_ = executableDirectory_; break;
    case Mode::Debug: controlDirectory_ = childPath(executableDirectory_, QStringLiteral("debug-storage")); break;
    case Mode::Test: controlDirectory_ = childPath(executableDirectory_, QStringLiteral("test-storage")); break;
    }
}

bool AppPaths::fail(const QString &message)
{
    error_ = message;
    return false;
}

QString AppPaths::bootstrapFilePath() const
{
    return childPath(controlDirectory_, bootstrapName);
}

QString AppPaths::instanceKey() const
{
    // Keep the release key stable so an already running version can receive activation.
    if (allowsDataDirectoryChange())
        return QStringLiteral("ClipboardHistory");
    return QStringLiteral("ClipboardHistory/%1/%2").arg(modeName(mode_),
        QFileInfo(controlDirectory_).canonicalFilePath());
}

bool AppPaths::resolve()
{
    if (dataLock_)
        return fail(QStringLiteral("数据目录正在使用。"));
    if (controlDirectory_.isEmpty() || executableDirectory_.isEmpty()
        || isLink(QFileInfo(controlDirectory_)))
        return fail(QStringLiteral("软件存储根目录不可用。"));

    error_.clear();
    pendingDirectory_.clear();
    pendingRestore_.clear();
    themesInData_ = false;
    const QString defaultDirectory = childPath(controlDirectory_, QStringLiteral("data"));
    dataDirectory_ = defaultDirectory;
    fresh_ = false;
    registered_ = false;
    adoptLegacyThemes_ = false;

    QString bootstrapPath = bootstrapFilePath();
    const QFileInfo registration(childPath(controlDirectory_, registrationName));
    const bool hasRegistration = present(registration);
    if (hasRegistration && (!checkMarker(registration, modeName(mode_).toLatin1(), true)
                           || !present(QFileInfo(bootstrapPath))))
        return fail(QStringLiteral("存储配置文件或登记标记缺失或不匹配。请恢复原配置后重试。"));
    if (mode_ == Mode::Installed && !present(QFileInfo(bootstrapPath))
        && !present(QFileInfo(defaultDirectory))) {
        const QString legacyBootstrap = childPath(executableDirectory_, bootstrapName);
        const QString legacyData = childPath(executableDirectory_, QStringLiteral("data"));
        if (present(QFileInfo(legacyBootstrap)) || present(QFileInfo(legacyData))) {
            bootstrapPath = legacyBootstrap;
            dataDirectory_ = legacyData;
            adoptLegacyThemes_ = true;
        }
    }

    const QFileInfo bootstrap(bootstrapPath);
    const bool hasBootstrap = present(bootstrap);
    bool requireDataMarker = false;
    if (hasBootstrap) {
        if (!bootstrap.isFile() || isLink(bootstrap))
            return fail(QStringLiteral("存储配置文件不可用。"));

        QSettings settings(bootstrapPath, QSettings::IniFormat);
        settings.sync();
        const QString profile = settings.value(profileKey).toString();
        const bool hasProfile = settings.contains(profileKey);
        const bool hasActive = settings.contains(activeKey);
        const bool hasDefault = settings.contains(defaultKey);
        const bool usesDefault = settings.value(defaultKey).toString() == QStringLiteral("true");
        if (hasActive)
            dataDirectory_ = absolutePath(settings.value(activeKey).toString());
        const QString pending = settings.value(pendingKey).toString();
        if (settings.status() != QSettings::NoError)
            return fail(QStringLiteral("无法读取存储配置文件，或 INI 格式损坏。"));

        requireDataMarker = hasProfile;
        registered_ = hasProfile && !adoptLegacyThemes_;
        const QString expected = adoptLegacyThemes_ ? modeName(Mode::Portable) : modeName(mode_);
        if ((hasProfile && (profile != expected || hasActive == hasDefault || (hasDefault && !usesDefault)))
            || (!hasProfile && (hasRegistration || !allowsDataDirectoryChange())))
            return fail(QStringLiteral("存储配置与当前运行模式不匹配。"));
        pendingDirectory_ = pending;
        const QString themeLocation = settings.value(themesInDataKey).toString();
        themesInData_ = themeLocation == QStringLiteral("true");
        const QString restore = settings.value(restoreKey).toString();
        if ((!themeLocation.isEmpty() && !themesInData_) || (themesInData_ && !hasProfile)
            || (!restore.isEmpty() && (!allowsDataDirectoryChange() || !hasProfile
                                       || adoptLegacyThemes_ || !pending.isEmpty() || !isRestoreDirectoryName(restore))))
            return fail(QStringLiteral("存储配置中的主题位置或待恢复目录无效。"));
        if (!restore.isEmpty())
            pendingRestore_ = childPath(controlDirectory_, restore);
    }

    if (!allowsDataDirectoryChange()) {
        if (!samePath(dataDirectory_, defaultDirectory) || !pendingDirectory_.isEmpty()
            || (!registered_ && present(QFileInfo(dataDirectory_))))
            return fail(QStringLiteral("调试或测试模式只能使用已登记的隔离数据目录。"));
    }

    fresh_ = !hasBootstrap && !adoptLegacyThemes_ && !present(QFileInfo(dataDirectory_));
    if (fresh_)
        return true;
    if (dataDirectory_.isEmpty() || !QFileInfo(dataDirectory_).isDir() || isLink(QFileInfo(dataDirectory_)))
        return fail(QStringLiteral("已有数据目录缺失或无法访问。请恢复原目录后重试。"));
    if (!hasBootstrap && present(QFileInfo(childPath(dataDirectory_, profileFileName))))
        return fail(QStringLiteral("找到了已登记的数据目录，但缺少原存储配置文件。"));
    if (!checkProfile(dataDirectory_, dataProfile(mode_), requireDataMarker))
        return fail(QStringLiteral("数据目录属于其他运行模式，或缺少存储标记。"));
    if (themesInData_ && !isSafeStorageDirectory(themeDirectory()))
        return fail(QStringLiteral("当前档案的用户主题目录缺失或不可访问。"));
    if (!checkExistingData(dataDirectory_))
        return fail(QStringLiteral("已有数据库、配置或图片目录缺失或无法读取。请恢复原数据后重试。"));
    return true;
}

bool AppPaths::prepareControlDirectory()
{
    if (controlDirectory_.isEmpty() || isLink(QFileInfo(controlDirectory_)) || !QDir().mkpath(controlDirectory_))
        return fail(QStringLiteral("无法创建或访问软件存储根目录。"));
    return true;
}

bool AppPaths::prepareDataDirectory()
{
    if (!resolve())
        return false;

    if (fresh_ && !QDir(controlDirectory_).mkdir(QStringLiteral("data")))
        return fail(QStringLiteral("无法创建首次使用的数据目录。"));

    auto lock = storageLock(dataDirectory_);
    if (!lock)
        return fail(QStringLiteral("无法锁定数据目录。请检查目录权限或退出正在使用该目录的实例。"));

    if (!isWritableDirectory(dataDirectory_))
        return fail(QStringLiteral("数据目录不可写。"));
    if (!fresh_ && (!checkExistingData(dataDirectory_)
                    || !checkProfile(dataDirectory_, dataProfile(mode_), registered_)))
        return fail(QStringLiteral("已有数据在启动期间变为不可用。"));

    if (adoptLegacyThemes_ && !themesInData_ && !copyLegacyThemes())
        return fail(QStringLiteral("无法复制旧版主题文件。请检查存储目录中的主题文件及写入权限。"));
    if (!present(QFileInfo(childPath(dataDirectory_, profileFileName)))
        && !writeFile(childPath(dataDirectory_, profileFileName), dataProfile(mode_)))
        return fail(QStringLiteral("无法写入数据目录标记。"));
    const QString registrationPath = childPath(controlDirectory_, registrationName);
    if (!present(QFileInfo(registrationPath))
        && !writeFile(registrationPath, modeName(mode_).toLatin1()))
        return fail(QStringLiteral("无法写入存储登记标记。"));
    if (!registered_ && !saveBootstrap(dataDirectory_, pendingDirectory_, themesInData_, pendingRestore_))
        return fail(QStringLiteral("无法登记数据目录，请检查存储配置文件及其目录的权限。"));
    if (fresh_ && !QDir(dataDirectory_).mkdir(QStringLiteral("images")))
        return fail(QStringLiteral("无法创建首次使用的图片目录。"));

    dataLock_ = std::move(lock);
    return true;
}

bool AppPaths::saveBootstrap(const QString &dataDirectory, const QString &pendingDirectory,
                             bool themesInData, const QString &pendingRestore)
{
    QVariantMap values{{profileKey, modeName(mode_)}};
    QStringList removed;
    if (samePath(dataDirectory, childPath(controlDirectory_, QStringLiteral("data")))) {
        values.insert(defaultKey, true);
        removed.append(activeKey);
    } else {
        values.insert(activeKey, dataDirectory);
        removed.append(defaultKey);
    }
    if (pendingDirectory.isEmpty())
        removed.append(pendingKey);
    else
        values.insert(pendingKey, pendingDirectory);
    if (themesInData)
        values.insert(themesInDataKey, true);
    else
        removed.append(themesInDataKey);
    if (pendingRestore.isEmpty())
        removed.append(restoreKey);
    else
        values.insert(restoreKey, QFileInfo(pendingRestore).fileName());
    return updateIni(bootstrapFilePath(), values, removed);
}

QString AppPaths::imagesDirectory() const
{
    return childPath(dataDirectory_, QStringLiteral("images"));
}

QString AppPaths::databaseFilePath() const
{
    return childPath(dataDirectory_, QStringLiteral("history.sqlite3"));
}

QString AppPaths::configFilePath() const
{
    return childPath(dataDirectory_, QStringLiteral("config.ini"));
}

QUrl AppPaths::currentDataDirectoryUrl() const
{
    return dataDirectory_.isEmpty() ? QUrl() : QUrl::fromLocalFile(dataDirectory_);
}

QString AppPaths::themeDirectory() const
{
    return themesInData_ ? snapshotThemesDirectory(dataDirectory_) : controlDirectory_;
}

QString AppPaths::customThemeFilePath() const
{
    return childPath(themeDirectory(), QStringLiteral("custom-theme.json"));
}

bool AppPaths::copyLegacyThemes() const
{
    const QFileInfo custom(childPath(executableDirectory_, QStringLiteral("custom-theme.json")));
    const QDir source(childPath(executableDirectory_, QStringLiteral("themes")));
    const QFileInfo sourceInfo(source.path());
    const QDir destination(childPath(themeDirectory(), QStringLiteral("themes")));
    const QFileInfo destinationInfo(destination.path());
    if ((present(sourceInfo) && (!isSafeStorageDirectory(source.path()) || !sourceInfo.isReadable()))
        || (present(destinationInfo) && !isSafeStorageDirectory(destination.path())))
        return false;

    QMap<QString, QByteArray> newFiles;
    qint64 requiredBytes = 0;
    const auto addTheme = [&](const QFileInfo &info, const QString &path) {
        QFile input(info.filePath());
        if (!info.isFile() || isLink(info) || !input.open(QIODevice::ReadOnly))
            return false;
        const QByteArray contents = input.read(maxThemeBytes + 1);
        if (input.error() != QFileDevice::NoError || contents.size() > maxThemeBytes)
            return false;
        const QFileInfo target(path);
        if (!present(target)) {
            newFiles.insert(path, contents);
            requiredBytes += contents.size();
            return true;
        }
        QFile existing(path);
        return target.isFile() && !isLink(target) && existing.open(QIODevice::ReadOnly)
            && existing.read(maxThemeBytes + 1) == contents && existing.error() == QFileDevice::NoError;
    };
    if (present(custom) && !addTheme(custom, customThemeFilePath()))
        return false;
    for (const auto &info : source.entryInfoList({QStringLiteral("*.json")}, directoryEntries)) {
        if (!addTheme(info, destination.filePath(info.fileName())))
            return false;
    }
    if (newFiles.isEmpty())
        return true;
    const QStorageInfo storage(themeDirectory());
    if (!storage.isValid() || !storage.isReady() || storage.isReadOnly()
        || storage.bytesAvailable() < requiredBytes + maxThemeBytes)
        return false;

    QStringList createdDirectories;
    if (present(sourceInfo) && !present(destinationInfo)) {
        if (!QDir().mkdir(destination.path()))
            return false;
        createdDirectories.append(destination.path());
    }
    QStringList copied;
    for (auto it = newFiles.cbegin(); it != newFiles.cend(); ++it) {
        if (!writeNewTheme(it.key(), it.value())) {
            rollbackCopiedFiles(copied, createdDirectories);
            return false;
        }
        copied.append(it.key());
    }
    return true;
}

QVariantMap AppPaths::readThemeFile(const QUrl &url) const
{
    const auto failure = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), message}};
    };
    if (!url.isLocalFile())
        return failure(QStringLiteral("请选择本地 JSON 主题文件。"));

    const QString path = url.toLocalFile();
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > maxThemeBytes)
        return failure(QStringLiteral("主题文件不存在，或超过 64 KB。"));

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return failure(QStringLiteral("无法读取所选主题文件。"));
    const QByteArray contents = file.read(maxThemeBytes + 1);
    if (file.error() != QFileDevice::NoError || contents.size() > maxThemeBytes)
        return failure(QStringLiteral("主题文件读取失败，或超过 64 KB。"));

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(contents, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return failure(QStringLiteral("主题文件不是有效的 JSON 对象。"));

    return {{QStringLiteral("ok"), true}, {QStringLiteral("json"), QString::fromUtf8(contents)}};
}

QVariantMap AppPaths::readCustomThemeFile(const QString &legacyJson) const
{
    const auto failure = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), message}};
    };
    if (!dataLock_)
        return failure(QStringLiteral("软件存储尚未初始化。"));
    const QString path = customThemeFilePath();
    const QFileInfo sidecar(path);
    if (isLink(sidecar))
        return failure(QStringLiteral("自定义主题文件不能是链接。"));
    const QByteArray legacyContents = legacyJson.toUtf8();
    QJsonParseError legacyParseError;
    const QJsonDocument legacyDocument = QJsonDocument::fromJson(legacyContents, &legacyParseError);
    const bool hasValidLegacyTheme = !legacyContents.isEmpty() && legacyContents.size() <= maxThemeBytes
                                     && legacyParseError.error == QJsonParseError::NoError
                                     && legacyDocument.isObject();
    const bool sidecarExists = sidecar.exists();
    if (!sidecarExists && !fresh_ && !hasValidLegacyTheme)
        return failure(QStringLiteral("自定义主题文件缺失。当前预览使用内置示例，请恢复原文件后重试。"));
    QByteArray defaultContents;
    if (!sidecarExists || hasValidLegacyTheme) {
        QFile seedFile(QStringLiteral(":/themes/custom-theme.json"));
        if (seedFile.open(QIODevice::ReadOnly))
            defaultContents = seedFile.read(maxThemeBytes + 1);
    }
    if (!sidecarExists) {
        QByteArray initialContents = hasValidLegacyTheme ? legacyContents : defaultContents;
        if (initialContents.isEmpty())
            return failure(QStringLiteral("找不到内置自定义主题模板。"));

        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(initialContents) != initialContents.size()
            || !file.commit())
            return failure(QStringLiteral("无法在软件存储目录创建 custom-theme.json。"));
    } else if (hasValidLegacyTheme && !defaultContents.isEmpty()) {
        QFile currentFile(path);
        if (currentFile.open(QIODevice::ReadOnly)
            && currentFile.read(maxThemeBytes + 1) == defaultContents) {
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly)
                || file.write(legacyContents) != legacyContents.size() || !file.commit())
                return failure(QStringLiteral("无法迁移旧自定义主题到 custom-theme.json。"));
        }
    }
    auto result = readThemeFile(QUrl::fromLocalFile(path));
    if (hasValidLegacyTheme && result.value(QStringLiteral("ok")).toBool())
        result.insert(QStringLiteral("legacyMigrated"),
                      result.value(QStringLiteral("json")).toString().toUtf8() == legacyContents);
    return result;
}

QVariantMap AppPaths::saveCustomThemeFile(const QString &json) const
{
    const QByteArray contents = json.toUtf8();
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(contents, &parseError);
    if (contents.isEmpty() || contents.size() > maxThemeBytes
        || parseError.error != QJsonParseError::NoError || !document.isObject())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("主题文件不是有效的 JSON 对象，或超过 64 KB。")}};

    const QString path = customThemeFilePath();
    if (!dataLock_ || isLink(QFileInfo(path)))
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("软件存储尚未初始化，或主题文件是链接。")}};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("无法写入软件存储目录中的 custom-theme.json。")}};

    return {{QStringLiteral("ok"), true}};
}

QVariantMap AppPaths::readImportedThemeFiles() const
{
    if (!dataLock_)
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("软件存储尚未初始化。")}};
    const QDir directory(childPath(themeDirectory(), QStringLiteral("themes")));
    const QFileInfo info(directory.path());
    if (present(info) && (!info.isDir() || isLink(info)))
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("软件存储目录中的 themes 不是文件夹。")}};

    QVariantList themes;
    QStringList errors;
    for (const auto &info : directory.entryInfoList({QStringLiteral("*.json")},
             QDir::Files | QDir::NoSymLinks, QDir::Name)) {
        const QVariantMap result = readThemeFile(QUrl::fromLocalFile(info.absoluteFilePath()));
        if (!result.value(QStringLiteral("ok")).toBool()) {
            errors.append(info.fileName() + QStringLiteral("：") + result.value(QStringLiteral("error")).toString());
            continue;
        }
        themes.append(QVariantMap{{QStringLiteral("id"), info.completeBaseName()},
                                  {QStringLiteral("json"), result.value(QStringLiteral("json"))}});
    }
    return {{QStringLiteral("ok"), true}, {QStringLiteral("themes"), themes},
            {QStringLiteral("errors"), errors}};
}

QVariantMap AppPaths::saveImportedThemeFile(const QString &id, const QString &json) const
{
    const auto failure = [](const QString &message) {
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), message}};
    };
    if (!dataLock_)
        return failure(QStringLiteral("软件存储尚未初始化。"));
    static const QRegularExpression validId(QStringLiteral(R"(\A[A-Za-z0-9_-]{1,64}\z)"));
    if (!validId.match(id).hasMatch())
        return failure(QStringLiteral("主题文件标识无效。"));
    const QByteArray input = json.toUtf8();
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(input, &parseError);
    if (input.isEmpty() || input.size() > maxThemeBytes
        || parseError.error != QJsonParseError::NoError || !document.isObject())
        return failure(QStringLiteral("主题文件不是有效的 JSON 对象，或超过 64 KB。"));
    const QByteArray contents = document.toJson(QJsonDocument::Indented);
    if (contents.size() > maxThemeBytes)
        return failure(QStringLiteral("格式化后的主题文件超过 64 KB。"));
    const QString directory = childPath(themeDirectory(), QStringLiteral("themes"));
    if (isLink(QFileInfo(directory)) || !QDir().mkpath(directory))
        return failure(QStringLiteral("无法创建软件存储目录中的 themes 文件夹，请检查目录写入权限。"));
    const QString path = QDir(directory).filePath(id + QStringLiteral(".json"));
    const QFileInfo info(path);
    if (present(info)) {
        QFile existing(path);
        if (info.isFile() && !isLink(info) && info.size() <= maxThemeBytes
            && existing.open(QIODevice::ReadOnly)
            && QJsonDocument::fromJson(existing.read(maxThemeBytes + 1)) == document)
            return {{QStringLiteral("ok"), true}, {QStringLiteral("path"), path}};
        return failure(QStringLiteral("themes 中已有同名且内容不同的文件，未覆盖该文件。"));
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit())
        return failure(QStringLiteral("无法保存到软件存储目录的 themes 文件夹，请检查目录写入权限或磁盘空间。"));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("path"), path}};
}

namespace {

bool isMigrationDestination(const QString &source, const QString &destination)
{
    const QFileInfo sourceInfo(source);
    const QFileInfo destinationInfo(destination);
    if (!isSafeStorageDirectory(destination))
        return false;
    const QString sourcePath = sourceInfo.canonicalFilePath();
    const QString destinationPath = destinationInfo.canonicalFilePath();
    return !sourcePath.isEmpty() && !destinationPath.isEmpty()
        && !samePath(sourcePath, destinationPath)
        && !isWithin(destinationPath, sourcePath) && !isWithin(sourcePath, destinationPath);
}

} // namespace

bool AppPaths::setDataDirectory(const QString &path)
{
    const QString destination = absolutePath(path);
    if (!allowsDataDirectoryChange() || !dataLock_ || !pendingRestore_.isEmpty() || destination.isEmpty())
        return false;

    const bool keepCurrent = samePath(destination, dataDirectory_);
    if (!keepCurrent && (!isMigrationDestination(dataDirectory_, destination)
        || !emptyTransferTarget(destination) || !isWritableDirectory(destination)))
        return false;

    const QString pending = keepCurrent ? QString() : destination;
    if (!saveBootstrap(dataDirectory_, pending, themesInData_))
        return false;
    pendingDirectory_ = pending;
    emit dataDirectoryChanged();
    return true;
}

bool AppPaths::applyPendingDataDirectoryChange()
{
    if (!dataLock_)
        return fail(QStringLiteral("尚未锁定原数据目录。"));
    if (pendingDirectory_.isEmpty())
        return true;
    if (backupRunner_)
        return fail(QStringLiteral("请退出程序并重新启动以应用迁移。"));

    const QString destination = absolutePath(pendingDirectory_);
    if (destination.isEmpty())
        return fail(QStringLiteral("目标数据目录路径无效。"));
    if (samePath(destination, dataDirectory_))
        return setDataDirectory(dataDirectory_) || fail(QStringLiteral("无法保存存储配置。"));

    const QDir target(destination);
    if (!isMigrationDestination(dataDirectory_, destination) || !emptyTransferTarget(destination))
        return fail(QStringLiteral("目标数据目录不可用或已经包含文件。"));

    auto targetLock = storageLock(destination);
    if (!targetLock || target.entryList(directoryEntries) != QStringList{dataLockName})
        return fail(QStringLiteral("无法锁定空的目标数据目录。"));

    QTemporaryDir stage(target.filePath(QStringLiteral(".clipboardhistory-stage-XXXXXX")));
    if (!stage.isValid())
        return fail(QStringLiteral("无法在目标目录创建迁移副本。"));
    const QString copyError = writeStorageSnapshot(dataDirectory_, themeDirectory(), stage.path(),
                                                   SnapshotType::Migration);
    if (!copyError.isEmpty())
        return fail(copyError);
    if (!writeFile(stage.filePath(profileFileName), dataProfile(mode_)))
        return fail(QStringLiteral("无法写入迁移副本的存储标记。"));

    QStringList published;
    const auto rollback = [&] {
        bool ok = true;
        for (auto it = published.crbegin(); it != published.crend(); ++it)
            ok = QDir().rename(target.filePath(*it), stage.filePath(*it)) && ok;
        return ok;
    };
    for (const auto &name : QDir(stage.path()).entryList(directoryEntries)) {
        if (!QDir().rename(stage.filePath(name), target.filePath(name))) {
            return fail(rollback() ? QStringLiteral("无法发布迁移副本，仍使用原数据目录。")
                                   : QStringLiteral("迁移失败，仍使用原数据目录，目标有残留文件。"));
        }
        published.append(name);
    }
    if (!saveBootstrap(destination, {}, true)) {
        return fail(rollback() ? QStringLiteral("无法保存存储配置，仍使用原数据目录。")
                               : QStringLiteral("无法保存存储配置，仍使用原目录，目标有残留文件。"));
    }

    dataDirectory_ = destination;
    themesInData_ = true;
    pendingDirectory_.clear();
    dataLock_ = std::move(targetLock);
    emit dataDirectoryChanged();
    return true;
}

void AppPaths::setBackupRunner(BackupRunner runner)
{
    backupRunner_ = std::move(runner);
}

QVariantMap AppPaths::createBackup(const QUrl &url)
{
    const QString parent = absolutePath(url.toLocalFile());
    if (!dataLock_ || !allowsDataDirectoryChange() || !isSafeStorageDirectory(parent))
        return transferResult(QStringLiteral("请选择可用的本地备份位置。"));
    const auto parentCanonical = QFileInfo(parent).canonicalFilePath();
    const auto dataCanonical = QFileInfo(dataDirectory_).canonicalFilePath();
    const auto controlCanonical = QFileInfo(controlDirectory_).canonicalFilePath();
    if (samePath(parentCanonical, dataCanonical) || isWithin(parentCanonical, dataCanonical)
        || samePath(parentCanonical, controlCanonical) || isWithin(parentCanonical, controlCanonical))
        return transferResult(QStringLiteral("请选择软件存储目录和当前数据目录以外的位置。"));

    const QString data = dataDirectory_;
    const QString themes = themeDirectory();
    QVariantMap result;
    if (!backupRunner_ || !backupRunner_([&] {
        const QDir directory(parent);
        QTemporaryDir stage(directory.filePath(QStringLiteral(".clipboardhistory-stage-XXXXXX")));
        if (!stage.isValid()) {
            result = transferResult(QStringLiteral("无法在所选位置创建备份目录。"));
            return;
        }

        QString error = writeStorageSnapshot(data, themes, stage.path(), SnapshotType::Backup);
        if (error.isEmpty())
            error = sealStorageSnapshot(stage.path());
        if (!error.isEmpty()) {
            result = transferResult(error);
            return;
        }
        const QString destination = directory.filePath(QStringLiteral("ClipboardHistory-%1-%2")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")),
                 QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)));
        if (!QDir().rename(stage.path(), destination)) {
            result = transferResult(QStringLiteral("无法发布备份目录。"));
            return;
        }
        stage.setAutoRemove(false);
        result = transferResult({}, destination);
    })) {
        return transferResult(QStringLiteral("历史服务尚未就绪，请稍后重试。"));
    }
    return result;
}

QVariantMap AppPaths::scheduleRestore(const QUrl &url)
{
    if (!dataLock_ || !allowsDataDirectoryChange())
        return transferResult(QStringLiteral("存储服务尚未就绪。"));
    if (!pendingDirectory_.isEmpty() || !pendingRestore_.isEmpty())
        return transferResult(QStringLiteral("已有安排的迁移或恢复，请先取消或重启。"));
    const QString backup = absolutePath(url.toLocalFile());
    if (!isMigrationDestination(dataDirectory_, backup) || !isMigrationDestination(controlDirectory_, backup))
        return transferResult(QStringLiteral("请选择独立于当前数据和软件存储位置的备份文件夹。"));

    QTemporaryDir stage(childPath(controlDirectory_, QStringLiteral("restored-XXXXXX")));
    if (!stage.isValid())
        return transferResult(QStringLiteral("无法在软件存储目录创建恢复副本。"));
    const QString error = prepareStorageRestore(backup, stage.path());
    if (!error.isEmpty())
        return transferResult(error);
    if (!saveBootstrap(dataDirectory_, {}, themesInData_, stage.path()))
        return transferResult(QStringLiteral("无法保存待恢复的存储配置。"));

    stage.setAutoRemove(false);
    pendingRestore_ = stage.path();
    emit dataDirectoryChanged();
    return transferResult({}, pendingRestore_);
}

bool AppPaths::cancelRestore()
{
    if (!dataLock_ || pendingRestore_.isEmpty() || !saveBootstrap(dataDirectory_, {}, themesInData_))
        return false;
    // A canceled copy remains available for inspection and cannot become active.
    pendingRestore_.clear();
    emit dataDirectoryChanged();
    return true;
}

bool AppPaths::applyPendingRestore()
{
    if (!dataLock_)
        return fail(QStringLiteral("尚未锁定当前数据目录。"));
    if (pendingRestore_.isEmpty())
        return true;
    if (backupRunner_)
        return fail(QStringLiteral("请退出程序并重新启动以应用恢复。"));

    const QString candidate = pendingRestore_;
    if (!isMigrationDestination(dataDirectory_, candidate) || !isRestoreDirectoryName(QFileInfo(candidate).fileName()))
        return fail(QStringLiteral("待恢复档案目录无效，仍使用原档案。"));
    auto targetLock = storageLock(candidate);
    if (!targetLock)
        return fail(QStringLiteral("无法锁定待恢复档案，仍使用原档案。"));
    const QString error = verifyStorageSnapshot(candidate, true);
    if (!error.isEmpty())
        return fail(error);
    const QString profile = childPath(candidate, profileFileName);
    if (!checkProfile(candidate, dataProfile(mode_), false)
        || (!present(QFileInfo(profile)) && !writeFile(profile, dataProfile(mode_)))
        || !saveBootstrap(candidate, {}, true))
        return fail(QStringLiteral("无法登记恢复档案，仍使用原档案。"));

    dataDirectory_ = candidate;
    pendingRestore_.clear();
    themesInData_ = true;
    dataLock_ = std::move(targetLock);
    emit dataDirectoryChanged();
    return true;
}

} // namespace ClipboardHistory::Core
