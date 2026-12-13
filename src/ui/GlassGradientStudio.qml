import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

SettingsSection {
    id: studio
    required property var settings
    required property var themeTokens
    property var previewValues: ({})
    heading: "液态玻璃配色"
    description: "选择预设或微调颜色与光晕；旧主题和 JSON 主题继续可用"
    iconText: "palette"
    iconColor: themeTokens.accent
    surfaceColor: themeTokens.surface
    borderColor: themeTokens.line
    titleColor: themeTokens.textMain
    subtitleColor: themeTokens.textMuted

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
        settings.themeMode = "液态玻璃"
    }
    function applyPreset(p) {
        settings.applyGlassPreset(Object.assign({}, p, {
            mode: p.id === "mist" || p.id === "ivory" ? "light" : "dark"
        }))
    }

    GridLayout {
        columns: 3
        columnSpacing: 7
        rowSpacing: 7
        Layout.fillWidth: true

        Repeater {
            model: studio.presets
            delegate: Button {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                implicitHeight: 64
                objectName: "preset_" + modelData.id
                text: modelData.name
                background: Rectangle {
                    radius: 10
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: Qt.tint(modelData.base, "#99" + modelData.primary.slice(1)) }
                        GradientStop { position: 1; color: Qt.tint(modelData.base, "#88" + modelData.blend.slice(1)) }
                    }
                    border.width: parent.highlighted ? 2 : 1
                    border.color: parent.highlighted ? studio.themeTokens.textMain : studio.themeTokens.line
                    opacity: parent.down ? 0.7 : 1
                }
                contentItem: Text {
                    text: modelData.name
                    color: "white"
                    font.pixelSize: 12
                    font.bold: true
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                    style: Text.Outline
                    styleColor: "#60000000"
                }
                highlighted: studio.settings.themeMode === "液态玻璃" && studio.settings.glassPreset === modelData.id
                onClicked: studio.applyPreset(modelData)
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: "界面模式"; color: studio.themeTokens.textMain; Layout.fillWidth: true }
        SettingsActionButton { themeTokens: studio.themeTokens; text: "深色"; primaryAction: studio.settings.glassTextMode === "dark"; onClicked: studio.switchMode(false) }
        SettingsActionButton { themeTokens: studio.themeTokens; text: "浅色"; primaryAction: studio.settings.glassTextMode === "light"; onClicked: studio.switchMode(true) }
        SettingsActionButton { themeTokens: studio.themeTokens; text: "恢复默认"; onClicked: studio.applyPreset(studio.presets[0]) }
    }
    LiquidGlassBackground {
        Layout.fillWidth: true
        Layout.preferredHeight: 72
        baseColor: studio.settings.glassBaseColor
        primaryColor: studio.settings.glassPrimaryColor
        blendColor: studio.settings.glassBlendColor
        strength: studio.previewValues.glassGradientStrength === undefined
                  ? studio.settings.glassGradientStrength : studio.previewValues.glassGradientStrength
        angle: studio.previewValues.glassGradientAngle === undefined
               ? studio.settings.glassGradientAngle : studio.previewValues.glassGradientAngle
        opacityPercent: studio.previewValues.glassOpacity === undefined
                        ? studio.settings.glassOpacity : studio.previewValues.glassOpacity
    }
    Repeater {
        model: [
            { label: "基础底色", key: "glassBaseColor" },
            { label: "主光晕色", key: "glassPrimaryColor" },
            { label: "混合副色", key: "glassBlendColor" }
        ]
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            Label { text: modelData.label; color: studio.themeTokens.textMain; Layout.preferredWidth: 80 }
            Button {
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                Accessible.name: "选择" + modelData.label
                background: Rectangle {
                    radius: 7
                    color: studio.settings[modelData.key]
                    border.color: studio.themeTokens.line
                }
                onClicked: colorPicker.open()
            }
            ColorDialog {
                id: colorPicker
                title: "选择" + modelData.label
                selectedColor: studio.settings[modelData.key]
                onAccepted: {
                    studio.settings[modelData.key] = studio.hexColor(selectedColor)
                    studio.settings.glassPreset = "custom"
                    studio.settings.themeMode = "液态玻璃"
                }
            }
            TextField {
                Layout.fillWidth: true
                text: studio.settings[modelData.key]
                color: studio.themeTokens.textMain
                background: Rectangle {
                    radius: 7
                    color: studio.themeTokens.inputSurface
                    border.color: studio.themeTokens.line
                }
                inputMethodHints: Qt.ImhNoPredictiveText
                onEditingFinished: {
                    if (/^#[0-9a-fA-F]{6}$/.test(text)) {
                        studio.settings[modelData.key] = text
                        studio.settings.glassPreset = "custom"
                        studio.settings.themeMode = "液态玻璃"
                    }
                    text = Qt.binding(() => studio.settings[modelData.key])
                }
            }
        }
    }
    Repeater {
        model: [
            { label: "混合强度", key: "glassGradientStrength", low: 0, high: 60, unit: "%" },
            { label: "渐变角度", key: "glassGradientAngle", low: 0, high: 360, unit: "°" },
            { label: "底色浓度", key: "glassOpacity", low: 65, high: 98, unit: "%" }
        ]
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            Label { text: modelData.label; color: studio.themeTokens.textMain; Layout.preferredWidth: 80 }
            Slider {
                id: adjust
                Accessible.name: modelData.label
                background: Rectangle {
                    x: adjust.leftPadding
                    y: (adjust.height - height) / 2
                    width: adjust.availableWidth
                    height: 5
                    radius: 3
                    color: studio.themeTokens.tagSurface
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
                    implicitWidth: 16
                    implicitHeight: 16
                    radius: 8
                    color: "white"
                    border.color: studio.themeTokens.accent
                    border.width: adjust.pressed || adjust.visualFocus ? 3 : 1
                }
                Layout.fillWidth: true
                from: modelData.low; to: modelData.high; stepSize: 1
                value: studio.settings[modelData.key]
                onMoved: {
                    const next = Object.assign({}, studio.previewValues)
                    next[modelData.key] = Math.round(value)
                    studio.previewValues = next
                }
                onPressedChanged: if (!pressed) {
                    studio.settings[modelData.key] = Math.round(value)
                    studio.settings.glassPreset = "custom"
                    studio.settings.themeMode = "液态玻璃"
                    studio.previewValues = ({})
                }
            }
            Label { text: Math.round(adjust.value) + modelData.unit; color: studio.themeTokens.textMuted; Layout.preferredWidth: 44 }
        }
    }
}
