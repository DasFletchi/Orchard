import QtQuick
import QtQuick.Shapes

Shape {
    id: root
    property string pathData: ""
    property color iconColor: "#F2F4F8"
    property bool filled: false
    property real strokeW: 1.8

    width: 18
    height: 18
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        strokeWidth: root.filled ? 0 : root.strokeW
        strokeColor: root.filled ? "transparent" : root.iconColor
        fillColor: root.filled ? root.iconColor : "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin

        PathSvg {
            path: root.pathData
        }
    }

    transform: Scale {
        xScale: root.width / 24.0
        yScale: root.height / 24.0
    }
}
