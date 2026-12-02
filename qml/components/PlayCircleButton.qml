import QtQuick
import "../theme"

Rectangle {
    id: root
    property int buttonSize: 32
    property bool playing: app.isPlaying
    property bool loading: app.isLoading
    // A fast start should not flash a spinner for a couple of frames. Delay
    // the indicator until loading is actually noticeable; the audio path itself
    // is already off the GUI thread.
    property bool showSpinner: false

    onLoadingChanged: {
        if (!loading) {
            spinnerDelay.stop()
            showSpinner = false
        } else if (!showSpinner) {
            spinnerDelay.restart()
        }
    }

    Timer {
        id: spinnerDelay
        interval: 160
        repeat: false
        onTriggered: if (root.loading) root.showSpinner = true
    }
    Component.onCompleted: if (root.loading) spinnerDelay.start()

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
        visible: !root.showSpinner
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
        visible: root.showSpinner

        VectorIcon {
            anchors.fill: parent
            filled: false
            iconColor: playHov.hovered ? Theme.text : Theme.bg
            pathData: "M21 12a9 9 0 1 1-6.36-8.36"
            // The rotated item caches its raster once; rotating a texture avoids
            // re-rendering the small stroked arc on every animation frame.
            layer.enabled: root.showSpinner && !app.reduceMotion
            layer.smooth: true
            // Render-thread animator: the arc keeps a constant angular speed
            // even while the main thread is busy starting a track, instead of
            // stepping with the UI frame and looking like it wobbles.
            RotationAnimator on rotation {
                from: 0
                to: 360
                duration: 700
                loops: Animation.Infinite
                easing.type: Easing.Linear
                running: root.showSpinner && !app.reduceMotion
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
