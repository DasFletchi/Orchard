import QtQuick
import "../theme"

Rectangle {
    id: root
    property int buttonSize: 32
    property bool playing: app.isPlaying
    property bool loading: app.isLoading

    signal clicked()

    implicitWidth: buttonSize
    implicitHeight: buttonSize
    width: buttonSize
    height: buttonSize
    radius: width / 2
    color: playHov.hovered ? Theme.accentFill : Theme.text
    activeFocusOnTab: true
    Behavior on color { ColorAnimation { duration: 100 } }

    VectorIcon {
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: root.playing ? 0 : 1
        width: Math.round(root.buttonSize * 0.44)
        height: width
        visible: !root.loading
        filled: true
        iconColor: playHov.hovered ? Theme.text : Theme.bg
        pathData: root.playing
            ? "M6 5h4v14H6z M14 5h4v14h-4z"
            : "M7 4l13 8-13 8z"
    }

    // Buffering indicator: a rotating arc while the engine fetches segments.
    Item {
        anchors.centerIn: parent
        width: Math.round(root.buttonSize * 0.52)
        height: width
        visible: root.loading

        VectorIcon {
            anchors.fill: parent
            filled: false
            iconColor: playHov.hovered ? Theme.text : Theme.bg
            pathData: "M21 12a9 9 0 1 1-6.36-8.36"
            // The rotated item caches its raster once; rotating a texture avoids
            // re-rendering the small stroked arc on every animation frame.
            layer.enabled: root.loading && !app.reduceMotion
            layer.smooth: true
            // Render-thread animator: the arc keeps a constant angular speed
            // even while the main thread is busy starting a track, instead of
            // stepping with the UI frame and looking like it wobbles.
            RotationAnimator on rotation {
                from: 0
                to: 360
                duration: 900
                loops: Animation.Infinite
                running: root.loading && !app.reduceMotion
            }
        }
    }

    HoverHandler { id: playHov }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            root.clicked()
            event.accepted = true
        }
    }

    FocusRing {
        target: root
        targetRadius: root.radius
        ringColor: playHov.hovered ? Theme.focusRingOnAccent : Theme.focusRing
    }
}
