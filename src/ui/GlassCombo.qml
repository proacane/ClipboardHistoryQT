import QtQuick
import QtQuick.Controls

ComboBox {
    id: combo
    required property var themeTokens
    implicitHeight: 32
    implicitWidth: 118
    opacity: enabled ? 1 : 0.62
    padding: 0
    background: Rectangle {
        radius: 9
        color: combo.down ? combo.themeTokens.selectedRow : combo.themeTokens.inputSurface
        border.color: combo.activeFocus ? combo.themeTokens.accent : combo.themeTokens.line
    }
    contentItem: Text {
        leftPadding: 12
        rightPadding: 30
        text: combo.displayText
        color: combo.themeTokens.textMain
        font.pixelSize: 11
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Text {
        x: combo.width - width - 11
        y: (combo.height - height) / 2
        text: combo.popup.visible ? "⌃" : "⌄"
        color: combo.themeTokens.accent
        font.family: "Segoe UI Symbol"
        font.pixelSize: 16
    }
    delegate: ItemDelegate {
        id: option
        required property int index
        required property string modelData
        width: combo.width - 8
        height: 30
        highlighted: combo.highlightedIndex === index
        background: Rectangle {
            radius: 5
            color: parent.highlighted ? combo.themeTokens.selectedRow : "transparent"
        }
        contentItem: Text {
            text: modelData
            leftPadding: 10
            color: option.highlighted ? combo.themeTokens.accent : combo.themeTokens.textMain
            font.pixelSize: 11
            verticalAlignment: Text.AlignVCenter
        }
    }
    popup: Popup {
        y: combo.height + 4
        width: combo.width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 132)
        padding: 4
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: combo.popup.visible ? combo.delegateModel : null
            currentIndex: combo.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
        }
        background: Rectangle {
            radius: 8
            color: combo.themeTokens.surface
            border.color: combo.themeTokens.line
        }
    }
}
