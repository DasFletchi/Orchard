import QtQuick
import "../theme"

Rectangle {
    id: root
    property string iconPath: ""
    property bool filled: false
    property bool active: false
    property int iconSize: 16
    property color iconColor: !enabled
                              ? Theme.textDim
                              : (active ? Theme.accent : (hover.hovered || activeFocus ? Theme.text : Theme.textMuted))
    property string tooltip: ""
    property string accessibleName: ""
    property color ringColor: Theme.focusRing

    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName || root.tooltip || "Button"

    signal clicked()

    implicitWidth: 30
    implicitHeight: 30
    radius: Theme.radiusSm
    color: active ? Theme.surfaceActive : (hover.hovered && enabled ? Theme.surfaceHover : "transparent")
    opacity: enabled ? 1.0 : 0.38
    activeFocusOnTab: enabled
    Behavior on color { ColorAnimation { duration: 100 } }

    VectorIcon {
        anchors.centerIn: parent
        width: root.iconSize
        height: root.iconSize
        pathData: root.iconPath
        filled: root.filled
        iconColor: root.iconColor
    }

    HoverHandler {
        id: hover
        enabled: root.enabled
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            if (root.enabled) root.clicked()
            event.accepted = true
        }
    }

    FocusRing {
        target: root
        targetRadius: root.radius
        ringColor: root.ringColor
    }
}
