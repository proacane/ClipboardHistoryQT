import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: settingsSection
    required property string heading
    required property string description
    required property string iconText
    required property color iconColor
    required property color surfaceColor
    required property color borderColor
    required property color titleColor
    required property color subtitleColor
    default property alias content: sectionBody.data
    implicitHeight: sectionLayout.implicitHeight
    color: surfaceColor
    border.color: borderColor
    radius: 14

    ColumnLayout {
        id: sectionLayout
        anchors.fill: parent
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 62
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            spacing: 10
            Rectangle {
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                radius: 8
                color: Qt.rgba(settingsSection.iconColor.r, settingsSection.iconColor.g,
                               settingsSection.iconColor.b, 0.13)
                VectorIcon {
                    anchors.centerIn: parent
                    iconName: settingsSection.iconText
                    iconSize: 15
                    iconColor: settingsSection.iconColor
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: settingsSection.heading
                    color: settingsSection.titleColor
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: settingsSection.description
                    color: settingsSection.subtitleColor
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: settingsSection.borderColor
        }
        ColumnLayout {
            id: sectionBody
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 14
            Layout.bottomMargin: 16
            spacing: 12
        }
    }
}
