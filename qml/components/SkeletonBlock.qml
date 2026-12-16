import QtQuick
import "../theme"

Rectangle {
    id: root
    property int cornerRadius: Theme.radiusSm
    radius: cornerRadius
    // Light enough to be perceptible on the navy background without
    // looking like real content.
    color: Theme.textDim
    opacity: 0.30

    SequentialAnimation {
        running: root.visible && !app.reduceMotion
        loops: Animation.Infinite
        NumberAnimation {
            target: root
            property: "opacity"
            to: 0.50
            duration: 700
            easing.type: Easing.InOutQuad
        }
        NumberAnimation {
            target: root
            property: "opacity"
            to: 0.24
            duration: 700
            easing.type: Easing.InOutQuad
        }
    }
}
