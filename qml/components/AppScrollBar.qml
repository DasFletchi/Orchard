import QtQuick
import QtQuick.Controls
import "../theme"

ScrollBar {
    id: root

    policy: ScrollBar.AsNeeded
    padding: 3

    contentItem: Rectangle {
        implicitWidth: root.orientation === Qt.Vertical ? 5 : 48
        implicitHeight: root.orientation === Qt.Vertical ? 48 : 5
        radius: 2.5
        color: root.pressed ? Theme.text : (root.hovered ? Theme.textMuted : Theme.textDim)
        visible: root.size < 1.0
        // ~4:1 on the page background at rest, brighter on hover.
        opacity: root.pressed ? 1.0 : (root.hovered ? 0.9 : 0.55)
        Behavior on color { ColorAnimation { duration: 100 } }
        Behavior on opacity { NumberAnimation { duration: 100 } }
    }

    background: Item {}
}
