import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

CheckBox {
    id: themedCheckBox
    required property var themeTokens
    spacing: 8
    implicitHeight: 30
    indicator: Rectangle {
        x: themedCheckBox.leftPadding
        y: themedCheckBox.height / 2 - height / 2
        implicitWidth: 18
        implicitHeight: 18
        radius: 5
        color: themedCheckBox.checked ? themedCheckBox.themeTokens.accent : themedCheckBox.themeTokens.inputSurface
        border.color: themedCheckBox.activeFocus || themedCheckBox.checked
                      ? themedCheckBox.themeTokens.accent : themedCheckBox.themeTokens.line
        border.width: themedCheckBox.activeFocus ? 2 : 1
        Text {
            anchors.centerIn: parent
            visible: themedCheckBox.checked
            text: "✓"
            color: themedCheckBox.themeTokens.onAccent
            font.pixelSize: 12
            font.bold: true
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
