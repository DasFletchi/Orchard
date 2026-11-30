import QtQuick
import "../theme"

Rectangle {
    id: root
    property string iconPath: ""
    property bool filled: false
    property bool active: false
    property int iconSize: 16
    property color iconColor: active ? Theme.accent : (hover.hovered ? Theme.text : Theme.textMuted)
    property string tooltip: ""

    signal clicked()

    implicitWidth: 30
    implicitHeight: 30
    radius: Theme.radiusSm
    color: active ? Theme.surfaceActive : (hover.hovered ? Theme.surfaceHover : "transparent")
    Behavior on color { ColorAnimation { duration: 100 } }

    VectorIcon {
        anchors.centerIn: parent
        width: root.iconSize
        height: root.iconSize
        pathData: root.iconPath
        filled: root.filled
        iconColor: root.iconColor
    }

    HoverHandler { id: hover }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
