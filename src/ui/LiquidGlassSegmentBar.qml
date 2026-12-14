import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: bar
    required property var themeTokens
    property string currentCategory: "全部"
    signal categorySelected(string category)
    readonly property var categories: ["全部", "文本", "链接", "文件", "图片", "收藏"]
    readonly property int selectedIndex: Math.max(0, categories.indexOf(currentCategory))
    implicitHeight: 36
    radius: 10
    color: themeTokens.glassLight ? "#12000000" : "#42000000"
    border.color: Qt.rgba(themeTokens.textMain.r, themeTokens.textMain.g, themeTokens.textMain.b, 0.08)

    Rectangle {
        id: selectedPill
        x: 3 + bar.selectedIndex * (bar.width - 6) / 6
        y: 3
        width: (bar.width - 6) / 6
        height: bar.height - 6
        radius: 8
        color: bar.themeTokens.glassLight ? "#e6ffffff" : "#29ffffff"
        border.color: Qt.rgba(bar.themeTokens.textMain.r, bar.themeTokens.textMain.g,
                              bar.themeTokens.textMain.b, 0.14)
        Behavior on x { enabled: bar.themeTokens.motionEnabled; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    }
    RowLayout {
        anchors.fill: parent
        anchors.margins: 3
        spacing: 0
        Repeater {
            model: bar.categories
            delegate: Button {
                required property string modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                padding: 0
                Accessible.name: modelData + (bar.currentCategory === modelData ? "，当前分类" : "")
                contentItem: Item {
                  Row {
                    anchors.centerIn: parent
                    spacing: 4
                    VectorIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: ({"全部":"all","文本":"text","链接":"link","文件":"file","图片":"image","收藏":"star"})[modelData]
                        iconSize: 12
                        iconColor: bar.currentCategory === modelData ? bar.themeTokens.textMain : bar.themeTokens.textMuted
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        color: bar.currentCategory === modelData ? bar.themeTokens.textMain : bar.themeTokens.textMuted
                        font.pixelSize: 12
                        font.weight: bar.currentCategory === modelData ? Font.DemiBold : Font.Normal
                    }
                }
                }
                background: Rectangle { radius: 8; color: parent.hovered ? bar.themeTokens.selectedRow : "transparent" }
                onClicked: bar.categorySelected(modelData)
            }
        }
    }
}
