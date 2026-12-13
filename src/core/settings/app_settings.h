#pragma once

#include <QObject>
#include <QVariant>
#include <array>

namespace ClipboardHistory::Core {

class AppSettings final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY themeModeChanged)
    Q_PROPERTY(QString glassPreset READ glassPreset WRITE setGlassPreset NOTIFY glassChanged)
    Q_PROPERTY(QString glassTextMode READ glassTextMode WRITE setGlassTextMode NOTIFY glassChanged)
    Q_PROPERTY(QString glassBaseColor READ glassBaseColor WRITE setGlassBaseColor NOTIFY glassChanged)
    Q_PROPERTY(QString glassPrimaryColor READ glassPrimaryColor WRITE setGlassPrimaryColor NOTIFY glassChanged)
    Q_PROPERTY(QString glassBlendColor READ glassBlendColor WRITE setGlassBlendColor NOTIFY glassChanged)
    Q_PROPERTY(int glassGradientStrength READ glassGradientStrength WRITE setGlassGradientStrength NOTIFY glassChanged)
    Q_PROPERTY(int glassGradientAngle READ glassGradientAngle WRITE setGlassGradientAngle NOTIFY glassChanged)
    Q_PROPERTY(int glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY glassChanged)
    Q_PROPERTY(QString selectedImportedThemeId READ selectedImportedThemeId WRITE setSelectedImportedThemeId NOTIFY selectedImportedThemeIdChanged)
    Q_PROPERTY(QString importedThemesJson READ importedThemesJson WRITE setImportedThemesJson NOTIFY importedThemesJsonChanged)
    Q_PROPERTY(QString customThemeJson READ customThemeJson WRITE setCustomThemeJson NOTIFY customThemeJsonChanged)
    Q_PROPERTY(int windowSizeWidth READ windowSizeWidth WRITE setWindowSizeWidth NOTIFY windowSizeWidthChanged)
    Q_PROPERTY(int windowSizeHeight READ windowSizeHeight WRITE setWindowSizeHeight NOTIFY windowSizeHeightChanged)
    Q_PROPERTY(bool resolutionLocked READ resolutionLocked WRITE setResolutionLocked NOTIFY resolutionLockedChanged)
    Q_PROPERTY(bool alwaysOnTop READ alwaysOnTop WRITE setAlwaysOnTop NOTIFY alwaysOnTopChanged)
    Q_PROPERTY(bool autoHideOnBlur READ autoHideOnBlur WRITE setAutoHideOnBlur NOTIFY autoHideOnBlurChanged)
    Q_PROPERTY(QString closeAction READ closeAction WRITE setCloseAction NOTIFY closeActionChanged)
    Q_PROPERTY(bool startWithWindows READ startWithWindows WRITE setStartWithWindows NOTIFY startWithWindowsChanged)
    Q_PROPERTY(QString excludedApps READ excludedApps WRITE setExcludedApps NOTIFY excludedAppsChanged)
    Q_PROPERTY(QString globalHotkey READ globalHotkey WRITE setGlobalHotkey NOTIFY globalHotkeyChanged)
    Q_PROPERTY(bool autoPasteIntoPreviousWindow READ autoPasteIntoPreviousWindow WRITE setAutoPasteIntoPreviousWindow NOTIFY autoPasteIntoPreviousWindowChanged)
    Q_PROPERTY(bool copyToast READ copyToast WRITE setCopyToast NOTIFY copyToastChanged)
    Q_PROPERTY(bool doubleClickToPaste READ doubleClickToPaste WRITE setDoubleClickToPaste NOTIFY doubleClickToPasteChanged)
    Q_PROPERTY(int maximumEntries READ maximumEntries WRITE setMaximumEntries NOTIFY maximumEntriesChanged)
    Q_PROPERTY(int maximumStorageMiB READ maximumStorageMiB WRITE setMaximumStorageMiB NOTIFY maximumStorageMiBChanged)
    Q_PROPERTY(int retentionHours READ retentionHours WRITE setRetentionHours NOTIFY retentionHoursChanged)

public:
    explicit AppSettings(const QString &filePath, bool createIfMissing = true);

    QString errorString() const { return error_; }
    static QString validateExistingFile(const QString &filePath);
    static bool useSafeRestoreDefaults(const QString &filePath);

    QString themeMode() const { return values_[ThemeMode].toString(); }
    QString glassPreset() const { return values_[GlassPreset].toString(); }
    QString glassTextMode() const { return values_[GlassTextMode].toString(); }
    QString glassBaseColor() const { return values_[GlassBaseColor].toString(); }
    QString glassPrimaryColor() const { return values_[GlassPrimaryColor].toString(); }
    QString glassBlendColor() const { return values_[GlassBlendColor].toString(); }
    int glassGradientStrength() const { return values_[GlassGradientStrength].toInt(); }
    int glassGradientAngle() const { return values_[GlassGradientAngle].toInt(); }
    int glassOpacity() const { return values_[GlassOpacity].toInt(); }
    QString selectedImportedThemeId() const { return values_[SelectedImportedThemeId].toString(); }
    QString importedThemesJson() const { return values_[ImportedThemesJson].toString(); }
    QString customThemeJson() const { return values_[CustomThemeJson].toString(); }
    int windowSizeWidth() const { return values_[WindowSizeWidth].toInt(); }
    int windowSizeHeight() const { return values_[WindowSizeHeight].toInt(); }
    bool resolutionLocked() const { return values_[ResolutionLocked].toBool(); }
    bool alwaysOnTop() const { return values_[AlwaysOnTop].toBool(); }
    bool autoHideOnBlur() const { return values_[AutoHideOnBlur].toBool(); }
    QString closeAction() const { return values_[CloseAction].toString(); }
    bool startWithWindows() const { return values_[StartWithWindows].toBool(); }
    QString excludedApps() const { return values_[ExcludedApps].toString(); }
    void setExcludedApps(const QString &value);
    QString globalHotkey() const { return values_[GlobalHotkey].toString(); }
    bool autoPasteIntoPreviousWindow() const { return values_[AutoPasteIntoPreviousWindow].toBool(); }
    bool copyToast() const { return values_[CopyToast].toBool(); }
    void setCopyToast(bool value);
    bool doubleClickToPaste() const { return values_[DoubleClickToPaste].toBool(); }
    int maximumEntries() const { return values_[MaximumEntries].toInt(); }
    int maximumStorageMiB() const { return values_[MaximumStorageMiB].toInt(); }
    void setMaximumStorageMiB(int value);
    int retentionHours() const { return values_[RetentionHours].toInt(); }

    void setThemeMode(const QString &value);
    Q_INVOKABLE bool applyGlassPreset(const QVariantMap &preset);
    void setGlassPreset(const QString &value);
    void setGlassTextMode(const QString &value);
    void setGlassBaseColor(const QString &value);
    void setGlassPrimaryColor(const QString &value);
    void setGlassBlendColor(const QString &value);
    void setGlassGradientStrength(int value);
    void setGlassGradientAngle(int value);
    void setGlassOpacity(int value);
    void setSelectedImportedThemeId(const QString &value);
    void setImportedThemesJson(const QString &value);
    void setCustomThemeJson(const QString &value);
    void setWindowSizeWidth(int value);
    void setWindowSizeHeight(int value);
    void setResolutionLocked(bool value);
    void setAlwaysOnTop(bool value);
    void setAutoHideOnBlur(bool value);
    void setCloseAction(const QString &value);
    void setStartWithWindows(bool value);
    void setGlobalHotkey(const QString &value);
    void setAutoPasteIntoPreviousWindow(bool value);
    void setDoubleClickToPaste(bool value);
    void setMaximumEntries(int value);
    void setRetentionHours(int value);

signals:
    void writeFailed(const QString &message);
    void themeModeChanged();
    void glassChanged();
    void selectedImportedThemeIdChanged();
    void importedThemesJsonChanged();
    void customThemeJsonChanged();
    void windowSizeWidthChanged();
    void windowSizeHeightChanged();
    void resolutionLockedChanged();
    void alwaysOnTopChanged();
    void autoHideOnBlurChanged();
    void closeActionChanged();
    void startWithWindowsChanged();
    void excludedAppsChanged();
    void globalHotkeyChanged();
    void autoPasteIntoPreviousWindowChanged();
    void copyToastChanged();
    void doubleClickToPasteChanged();
    void maximumEntriesChanged();
    void retentionHoursChanged();
    void maximumStorageMiBChanged();

private:
    enum Field { ThemeMode, SelectedImportedThemeId, ImportedThemesJson, CustomThemeJson,
                 WindowSizeWidth, WindowSizeHeight, ResolutionLocked, AlwaysOnTop, AutoHideOnBlur, CloseAction,
                 StartWithWindows, GlobalHotkey, AutoPasteIntoPreviousWindow, DoubleClickToPaste, MaximumEntries, RetentionHours, MaximumStorageMiB, ExcludedApps,
                 GlassPreset, GlassTextMode, GlassBaseColor, GlassPrimaryColor, GlassBlendColor, GlassGradientStrength, GlassGradientAngle, GlassOpacity, CopyToast, FieldCount };
    struct Setting { const char *category; const char *name; QVariant defaultValue; };
    static const std::array<Setting, FieldCount> definitions_;
    static QVariant validate(Field field, const QVariant &value);
    bool write(Field field, const QVariant &value);

    QString filePath_;
    QString error_;
    std::array<QVariant, FieldCount> values_;
};

bool parseGlobalHotkey(const QString &text, QKeyCombination *combination);

} // namespace ClipboardHistory::Core
