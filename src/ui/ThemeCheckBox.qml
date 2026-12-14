import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

CheckBox {
    id: themedCheckBox
    required property var themeTokens
    spacing: 8
    implicitHeight: 30
    leftPadding: 0
    rightPadding: 0
    indicator: Rectangle {
        x: themedCheckBox.leftPadding
        y: (themedCheckBox.height - height) / 2
        implicitWidth: 34
        implicitHeight: 20
        radius: 10
        color: themedCheckBox.checked ? themedCheckBox.themeTokens.accent : themedCheckBox.themeTokens.tagSurface
        border.color: themedCheckBox.visualFocus ? themedCheckBox.themeTokens.accent : themedCheckBox.themeTokens.line
        opacity: themedCheckBox.enabled ? 1 : 0.55
        Rectangle {
            x: themedCheckBox.checked ? 16 : 2
            y: 2
            width: 16
            height: 16
            radius: 8
            color: themedCheckBox.checked ? "#ffffff" : themedCheckBox.themeTokens.textMuted
            Behavior on x {
                enabled: themedCheckBox.themeTokens.motionEnabled
                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
            }
        }
    }
    contentItem: Text {
        leftPadding: themedCheckBox.indicator.width + themedCheckBox.spacing
        text: themedCheckBox.text
        color: themedCheckBox.enabled ? themedCheckBox.themeTokens.textMain : themedCheckBox.themeTokens.textMuted
        font.pixelSize: 11
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.NoWrap
    }
}
