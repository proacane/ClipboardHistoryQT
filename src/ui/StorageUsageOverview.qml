import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: overview
    required property var usage
    required property color textColor
    required property color mutedColor
    required property color trackColor
    required property color databaseColor
    required property color imageColor
    required property color cacheColor
    spacing: 10

    function bytes(value) { return Math.max(0, Number(value || 0)) }
    function formatBytes(value) {
        const count = bytes(value)
        return count >= 1073741824 ? (count / 1073741824).toFixed(2) + " GiB"
             : (count / 1048576).toFixed(2) + " MiB"
    }

    readonly property real databaseBytes: bytes(usage.databaseBytes)
    readonly property real imageBytes: bytes(usage.imageBytes)
    readonly property real historyBytes: databaseBytes + imageBytes
    readonly property real diskCacheBytes: bytes(usage.thumbnailDiskBytes)
    readonly property real memoryCacheBytes: bytes(usage.thumbnailMemoryBytes)
    readonly property real scaleBytes: Math.max(historyBytes, 1)

    RowLayout {
        Layout.fillWidth: true
        Text {
            Layout.fillWidth: true
            text: "历史占用"
            color: overview.textColor
            font.pixelSize: 12
            font.bold: true
        }
        Text {
            text: overview.usage.ok ? overview.formatBytes(overview.historyBytes) : "暂不可用"
            color: overview.textColor
            font.pixelSize: 14
            font.bold: true
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 12
        radius: 6
        color: overview.trackColor
        clip: true
        Row {
            anchors.fill: parent
            Rectangle {
                width: parent.width * overview.databaseBytes / overview.scaleBytes
                height: parent.height
                color: overview.databaseColor
            }
            Rectangle {
                width: parent.width * overview.imageBytes / overview.scaleBytes
                height: parent.height
                color: overview.imageColor
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        Text {
            Layout.fillWidth: true
            text: "● 数据库  " + overview.formatBytes(overview.databaseBytes)
            color: overview.databaseColor
            font.pixelSize: 11
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            text: "● 历史图片  " + overview.formatBytes(overview.imageBytes)
            color: overview.imageColor
            font.pixelSize: 11
            elide: Text.ElideRight
        }
    }

    Text {
        Layout.fillWidth: true
        text: "缩略图缓存"
        color: overview.textColor
        font.pixelSize: 12
        font.bold: true
    }
    Text {
        Layout.fillWidth: true
        text: "磁盘 " + overview.formatBytes(overview.diskCacheBytes) + " / 64 MiB"
        color: overview.mutedColor
        font.pixelSize: 11
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 7
        radius: 4
        color: overview.trackColor
        Rectangle {
            width: parent.width * Math.min(1, overview.diskCacheBytes / (64 * 1048576))
            height: parent.height
            radius: parent.radius
            color: overview.cacheColor
        }
    }
    Text {
        Layout.fillWidth: true
        text: "内存 " + overview.formatBytes(overview.memoryCacheBytes) + " / 16 MiB"
        color: overview.mutedColor
        font.pixelSize: 11
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 7
        radius: 4
        color: overview.trackColor
        Rectangle {
            width: parent.width * Math.min(1, overview.memoryCacheBytes / (16 * 1048576))
            height: parent.height
            radius: parent.radius
            color: overview.cacheColor
        }
    }

    Text {
        Layout.fillWidth: true
        text: "所在磁盘剩余  " + overview.formatBytes(overview.usage.availableBytes)
        color: overview.mutedColor
        font.pixelSize: 11
    }
}
