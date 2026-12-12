#include "app_paths.h"

#include "ini_file.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace ClipboardHistory::Core {
namespace {

const auto bootstrapName = QStringLiteral("ClipboardHistory.ini");
const auto activeKey = QStringLiteral("Storage/dataDirectory");
const auto defaultKey = QStringLiteral("Storage/useDefaultDataDirectory");
const auto pendingKey = QStringLiteral("Storage/pendingDataDirectory");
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

bool copyDirectoryContents(const QDir &source, const QDir &destination,
                           QStringList &copiedFiles, QStringList &createdDirectories, bool topLevel = true)
{
    if (!QFileInfo(source.path()).isReadable())
        return false;
    for (const QFileInfo &info : source.entryInfoList(directoryEntries)) {
        const QString name = info.fileName();
        if (topLevel && (name == dataLockName || name == QStringLiteral("cache")
                        || (name.startsWith(QStringLiteral("ClipboardHistory-")) && name.endsWith(QStringLiteral(".lock")))))
            continue;
        if (isLink(info))
            return false;

        const QString destinationPath = destination.filePath(name);
        if (info.isDir()) {
            if (!destination.mkdir(name))
                return false;
            createdDirectories.append(destinationPath);
            if (!copyDirectoryContents(QDir(info.filePath()), QDir(destinationPath),
                                       copiedFiles, createdDirectories, false))
                return false;
        } else if (info.isFile()) {
            if (!QFile::copy(info.filePath(), destinationPath))
                return false;
            copiedFiles.append(destinationPath);
        } else {
            return false;
        }
    }
    return true;
}

bool copyThemeIfNeeded(const QFileInfo &source, const QString &destinationPath)
{
    QFile input(source.filePath());
    if (!source.isFile() || isLink(source) || !input.open(QIODevice::ReadOnly))
        return false;
    const QByteArray contents = input.read(maxThemeBytes + 1);
    if (input.error() != QFileDevice::NoError || contents.size() > maxThemeBytes)
        return false;

    const QFileInfo destination(destinationPath);
    if (!present(destination))
        return writeFile(destinationPath, contents);
    QFile existing(destinationPath);
    return destination.isFile() && !isLink(destination) && existing.open(QIODevice::ReadOnly)
        && existing.read(maxThemeBytes + 1) == contents;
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

    auto lock = std::make_unique<QLockFile>(childPath(dataDirectory_, dataLockName));
    if (!lock->tryLock(0))
        return fail(QStringLiteral("无法锁定数据目录。请检查目录权限或退出正在使用该目录的实例。"));

    if (!isWritableDirectory(dataDirectory_))
        return fail(QStringLiteral("数据目录不可写。"));
    if (!fresh_ && (!checkExistingData(dataDirectory_)
                    || !checkProfile(dataDirectory_, dataProfile(mode_), registered_)))
        return fail(QStringLiteral("已有数据在启动期间变为不可用。"));

    if (adoptLegacyThemes_ && !copyLegacyThemes())
        return fail(QStringLiteral("无法复制旧版主题文件。请检查存储目录中的主题文件及写入权限。"));
    if (!present(QFileInfo(childPath(dataDirectory_, profileFileName)))
        && !writeFile(childPath(dataDirectory_, profileFileName), dataProfile(mode_)))
        return fail(QStringLiteral("无法写入数据目录标记。"));
    const QString registrationPath = childPath(controlDirectory_, registrationName);
    if (!present(QFileInfo(registrationPath))
        && !writeFile(registrationPath, modeName(mode_).toLatin1()))
        return fail(QStringLiteral("无法写入存储登记标记。"));
    if (!registered_ && !saveBootstrap(dataDirectory_, pendingDirectory_))
        return fail(QStringLiteral("无法登记数据目录，请检查存储配置文件及其目录的权限。"));
    if (fresh_ && !QDir(dataDirectory_).mkdir(QStringLiteral("images")))
        return fail(QStringLiteral("无法创建首次使用的图片目录。"));

    dataLock_ = std::move(lock);
    return true;
}

bool AppPaths::saveBootstrap(const QString &dataDirectory, const QString &pendingDirectory)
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

QString AppPaths::customThemeFilePath() const
{
    return childPath(controlDirectory_, QStringLiteral("custom-theme.json"));
}

bool AppPaths::copyLegacyThemes() const
{
    const QFileInfo custom(childPath(executableDirectory_, QStringLiteral("custom-theme.json")));
    if (present(custom) && !copyThemeIfNeeded(custom, customThemeFilePath()))
        return false;
    const QDir source(childPath(executableDirectory_, QStringLiteral("themes")));
    const QFileInfo sourceInfo(source.path());
    if (!present(sourceInfo))
        return true;
    if (!sourceInfo.isDir() || isLink(sourceInfo) || !sourceInfo.isReadable())
        return false;
    const QDir destination(childPath(controlDirectory_, QStringLiteral("themes")));
    if (isLink(QFileInfo(destination.path())) || !QDir().mkpath(destination.path()))
        return false;
    for (const QFileInfo &info : source.entryInfoList({QStringLiteral("*.json")}, directoryEntries)) {
        if (!copyThemeIfNeeded(info, destination.filePath(info.fileName())))
            return false;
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
    const QDir directory(childPath(controlDirectory_, QStringLiteral("themes")));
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
    const QString directory = childPath(controlDirectory_, QStringLiteral("themes"));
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
    if (!destinationInfo.isDir() || isLink(destinationInfo))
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
    if (!allowsDataDirectoryChange() || !dataLock_ || destination.isEmpty())
        return false;

    const bool keepCurrent = samePath(destination, dataDirectory_);
    if (!keepCurrent && (!isMigrationDestination(dataDirectory_, destination)
        || !QDir(destination).entryList(directoryEntries).isEmpty() || !isWritableDirectory(destination)))
        return false;

    const QString pending = keepCurrent ? QString() : destination;
    if (!saveBootstrap(dataDirectory_, pending))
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

    const QString destination = absolutePath(pendingDirectory_);
    if (destination.isEmpty())
        return fail(QStringLiteral("目标数据目录路径无效。"));
    if (samePath(destination, dataDirectory_))
        return setDataDirectory(dataDirectory_) || fail(QStringLiteral("无法保存存储配置。"));

    const QDir target(destination);
    if (!isMigrationDestination(dataDirectory_, destination) || !target.entryList(directoryEntries).isEmpty())
        return fail(QStringLiteral("目标数据目录不可用或已经包含文件。"));

    auto targetLock = std::make_unique<QLockFile>(target.filePath(dataLockName));
    if (!targetLock->tryLock(0)
        || QDir(destination).entryList(directoryEntries) != QStringList{dataLockName})
        return fail(QStringLiteral("无法锁定空的目标数据目录。"));

    QStringList copiedFiles;
    QStringList createdDirectories;
    if (!copyDirectoryContents(QDir(dataDirectory_), target, copiedFiles, createdDirectories)
        || !checkExistingData(destination) || !checkProfile(destination, dataProfile(mode_), true)
        || !saveBootstrap(destination, {})) {
        rollbackCopiedFiles(copiedFiles, createdDirectories);
        return fail(QStringLiteral("无法完整复制数据或保存存储配置，仍使用原数据目录。"));
    }

    dataDirectory_ = destination;
    pendingDirectory_.clear();
    dataLock_ = std::move(targetLock);
    emit dataDirectoryChanged();
    return true;
}

} // namespace ClipboardHistory::Core
