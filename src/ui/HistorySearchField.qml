import QtQuick
import QtQuick.Controls

TextField {
    id: field
    objectName: "historySearch"
    required property var themeTokens
    readonly property bool menuOpen: editMenu.visible
    readonly property string syntaxHint: {
        const match = /^(note:|literal:|(?:type:(?:text|link|path|image)|is:favorite)(?= |$))/i.exec(text.trim())
        return match ? match[1] : ""
    }

    function resetSearch() {
        if (inputMethodComposing) Qt.inputMethod.reset()
        clear()
        forceActiveFocus()
    }

    placeholderText: "搜索历史、note:备注、type:image…"
    leftPadding: 26
    rightPadding: clearButton.width + 6 + (hint.visible ? hint.width + 5 : 0)
    font.pixelSize: 12
    color: themeTokens.textMain
    placeholderTextColor: themeTokens.textMuted
    selectionColor: themeTokens.accent
    selectedTextColor: themeTokens.onAccent
    Accessible.name: "搜索历史记录"
    persistentSelection: menuOpen
    selectByMouse: true
    background: Item { implicitWidth: 140 }

    // Interactive controls must be above TextInput, not inside its background.
    VectorIcon {
        anchors.left: parent.left
        anchors.leftMargin: 1
        anchors.verticalCenter: parent.verticalCenter
        iconName: "search"
        iconSize: 15
        iconColor: field.activeFocus ? field.themeTokens.accent : field.themeTokens.textMuted
        MouseArea {
            anchors.fill: parent
            anchors.margins: -5
            cursorShape: Qt.SizeAllCursor
            onPressed: field.Window.window.startSystemMove()
        }
    }
    ToolButton {
        id: clearButton
        objectName: "clearHistorySearch"
        anchors.right: parent.right
        anchors.rightMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        width: 28
        height: 28
        padding: 0
        focusPolicy: Qt.NoFocus
        visible: field.length > 0 || field.preeditText.length > 0
        Accessible.name: "清空搜索"
        ToolTip.visible: hovered
        ToolTip.delay: 450
        ToolTip.text: "清空搜索 (Esc)"
        contentItem: Item {
            VectorIcon {
                anchors.centerIn: parent
                iconName: "close"
                iconSize: 14
                iconColor: clearButton.hovered ? field.themeTokens.textMain : field.themeTokens.textMuted
            }
        }
        background: Rectangle {
            radius: 8
            color: clearButton.down ? field.themeTokens.selectedRow
                   : clearButton.hovered ? field.themeTokens.tileSurface : "transparent"
        }
        onClicked: field.resetSearch()
    }
    Rectangle {
        id: hint
        visible: field.syntaxHint.length > 0 && field.width > 250
        anchors.right: clearButton.left
        anchors.verticalCenter: parent.verticalCenter
        width: syntaxText.implicitWidth + 12
        height: 20
        radius: 6
        color: field.themeTokens.selectedRow
        Text {
            id: syntaxText
            anchors.centerIn: parent
            text: field.syntaxHint
            font.pixelSize: 10
            color: field.themeTokens.accent
        }
    }

    ContextMenu.menu: Menu {
        id: editMenu
        objectName: "searchEditMenu"
        popupType: Popup.Item
        width: 184
        padding: 5
        margins: 6
        background: Rectangle {
            radius: 12
            color: field.themeTokens.surface
            border.color: field.themeTokens.line
        }
        component EditItem: MenuItem {
            id: actionItem
            required property string hintText
            implicitHeight: 30
            padding: 0
            background: Rectangle {
                radius: 7
                color: actionItem.highlighted ? field.themeTokens.selectedRow : "transparent"
            }
            contentItem: Item {
                opacity: actionItem.enabled ? 1 : 0.45
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: actionItem.text
                    color: actionItem.highlighted ? field.themeTokens.accent : field.themeTokens.textMain
                    font.pixelSize: 12
                }
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: actionItem.hintText
                    color: field.themeTokens.textMuted
                    font.pixelSize: 11
                }
            }
        }
        component Divider: MenuSeparator {
            padding: 4
            contentItem: Rectangle { implicitHeight: 1; color: field.themeTokens.line }
        }
        EditItem { text: "撤销"; hintText: "Ctrl+Z"; enabled: field.canUndo; onTriggered: field.undo() }
        EditItem { text: "重做"; hintText: "Ctrl+Y"; enabled: field.canRedo; onTriggered: field.redo() }
        Divider {}
        EditItem { text: "剪切"; hintText: "Ctrl+X"; enabled: field.selectionStart !== field.selectionEnd; onTriggered: field.cut() }
        EditItem { text: "复制"; hintText: "Ctrl+C"; enabled: field.selectionStart !== field.selectionEnd; onTriggered: field.copy() }
        EditItem { text: "粘贴"; hintText: "Ctrl+V"; enabled: field.canPaste; onTriggered: field.paste() }
        EditItem {
            text: "删除"
            hintText: "Del"
            enabled: field.selectionStart !== field.selectionEnd
            onTriggered: field.remove(field.selectionStart, field.selectionEnd)
        }
        Divider {}
        EditItem { text: "全选"; hintText: "Ctrl+A"; enabled: field.length > 0; onTriggered: field.selectAll() }
        EditItem { objectName: "clearSearchAction"; text: "清空搜索"; hintText: "Esc"; enabled: field.length > 0; onTriggered: field.resetSearch() }
    }
}
