import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ColumnLayout {
    id: studio
    required property var settings
    required property var themeTokens
    spacing: 14
    component Card: Rectangle {
        Layout.fillWidth: true
        radius: 12
        color: studio.themeTokens.cardSurface
        border.color: studio.themeTokens.line
    }
    component Caption: Text {
        font.pixelSize: 12
        font.weight: Font.DemiBold
        color: studio.themeTokens.textMain
    }
    component Divider: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: studio.themeTokens.line
    }
    readonly property var presets: [
        { id: "aurora", name: "深海极光", base: "#131722", primary: "#3B82F6", blend: "#2DD4BF", strength: 24, angle: 135, opacity: 84 },
        { id: "pine", name: "雾松青岚", base: "#111A19", primary: "#10B981", blend: "#38BDF8", strength: 22, angle: 150, opacity: 86 },
        { id: "amber", name: "暮光琥珀", base: "#191512", primary: "#F59E0B", blend: "#FB7185", strength: 20, angle: 125, opacity: 86 },
        { id: "violet", name: "曜石紫霞", base: "#14121F", primary: "#8B5CF6", blend: "#38BDF8", strength: 26, angle: 140, opacity: 85 },
        { id: "mist", name: "晨雾浅白", base: "#F4F6FB", primary: "#2563EB", blend: "#14B8A6", strength: 16, angle: 135, opacity: 88 },
        { id: "ivory", name: "暖玉浅金", base: "#F8F5EF", primary: "#D97706", blend: "#EC4899", strength: 14, angle: 145, opacity: 90 }
    ]
    function hexColor(color) {
        function part(channel) { return Math.round(channel * 255).toString(16).padStart(2, "0") }
        return ("#" + part(color.r) + part(color.g) + part(color.b)).toUpperCase()
    }
    function switchMode(light) {
        const base = settings.glassBaseColor
        const brightness = parseInt(base.slice(1,3),16) * 0.299 + parseInt(base.slice(3,5),16) * 0.587
                         + parseInt(base.slice(5,7),16) * 0.114
        if ((brightness > 135) !== light)
            settings.glassBaseColor = light ? "#F4F6FB" : "#131722"
        settings.glassTextMode = light ? "light" : "dark"
        settings.glassPreset = "custom"
    }
    function applyPreset(p) {
        settings.applyGlassPreset(Object.assign({}, p, {
            mode: p.id === "mist" || p.id === "ivory" ? "light" : "dark"
        }))
    }

    Card {
        implicitHeight: presetColumn.implicitHeight + 20
        ColumnLayout {
            id: presetColumn
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Caption { text: "液态玻璃预设"; Layout.fillWidth: true }
                SettingsActionButton {
                    themeTokens: studio.themeTokens
                    text: "恢复默认极光"
                    implicitHeight: 25
                    implicitWidth: 92
                    onClicked: studio.applyPreset(studio.presets[0])
                }
            }
            Divider {}
            GridLayout {
                columns: 3
                columnSpacing: 8
                rowSpacing: 8
                Layout.fillWidth: true
                Repeater {
                    model: studio.presets
                    delegate: Button {
                        id: preset
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 72
                        padding: 8
                        objectName: "preset_" + modelData.id
                        text: modelData.name
                        highlighted: studio.settings.glassPreset === modelData.id
                        background: Rectangle {
                            radius: 10
                            color: preset.hovered ? studio.themeTokens.tileSurface : studio.themeTokens.inputSurface
                            border.color: preset.highlighted || preset.visualFocus ? studio.themeTokens.accent : studio.themeTokens.line
                            border.width: preset.highlighted ? 2 : 1
                        }
                        contentItem: ColumnLayout {
                            spacing: 5
                            LiquidGlassBackground {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                corner: 6
                                baseColor: preset.modelData.base
                                primaryColor: preset.modelData.primary
                                blendColor: preset.modelData.blend
                                strength: preset.modelData.strength
                                angle: preset.modelData.angle
                            }
                            Caption { text: preset.text; font.pixelSize: 11 }
                        }
                        onClicked: studio.applyPreset(modelData)
                    }
                }
            }
        }
    }

    Card {
        implicitHeight: controls.implicitHeight + 24
        ColumnLayout {
            id: controls
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10
            RowLayout {
                Caption { text: "自定义渐变配色与通透度"; Layout.fillWidth: true }
                Text { text: "实时生效"; font.pixelSize: 11; color: studio.themeTokens.accent }
            }
            Divider {}
            RowLayout {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Caption { text: "文字与控件明暗模式" }
                    Text {
                        Layout.fillWidth: true
                        text: "浅色底色建议搭配浅色模式"
                        color: studio.themeTokens.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                }
                ComboBox {
                    id: modeBox
                    model: ["深色模式", "浅色模式"]
                    currentIndex: studio.themeTokens.glassLight ? 1 : 0
                    implicitWidth: 114
                    implicitHeight: 32
                    palette.buttonText: studio.themeTokens.textMain
                    palette.text: studio.themeTokens.textMain
                    palette.window: studio.themeTokens.surface
                    palette.base: studio.themeTokens.surface
                    background: Rectangle {
                        color: studio.themeTokens.inputSurface
                        border.color: studio.themeTokens.line
                        radius: 7
                    }
                    onActivated: studio.switchMode(currentIndex === 1)
                }
            }
            Divider {}
            Caption { text: "配色取色器" }
            RowLayout {
                spacing: 8
                Repeater {
                    model: [{ label: "底色", key: "glassBaseColor" },
                            { label: "主色", key: "glassPrimaryColor" },
                            { label: "混合色", key: "glassBlendColor" }]
                    delegate: Button {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 40
                        padding: 9
                        Accessible.name: "选择" + modelData.label
                        background: Rectangle {
                            radius: 7
                            color: studio.themeTokens.inputSurface
                            border.color: parent.hovered ? studio.themeTokens.accent : studio.themeTokens.line
                        }
                        contentItem: RowLayout {
                            Caption { text: modelData.label; Layout.fillWidth: true }
                            Rectangle {
                                width: 20; height: 16
                                color: studio.settings[modelData.key]
                                border.color: studio.themeTokens.textMuted
                            }
                        }
                        onClicked: {
                            colorPicker.selectedColor = studio.settings[modelData.key]
                            colorPicker.open()
                        }
                        ColorDialog {
                            id: colorPicker
                            title: "选择" + modelData.label
                            onAccepted: {
                                studio.settings[modelData.key] = studio.hexColor(selectedColor)
                                studio.settings.glassPreset = "custom"
                            }
                        }
                    }
                }
            }
            Repeater {
                model: [
                    { label: "渐变混合强度", key: "glassGradientStrength", low: 0, high: 60, unit: "%" },
                    { label: "渐变光线角度", key: "glassGradientAngle", low: 0, high: 360, unit: "°" },
                    { label: "底色不透明度", key: "glassOpacity", low: 65, high: 98, unit: "%" }
                ]
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 7
                    Divider {}
                    Caption { text: modelData.label }
                    RowLayout {
                        Layout.fillWidth: true
                        Slider {
                            id: adjust
                            Layout.fillWidth: true
                            implicitHeight: 24
                            Accessible.name: modelData.label
                            from: modelData.low
                            to: modelData.high
                            stepSize: 1
                            value: studio.settings[modelData.key]
                            background: Rectangle {
                                x: adjust.leftPadding
                                y: (adjust.height - height) / 2
                                width: adjust.availableWidth
                                height: 6
                                radius: 3
                                color: studio.themeTokens.glassLight ? "#25000000" : "#baffffff"
                                Rectangle {
                                    width: parent.width * adjust.visualPosition
                                    height: parent.height
                                    radius: 3
                                    color: studio.themeTokens.accent
                                }
                            }
                            handle: Rectangle {
                                x: adjust.leftPadding + adjust.visualPosition * (adjust.availableWidth - width)
                                y: (adjust.height - height) / 2
                                implicitWidth: 15
                                implicitHeight: 15
                                radius: 8
                                color: studio.themeTokens.accent
                                border.color: adjust.visualFocus ? studio.themeTokens.textMain : "transparent"
                            }
                            function commit() {
                                studio.settings[modelData.key] = Math.round(value)
                                studio.settings.glassPreset = "custom"
                                studio.themeTokens.glassPreviewValues = ({})
                            }
                            onMoved: {
                                if (!pressed) commit()
                                else studio.themeTokens.glassPreviewValues = ({ [modelData.key]: Math.round(value) })
                            }
                            onPressedChanged: if (!pressed) commit()
                        }
                        Text {
                            text: Math.round(adjust.value) + modelData.unit
                            color: studio.themeTokens.textMuted
                            font.pixelSize: 11
                            Layout.preferredWidth: 38
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
            }
        }
    }
}
