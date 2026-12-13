import QtQuick
import QtQuick.Shapes

Item {
    id: glass
    property real corner: 10
    property color baseColor: "#131722"
    property color primaryColor: "#3B82F6"
    property color blendColor: "#2DD4BF"
    property int strength: 24
    property int angle: 135
    property int opacityPercent: 84
    readonly property real gradientRadians: angle * Math.PI / 180
    readonly property real gradientCos: Math.cos(gradientRadians)
    readonly property real gradientSin: Math.sin(gradientRadians)
    readonly property real gradientRadius: (Math.abs(gradientCos) * width + Math.abs(gradientSin) * height) / 2

    Rectangle {
        anchors.fill: parent
        radius: glass.corner
        color: glass.baseColor
    }
    Shape {
        anchors.fill: parent
        opacity: glass.strength / 100
        ShapePath {
            strokeWidth: -1
            fillGradient: LinearGradient {
                x1: glass.width / 2 - glass.gradientCos * glass.gradientRadius
                y1: glass.height / 2 - glass.gradientSin * glass.gradientRadius
                x2: glass.width / 2 + glass.gradientCos * glass.gradientRadius
                y2: glass.height / 2 + glass.gradientSin * glass.gradientRadius
                GradientStop { position: 0; color: glass.primaryColor }
                GradientStop { position: 1; color: glass.blendColor }
            }
            startX: glass.corner; startY: 0
            PathLine { x: glass.width - glass.corner; y: 0 }
            PathQuad { x: glass.width; y: glass.corner; controlX: glass.width; controlY: 0 }
            PathLine { x: glass.width; y: glass.height - glass.corner }
            PathQuad { x: glass.width - glass.corner; y: glass.height; controlX: glass.width; controlY: glass.height }
            PathLine { x: glass.corner; y: glass.height }
            PathQuad { x: 0; y: glass.height - glass.corner; controlX: 0; controlY: glass.height }
            PathLine { x: 0; y: glass.corner }
            PathQuad { x: glass.corner; y: 0; controlX: 0; controlY: 0 }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: glass.corner
        color: glass.baseColor
        opacity: (glass.opacityPercent - 65) / 100
    }
}
