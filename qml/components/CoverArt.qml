import QtQuick
import "../theme"

Rectangle {
    id: root
    property string source: ""
    property int cornerRadius: Theme.radiusMd
    property bool interactive: false
    property bool hovered: hoverHandler.hovered
    // Rows and tiles disable the fade: starting a 180 ms opacity animation
    // for every cover that scrolls into view adds GUI work exactly while the
    // view is moving. Hero covers keep the soft fade.
    property bool animated: true

    color: Theme.surface
    radius: cornerRadius
    border.width: 1
    border.color: Theme.borderSubtle
    clip: true

    Image {
        id: img
        anchors.fill: parent
        source: root.source !== ""
                ? (root.source.startsWith("http") ? ("image://art/" + root.source) : root.source)
                : ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        sourceSize: Qt.size(Math.min(900, Math.max(64, width * 2)),
                            Math.min(900, Math.max(64, height * 2)))
        opacity: status === Image.Ready ? 1.0 : 0.0
        Behavior on opacity {
            enabled: root.animated
            NumberAnimation { duration: 180 }
        }
    }

    // Minimal crisp fallback tile while artwork loads
    Rectangle {
        anchors.fill: parent
        visible: img.status !== Image.Ready
        color: Theme.surface
        VectorIcon {
            anchors.centerIn: parent
            width: Math.min(parent.width, parent.height) * 0.36
            height: width
            iconColor: Theme.textDim
            pathData: "M9 18V5l12-2v13 M6 21a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M18 19a3 3 0 1 0 0-6 3 3 0 0 0 0 6z"
        }
    }

    HoverHandler {
        id: hoverHandler
        enabled: root.interactive
    }
}
