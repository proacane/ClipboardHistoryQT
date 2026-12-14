#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickWindow>
#include <cstdio>
#include <memory>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #condition); return 1; } } while (false)

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    QGuiApplication app(argc, argv);
    QQmlEngine engine;
    QQmlComponent root(&engine);
    root.setData("import QtQuick\nimport QtQuick.Controls\nApplicationWindow {}", QUrl());
    const std::unique_ptr<QObject> historyOwner(root.create());
    auto *rootWindow = qobject_cast<QQuickWindow *>(historyOwner.get());
    CHECK(rootWindow);
    auto &history = *rootWindow;
    history.setMinimumSize({440, 460});
    history.setMaximumSize({1200, 900});
    history.resize(620, 710);
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(SETTINGS_WINDOW_QML)));
    if (!component.isReady()) {
        std::fprintf(stderr, "%s", qPrintable(component.errorString()));
        return 1;
    }
    const std::unique_ptr<QObject> owner(component.createWithInitialProperties(
        {{"historyWindow", QVariant::fromValue(&history)}}));
    auto *settings = qobject_cast<QQuickWindow *>(owner.get());
    CHECK(settings);
    CHECK(settings->size() == history.size());
    CHECK(settings->minimumSize() == history.minimumSize());
    CHECK(settings->maximumSize() == history.maximumSize());

    // The history window is hidden while the preferences window is being resized.
    history.show();
    history.hide();
    settings->show();
    app.processEvents();
    for (const QSize size : {QSize(698, 633), QSize(440, 460), QSize(761, 681)}) {
        settings->resize(size);
        app.processEvents();
        CHECK(history.size() == size);
        CHECK(settings->size() == size);
    }
    settings->hide();
    history.show();
    app.processEvents();
    CHECK(history.size() == QSize(761, 681));
    history.resize(540, 615);
    app.processEvents();
    CHECK(settings->size() == history.size());

    history.setMinimumSize(history.size());
    history.setMaximumSize(history.size());
    CHECK(settings->minimumSize() == history.size());
    CHECK(settings->maximumSize() == history.size());
    history.setMinimumSize({440, 460});
    history.setMaximumSize({1200, 900});
    settings->show();
    app.processEvents();
    settings->resize(602, 571);
    app.processEvents();
    CHECK(history.size() == QSize(602, 571));
    return 0;
}
