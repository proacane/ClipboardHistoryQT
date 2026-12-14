#include "app_settings.h"

#include "ini_file.h"
#include "../history/history_task_queue.h"

#include <QFileInfo>
#include <QKeySequence>
#include <QSettings>
#include <QRegularExpression>
#include <algorithm>
#include <limits>

namespace ClipboardHistory::Core {
namespace {

constexpr int currentSchemaVersion = 2;
const auto versionKey = QStringLiteral("meta/schemaVersion");

QString settingKey(const char *category, const char *name)
{
    return QString::fromLatin1(category) + QLatin1Char('/') + QString::fromLatin1(name);
}

QString readSettingsVersion(QSettings &settings, int &version)
{
    settings.sync();
    bool ok = false;
    version = settings.value(versionKey, 0).toString().toInt(&ok);
    if (settings.status() != QSettings::NoError)
        return QStringLiteral("无法读取设置文件，或 INI 格式损坏。");
    if (!ok || version < 0 || version > currentSchemaVersion)
        return QStringLiteral("设置文件版本无效或高于当前程序支持的版本。");
    return {};
}

bool isSupportedHotkey(Qt::Key key)
{
    if ((key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9)
        || (key >= Qt::Key_F1 && key <= Qt::Key_F24))
        return true;

    switch (key) {
    case Qt::Key_Space: case Qt::Key_Tab: case Qt::Key_Return: case Qt::Key_Enter:
    case Qt::Key_Escape: case Qt::Key_Insert: case Qt::Key_Delete: case Qt::Key_Home:
    case Qt::Key_End: case Qt::Key_PageUp: case Qt::Key_PageDown:
    case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_Right: case Qt::Key_Down:
        return true;
    default:
        return false;
    }
}

} // namespace

bool parseGlobalHotkey(const QString &text, QKeyCombination *combination)
{
    *combination = {};
    const QString hotkey = text.trimmed();
    if (hotkey.isEmpty())
        return true;

    const auto sequence = QKeySequence::fromString(hotkey, QKeySequence::PortableText);
    if (sequence.count() != 1)
        return false;
    const QKeyCombination key = sequence[0];
    const auto supportedModifiers = Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier;
    if (!key.keyboardModifiers().testAnyFlags(supportedModifiers)
        || (key.keyboardModifiers() & ~supportedModifiers) || !isSupportedHotkey(key.key()))
        return false;

    *combination = key;
    return true;
}

const std::array<AppSettings::Setting, AppSettings::FieldCount> AppSettings::definitions_ = {{
    {"Appearance", "themeMode", QStringLiteral("液态玻璃")},
    {"Appearance", "selectedImportedThemeId", QString()},
    {"ThemeMigration", "importedThemesJson", QStringLiteral("[]")},
    {"ThemeMigration", "customThemeJson", QString()},
    {"Window", "windowSizeWidth", 600},
    {"Window", "windowSizeHeight", 660},
    {"Window", "resolutionLocked", false},
    {"Window", "alwaysOnTop", false},
    {"Window", "autoHideOnBlur", false},
    {"Window", "closeAction", QStringLiteral("ask")},
    {"Windows", "startWithWindows", false},
    {"Interaction", "globalHotkey", QStringLiteral("Ctrl+Shift+V")},
    {"Interaction", "autoPasteIntoPreviousWindow", true},
    {"Interaction", "doubleClickToPaste", false},
    {"Retention", "maximumEntries", 0},
    {"Retention", "retentionHours", 0},
    {"Retention", "maximumStorageMiB", 0},
    {"Privacy", "excludedApps", QStringLiteral("")},
    {"Glass", "preset", QStringLiteral("aurora")},
    {"Glass", "textMode", QStringLiteral("dark")},
    {"Glass", "baseColor", QStringLiteral("#131722")},
    {"Glass", "primaryColor", QStringLiteral("#3B82F6")},
    {"Glass", "blendColor", QStringLiteral("#2DD4BF")},
    {"Glass", "gradientStrength", 24},
    {"Glass", "gradientAngle", 135},
    {"Glass", "opacity", 84},
    {"Interaction", "copyToast", true},
}};

AppSettings::AppSettings(const QString &filePath, bool createIfMissing)
    : filePath_(filePath)
{
    for (std::size_t i = 0; i < definitions_.size(); ++i)
        values_[i] = definitions_[i].defaultValue;

    const QFileInfo info(filePath_);
    if (!info.isAbsolute() || info.isSymLink() || info.isJunction() || (info.exists() && !info.isFile())) {
        error_ = QStringLiteral("设置文件路径无效。");
        return;
    }

    if (!info.exists() && !createIfMissing) {
        error_ = QStringLiteral("已有设置文件缺失，请恢复原设置后重试。");
        return;
    }

    QSettings settings(filePath_, QSettings::IniFormat);
    int version = 0;
    error_ = readSettingsVersion(settings, version);
    if (!error_.isEmpty())
        return;
    // Existing profiles without a theme preference retain the previous default.
    if (info.exists() && !settings.contains(QStringLiteral("Appearance/themeMode")))
        values_[ThemeMode] = QStringLiteral("暗色");

    QVariantMap upgraded;
    if (!info.exists())
        upgraded.insert(QStringLiteral("Appearance/themeMode"), values_[ThemeMode]);
    for (std::size_t i = 0; i < definitions_.size(); ++i) {
        const Setting &definition = definitions_[i];
        const QString key = settingKey(definition.category, definition.name);
        QVariant stored = settings.value(key);
        if (version < currentSchemaVersion && !settings.contains(key)) {
            const QString legacyKey = settingKey("Appearance", definition.name);
            if (settings.contains(legacyKey)) {
                stored = settings.value(legacyKey);
                upgraded.insert(key, stored);
            }
        }
        const QVariant validated = validate(static_cast<Field>(i), stored);
        if (validated.isValid())
            values_[i] = validated;
    }
    if (version < currentSchemaVersion) {
        upgraded.insert(versionKey, currentSchemaVersion);
        if (!updateIni(filePath_, upgraded))
            error_ = QStringLiteral("无法保存设置迁移，请检查设置文件和目录的写入权限。");
    }
}

QString AppSettings::validateExistingFile(const QString &filePath)
{
    const QFileInfo info(filePath);
    if (!info.isFile() || info.isSymLink() || info.isJunction())
        return QStringLiteral("设置文件缺失或不可用。");
    QSettings settings(filePath, QSettings::IniFormat);
    int version = 0;
    return readSettingsVersion(settings, version);
}

bool AppSettings::useSafeRestoreDefaults(const QString &filePath)
{
    QVariantMap values;
    for (const Field field : {RetentionHours, MaximumEntries, MaximumStorageMiB, StartWithWindows,
                              AutoPasteIntoPreviousWindow, DoubleClickToPaste}) {
        const Setting &setting = definitions_[field];
        values.insert(settingKey(setting.category, setting.name),
                      field == AutoPasteIntoPreviousWindow ? QVariant(false) : setting.defaultValue);
    }
    return updateIni(filePath, values);
}

QVariant AppSettings::validate(Field field, const QVariant &value)
{
    const int type = value.metaType().id();
    const auto expected = definitions_[field].defaultValue.metaType().id();
    if (expected == QMetaType::Bool) {
        if (type == QMetaType::Bool)
            return value;
        const QString text = value.toString().trimmed().toLower();
        if (text == QStringLiteral("true") || text == QStringLiteral("1"))
            return true;
        if (text == QStringLiteral("false") || text == QStringLiteral("0"))
            return false;
        return {};
    }
    if (expected == QMetaType::Int) {
        if (type != QMetaType::Int && type != QMetaType::LongLong && type != QMetaType::QString)
            return {};
        bool ok = false;
        const qlonglong number = value.toLongLong(&ok);
        if (!ok)
            return {};
        switch (field) {
        case WindowSizeWidth: return int(std::clamp(number, 440LL, 3840LL));
        case WindowSizeHeight: return int(std::clamp(number, 460LL, 2160LL));
        case MaximumEntries:
            if (number >= 0 && number <= std::numeric_limits<int>::max())
                return int(number);
            return {};
        case MaximumStorageMiB:
            if (number == 0 || (number >= 1 && number <= 1048576)) return int(number);
            return {};
        case RetentionHours:
            if (number >= 0 && number <= HistoryTaskQueue::maxRetentionHours())
                return int(number);
            return {};
        case GlassGradientStrength: return int(std::clamp(number, 0LL, 60LL));
        case GlassGradientAngle: return int(std::clamp(number, 0LL, 360LL));
        case GlassOpacity: return int(std::clamp(number, 65LL, 98LL));
        default:
            return {};
        }
    }

    if (type != QMetaType::QString)
        return {};
    const QString text = value.toString();
    switch (field) {
    case GlassPreset:
        return (text == QStringLiteral("aurora") || text == QStringLiteral("pine")
                || text == QStringLiteral("amber") || text == QStringLiteral("violet")
                || text == QStringLiteral("mist") || text == QStringLiteral("ivory")
                || text == QStringLiteral("custom")) ? QVariant(text) : QVariant();
    case GlassTextMode:
        return (text == QStringLiteral("dark") || text == QStringLiteral("light")) ? QVariant(text) : QVariant();
    case GlassBaseColor:
    case GlassPrimaryColor:
    case GlassBlendColor:
        return QRegularExpression(QStringLiteral("^#[0-9a-fA-F]{6}$")).match(text).hasMatch()
                   ? QVariant(text.toUpper()) : QVariant();
    case ThemeMode:
        if (text == QStringLiteral("暗色") || text == QStringLiteral("浅色")
            || text == QStringLiteral("北极光") || text == QStringLiteral("蓝色")
            || text == QStringLiteral("自定义") || text == QStringLiteral("液态玻璃"))
            return text;
        if (text == QStringLiteral("跟随系统"))
            return QStringLiteral("暗色");
        return {};
    case CloseAction:
        if (text == QStringLiteral("ask") || text == QStringLiteral("tray") || text == QStringLiteral("exit"))
            return text;
        return {};
    case ExcludedApps:
        return text.size() <= 4096 ? QVariant(text.trimmed()) : QVariant();
    case GlobalHotkey: {
        QKeyCombination combination;
        return parseGlobalHotkey(text, &combination) ? QVariant(text.trimmed()) : QVariant();
    }
    case SelectedImportedThemeId:
        // Existing theme filenames may use Unicode. The ID is only compared to enumerated files.
        return text.size() <= 255 ? value : QVariant();
    case ImportedThemesJson:
    case CustomThemeJson:
        return value;
    default:
        return {};
    }
}

bool AppSettings::write(Field field, const QVariant &value)
{
    const QVariant validated = validate(field, value);
    if (!validated.isValid()) {
        emit writeFailed(QStringLiteral("设置值无效，未保存。"));
        return false;
    }
    if (values_[field] == validated)
        return false;

    const Setting &definition = definitions_[field];
    const QString key = settingKey(definition.category, definition.name);
    if (!error_.isEmpty() || !QFileInfo(filePath_).isFile() || !updateIni(filePath_, {{key, validated}})) {
        emit writeFailed(QStringLiteral("无法保存设置，请检查设置文件及其目录。"));
        return false;
    }
    values_[field] = validated;
    return true;
}

void AppSettings::setThemeMode(const QString &value)
{
    if (write(ThemeMode, value))
        emit themeModeChanged();
}

bool AppSettings::applyGlassPreset(const QVariantMap &preset)
{
    auto next = values_;
    QVariantMap changes;
    const auto add = [&](Field field, const QVariant &value) {
        const QVariant validated = validate(field, value);
        if (!validated.isValid())
            return false;
        const auto &definition = definitions_[field];
        changes.insert(settingKey(definition.category, definition.name), validated);
        next[field] = validated;
        return true;
    };
    if (!add(ThemeMode, QStringLiteral("液态玻璃"))
        || !add(GlassPreset, preset.value(QStringLiteral("id")))
        || !add(GlassTextMode, preset.value(QStringLiteral("mode")))
        || !add(GlassBaseColor, preset.value(QStringLiteral("base")))
        || !add(GlassPrimaryColor, preset.value(QStringLiteral("primary")))
        || !add(GlassBlendColor, preset.value(QStringLiteral("blend")))
        || !add(GlassGradientStrength, preset.value(QStringLiteral("strength")).toString())
        || !add(GlassGradientAngle, preset.value(QStringLiteral("angle")).toString())
        || !add(GlassOpacity, preset.value(QStringLiteral("opacity")).toString())
        || !error_.isEmpty() || !QFileInfo(filePath_).isFile() || !updateIni(filePath_, changes)) {
        emit writeFailed(QStringLiteral("无法应用配色，已保留原有设置。"));
        return false;
    }
    const bool changedTheme = next[ThemeMode] != values_[ThemeMode];
    values_ = next;
    emit glassChanged();
    if (changedTheme)
        emit themeModeChanged();
    return true;
}

void AppSettings::setGlassPreset(const QString &value) { if (write(GlassPreset, value)) emit glassChanged(); }
void AppSettings::setGlassTextMode(const QString &value) { if (write(GlassTextMode, value)) emit glassChanged(); }
void AppSettings::setGlassBaseColor(const QString &value) { if (write(GlassBaseColor, value)) emit glassChanged(); }
void AppSettings::setGlassPrimaryColor(const QString &value) { if (write(GlassPrimaryColor, value)) emit glassChanged(); }
void AppSettings::setGlassBlendColor(const QString &value) { if (write(GlassBlendColor, value)) emit glassChanged(); }
void AppSettings::setGlassGradientStrength(int value) { if (write(GlassGradientStrength, value)) emit glassChanged(); }
void AppSettings::setGlassGradientAngle(int value) { if (write(GlassGradientAngle, value)) emit glassChanged(); }
void AppSettings::setGlassOpacity(int value) { if (write(GlassOpacity, value)) emit glassChanged(); }

void AppSettings::setSelectedImportedThemeId(const QString &value)
{
    if (write(SelectedImportedThemeId, value))
        emit selectedImportedThemeIdChanged();
}

void AppSettings::setImportedThemesJson(const QString &value)
{
    if (write(ImportedThemesJson, value))
        emit importedThemesJsonChanged();
}

void AppSettings::setCustomThemeJson(const QString &value)
{
    if (write(CustomThemeJson, value))
        emit customThemeJsonChanged();
}

void AppSettings::setWindowSizeWidth(int value)
{
    if (write(WindowSizeWidth, value))
        emit windowSizeWidthChanged();
}

void AppSettings::setWindowSizeHeight(int value)
{
    if (write(WindowSizeHeight, value))
        emit windowSizeHeightChanged();
}

void AppSettings::setResolutionLocked(bool value)
{
    if (write(ResolutionLocked, value))
        emit resolutionLockedChanged();
}

void AppSettings::setAlwaysOnTop(bool value)
{
    if (write(AlwaysOnTop, value))
        emit alwaysOnTopChanged();
}

void AppSettings::setAutoHideOnBlur(bool value)
{
    if (write(AutoHideOnBlur, value))
        emit autoHideOnBlurChanged();
}

void AppSettings::setCloseAction(const QString &value)
{
    if (write(CloseAction, value))
        emit closeActionChanged();
}

void AppSettings::setStartWithWindows(bool value)
{
    if (write(StartWithWindows, value))
        emit startWithWindowsChanged();
}

void AppSettings::setExcludedApps(const QString &value)
{
    if (write(ExcludedApps, value)) emit excludedAppsChanged();
}

void AppSettings::setGlobalHotkey(const QString &value)
{
    if (write(GlobalHotkey, value))
        emit globalHotkeyChanged();
}

void AppSettings::setAutoPasteIntoPreviousWindow(bool value)
{
    if (write(AutoPasteIntoPreviousWindow, value))
        emit autoPasteIntoPreviousWindowChanged();
}

void AppSettings::setCopyToast(bool value)
{
    if (write(CopyToast, value))
        emit copyToastChanged();
}

void AppSettings::setDoubleClickToPaste(bool value)
{
    if (write(DoubleClickToPaste, value))
        emit doubleClickToPasteChanged();
}

void AppSettings::setMaximumEntries(int value)
{
    if (write(MaximumEntries, value))
        emit maximumEntriesChanged();
}

void AppSettings::setMaximumStorageMiB(int value)
{
    if (write(MaximumStorageMiB, value)) emit maximumStorageMiBChanged();
}

void AppSettings::setRetentionHours(int value)
{
    if (write(RetentionHours, value))
        emit retentionHoursChanged();
}

} // namespace ClipboardHistory::Core
