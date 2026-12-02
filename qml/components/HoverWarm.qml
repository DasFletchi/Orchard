import QtQuick

// Delays hover-driven track warm-up until the pointer has actually rested on
// the row/tile. A fast flick moves rows under a stationary pointer, so an
// immediate prefetch would warm a different title on every frame.
Item {
    id: root
    property bool hovered: false
    property bool ready: true

    signal warmed()

    function stop() {
        dwell.stop()
        retry.stop()
    }

    visible: false
    width: 0
    height: 0

    onHoveredChanged: {
        if (hovered) {
            dwell.restart()
            retry.start()
        } else {
            dwell.stop()
            retry.stop()
        }
    }

    Timer {
        id: dwell
        interval: 180
        repeat: false
        onTriggered: if (root.hovered && root.ready) root.warmed()
    }

    // A previous prefetch may still be in flight when the pointer arrives;
    // retry while it rests so the click still finds a warm track.
    Timer {
        id: retry
        interval: 1000
        repeat: true
        onTriggered: if (root.hovered && root.ready) root.warmed()
    }
}
