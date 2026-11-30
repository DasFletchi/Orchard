import QtQuick
import "../theme"

Rectangle {
    id: root
    property int buttonSize: 32
    property bool playing: app.isPlaying

    signal clicked()

    implicitWidth: buttonSize
    implicitHeight: buttonSize
    width: buttonSize
    height: buttonSize
    radius: width / 2
    color: playHov.hovered ? Theme.accent : Theme.text
    Behavior on color { ColorAnimation { duration: 100 } }

    VectorIcon {
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: root.playing ? 0 : 1
        width: Math.round(root.buttonSize * 0.44)
        height: width
        filled: true
        iconColor: playHov.hovered ? Theme.text : Theme.bg
        pathData: root.playing
            ? "M6 5h4v14H6z M14 5h4v14h-4z"
            : "M7 4l13 8-13 8z"
    }

    HoverHandler { id: playHov }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
