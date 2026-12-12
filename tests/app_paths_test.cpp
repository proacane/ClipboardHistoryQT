#include "core/history/history_repository.h"
#include "core/history/image_store.h"
#include "core/settings/app_paths.h"
#include "core/settings/app_settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>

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

    CHECK(writeFile(destination.filePath(QStringLiteral("other.txt")), "keep"));
    CHECK(!paths.applyPendingDataDirectoryChange());
    CHECK(readFile(destination.filePath(QStringLiteral("other.txt"))) == "keep");
    CHECK(QFile::remove(destination.filePath(QStringLiteral("other.txt"))));
    CHECK(QDir().rmdir(destination.path()));
    CHECK(!paths.applyPendingDataDirectoryChange() && !QFileInfo::exists(destination.path()));
    CHECK(QDir().mkpath(destination.path()));

    // Force pointer publication to fail after the target has been copied.
    const QString backup = bootstrap + QStringLiteral(".saved");
    CHECK(QFile::rename(bootstrap, backup) && QDir().mkdir(bootstrap));
    CHECK(!paths.applyPendingDataDirectoryChange());
    CHECK(paths.currentDataDirectory() == source.path());
    CHECK(destination.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty());
    CHECK(QDir().rmdir(bootstrap) && QFile::rename(backup, bootstrap));

    CHECK(paths.applyPendingDataDirectoryChange());
    CHECK(paths.currentDataDirectory() == destination.path() && paths.pendingDataDirectory().isEmpty());
    CHECK(checkFixture(destination, QStringLiteral("待迁移")));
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
    return isolatedProfiles(scratch) && movePortableProfile(scratch) && adoptInstalledLegacy(scratch)
        && migrateAndRollback(scratch) && rejectsMissingFiles(scratch) ? 0 : 1;
}
