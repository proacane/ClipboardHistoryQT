import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: picker
    required property var themeTokens
    property string label
    property color original
    property real hue: 0
    property real saturation: 0
    property real brightness: 1
    readonly property color draft: Qt.hsva(hue, saturation, brightness, 1)
    signal applied(color chosen)
    function loadColor(value: color) {
        hue = Math.max(0, value.hsvHue)
        saturation = value.hsvSaturation
        brightness = value.hsvValue
        syncHex()
    }
    function syncHex() {
        hex.text = draft.toString().toUpperCase()
    }
    function edit(name, value) {
        label = name
        original = value
        loadColor(original)
        open()
    }
    objectName: "glassColorPicker"
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(346, parent.width - 32)
    padding: 18
    onVisibleChanged: if (themeTokens) themeTokens.pickingColor = visible
    Connections {
        target: picker.themeTokens
        function onSettingsPageVisibleChanged() {
            if (!picker.themeTokens.settingsPageVisible) picker.close()
        }
    }
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: "#60050b16" }
    enter: Transition {
        enabled: picker.themeTokens.motionEnabled
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 130 }
        NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: 190; easing.type: Easing.OutCubic }
    }
    background: Rectangle {
        radius: 16
        color: picker.themeTokens.surface
        border.color: picker.themeTokens.line
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.alpha(picker.themeTokens.accent, 0.14) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
    }
    contentItem: ColumnLayout {
        spacing: 13
        RowLayout {
            Text {
                Layout.fillWidth: true
                text: "选择" + picker.label
                color: picker.themeTokens.textMain
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Rectangle {
                width: 24; height: 22; radius: 6
                color: picker.original
                border.color: picker.themeTokens.line
            }
            Text { text: "→"; color: picker.themeTokens.textMuted }
            Rectangle {
                width: 24; height: 22; radius: 6
                color: picker.draft
                border.color: picker.themeTokens.line
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 164
            radius: 10
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "white" }
                GradientStop { position: 1; color: Qt.hsva(picker.hue, 1, 1, 1) }
            }
            Rectangle {
                anchors.fill: parent
                radius: 10
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 1; color: "black" }
                }
            }
            Rectangle {
                x: picker.saturation * parent.width - 7
                y: (1 - picker.brightness) * parent.height - 7
                width: 14; height: 14; radius: 7
                color: picker.draft
                border.color: "white"; border.width: 2
                Rectangle { anchors.fill: parent; anchors.margins: -1; radius: 8; color: "transparent"; border.color: "#66000000" }
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.CrossCursor
                function choose(point) {
                    picker.saturation = Math.max(0, Math.min(1, point.x / width))
                    picker.brightness = 1 - Math.max(0, Math.min(1, point.y / height))
                    picker.syncHex()
                }
                onPressed: mouse => choose(mouse)
                onPositionChanged: mouse => { if (pressed) choose(mouse) }
            }
        }
        Slider {
            id: hueSlider
            Layout.fillWidth: true
            implicitHeight: 22
            padding: 0
            value: picker.hue
            Accessible.name: "色相"
            onMoved: { picker.hue = value; picker.syncHex() }
            background: Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width; height: 12; radius: 6
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#ff0000" }
                    GradientStop { position: 1/6; color: "#ffff00" }
                    GradientStop { position: 2/6; color: "#00ff00" }
                    GradientStop { position: 3/6; color: "#00ffff" }
                    GradientStop { position: 4/6; color: "#0000ff" }
                    GradientStop { position: 5/6; color: "#ff00ff" }
                    GradientStop { position: 1; color: "#ff0000" }
                }
            }
            handle: Rectangle {
                x: hueSlider.visualPosition * (hueSlider.width - width)
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: 18; implicitHeight: 18; radius: 9
                color: Qt.hsva(picker.hue, 1, 1, 1)
                border.color: "white"; border.width: 3
            }
        }
        RowLayout {
            TextField {
                id: hex
                objectName: "colorHex"
                Layout.fillWidth: true
                implicitHeight: 32
                leftPadding: 10; rightPadding: 10
                color: picker.themeTokens.textMain
                font.family: "Consolas"
                font.pixelSize: 13
                Accessible.name: "十六进制颜色"
                selectByMouse: true
                validator: RegularExpressionValidator { regularExpression: /#?[0-9a-fA-F]{6}/ }
                onTextEdited: if (acceptableInput) picker.loadColor(text.startsWith("#") ? text : "#" + text)
                background: Rectangle {
                    radius: 8
                    color: picker.themeTokens.inputSurface
                    border.color: !hex.acceptableInput ? picker.themeTokens.dangerColor :
                                  hex.activeFocus ? picker.themeTokens.accent : picker.themeTokens.line
                }
            }
            Rectangle {
                visible: Qt.platform.os === "windows"
                implicitHeight: 32
                implicitWidth: 100
                radius: 8
                color: dropper.pressed ? picker.themeTokens.selectedRow : picker.themeTokens.tileSurface
                Text {
                    anchors.centerIn: parent
                    text: dropper.pressed ? "松开取色" : "拖动取色"
                    color: picker.themeTokens.textMain
                    font.pixelSize: 12
                }
                MouseArea {
                    id: dropper
                    anchors.fill: parent
                    preventStealing: true
                    cursorShape: Qt.CrossCursor
                    onReleased: {
                        const sample = windowsPlatform.pickCursorColor()
                        if (sample.length) picker.loadColor(sample)
                    }
                }
            }
        }
        RowLayout {
            Item { Layout.fillWidth: true }
            SettingsActionButton {
                text: "取消"
                themeTokens: picker.themeTokens
                onClicked: picker.close()
            }
            SettingsActionButton {
                text: "应用颜色"
                enabled: hex.acceptableInput
                primaryAction: true
                themeTokens: picker.themeTokens
                onClicked: { picker.applied(picker.draft); picker.close() }
            }
        }
    }
}
