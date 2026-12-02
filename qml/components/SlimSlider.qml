import QtQuick
import "../theme"

Item {
    id: root
    property real value: 0.0      // 0..1
    property real barHeight: 4
    property color fillColor: Theme.accent
    property color trackColor: Theme.border
    property bool showThumbOnHover: true
    /// Emit while dragging, not only on release. Off by default because most
    /// sliders write a setting and do not need a value on every mouse move.
    property bool live: false
    readonly property real step: 0.02

    signal moved(real newValue)

    implicitHeight: 18
    implicitWidth: 180
    activeFocusOnTab: true

    property bool hovered: hoverHandler.hovered || dragArea.pressed
    property real visualValue: dragArea.pressed
        ? Math.max(0.0, Math.min(1.0, dragArea.mouseX / Math.max(1, width)))
        : Math.max(0.0, Math.min(1.0, value))

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: root.hovered || root.activeFocus ? root.barHeight + 2 : root.barHeight
        radius: height / 2
        color: root.trackColor
        Behavior on height { NumberAnimation { duration: 100 } }

        Rectangle {
            width: parent.width * root.visualValue
            height: parent.height
            radius: parent.radius
            color: root.fillColor
        }
    }

    Rectangle {
        visible: root.showThumbOnHover && (root.hovered || root.activeFocus)
        width: 11
        height: 11
        radius: 6
        color: Theme.text
        anchors.verticalCenter: parent.verticalCenter
        x: Math.max(0, Math.min(parent.width - width, parent.width * root.visualValue - width / 2))
    }

    HoverHandler { id: hoverHandler }

    MouseArea {
        id: dragArea
        anchors.fill: parent
        enabled: root.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: (mouse) => {
            root.moved(Math.max(0.0, Math.min(1.0, mouse.x / Math.max(1, width))))
        }
        onPositionChanged: (mouse) => {
            if (root.live && dragArea.pressed) {
                root.moved(Math.max(0.0, Math.min(1.0, mouse.x / Math.max(1, width))))
            }
        }
        onReleased: (mouse) => {
            if (pressed) {
                root.moved(Math.max(0.0, Math.min(1.0, mouse.x / Math.max(1, width))))
            }
        }
    }

    Keys.onPressed: (event) => {
        let next = root.value
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Down) next -= root.step
        else if (event.key === Qt.Key_Right || event.key === Qt.Key_Up) next += root.step
        else if (event.key === Qt.Key_Home) next = 0.0
        else if (event.key === Qt.Key_End) next = 1.0
        else return
        root.moved(Math.max(0.0, Math.min(1.0, next)))
        event.accepted = true
    }

    FocusRing {
        target: root
        targetRadius: 4
    }
}
