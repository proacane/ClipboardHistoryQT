#include "../core/settings/app_paths.h"
#include "../core/settings/app_settings.h"
#include "graphics_cache.h"
#include "../ui/history_thumbnail_provider.h"
#include "../core/history/clipboard_capture.h"
#include "../core/history/history_model.h"
#ifdef Q_OS_WIN
#include "../platform/windows/windows_platform_controller.h"
#endif

#include <QGuiApplication>
#include <QClipboard>
#include <QDebug>
#include <QFont>
#include <QIcon>
#include <QMimeData>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QUrl>
#include <QWindow>

#include <cstdlib>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

void reportStorageError(const QString &message, const QString &configPath, const QString &dataPath)
{
    qCritical() << message;
#ifdef Q_OS_WIN
    const QString details = QStringLiteral("%1\n配置文件：%2\n数据目录：%3")
        .arg(message, configPath, dataPath.isEmpty() ? QStringLiteral("未解析") : dataPath);
    MessageBoxW(nullptr, details.toStdWString().c_str(), L"剪切板历史", MB_OK | MB_ICONERROR);
#else
    Q_UNUSED(configPath);
    Q_UNUSED(dataPath);
#endif
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QQuickWindow::setDefaultAlphaBuffer(true);
    QGuiApplication app(argc, argv);
#ifdef Q_OS_WIN
    QFont uiFont = app.font();
    uiFont.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Segoe UI")});
    app.setFont(uiFont);
#endif
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app-icon.png")));
    QCoreApplication::setApplicationName(QStringLiteral("Clipboard History"));
    QCoreApplication::setOrganizationName(QStringLiteral("ClipboardHistory"));

    using ClipboardHistory::Core::AppPaths;
    using ClipboardHistory::Core::AppSettings;

    AppPaths appPaths;
    if (!appPaths.resolve() || !appPaths.prepareControlDirectory()) {
        reportStorageError(appPaths.errorString(), appPaths.bootstrapFilePath(), appPaths.currentDataDirectory());
        return EXIT_FAILURE;
    }

#ifdef Q_OS_WIN
    const bool launchedAtStartup = appPaths.allowsSystemStartup() && app.arguments().contains(QStringLiteral("--startup"));
    app.setQuitOnLastWindowClosed(false);
    ClipboardHistory::Platform::Windows::WindowsPlatformController windowsPlatform(appPaths.allowsSystemStartup());
    const auto instanceResult = windowsPlatform.acquireSingleInstance(appPaths.instanceKey(),
                                                                       appPaths.controlDirectory());
    if (instanceResult == ClipboardHistory::Platform::Windows::WindowsPlatformController::InstanceResult::Forwarded)
        return EXIT_SUCCESS;
    if (instanceResult == ClipboardHistory::Platform::Windows::WindowsPlatformController::InstanceResult::Error) {
        qCritical() << "Clipboard History single-instance setup failed:" << windowsPlatform.lastError();
        MessageBoxW(nullptr, L"无法启动剪切板历史（单实例服务初始化失败）。", L"剪切板历史", MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }
#endif

    if (!appPaths.prepareDataDirectory()) {
        reportStorageError(appPaths.errorString(), appPaths.bootstrapFilePath(), appPaths.currentDataDirectory());
        return EXIT_FAILURE;
    }
    if (!appPaths.applyPendingRestore() || !appPaths.applyPendingDataDirectoryChange()) {
        const QString message = QStringLiteral("%1\n可在偏好设置中取消或重新安排。")
            .arg(appPaths.errorString());
        qWarning() << message;
#ifdef Q_OS_WIN
        MessageBoxW(nullptr, message.toStdWString().c_str(), L"剪切板历史", MB_OK | MB_ICONWARNING);
#endif
    }

    const QString activeDataPath = appPaths.currentDataDirectory();
    AppSettings appSettings(appPaths.configFilePath(), appPaths.isNewDataDirectory());
    if (!appSettings.errorString().isEmpty()) {
        reportStorageError(appSettings.errorString(), appPaths.configFilePath(), activeDataPath);
        return EXIT_FAILURE;
    }

    using DatabaseOpenMode = ClipboardHistory::Core::HistoryRepository::OpenMode;
    const auto openMode = appPaths.isNewDataDirectory() ? DatabaseOpenMode::CreateIfMissing : DatabaseOpenMode::Existing;
    ClipboardHistory::Core::HistoryTaskQueue historyQueue(appPaths.databaseFilePath(), appPaths.imagesDirectory(), openMode);
    appPaths.setBackupRunner([&historyQueue](const std::function<void()> &operation) {
        return historyQueue.runBackup(operation);
    });
    ClipboardHistory::Core::ClipboardCapture clipboardCapture(QGuiApplication::clipboard(), &historyQueue);
    ClipboardHistory::Core::HistoryModel historyModel(&historyQueue, appPaths.imagesDirectory());
    clipboardCapture.setExcludedApps(appSettings.excludedApps());
    QObject::connect(&appSettings, &AppSettings::excludedAppsChanged, &clipboardCapture, [&] {
        clipboardCapture.setExcludedApps(appSettings.excludedApps());
    });
    historyQueue.setMaximumStorageMiB(appSettings.maximumStorageMiB());
    QObject::connect(&appSettings, &AppSettings::maximumStorageMiBChanged, &historyQueue, [&] {
        historyQueue.setMaximumStorageMiB(appSettings.maximumStorageMiB());
    });
    historyModel.setMaximumEntries(appSettings.maximumEntries());
    historyModel.setRetentionHours(appSettings.retentionHours());
    QObject::connect(&appSettings, &AppSettings::maximumEntriesChanged, &historyModel, [&] {
        historyModel.setMaximumEntries(appSettings.maximumEntries());
    });
    QObject::connect(&appSettings, &AppSettings::retentionHoursChanged, &historyModel, [&] {
        historyModel.setRetentionHours(appSettings.retentionHours());
    });

    using HistoryTaskQueue = ClipboardHistory::Core::HistoryTaskQueue;
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &historyQueue, [&historyQueue] {
        historyQueue.shutdown(HistoryTaskQueue::ShutdownMode::SkipPendingPages);
    });
#ifdef Q_OS_WIN
    QObject::connect(&windowsPlatform, &ClipboardHistory::Platform::Windows::WindowsPlatformController::quitRequested,
                     &historyQueue, [&clipboardCapture, &historyQueue] {
        clipboardCapture.setPaused(true);
        historyQueue.shutdown(HistoryTaskQueue::ShutdownMode::SkipPendingPages);
    });
    QObject::connect(&historyQueue, &HistoryTaskQueue::stopped, &app, [] {
        // The window close handler handles user requests, including minimize to tray.
        QCoreApplication::exit(EXIT_SUCCESS);
    });
#endif

    QObject::connect(&historyQueue, &ClipboardHistory::Core::HistoryTaskQueue::initialized,
                     &historyModel, [&historyModel, &appPaths](const auto &status) {
        if (status) {
            historyModel.refresh();
            return;
        }
        reportStorageError(QStringLiteral("无法打开历史数据库。请检查原文件、访问权限及数据库版本。"),
                           appPaths.configFilePath(), appPaths.currentDataDirectory());
        QCoreApplication::exit(EXIT_FAILURE);
    });
    QObject::connect(&historyQueue, &ClipboardHistory::Core::HistoryTaskQueue::recordCompleted,
                     &historyModel, [&historyModel](const auto &result) {
        if (result.status)
            historyModel.refresh();
    });
    QObject::connect(&historyModel, &ClipboardHistory::Core::HistoryModel::copyContentReady,
                     &app, [&app](const QString &kind, const QString &content) {
        QMimeData *mimeData = new QMimeData;
        if (kind == QStringLiteral("path")) {
            QList<QUrl> urls;
            for (const QString &path : content.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                urls.append(QUrl::fromLocalFile(path));
            mimeData->setUrls(urls);
        } else {
            mimeData->setText(content);
        }
        QGuiApplication::clipboard()->setMimeData(mimeData);
    });
    QObject::connect(&historyModel, &ClipboardHistory::Core::HistoryModel::copyImageReady,
                     &app, [](const QImage &image) {
        QGuiApplication::clipboard()->setImage(image);
    });

    const auto graphicsConfiguration = ClipboardHistory::prepareGraphicsCache(activeDataPath);
    QQmlApplicationEngine engine;
    auto *thumbnailProvider = new ClipboardHistory::HistoryThumbnailProvider(appPaths.imagesDirectory());
    engine.addImageProvider(QStringLiteral("history-thumbnail"), thumbnailProvider);
    appPaths.setThumbnailCacheCallbacks([thumbnailProvider] {
        return QVariantMap{{QStringLiteral("thumbnailDiskBytes"), thumbnailProvider->diskBytes()},
                           {QStringLiteral("thumbnailMemoryBytes"), thumbnailProvider->memoryBytes()}};
    }, [thumbnailProvider] { return thumbnailProvider->clearCache(); });
    // Configure graphics before showing the QML window and starting its render thread.
    engine.setInitialProperties({{QStringLiteral("visible"), false}});
    engine.rootContext()->setContextProperty(QStringLiteral("appPaths"), &appPaths);
    engine.rootContext()->setContextProperty(QStringLiteral("appSettings"), &appSettings);
    engine.rootContext()->setContextProperty(QStringLiteral("historyModel"), &historyModel);
    engine.rootContext()->setContextProperty(QStringLiteral("clipboardCapture"), &clipboardCapture);
#ifdef Q_OS_WIN
    QObject::connect(&windowsPlatform, &ClipboardHistory::Platform::Windows::WindowsPlatformController::pauseToggleRequested,
                     &clipboardCapture, &ClipboardHistory::Core::ClipboardCapture::togglePaused);
    QObject::connect(&clipboardCapture, &ClipboardHistory::Core::ClipboardCapture::pausedChanged,
                     &windowsPlatform, [&windowsPlatform, &clipboardCapture] {
        windowsPlatform.setCapturePaused(clipboardCapture.paused());
    });
    engine.rootContext()->setContextProperty(QStringLiteral("windowsPlatform"), &windowsPlatform);
    windowsPlatform.rememberForegroundWindow();
#endif
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        [] { QCoreApplication::exit(EXIT_FAILURE); },
        Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("ClipboardHistory"), QStringLiteral("Main"));
    if (!engine.rootObjects().isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        if (window) {
            window->setGraphicsConfiguration(graphicsConfiguration);
            window->show();
        }
    }
#ifdef Q_OS_WIN
    if (!engine.rootObjects().isEmpty()) {
        auto *window = qobject_cast<QWindow *>(engine.rootObjects().constFirst());
        if (!windowsPlatform.setWindow(window)) {
            qWarning() << "Clipboard History system tray is unavailable:" << windowsPlatform.lastError();
            if (launchedAtStartup && window)
                window->show();
        } else if (launchedAtStartup) {
            windowsPlatform.hideToTray();
        }
    }
#endif

    return app.exec();
}
