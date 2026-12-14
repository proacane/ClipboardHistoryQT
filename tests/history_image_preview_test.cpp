#include "ui/history_thumbnail_provider.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QThread>

#include <cstdio>
#include <memory>
#include <vector>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <psapi.h>
#endif

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; } } while (false)

namespace {
constexpr int PreviewWidth = 400;
constexpr int PreviewHeight = 96;
constexpr int ImageReady = 1;

bool waitForImage(const QQuickItem &item)
{
    QElapsedTimer limit;
    limit.start();
    while (item.property("status").toInt() != ImageReady && limit.elapsed() < 5000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return item.property("status").toInt() == ImageReady;
}

#ifdef Q_OS_WIN
double workingSetMiB()
{
    PROCESS_MEMORY_COUNTERS info{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof info))
        return -1;
    return double(info.WorkingSetSize) / (1024 * 1024);
}
#endif
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QSG_RENDER_LOOP", "basic");
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    qputenv("QT_SCALE_FACTOR", qEnvironmentVariableIsSet("HISTORY_PREVIEW_TEST_SCALE")
            ? qgetenv("HISTORY_PREVIEW_TEST_SCALE") : QByteArray("1"));
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    QGuiApplication app(argc, argv);
    CHECK(app.arguments().size() <= 2);
    const auto mode = app.arguments().value(1);
    const bool baseline = mode == QStringLiteral("--benchmark-baseline");
    const bool benchmark = baseline || mode == QStringLiteral("--benchmark");
    CHECK(mode.isEmpty() || benchmark);
    QTemporaryDir scratch(QDir::current().filePath(QStringLiteral("preview-XXXXXX")));
    CHECK(scratch.isValid());

    QQmlEngine engine;
    // Compile the complete tree without instantiating the window or starting capture.
    const auto mainUrl = QUrl::fromLocalFile(QStringLiteral(HISTORY_PREVIEW_QML))
                             .resolved(QUrl(QStringLiteral("Main.qml")));
    QQmlComponent mainPage(&engine, mainUrl);
    if (!mainPage.isReady()) {
        qCritical().noquote() << mainPage.errorString();
        return 1;
    }
    engine.addImageProvider(QStringLiteral("history-thumbnail"),
                            new ClipboardHistory::HistoryThumbnailProvider(scratch.path()));
    QQmlComponent preview(&engine, QUrl::fromLocalFile(QStringLiteral(HISTORY_PREVIEW_QML)));
    if (preview.isError())
        std::fprintf(stderr, "%s", qPrintable(preview.errorString()));
    CHECK(preview.isReady());

    const QVector<QSize> sizes = benchmark
        ? QVector<QSize>(8, QSize(480, 3600)) : QVector<QSize>{{480, 3600}, {1200, 200}, {120, 54}, {140, 1050}};
    QVector<QUrl> sources;
    for (qsizetype i = 0; i < sizes.size(); ++i) {
        QImage source(sizes[i], QImage::Format_RGB32);
        for (int y = 0; y < source.height(); ++y) {
            auto *row = reinterpret_cast<QRgb *>(source.scanLine(y));
            for (int x = 0; x < source.width(); ++x)
                row[x] = qRgb((y / 48 * 19 + i) % 255, x / 24 * 11 % 255, 124);
        }
        const auto file = scratch.filePath(QStringLiteral("%1.png").arg(i, 64, 16, QLatin1Char('0')));
        CHECK(source.save(file));
        sources.append(QUrl::fromLocalFile(file));
    }

    if (!benchmark) {
        ClipboardHistory::HistoryThumbnailProvider provider(scratch.path());
        const auto glass = [&provider](int index) {
            const QString id = QStringLiteral("%1/glass").arg(index, 64, 16, QLatin1Char('0'));
            return provider.requestImage(id, nullptr, QSize(392, -1));
        };
        CHECK(glass(0).size() == QSize(390, 191));
        CHECK(glass(1).size() == QSize(392, 65));
        const auto landscape = glass(2);
        CHECK(landscape.size() == QSize(392, 176));
        CHECK(landscape.pixelColor(0, 0).alpha() == 0);
        CHECK(landscape.pixelColor(196, 165).red() > 10); // Bottom of original survives.
    }

    QQmlComponent reference(&engine);
    if (baseline || !benchmark) {
        reference.setData(R"(import QtQuick
Image {
    required property bool expanded
    sourceSize.width: Math.max(1, Math.round(width))
    fillMode: expanded ? Image.PreserveAspectFit : Image.PreserveAspectCrop
    verticalAlignment: Image.AlignTop
    asynchronous: true
    cache: true
})", QUrl());
        QElapsedTimer loadBudget;
        loadBudget.start();
        while (reference.isLoading() && loadBudget.elapsed() < 5000) {
            app.processEvents();
            QThread::msleep(1);
        }
        CHECK(reference.isReady());
    }

    QQuickWindow window;
    window.resize(benchmark ? PreviewWidth : PreviewWidth * 2, PreviewHeight * sizes.size());
    window.show();
    app.processEvents();
    std::vector<std::unique_ptr<QObject>> items;
    QVector<QQuickItem *> previews;
    QVector<QQuickItem *> references;
    const auto createImage = [&](QQmlComponent &component, qsizetype i, int x) {
        const auto sourceProperty = &component == &reference ? QStringLiteral("source")
                                                              : QStringLiteral("imageFile");
        std::unique_ptr<QObject> object(component.createWithInitialProperties({
            {QStringLiteral("expanded"), false}, {sourceProperty, sources[i]},
            {QStringLiteral("width"), PreviewWidth}, {QStringLiteral("height"), PreviewHeight}}));
        auto *item = qobject_cast<QQuickItem *>(object.get());
        if (!item)
            return item;
        item->setParentItem(window.contentItem());
        item->setPosition(QPointF(x, i * PreviewHeight));
        items.push_back(std::move(object));
        return item;
    };
#ifdef Q_OS_WIN
    const double before = workingSetMiB();
#endif
    QElapsedTimer elapsed;
    elapsed.start();
    for (qsizetype i = 0; i < sizes.size(); ++i) {
        auto *item = createImage(baseline ? reference : preview, i, 0);
        CHECK(item);
        previews.append(item);
        if (!benchmark) {
            auto *original = createImage(reference, i, PreviewWidth);
            CHECK(original);
            references.append(original);
        }
    }
    for (auto *item : previews)
        CHECK(waitForImage(*item));
    for (auto *item : references)
        CHECK(waitForImage(*item));
    const QImage rendered = window.grabWindow();
    CHECK(!rendered.isNull());

    if (benchmark) {
        qint64 bytes = 0;
        for (const auto *item : previews)
            bytes += qint64(item->implicitWidth()) * qint64(item->implicitHeight()) * 4;
        std::printf("ready_ms=%.3f decoded_rgba_mib=%.3f",
                    elapsed.nsecsElapsed() / 1e6, double(bytes) / (1024 * 1024));
#ifdef Q_OS_WIN
        std::printf(" working_set_delta_mib=%.3f", workingSetMiB() - before);
#endif
        std::puts("");
        return 0;
    }

    // Compare the rendered area to the original width-only, top-aligned crop.
    const int halfWidth = rendered.width() / 2;
    const auto left = rendered.copy(0, 0, halfWidth, rendered.height());
    const auto right = rendered.copy(halfWidth, 0, halfWidth, rendered.height());
    if (left != right) {
        for (qsizetype i = 0; i < previews.size(); ++i) {
            const auto *item = previews[i];
            qsizetype different = 0;
            const int rowHeight = rendered.height() / previews.size();
            for (int y = i * rowHeight; y < (i + 1) * rowHeight; ++y)
                for (int x = 0; x < halfWidth; ++x)
                    different += left.pixel(x, y) != right.pixel(x, y);
            std::fprintf(stderr, "image %lld (%lld different): %.0fx%.0f / %.0fx%.0f\n",
                         static_cast<long long>(i), static_cast<long long>(different),
                         item->implicitWidth(), item->implicitHeight(),
                         references[i]->implicitWidth(), references[i]->implicitHeight());
        }
    }
    CHECK(left == right);
    const bool clipped = window.devicePixelRatio() == 1;
    CHECK((previews[0]->implicitHeight() < references[0]->implicitHeight()) == clipped);
    previews[0]->setProperty("expanded", true);
    CHECK(waitForImage(*previews[0]));
    CHECK(previews[0]->implicitWidth() == references[0]->implicitWidth());
    CHECK(previews[0]->implicitHeight() == references[0]->implicitHeight());
    previews[0]->setProperty("expanded", false);
    CHECK(waitForImage(*previews[0]));
    CHECK((previews[0]->implicitHeight() < references[0]->implicitHeight()) == clipped);
    return 0;
}
