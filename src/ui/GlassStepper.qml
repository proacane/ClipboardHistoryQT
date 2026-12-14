import QtQuick
import QtQuick.Controls

SpinBox {
    id: stepper
    required property var themeTokens
    implicitHeight: 32
    implicitWidth: 148
    leftPadding: 30
    rightPadding: 30
    editable: true
    opacity: enabled ? 1 : 0.62
    background: Rectangle {
        radius: 9
        color: stepper.themeTokens.inputSurface
        border.color: stepper.activeFocus ? stepper.themeTokens.accent : stepper.themeTokens.line
    }
    contentItem: TextInput {
        text: stepper.displayText
        color: stepper.themeTokens.textMain
        font.pixelSize: 12
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        selectionColor: stepper.themeTokens.accent
        selectedTextColor: stepper.themeTokens.onAccent
        readOnly: !stepper.editable
        validator: stepper.validator
        inputMethodHints: Qt.ImhDigitsOnly
        selectByMouse: true
        clip: true
    }
    component Step: Rectangle {
        required property bool increase
        implicitWidth: 26
        implicitHeight: 26
        x: increase ? stepper.width - width - 3 : 3
        y: (stepper.height - height) / 2
        radius: 7
        color: (increase ? stepper.up.pressed || stepper.up.hovered : stepper.down.pressed || stepper.down.hovered)
               ? stepper.themeTokens.selectedRow : stepper.themeTokens.tileSurface
        Text {
            anchors.centerIn: parent
            color: parent.enabled ? stepper.themeTokens.textMain : stepper.themeTokens.textMuted
            text: parent.increase ? "+" : "−"
            font.pixelSize: 16
        }
    }
    up.indicator: Step { increase: true }
    down.indicator: Step { increase: false }
}
