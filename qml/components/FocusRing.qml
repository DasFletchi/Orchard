import QtQuick
import "../theme"

Rectangle {
    id: root
    property Item target: parent
    property real targetRadius: 6
    property color ringColor: Theme.focusRing

    anchors.fill: target
    anchors.margins: -3
    radius: targetRadius + 3
    color: "transparent"
    border.width: 2
    border.color: ringColor
    visible: target !== null && target.activeFocus
    z: 1000
}
