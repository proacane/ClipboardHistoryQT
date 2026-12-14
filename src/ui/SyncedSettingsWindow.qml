import QtQuick
import QtQuick.Window

Window {
    required property Window historyWindow

    // Native edge dragging changes the platform window directly. Mirror that
    // change back to the history window, which owns the persisted dimensions.
    width: historyWindow.width
    height: historyWindow.height
    minimumWidth: historyWindow.minimumWidth
    minimumHeight: historyWindow.minimumHeight
    maximumWidth: historyWindow.maximumWidth
    maximumHeight: historyWindow.maximumHeight

    onWidthChanged: {
        if (visible && visibility !== Window.Minimized && minimumWidth < maximumWidth
            && width >= minimumWidth && width <= maximumWidth && width !== historyWindow.width)
            historyWindow.width = width
    }
    onHeightChanged: {
        if (visible && visibility !== Window.Minimized && minimumHeight < maximumHeight
            && height >= minimumHeight && height <= maximumHeight && height !== historyWindow.height)
            historyWindow.height = height
    }
}
