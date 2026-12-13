import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var themeTokens
    required property var capture
    required property var preferences
    required property color foreground
    spacing: 10

    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: [5, 30, 60]
            SettingsActionButton {
                themeTokens: root.themeTokens
                required property int modelData
                text: "暂停 " + modelData + " 分钟"
                onClicked: root.capture.pauseFor(modelData)
            }
        }
        SettingsActionButton {
                themeTokens: root.themeTokens
            text: "恢复监听"
            enabled: root.capture.paused
            onClicked: root.capture.setPaused(false)
        }
    }
    Label {
        Layout.fillWidth: true
        text: "排除应用（以英文分号分隔进程名）"
        wrapMode: Text.Wrap
        color: root.foreground
    }
    TextField {
        Layout.fillWidth: true
        Accessible.name: "排除应用"
        color: root.foreground
        placeholderTextColor: root.themeTokens.textMuted
        background: Rectangle {
            radius: 8
            color: root.themeTokens.inputSurface
            border.color: parent.activeFocus ? root.themeTokens.accent : root.themeTokens.line
        }
        maximumLength: 4096
        placeholderText: "例如 Vault.exe;PrivateNotes.exe"
        text: root.preferences.excludedApps
        onEditingFinished: root.preferences.excludedApps = text.trim()
    }
    Label {
        Layout.fillWidth: true
        color: root.foreground
        wrapMode: Text.Wrap
        text: "填写后，无法识别来源的复制也会跳过。程序以 Windows 剪贴板所有者判断来源，可能无法识别代为复制的应用。"
    }
}
