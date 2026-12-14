#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <memory>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    QGuiApplication app(argc, argv);
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl::fromLocalFile(SEARCH_FIELD_QML));
    QVariantMap colors;
    for (auto key : {"textMain", "textMuted", "accent", "onAccent", "tileSurface",
                     "selectedRow", "surface", "line"})
        colors.insert(key, QColor(Qt::blue));

    QQuickWindow window;
    window.resize(440, 460);
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"themeTokens", colors}}));
    auto *field = qobject_cast<QQuickItem *>(root.get());
    if (!field) {
        qCritical() << component.errors();
        return 1;
    }
    field->setParentItem(window.contentItem());
    field->setSize(QSizeF(300, 31));
    window.show();
    field->forceActiveFocus();
    if (!QTest::qWaitForWindowActive(&window))
        return 2;

    const auto click = [&](QQuickItem *item) {
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                          item->mapToScene(item->boundingRect().center()).toPoint());
    };
    const auto cleared = [&] {
        return field->property("text").toString().isEmpty() && field->hasActiveFocus()
            && !field->property("menuOpen").toBool();
    };
    auto *button = field->findChild<QQuickItem *>("clearHistorySearch");
    QTest::keyClick(&window, Qt::Key_S);
    if (!button || !button->isVisible())
        return 3;
    click(button);
    if (!cleared() || button->isVisible())
        return 4;

    field->setProperty("text", "type:image");
    const QPoint pos(40, 15);
    for (bool dismiss : {true, false}) {
        QContextMenuEvent event(QContextMenuEvent::Mouse, pos, window.mapToGlobal(pos));
        QCoreApplication::sendEvent(&window, &event);
        auto *action = field->findChild<QQuickItem *>("clearSearchAction");
        if (!QTest::qWaitFor([&] { return action && action->isVisible()
                                         && field->property("menuOpen").toBool(); }))
            return 5;
        if (dismiss) {
            QTest::keyClick(&window, Qt::Key_Escape);
            if (!QTest::qWaitFor([&] { return !field->property("menuOpen").toBool(); })
                || field->property("text").toString() != "type:image")
                return 6;
        } else {
            click(action);
            if (!QTest::qWaitFor(cleared))
                return 7;
        }
    }
    return 0;
}
