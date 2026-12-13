#pragma once

#include <QLockFile>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QUrl>
#include <functional>
#include <memory>

namespace ClipboardHistory::Core {

class AppPaths final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentDataDirectory READ currentDataDirectory NOTIFY dataDirectoryChanged)
    Q_PROPERTY(QString pendingDataDirectory READ pendingDataDirectory NOTIFY dataDirectoryChanged)
    Q_PROPERTY(QUrl currentDataDirectoryUrl READ currentDataDirectoryUrl NOTIFY dataDirectoryChanged)
    Q_PROPERTY(QString pendingRestoreDirectory READ pendingRestoreDirectory NOTIFY dataDirectoryChanged)
    Q_PROPERTY(bool allowsSystemStartup READ allowsSystemStartup CONSTANT)
    Q_PROPERTY(bool allowsDataDirectoryChange READ allowsDataDirectoryChange CONSTANT)

public:
    enum class Mode { Installed, Portable, Debug, Test };

    AppPaths();
    AppPaths(Mode mode, const QString &executableDirectory, const QString &installedDirectory = {});

    bool resolve();
    bool prepareControlDirectory();
    bool prepareDataDirectory();
    bool applyPendingDataDirectoryChange();
    bool applyPendingRestore();

    using BackupRunner = std::function<bool(const std::function<void()> &)>;
    void setBackupRunner(BackupRunner runner);
    Q_INVOKABLE QVariantMap createBackup(const QUrl &parent);
    Q_INVOKABLE QVariantMap scheduleRestore(const QUrl &backup);
    Q_INVOKABLE bool cancelRestore();
    Q_INVOKABLE QVariantMap storageUsage() const;
    Q_INVOKABLE bool clearThumbnailCache();
    void setThumbnailCacheCallbacks(std::function<QVariantMap()> usage, std::function<bool()> clear);

    QString controlDirectory() const { return controlDirectory_; }
    QString bootstrapFilePath() const;
    QString instanceKey() const;
    QString errorString() const { return error_; }
    QString databaseFilePath() const;
    bool isNewDataDirectory() const { return fresh_; }
    QString imagesDirectory() const;
    QString configFilePath() const;
    QString currentDataDirectory() const { return dataDirectory_; }
    QString pendingDataDirectory() const { return pendingDirectory_; }
    QString pendingRestoreDirectory() const { return pendingRestore_; }
    QUrl currentDataDirectoryUrl() const;
    QString customThemeFilePath() const;
    bool allowsSystemStartup() const { return allowsDataDirectoryChange(); }
    bool allowsDataDirectoryChange() const { return mode_ == Mode::Installed || mode_ == Mode::Portable; }

    Q_INVOKABLE QString localFilePath(const QUrl &url) const { return url.toLocalFile(); }
    Q_INVOKABLE QVariantMap readThemeFile(const QUrl &url) const;
    Q_INVOKABLE QVariantMap readCustomThemeFile(const QString &legacyJson = {}) const;
    Q_INVOKABLE QVariantMap saveCustomThemeFile(const QString &json) const;
    Q_INVOKABLE QVariantMap readImportedThemeFiles() const;
    Q_INVOKABLE QVariantMap saveImportedThemeFile(const QString &id, const QString &json) const;
    Q_INVOKABLE bool setDataDirectory(const QString &path);

signals:
    void dataDirectoryChanged();

private:
    bool fail(const QString &message);
    bool saveBootstrap(const QString &dataDirectory, const QString &pendingDirectory,
                       bool themesInData, const QString &pendingRestore = {});
    QString themeDirectory() const;
    bool copyLegacyThemes() const;

    Mode mode_;
    QString executableDirectory_;
    QString controlDirectory_;
    QString dataDirectory_;
    QString pendingDirectory_;
    QString pendingRestore_;
    bool themesInData_ = false;
    BackupRunner backupRunner_;
    std::function<QVariantMap()> thumbnailUsage_;
    std::function<bool()> clearThumbnails_;
    QString error_;
    bool fresh_ = false;
    bool registered_ = false;
    bool adoptLegacyThemes_ = false;
    std::unique_ptr<QLockFile> dataLock_;
};

} // namespace ClipboardHistory::Core
