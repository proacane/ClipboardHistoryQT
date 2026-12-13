import QtQuick

Image {
    required property bool expanded
    required property url imageFile
    property bool glassPreview: false
    readonly property bool nativeSource: Screen.devicePixelRatio !== 1 || !referenceMatch || width > 2048
    readonly property bool tallPreview: glassPreview && !expanded &&
        (nativeSource ? implicitHeight > width * 2 : implicitHeight === 97)

    readonly property var referenceMatch: /^([0-9a-f]{64})[.]png$/.exec(imageFile.toString().split("/").pop())
    // File URLs retain Qt Quick's native sampling and rounding on scaled displays.
    source: expanded || nativeSource ? imageFile
        : "image://history-thumbnail/" + referenceMatch[1] + "/"
          + (glassPreview ? "glass" : Math.max(1, Math.ceil(height * sourceSize.width / Math.max(1, width))))
    sourceSize.width: Math.max(1, Math.round(width))
    fillMode: expanded ? Image.PreserveAspectFit : Image.PreserveAspectCrop
    verticalAlignment: Image.AlignTop
    asynchronous: true
    cache: true
}
