import QtQuick

Image {
    required property bool expanded
    required property url imageFile

    readonly property var referenceMatch: /^([0-9a-f]{64})[.]png$/.exec(imageFile.toString().split("/").pop())
    // File URLs retain Qt Quick's native sampling and rounding on scaled displays.
    source: expanded || Screen.devicePixelRatio !== 1 || !referenceMatch ? imageFile
        : "image://history-thumbnail/" + referenceMatch[1] + "/"
          + Math.max(1, Math.ceil(height * sourceSize.width / Math.max(1, width)))
    sourceSize.width: Math.max(1, Math.round(width))
    fillMode: expanded ? Image.PreserveAspectFit : Image.PreserveAspectCrop
    verticalAlignment: Image.AlignTop
    asynchronous: true
    cache: true
}
