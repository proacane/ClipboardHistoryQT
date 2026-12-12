#include "core/history/history_repository.h"
#include "core/history/history_task_queue.h"
#include "core/history/image_store.h"
#include "core/settings/app_paths.h"
#include "core/settings/app_settings.h"
#include "core/settings/storage_snapshot.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimer>
#include <QTemporaryDir>
#include <cstdio>

#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
#include <winioctl.h>
#endif

using namespace ClipboardHistory::Core;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); return false; } } while (false)

namespace {

const auto databaseName = QStringLiteral("history.sqlite3");
const auto bootstrapName = QStringLiteral("ClipboardHistory.ini");
const auto configName = QStringLiteral("config.ini");
const auto profileName = QStringLiteral(".clipboardhistory-profile");
const auto imagesName = QStringLiteral("images");

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool ageFixture(const QDir &directory, const QString &content, bool oldConfig = false)
{
    CHECK(QDir().mkpath(directory.filePath(imagesName)));
    const QString configPath = directory.filePath(configName);
    if (oldConfig) {
        CHECK(writeFile(configPath, QStringLiteral("[Appearance]\nthemeMode=浅色\n").toUtf8()));
    } else {
        AppSettings settings(configPath);
        CHECK(settings.errorString().isEmpty());
    }
    ImageStore images(directory.filePath(imagesName), false);
    QImage original(2, 2, QImage::Format_ARGB32);
    original.fill(QColor(12, 34, 56));
    const auto stored = images.store(original);
    CHECK(stored);

    HistoryRepository history(directory.filePath(databaseName));
    CHECK(history.initialize());
    qint64 id = 0;
    CHECK(history.insert({QStringLiteral("image"), content, stored.reference, 123}, id));
    CHECK(history.setFavorite(id, true));
    return true;
}

bool checkFixture(const QDir &directory, const QString &content)
{
    HistoryRepository history(directory.filePath(databaseName), HistoryRepository::OpenMode::Existing);
    CHECK(history.initialize());
    const HistoryPage page = history.page(0, 2);
    CHECK(page.status && page.entries.size() == 1);
    const auto &entry = page.entries.first();
    CHECK(entry.content == content && entry.favorite);
    ImageStore images(directory.filePath(imagesName), false);
    QImage loaded;
    CHECK(images.load(entry.imageRef, loaded));
    CHECK(loaded.size() == QSize(2, 2) && loaded.pixelColor(1, 1) == QColor(12, 34, 56));
    return true;
}

bool isolatedProfiles(const QDir &scratch)
{
    const QString portableExe = scratch.filePath(QStringLiteral("portable"));
    const QString installedExe = scratch.filePath(QStringLiteral("installed-bin"));
    const QString installedRoot = scratch.filePath(QStringLiteral("installed-state"));
    CHECK(QDir().mkpath(portableExe) && QDir().mkpath(installedExe));

    AppPaths portable(AppPaths::Mode::Portable, portableExe);
    CHECK(portable.resolve() && portable.isNewDataDirectory());
    CHECK(!QFileInfo::exists(portable.currentDataDirectory()));
    CHECK(portable.prepareControlDirectory() && portable.prepareDataDirectory());
    CHECK(portable.currentDataDirectory() == QDir(portableExe).filePath(QStringLiteral("data")));
    CHECK(ageFixture(QDir(portable.currentDataDirectory()), QStringLiteral("便携")));

    AppPaths installed(AppPaths::Mode::Installed, installedExe, installedRoot);
    CHECK(installed.resolve() && installed.isNewDataDirectory());
    CHECK(installed.prepareControlDirectory() && installed.prepareDataDirectory());
    CHECK(installed.currentDataDirectory() == QDir(installedRoot).filePath(QStringLiteral("data")));
    CHECK(installed.customThemeFilePath() == QDir(installedRoot).filePath(QStringLiteral("custom-theme.json")));
    CHECK(!QFileInfo::exists(QDir(installedExe).filePath(bootstrapName)));
    CHECK(ageFixture(QDir(installed.currentDataDirectory()), QStringLiteral("安装")));

    for (const auto mode : {AppPaths::Mode::Debug, AppPaths::Mode::Test}) {
        const auto subdir = mode == AppPaths::Mode::Debug ? QStringLiteral("debug-storage")
                                                        : QStringLiteral("test-storage");
        const QString expected = QDir(portableExe).filePath(subdir + QStringLiteral("/data"));
        AppPaths isolated(mode, portableExe);
        CHECK(!isolated.allowsSystemStartup() && !isolated.allowsDataDirectoryChange());
        CHECK(isolated.resolve() && isolated.currentDataDirectory() == expected);
        CHECK(isolated.prepareControlDirectory() && isolated.prepareDataDirectory());
        CHECK(isolated.instanceKey() != portable.instanceKey());
        CHECK(!isolated.setDataDirectory(portable.currentDataDirectory()));
        CHECK(ageFixture(QDir(expected), subdir));
        CHECK(checkFixture(QDir(expected), subdir));
    }

    AppPaths noImplicitTestPath;
    CHECK(!noImplicitTestPath.resolve());
    CHECK(checkFixture(QDir(portable.currentDataDirectory()), QStringLiteral("便携")));
    CHECK(checkFixture(QDir(installed.currentDataDirectory()), QStringLiteral("安装")));

    // A copied release bootstrap must not grant a debug process access to release data.
    AppPaths debug(AppPaths::Mode::Debug, installedExe);
    CHECK(debug.prepareControlDirectory());
    CHECK(QFile::copy(portable.bootstrapFilePath(), debug.bootstrapFilePath()));
    CHECK(!debug.resolve());
    CHECK(!QFileInfo::exists(QDir(debug.controlDirectory()).filePath(QStringLiteral("data"))));

    const QString unregisteredExe = scratch.filePath(QStringLiteral("unregistered"));
    const QString devData = QDir(unregisteredExe).filePath(QStringLiteral("debug-storage/data"));
    CHECK(ageFixture(QDir(devData), QStringLiteral("其他实例")));
    AppPaths unregistered(AppPaths::Mode::Debug, unregisteredExe);
    CHECK(!unregistered.resolve());
    CHECK(!QFileInfo::exists(unregistered.bootstrapFilePath()));
    return true;
}

bool movePortableProfile(const QDir &scratch)
{
    const QString original = scratch.filePath(QStringLiteral("portable-original"));
    const QString moved = scratch.filePath(QStringLiteral("portable-moved"));
    CHECK(QDir().mkdir(original));
    {
        AppPaths paths(AppPaths::Mode::Portable, original);
        CHECK(paths.resolve() && paths.prepareControlDirectory() && paths.prepareDataDirectory());
        CHECK(ageFixture(QDir(paths.currentDataDirectory()), QStringLiteral("随程序移动")));
        CHECK(paths.readCustomThemeFile().value(QStringLiteral("ok")).toBool());
    }
    CHECK(QDir().rename(original, moved));
    AppPaths reopened(AppPaths::Mode::Portable, moved);
    CHECK(reopened.resolve() && reopened.prepareDataDirectory());
    CHECK(reopened.currentDataDirectory() == QDir(moved).filePath(QStringLiteral("data")));
    CHECK(checkFixture(QDir(reopened.currentDataDirectory()), QStringLiteral("随程序移动")));
    const QString theme = reopened.customThemeFilePath();
    CHECK(QFile::rename(theme, theme + QStringLiteral(".saved")));
    CHECK(!reopened.readCustomThemeFile().value(QStringLiteral("ok")).toBool());
    CHECK(!QFile::exists(theme) && !QFileInfo::exists(original));
    return true;
}

bool adoptInstalledLegacy(const QDir &scratch)
{
    const QDir exe(scratch.filePath(QStringLiteral("old-program")));
    const QString root = scratch.filePath(QStringLiteral("new-control"));
    const QDir data(exe.filePath(QStringLiteral("data")));
    const QString jsonName = QStringLiteral("custom-theme.json");
    CHECK(ageFixture(data, QStringLiteral("升级历史"), true));
    CHECK(exe.mkpath(QStringLiteral("themes")));
    CHECK(writeFile(exe.filePath(jsonName), R"({"name":"legacy"})"));
    CHECK(writeFile(exe.filePath(QStringLiteral("themes/sample.json")), R"({"name":"imported"})"));

    {
        AppPaths paths(AppPaths::Mode::Installed, exe.path(), root);
        CHECK(paths.resolve() && !paths.isNewDataDirectory());
        CHECK(paths.currentDataDirectory() == data.path());
        CHECK(paths.prepareControlDirectory() && paths.prepareDataDirectory());
        CHECK(readFile(paths.customThemeFilePath()) == readFile(exe.filePath(jsonName)));
        const QVariantMap imported = paths.readImportedThemeFiles();
        CHECK(imported.value(QStringLiteral("ok")).toBool());
        CHECK(imported.value(QStringLiteral("themes")).toList().size() == 1);
        CHECK(!QFileInfo::exists(QDir(root).filePath(QStringLiteral("data"))));
        AppSettings preferences(paths.configFilePath());
        CHECK(preferences.errorString().isEmpty() && preferences.themeMode() == QStringLiteral("浅色"));
        CHECK(checkFixture(data, QStringLiteral("升级历史")));
    }
    AppPaths reopened(AppPaths::Mode::Installed, exe.path(), root);
    CHECK(reopened.resolve() && reopened.currentDataDirectory() == data.path());
    CHECK(QFile::rename(data.filePath(databaseName), data.filePath(QStringLiteral("history.saved"))));
    CHECK(!reopened.resolve());
    CHECK(!QFileInfo::exists(data.filePath(databaseName)));
    return true;
}

bool migrateAndRollback(const QDir &scratch)
{
    const QDir exe(scratch.filePath(QStringLiteral("migration-program")));
    const QDir source(scratch.filePath(QStringLiteral("旧存档 # %")));
    QDir destination(scratch.filePath(QStringLiteral("新存档 # %")));
    CHECK(QDir().mkpath(exe.path()) && QDir().mkpath(destination.path()));
    CHECK(ageFixture(source, QStringLiteral("待迁移"), true));
    CHECK(ageFixture(QDir(exe.filePath(QStringLiteral("data"))), QStringLiteral("备用目录")));
    const QString bootstrap = exe.filePath(bootstrapName);
    {
        QSettings previous(bootstrap, QSettings::IniFormat);
        previous.setValue(QStringLiteral("Storage/dataDirectory"), source.path());
        previous.setValue(QStringLiteral("Storage/pendingDataDirectory"), destination.path());
        previous.setValue(QStringLiteral("Other/unknown"), 73);
        previous.sync();
        CHECK(previous.status() == QSettings::NoError);
    }

    AppPaths paths(AppPaths::Mode::Portable, exe.path());
    CHECK(paths.resolve() && paths.currentDataDirectory() == source.path());
    CHECK(paths.prepareControlDirectory() && paths.prepareDataDirectory());
    CHECK(paths.pendingDataDirectory() == destination.path());

    // A live owner of an empty target must never be mistaken for a stale lock.
    {
        QLockFile live(destination.filePath(QStringLiteral(".clipboardhistory-storage.lock")));
        CHECK(live.tryLock(0));
        CHECK(!paths.applyPendingDataDirectoryChange());
        CHECK(live.isLocked());
    }

    CHECK(writeFile(destination.filePath(QStringLiteral("other.txt")), "keep"));
    CHECK(!paths.applyPendingDataDirectoryChange());
    CHECK(readFile(destination.filePath(QStringLiteral("other.txt"))) == "keep");
    CHECK(QFile::remove(destination.filePath(QStringLiteral("other.txt"))));
    CHECK(QDir().rmdir(destination.path()));
    CHECK(!paths.applyPendingDataDirectoryChange() && !QFileInfo::exists(destination.path()));
    CHECK(QDir().mkpath(destination.path()));

    CHECK(source.mkpath(QStringLiteral("cache")));
    CHECK(writeFile(source.filePath(QStringLiteral("cache/rebuild.bin")), "cache"));
    CHECK(writeFile(source.filePath(QStringLiteral("keep.bin")), "keep"));
#ifdef Q_OS_WIN
    // A sparse file exercises the free-space rejection without filling the disk.
    {
        const QString path = source.filePath(QStringLiteral("synthetic-sparse.bin"));
        QFile sparse(path);
        CHECK(sparse.open(QIODevice::ReadWrite));
        DWORD result = 0;
        const HANDLE handle = reinterpret_cast<HANDLE>(_get_osfhandle(sparse.handle()));
        if (DeviceIoControl(handle, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &result, nullptr)) {
            CHECK(sparse.resize(QStorageInfo(destination.path()).bytesAvailable() + 16 * 1024 * 1024));
            sparse.close();
            CHECK(!paths.applyPendingDataDirectoryChange());
            CHECK(paths.errorString().contains(QStringLiteral("可用空间")));
            std::puts("Sparse fixture exercised the insufficient-space check.");
            CHECK(destination.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty());
        }
        CHECK(sparse.remove());
    }
#endif
    CHECK(writeFile(paths.customThemeFilePath(), R"({"name":"迁移主题"})"));
    CHECK(paths.saveImportedThemeFile(QStringLiteral("sample"), QStringLiteral(R"({"name":"导入"})"))
          .value(QStringLiteral("ok")).toBool());

    // A stale lock must not make an otherwise empty destination unusable.
    CHECK(writeFile(destination.filePath(QStringLiteral(".clipboardhistory-storage.lock")),
                    "2147483647\nClipboardHistory\n\n\n\n"));

    // Force pointer publication to fail after the target has been copied.
    const QString backup = bootstrap + QStringLiteral(".saved");
    CHECK(QFile::rename(bootstrap, backup) && QDir().mkdir(bootstrap));
    CHECK(!paths.applyPendingDataDirectoryChange());
    CHECK(paths.currentDataDirectory() == source.path());
    CHECK(destination.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty());
    CHECK(QDir().rmdir(bootstrap) && QFile::rename(backup, bootstrap));

    const auto imageName = QDir(paths.imagesDirectory()).entryList({QStringLiteral("*.png")}, QDir::Files).first();
    const QString imagePath = QDir(paths.imagesDirectory()).filePath(imageName);
    const QByteArray image = readFile(imagePath);
    CHECK(writeFile(imagePath, "damaged PNG"));
    CHECK(!paths.applyPendingDataDirectoryChange());
    CHECK(paths.currentDataDirectory() == source.path());
    CHECK(destination.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty());
    CHECK(QFile::remove(imagePath));

    CHECK(!paths.applyPendingDataDirectoryChange());
    CHECK(destination.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty());
    CHECK(writeFile(imagePath, image));

    const QString sourceDatabase = source.filePath(databaseName);
    const QByteArray originalDatabase = readFile(sourceDatabase);
    QByteArray corruptDatabase = originalDatabase;
    CHECK(corruptDatabase.size() > 100);
    corruptDatabase[100] = char(0);
    CHECK(writeFile(sourceDatabase, corruptDatabase));
    CHECK(!paths.applyPendingDataDirectoryChange() && paths.currentDataDirectory() == source.path());
    CHECK(destination.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty());
    CHECK(writeFile(sourceDatabase, originalDatabase));

    CHECK(paths.applyPendingDataDirectoryChange());
    CHECK(paths.currentDataDirectory() == destination.path() && paths.pendingDataDirectory().isEmpty());
    CHECK(checkFixture(destination, QStringLiteral("待迁移")));
    CHECK(!destination.exists(QStringLiteral("cache")));
    CHECK(readFile(destination.filePath(QStringLiteral("keep.bin"))) == "keep");
    CHECK(QFileInfo(paths.customThemeFilePath()).absoluteFilePath().startsWith(destination.path() + '/'));
    CHECK(readFile(paths.customThemeFilePath()) == R"({"name":"迁移主题"})");
    CHECK(paths.readImportedThemeFiles().value(QStringLiteral("themes")).toList().size() == 1);
    CHECK(checkFixture(source, QStringLiteral("待迁移")));
    CHECK(checkFixture(QDir(exe.filePath(QStringLiteral("data"))), QStringLiteral("备用目录")));
    const QSettings changed(bootstrap, QSettings::IniFormat);
    CHECK(changed.value(QStringLiteral("Storage/dataDirectory")).toString() == destination.path());
    CHECK(!changed.contains(QStringLiteral("Storage/pendingDataDirectory")));
    CHECK(changed.value(QStringLiteral("Other/unknown")).toInt() == 73);
    const QString nextDestination = scratch.filePath(QStringLiteral("another-empty-target"));
    CHECK(QDir().mkpath(nextDestination));
    CHECK(paths.setDataDirectory(nextDestination) && paths.pendingDataDirectory() == nextDestination);
    CHECK(paths.setDataDirectory(destination.path()) && paths.pendingDataDirectory().isEmpty());

    AppPaths reopened(AppPaths::Mode::Portable, exe.path());
    CHECK(reopened.resolve() && reopened.currentDataDirectory() == destination.path());
    const QByteArray pointer = readFile(bootstrap);
    CHECK(QFile::rename(bootstrap, backup));
    CHECK(!reopened.resolve() && !QFileInfo::exists(bootstrap));
    CHECK(QFile::rename(backup, bootstrap) && reopened.resolve());
    for (const auto &name : {databaseName, imagesName, configName, profileName}) {
        CHECK(destination.rename(name, name + QStringLiteral(".saved")));
        CHECK(!reopened.resolve());
        CHECK(!QFileInfo::exists(destination.filePath(name)) && readFile(bootstrap) == pointer);
        CHECK(destination.rename(name + QStringLiteral(".saved"), name));
    }
    CHECK(destination.rename(databaseName, QStringLiteral("history.saved")));
    CHECK(writeFile(destination.filePath(databaseName), {}));
    CHECK(!reopened.resolve() && QFileInfo(destination.filePath(databaseName)).size() == 0);
    return true;
}

bool migrateWithWal(const QDir &scratch)
{
    const QDir control(scratch.filePath(QStringLiteral("wal-migration")));
    const QDir target(scratch.filePath(QStringLiteral("wal-migration-target")));
    CHECK(QDir().mkpath(control.path()) && QDir().mkpath(target.path()));
    QString source;
    {
        AppPaths paths(AppPaths::Mode::Portable, control.path());
        CHECK(paths.prepareControlDirectory() && paths.prepareDataDirectory());
        CHECK(ageFixture(QDir(paths.currentDataDirectory()), QStringLiteral("未合并的 WAL")));
        source = paths.databaseFilePath();
        CHECK(paths.setDataDirectory(target.path()));
    }

    const QString connection = QStringLiteral("synthetic-migration-wal");
    {
        // Keep the WAL on disk and make no database writes during the simulated restart.
        auto keeper = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        keeper.setDatabaseName(source);
        CHECK(keeper.open());
        QSqlQuery sql(keeper);
        CHECK(sql.exec(QStringLiteral("PRAGMA journal_mode=WAL")) && sql.next());
        sql.finish();
        CHECK(sql.exec(QStringLiteral("PRAGMA wal_autocheckpoint=0")));
        CHECK(sql.exec(QStringLiteral("UPDATE history_entries SET note = 'kept in WAL'")));
        const QString walPath = source + QStringLiteral("-wal");
        const QByteArray wal = readFile(walPath);
        const QByteArray main = readFile(source);
        CHECK(!wal.isEmpty() && !main.contains("kept in WAL"));

        AppPaths paths(AppPaths::Mode::Portable, control.path());
        CHECK(paths.prepareDataDirectory() && paths.applyPendingDataDirectoryChange());
        CHECK(paths.currentDataDirectory() == target.path());
        CHECK(readFile(walPath) == wal && readFile(source) == main);
        CHECK(!target.exists(databaseName + QStringLiteral("-wal"))
              && !target.exists(databaseName + QStringLiteral("-shm")));
        HistoryRepository moved(paths.databaseFilePath(), HistoryRepository::OpenMode::Existing);
        CHECK(moved.initialize());
        const HistoryPage page = moved.page(0, 2);
        CHECK(page.status && page.entries.size() == 1
              && page.entries.first().note == QStringLiteral("kept in WAL"));
    }
    QSqlDatabase::removeDatabase(connection);
    return true;
}

bool runBackupRestoreRoundTrip(const QDir &scratch)
{
    const QDir control(scratch.filePath(QStringLiteral("备份程序")));
    const QDir backups(scratch.filePath(QStringLiteral("备份文件 # %")));
    CHECK(QDir().mkpath(control.path()) && QDir().mkpath(backups.path()));
    const auto backupUrl = QUrl::fromLocalFile(backups.path());
    const QByteArray theme = R"({"name":"自定义"})";
    QString original;
    QString staged;
    QString backup;
    {
        AppPaths paths(AppPaths::Mode::Portable, control.path());
        CHECK(paths.prepareControlDirectory() && paths.prepareDataDirectory());
        original = paths.currentDataDirectory();
        CHECK(ageFixture(QDir(original), QStringLiteral("备份原有图片")));
        AppSettings prefs(paths.configFilePath());
        prefs.setStartWithWindows(true);
        prefs.setAutoPasteIntoPreviousWindow(true);
        prefs.setDoubleClickToPaste(true);
        prefs.setMaximumEntries(3);
        prefs.setRetentionHours(2);
        prefs.setThemeMode(QStringLiteral("自定义"));
        CHECK(prefs.startWithWindows() && prefs.maximumEntries() == 3);
        CHECK(paths.saveCustomThemeFile(QString::fromUtf8(theme)).value(QStringLiteral("ok")).toBool());
        CHECK(paths.saveImportedThemeFile(QStringLiteral("saved"), QStringLiteral(R"({"name":"收藏主题"})"))
              .value(QStringLiteral("ok")).toBool());

        QDir live(original);
        CHECK(live.mkpath(QStringLiteral("cache")));
        CHECK(writeFile(live.filePath(QStringLiteral("cache/generated")), "skip"));
        CHECK(writeFile(live.filePath(QStringLiteral("unrelated.txt")), "skip backup"));

        // Keep a connection open in WAL mode so recent commits are only in the log.
        const auto connection = QStringLiteral("synthetic-storage-wal");
        {
            auto keeper = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            keeper.setDatabaseName(paths.databaseFilePath());
            CHECK(keeper.open());
            QSqlQuery sql(keeper);
            CHECK(sql.exec(QStringLiteral("PRAGMA journal_mode=WAL")) && sql.next()
                  && sql.value(0).toString() == QStringLiteral("wal"));
            sql.finish();
            CHECK(sql.exec(QStringLiteral("PRAGMA wal_autocheckpoint=0")));

            HistoryTaskQueue queue(paths.databaseFilePath(), paths.imagesDirectory(),
                                   HistoryRepository::OpenMode::Existing);
            QEventLoop wait;
            bool ready = false;
            QObject::connect(&queue, &HistoryTaskQueue::initialized, &wait, [&](const auto &status) {
                ready = static_cast<bool>(status);
                wait.quit();
            });
            QTimer::singleShot(5000, &wait, &QEventLoop::quit);
            wait.exec();
            CHECK(ready);
            paths.setBackupRunner([&](const std::function<void()> &operation) {
                return queue.runBackup(operation);
            });
            CHECK(!paths.createBackup(paths.currentDataDirectoryUrl()).value(QStringLiteral("ok")).toBool());
            QImage newImage(3, 4, QImage::Format_ARGB32);
            newImage.fill(QColor(50, 100, 200));
            CHECK(queue.submit({QStringLiteral("image"), {}, newImage}) == HistoryTaskQueue::SubmitResult::Accepted);
            CHECK(queue.submit({QStringLiteral("text"), QStringLiteral("待写入备份"), {}})
                  == HistoryTaskQueue::SubmitResult::Accepted);
            const QVariantMap result = paths.createBackup(backupUrl);
            if (!result.value(QStringLiteral("ok")).toBool())
                std::fprintf(stderr, "%s\n", qPrintable(result.value(QStringLiteral("error")).toString()));
            CHECK(result.value(QStringLiteral("ok")).toBool());
            backup = result.value(QStringLiteral("path")).toString();
            CHECK(QFileInfo(paths.databaseFilePath() + QStringLiteral("-wal")).size() > 0);
            CHECK(queue.submit({QStringLiteral("text"), QStringLiteral("备份之后写入"), {}})
                  == HistoryTaskQueue::SubmitResult::Accepted);
            CHECK(queue.runBackup([] {}));
            paths.setBackupRunner({});
        }
        QSqlDatabase::removeDatabase(connection);

        const QDir saved(backup);
        CHECK(saved.exists(QStringLiteral("manifest.json")) && !saved.exists(QStringLiteral("cache"))
              && !saved.exists(QStringLiteral("history.sqlite3-wal"))
              && !saved.exists(QStringLiteral("history.sqlite3-shm"))
              && !saved.exists(QStringLiteral("unrelated.txt"))
              && !saved.exists(QStringLiteral(".clipboardhistory-storage.lock")));
        CHECK(readFile(saved.filePath(configName)) == readFile(paths.configFilePath()));
        CHECK(verifyStorageSnapshot(backup).isEmpty());

        const auto restoreUrl = QUrl::fromLocalFile(backup);
        const QString manifest = snapshotManifestPath(backup);
        const QByteArray manifestBytes = readFile(manifest);
        CHECK(writeFile(manifest, manifestBytes + "tampered"));
        CHECK(!paths.scheduleRestore(restoreUrl).value(QStringLiteral("ok")).toBool());
        CHECK(paths.pendingRestoreDirectory().isEmpty() && paths.currentDataDirectory() == original);
        CHECK(writeFile(manifest, manifestBytes));
        CHECK(writeFile(saved.filePath(QStringLiteral("extra.txt")), "unexpected"));
        CHECK(!paths.scheduleRestore(restoreUrl).value(QStringLiteral("ok")).toBool());
        CHECK(QFile::remove(saved.filePath(QStringLiteral("extra.txt"))));

        const QString savedConfig = saved.filePath(configName);
        const QByteArray config = readFile(savedConfig);
        CHECK(writeFile(savedConfig, "tampered"));
        CHECK(!paths.scheduleRestore(restoreUrl).value(QStringLiteral("ok")).toBool());
        CHECK(writeFile(savedConfig, config));

        const QString savedDatabase = saved.filePath(databaseName);
        const QByteArray database = readFile(savedDatabase);
        QByteArray brokenDatabase = database;
        CHECK(brokenDatabase.size() > 100);
        brokenDatabase[100] = char(0);
        CHECK(writeFile(savedDatabase, brokenDatabase));
        CHECK(sealStorageSnapshot(backup).isEmpty());
        CHECK(!paths.scheduleRestore(restoreUrl).value(QStringLiteral("ok")).toBool());
        CHECK(writeFile(savedDatabase, database) && writeFile(manifest, manifestBytes));

        HistoryRepository liveHistory(paths.databaseFilePath(), HistoryRepository::OpenMode::Existing);
        CHECK(liveHistory.initialize());
        CHECK(liveHistory.page(0, 10).entries.size() == 4);
        CHECK(paths.scheduleRestore(restoreUrl).value(QStringLiteral("ok")).toBool());
        CHECK(paths.cancelRestore() && paths.pendingRestoreDirectory().isEmpty());
        CHECK(paths.scheduleRestore(restoreUrl).value(QStringLiteral("ok")).toBool());
        staged = paths.pendingRestoreDirectory();
        CHECK(!staged.isEmpty() && staged != original && paths.currentDataDirectory() == original);
        CHECK(!paths.scheduleRestore(restoreUrl).value(QStringLiteral("ok")).toBool());

        CHECK(liveHistory.page(0, 10).entries.size() == 4);
        CHECK(liveHistory.page(0, 1).entries.first().content == QStringLiteral("备份之后写入"));
    }

    // Recheck the staged copy at startup, preserving the original pointer on failure.
    {
        AppPaths paths(AppPaths::Mode::Portable, control.path());
        CHECK(paths.prepareDataDirectory());
        const QString configPath = QDir(staged).filePath(configName);
        const QByteArray config = readFile(configPath);
        CHECK(writeFile(configPath, config + "damaged"));
        CHECK(!paths.applyPendingRestore());
        CHECK(paths.currentDataDirectory() == original && paths.pendingRestoreDirectory() == staged);
        CHECK(writeFile(configPath, config));

        const QString pointer = paths.bootstrapFilePath();
        CHECK(QFile::rename(pointer, pointer + QStringLiteral(".saved")) && QDir().mkdir(pointer));
        CHECK(!paths.applyPendingRestore() && paths.currentDataDirectory() == original);
        CHECK(QDir().rmdir(pointer) && QFile::rename(pointer + QStringLiteral(".saved"), pointer));

        CHECK(paths.applyPendingRestore());
        CHECK(paths.currentDataDirectory() == staged && paths.pendingRestoreDirectory().isEmpty());
        const AppSettings prefs(paths.configFilePath(), false);
        CHECK(prefs.errorString().isEmpty() && prefs.maximumEntries() == 0 && prefs.retentionHours() == 0);
        CHECK(!prefs.startWithWindows() && !prefs.autoPasteIntoPreviousWindow() && !prefs.doubleClickToPaste());
        CHECK(prefs.themeMode() == QStringLiteral("自定义"));
        CHECK(readFile(paths.customThemeFilePath()) == theme);
        CHECK(paths.readImportedThemeFiles().value(QStringLiteral("themes")).toList().size() == 1);

        HistoryRepository restored(paths.databaseFilePath(), HistoryRepository::OpenMode::Existing);
        CHECK(restored.initialize());
        const auto page = restored.page(0, 10);
        CHECK(page.status && page.entries.size() == 3);
        CHECK(page.entries.at(0).content == QStringLiteral("待写入备份"));
        const auto image = page.entries.at(1);
        QImage pixels;
        CHECK(ImageStore(paths.imagesDirectory(), false).load(image.imageRef, pixels));
        CHECK(pixels.size() == QSize(3, 4) && pixels.pixelColor(1, 1) == QColor(50, 100, 200));
    }
    AppPaths reopened(AppPaths::Mode::Portable, control.path());
    CHECK(reopened.prepareDataDirectory() && reopened.currentDataDirectory() == staged);
    CHECK(verifyStorageSnapshot(backup).isEmpty());
    HistoryRepository originalHistory(QDir(original).filePath(databaseName), HistoryRepository::OpenMode::Existing);
    CHECK(originalHistory.initialize());
    const auto originalPage = originalHistory.page(0, 10);
    CHECK(originalPage.status && originalPage.entries.size() == 4);
    return true;
}

bool rejectsMissingFiles(const QDir &scratch)
{
    const QDir exe(scratch.filePath(QStringLiteral("legacy-missing")));
    const QString missing = scratch.filePath(QStringLiteral("offline-disk"));
    CHECK(ageFixture(QDir(exe.filePath(QStringLiteral("data"))), QStringLiteral("本地备用")));
    const QString bootstrap = exe.filePath(bootstrapName);
    {
        QSettings old(bootstrap, QSettings::IniFormat);
        old.setValue(QStringLiteral("Storage/dataDirectory"), missing);
        old.sync();
        CHECK(old.status() == QSettings::NoError);
    }
    AppPaths portable(AppPaths::Mode::Portable, exe.path());
    CHECK(!portable.resolve() && portable.currentDataDirectory() == missing);
    CHECK(!QFileInfo::exists(missing));
    const QString newControl = scratch.filePath(QStringLiteral("new-empty-installed-root"));
    AppPaths installed(AppPaths::Mode::Installed, exe.path(), newControl);
    CHECK(!installed.resolve() && installed.currentDataDirectory() == missing);
    CHECK(!QFileInfo::exists(newControl));

    const QString absent = scratch.filePath(QStringLiteral("absent #.sqlite"));
    HistoryRepository repository(absent, HistoryRepository::OpenMode::Existing);
    CHECK(repository.initialize().error == RepositoryError::OpenFailed && !QFileInfo::exists(absent));
    CHECK(writeFile(absent, {}));
    CHECK(repository.initialize().error == RepositoryError::UnsupportedSchemaVersion
          && QFileInfo(absent).size() == 0);
    const QString missingConfig = scratch.filePath(QStringLiteral("missing-config.ini"));
    AppSettings existingSettings(missingConfig, false);
    CHECK(!existingSettings.errorString().isEmpty() && !QFile::exists(missingConfig));
    ImageStore images(missing, false);
    QImage image(1, 1, QImage::Format_ARGB32);
    image.fill(Qt::white);
    CHECK(images.store(image).error == ImageStoreError::DirectoryUnavailable && !QFileInfo::exists(missing));
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir directory(QDir::current().filePath(QStringLiteral("storage-XXXXXX")));
    if (!directory.isValid())
        return 1;
    const QDir scratch(directory.path());
    if (app.arguments().contains(QStringLiteral("--backup-restore")))
        return runBackupRestoreRoundTrip(scratch) ? 0 : 1;
    return isolatedProfiles(scratch) && movePortableProfile(scratch) && adoptInstalledLegacy(scratch)
        && migrateAndRollback(scratch) && migrateWithWal(scratch) && rejectsMissingFiles(scratch) ? 0 : 1;
}
