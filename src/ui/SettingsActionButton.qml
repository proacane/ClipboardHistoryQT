import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: actionButton
    required property var themeTokens
    property bool primaryAction: false
    implicitHeight: 32
    horizontalPadding: 12
    background: Rectangle {
        radius: 9
        color: actionButton.primaryAction
               ? (actionButton.enabled
                  ? (actionButton.down ? Qt.darker(actionButton.themeTokens.accent, 1.12) : actionButton.themeTokens.accent)
                  : actionButton.themeTokens.tileSurface)
               : (actionButton.down || actionButton.hovered)
                 ? actionButton.themeTokens.selectedRow : actionButton.themeTokens.tileSurface
        border.color: actionButton.activeFocus ? actionButton.themeTokens.accent
                      : actionButton.primaryAction ? actionButton.themeTokens.accent : actionButton.themeTokens.line
        border.width: actionButton.activeFocus ? 2 : 1
        opacity: actionButton.enabled ? 1 : 0.55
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
