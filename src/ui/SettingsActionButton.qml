import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: actionButton
    required property var themeTokens
    property bool primaryAction: false
    implicitHeight: 36
    background: Rectangle {
        radius: 7
        color: actionButton.primaryAction
               ? (actionButton.enabled ? actionButton.themeTokens.accent : actionButton.themeTokens.tileSurface)
               : actionButton.hovered ? actionButton.themeTokens.selectedRow : actionButton.themeTokens.tileSurface
        border.color: actionButton.primaryAction ? actionButton.themeTokens.accent : actionButton.themeTokens.line
    }
    contentItem: Text {
        text: actionButton.text
        color: actionButton.primaryAction && actionButton.enabled
               ? actionButton.themeTokens.onAccent : actionButton.themeTokens.textMain
        font.pixelSize: 11
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
