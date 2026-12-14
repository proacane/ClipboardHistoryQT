#include "core/settings/app_settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>

using namespace ClipboardHistory::Core;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); return false; } } while (false)

namespace {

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

bool migrateAndReopen(const QString &path)
{
    const QByteArray legacy = QStringLiteral(
        "[Appearance]\n"
        "themeMode=蓝色\n"
        "selectedImportedThemeId=春节\n"
        "windowSizeWidth=620\n"
        "windowSizeHeight=710\n"
        "resolutionLocked=true\n"
        "alwaysOnTop=1\n"
        "autoHideOnBlur=true\n"
        "doubleClickToPaste=true\n"
        "globalHotkey=Ctrl+Alt+F12\n"
        "autoPasteIntoPreviousWindow=false\n"
        "startWithWindows=true\n"
        "closeAction=tray\n"
        "maximumEntries=1234\n"
        "retentionHours=336\n"
        "unknownPreference=保留\n"
        "[Plugin]\n"
        "name=本地插件\n").toUtf8();
    CHECK(writeFile(path, legacy));
    {
        QSettings old(path, QSettings::IniFormat);
        old.setValue(QStringLiteral("Appearance/customThemeJson"), QStringLiteral(R"({"name":"合成主题"})"));
        old.setValue(QStringLiteral("Appearance/importedThemesJson"), QStringLiteral(R"([{"id":"sample"}])"));
        old.sync();
        CHECK(old.status() == QSettings::NoError);
    }
    AppSettings migrated(path);
    CHECK(migrated.errorString().isEmpty());
    CHECK(migrated.themeMode() == QStringLiteral("蓝色"));
    CHECK(migrated.selectedImportedThemeId() == QStringLiteral("春节"));
    CHECK(migrated.customThemeJson() == QStringLiteral(R"({"name":"合成主题"})"));
    CHECK(migrated.importedThemesJson() == QStringLiteral(R"([{"id":"sample"}])"));
    CHECK(migrated.windowSizeWidth() == 620 && migrated.windowSizeHeight() == 710);
    CHECK(migrated.alwaysOnTop() && migrated.resolutionLocked() && migrated.autoHideOnBlur());
    CHECK(migrated.doubleClickToPaste() && !migrated.autoPasteIntoPreviousWindow() && migrated.startWithWindows());
    CHECK(migrated.globalHotkey() == QStringLiteral("Ctrl+Alt+F12"));
    CHECK(migrated.closeAction() == QStringLiteral("tray"));
    CHECK(migrated.maximumEntries() == 1234 && migrated.retentionHours() == 336);
    {
        QSettings written(path, QSettings::IniFormat);
        CHECK(written.value(QStringLiteral("meta/schemaVersion")).toInt() == 2);
        CHECK(written.value(QStringLiteral("Window/windowSizeWidth")).toInt() == 620);
        CHECK(written.value(QStringLiteral("Appearance/windowSizeWidth")).toInt() == 620);
        CHECK(written.value(QStringLiteral("Interaction/doubleClickToPaste")).toBool());
        CHECK(written.value(QStringLiteral("Windows/startWithWindows")).toBool());
        CHECK(written.value(QStringLiteral("Retention/retentionHours")).toInt() == 336);
        CHECK(written.value(QStringLiteral("Appearance/unknownPreference")).toString() == QStringLiteral("保留"));
        CHECK(written.value(QStringLiteral("Plugin/name")).toString() == QStringLiteral("本地插件"));
    }

    const QByteArray beforeReopen = readFile(path);
    AppSettings reopened(path);
    CHECK(reopened.errorString().isEmpty());
    CHECK(readFile(path) == beforeReopen);
    int changes = 0;
    QObject::connect(&reopened, &AppSettings::maximumEntriesChanged, [&changes] { ++changes; });
    CHECK(reopened.setProperty("maximumEntries", 42));
    CHECK(reopened.setProperty("maximumEntries", 42));
    CHECK(changes == 1);
    CHECK(reopened.glassPreset() == QStringLiteral("aurora"));
    reopened.setGlassPreset(QStringLiteral("mist"));
    reopened.setGlassTextMode(QStringLiteral("light"));
    reopened.setGlassBaseColor(QStringLiteral("#aabbcc"));
    reopened.setGlassGradientStrength(100);
    reopened.setGlassOpacity(20);
    reopened.setGlassPrimaryColor(QStringLiteral("invalid"));
    CHECK(reopened.glassBaseColor() == QStringLiteral("#AABBCC"));
    CHECK(reopened.glassGradientStrength() == 60 && reopened.glassOpacity() == 65);
    CHECK(reopened.glassPrimaryColor() == QStringLiteral("#3B82F6"));
    reopened.setGlobalHotkey(QString());
    reopened.setCustomThemeJson(QString());

    AppSettings saved(path);
    CHECK(saved.errorString().isEmpty());
    CHECK(saved.maximumEntries() == 42 && saved.globalHotkey().isEmpty() && saved.customThemeJson().isEmpty());
    CHECK(saved.glassPreset() == QStringLiteral("mist"));
    CHECK(saved.glassTextMode() == QStringLiteral("light"));
    CHECK(saved.glassBaseColor() == QStringLiteral("#AABBCC"));
    QSettings compatibility(path, QSettings::IniFormat);
    CHECK(compatibility.value(QStringLiteral("Appearance/maximumEntries")).toInt() == 1234);
    CHECK(compatibility.value(QStringLiteral("Appearance/customThemeJson")).toString() == migrated.customThemeJson());
    return true;
}

bool newGlassDefault(const QString &path)
{
    AppSettings fresh(path);
    CHECK(fresh.windowSizeWidth() == 600 && fresh.windowSizeHeight() == 460);
    CHECK(fresh.errorString().isEmpty());
    CHECK(fresh.themeMode() == QStringLiteral("液态玻璃"));
    CHECK(fresh.glassPreset() == QStringLiteral("aurora"));
    CHECK(fresh.copyToast());
    fresh.setCopyToast(false);
    AppSettings reopened(path);
    CHECK(reopened.themeMode() == QStringLiteral("液态玻璃"));
    CHECK(!reopened.copyToast());
    return true;
}

bool validateValues(const QString &path)
{
    const QByteArray values = QStringLiteral(
        "[meta]\nschemaVersion=1\n"
        "[Appearance]\n"
        "themeMode=跟随系统\nmaximumEntries=19\nretentionHours=24\n"
        "windowSizeWidth=-800\nwindowSizeHeight=99999\ncloseAction=unknown\n"
        "autoPasteIntoPreviousWindow=maybe\nstartWithWindows=invalid\n"
        "[Interaction]\nglobalHotkey=Ctrl+F3, Ctrl+F4\n"
        "[Retention]\nmaximumEntries=2147483648\nretentionHours=87601\n").toUtf8();
    CHECK(writeFile(path, values));
    AppSettings settings(path);
    CHECK(settings.errorString().isEmpty());
    CHECK(settings.themeMode() == QStringLiteral("暗色"));
    CHECK(settings.closeAction() == QStringLiteral("ask"));
    CHECK(settings.globalHotkey() == QStringLiteral("Ctrl+Shift+V"));
    CHECK(settings.autoPasteIntoPreviousWindow() && !settings.startWithWindows());
    CHECK(settings.maximumEntries() == 0 && settings.retentionHours() == 0);
    CHECK(settings.windowSizeWidth() == 440 && settings.windowSizeHeight() == 2160);

    int failures = 0;
    QObject::connect(&settings, &AppSettings::writeFailed, [&failures](const QString &) { ++failures; });
    const QByteArray migrated = readFile(path);
    settings.setMaximumEntries(-7);
    settings.setRetentionHours(87601);
    settings.setGlobalHotkey(QStringLiteral("F2"));
    settings.setCloseAction(QStringLiteral("unknown"));
    CHECK(failures == 4 && readFile(path) == migrated);
    settings.setMaximumEntries(2147483647);
    settings.setRetentionHours(87600);
    settings.setWindowSizeWidth(1234567);
    settings.setGlobalHotkey(QStringLiteral("Meta+PgUp"));
    CHECK(settings.maximumEntries() == 2147483647 && settings.retentionHours() == 87600);
    CHECK(settings.windowSizeWidth() == 3840 && settings.globalHotkey() == QStringLiteral("Meta+PgUp"));
    CHECK(QFile::rename(path, path + QStringLiteral(".saved")));
    settings.setRetentionHours(24);
    CHECK(failures == 5 && settings.retentionHours() == 87600 && !QFile::exists(path));
    return true;
}

bool rejectsBadVersions(const QDir &directory)
{
    const QList<QByteArray> fixtures = {
        "[meta]\nschemaVersion=3\n[Appearance]\nthemeMode=custom\n",
        "[meta]\nschemaVersion=-1\n",
        "[meta]\nschemaVersion=0.5\n",
        "[meta\nschemaVersion=2\n"
    };
    for (qsizetype i = 0; i < fixtures.size(); ++i) {
        const QString path = directory.filePath(QStringLiteral("bad-%1.ini").arg(i));
        CHECK(writeFile(path, fixtures[i]));
        AppSettings settings(path);
        CHECK(!settings.errorString().isEmpty());
        settings.setThemeMode(QStringLiteral("浅色"));
        CHECK(readFile(path) == fixtures[i]);
    }
    return true;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir scratch(QDir::current().filePath(QStringLiteral("settings-XXXXXX")));
    if (!scratch.isValid())
        return 1;
    const QDir directory(scratch.path());
    AppSettings quota(directory.filePath(QStringLiteral("quota.ini")));
    if (!quota.setProperty("maximumStorageMiB", 16) || quota.property("maximumStorageMiB").toInt() != 16) return 1;
    AppSettings quotaReopened(directory.filePath(QStringLiteral("quota.ini")));
    if (quotaReopened.property("maximumStorageMiB").toInt() != 16) return 1;
    quotaReopened.setProperty("maximumStorageMiB", -1);
    if (quotaReopened.property("maximumStorageMiB").toInt() != 16) return 1;
    if (!AppSettings::useSafeRestoreDefaults(directory.filePath(QStringLiteral("quota.ini")))) return 1;
    AppSettings quotaRestored(directory.filePath(QStringLiteral("quota.ini")));
    if (quotaRestored.property("maximumStorageMiB").toInt() != 0) return 1;
    quotaRestored.setExcludedApps(QStringLiteral("  Vault.exe;Other.exe  "));
    AppSettings privacy(directory.filePath(QStringLiteral("quota.ini")));
    if (privacy.excludedApps() != QStringLiteral("Vault.exe;Other.exe")) return 1;
    return newGlassDefault(directory.filePath(QStringLiteral("fresh.ini")))
        && migrateAndReopen(directory.filePath(QStringLiteral("old.ini")))
        && validateValues(directory.filePath(QStringLiteral("invalid.ini")))
        && rejectsBadVersions(directory) ? 0 : 1;
}
