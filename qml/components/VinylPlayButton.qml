import QtQuick
import "../theme"

Item {
    id: root
    property int buttonSize: 32
    property int vinylSize: app.vinylSize
    property bool showVinyl: app.vinylEnabled
    property bool playing: app.isPlaying

    signal clicked()

    implicitWidth: showVinyl ? Math.max(buttonSize, vinylSize) : buttonSize
    implicitHeight: showVinyl ? Math.max(buttonSize, vinylSize) : buttonSize

    // Rotating dark vinyl record ring behind the Play/Pause circle
    Item {
        id: vinylDisc
        visible: root.showVinyl
        width: root.vinylSize
        height: root.vinylSize
        anchors.centerIn: parent

        NumberAnimation on rotation {
            from: 0
            to: 360
            duration: 3800
            loops: Animation.Infinite
            running: root.showVinyl
            paused: !root.playing
        }

        Canvas {
            id: vinylCanvas
            anchors.fill: parent
            antialiasing: true
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                const cx = width / 2
                const cy = height / 2
                const outerR = Math.min(cx, cy) - 0.5
                const innerR = root.buttonSize / 2

                // Dark vinyl base
                ctx.beginPath()
                ctx.arc(cx, cy, outerR, 0, Math.PI * 2)
                ctx.fillStyle = "#14161D"
                ctx.fill()
                ctx.lineWidth = 1
                ctx.strokeStyle = "#313646"
                ctx.stroke()

                // Delicate concentric grooves
                const span = outerR - innerR
                if (span > 4) {
                    const r1 = innerR + span * 0.36
                    const r2 = innerR + span * 0.68
                    ctx.strokeStyle = "#222633"
                    ctx.lineWidth = 0.9
                    for (const r of [r1, r2]) {
                        ctx.beginPath()
                        ctx.arc(cx, cy, r, 0, Math.PI * 2)
                        ctx.stroke()
                    }
                }

                // Subtle specular sheen arcs so rotation is clearly legible
                const sheenR = innerR + (outerR - innerR) * 0.52
                ctx.strokeStyle = "rgba(255, 255, 255, 0.22)"
                ctx.lineWidth = 1.6
                ctx.lineCap = "round"
                ctx.beginPath()
                ctx.arc(cx, cy, sheenR, -0.55, 0.35)
                ctx.stroke()

                ctx.strokeStyle = "rgba(255, 255, 255, 0.14)"
                ctx.beginPath()
                ctx.arc(cx, cy, sheenR, Math.PI - 0.55, Math.PI + 0.35)
                ctx.stroke()
            }
        }
    }

    // Center Play / Pause circle
    Rectangle {
        width: root.buttonSize
        height: root.buttonSize
        radius: width / 2
        anchors.centerIn: parent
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
}
