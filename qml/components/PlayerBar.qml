import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property bool compactMode: false   // true on <= 680px (1/8 - 1/4 width)
    property string drawerTab: ""
    property bool enjoyMode: false

    signal toggleLyrics()
    signal toggleQueue()
    signal toggleEnjoyMode()
    signal toggleMiniPlayer()
    signal coverClicked()

    height: compactMode ? 64 : 74
    color: Theme.sidebar

    // Top hairline divider (plus slim seek progress on compact 1/8-screen mode)
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.compactMode ? 3 : 1
        color: Theme.border

        Rectangle {
            visible: root.compactMode && app.durationMs > 0
            width: parent.width * Math.min(1.0, app.positionMs / Math.max(1, app.durationMs))
            height: parent.height
            color: Theme.accent
        }

        MouseArea {
            enabled: root.compactMode && app.durationMs > 0
            anchors.fill: parent
            anchors.topMargin: -4
            anchors.bottomMargin: -4
            cursorShape: Qt.PointingHandCursor
            onClicked: (m) => {
                app.seekMs(Math.round((m.x / Math.max(1, width)) * app.durationMs))
            }
        }
    }

    // WIDE LAYOUT
    RowLayout {
        visible: !root.compactMode
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 14

        // Left: Artwork + Track Info
        RowLayout {
            Layout.preferredWidth: Math.min(280, root.width * 0.28)
            Layout.minimumWidth: 160
            spacing: 10

            CoverArt {
                Layout.preferredWidth: 46
                Layout.preferredHeight: 46
                cornerRadius: 6
                source: app.currentTrack.artworkUrl || ""
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.coverClicked()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    Layout.fillWidth: true
                    text: app.hasActiveTrack ? (app.currentTrack.title || "") : "Orchard bereit"
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: app.hasActiveTrack
                          ? (app.currentTrack.artist || "")
                          : (app.hasWidevine ? "PipeWire · Widevine bereit" : "Nur Vorschau (CDM fehlt)")
                    color: Theme.textMuted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
        }

        // Center: Transport + Scrubber
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 12

                IconButton {
                    active: app.shuffleMode
                    iconSize: 14
                    iconPath: "M16 3h5v5 M4 20L21 3 M21 16v5h-5 M15 15l6 6 M4 4l5 5"
                    onClicked: app.shuffleMode = !app.shuffleMode
                }

                IconButton {
                    iconSize: 15
                    filled: true
                    iconColor: Theme.text
                    iconPath: "M6 5h2v14H6z M9.5 12L20 19V5z"
                    onClicked: app.previousTrack()
                }

                Rectangle {
                    width: 32
                    height: 32
                    radius: 16
                    color: playHov.hovered ? Theme.accent : Theme.text
                    Behavior on color { ColorAnimation { duration: 100 } }

                    VectorIcon {
                        anchors.centerIn: parent
                        anchors.horizontalCenterOffset: app.isPlaying ? 0 : 1
                        width: 14
                        height: 14
                        filled: true
                        iconColor: playHov.hovered ? Theme.text : Theme.bg
                        pathData: app.isPlaying
                            ? "M6 5h4v14H6z M14 5h4v14h-4z"
                            : "M7 4l13 8-13 8z"
                    }
                    HoverHandler { id: playHov }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.togglePlayPause()
                    }
                }

                IconButton {
                    iconSize: 15
                    filled: true
                    iconColor: Theme.text
                    iconPath: "M16 5h2v14h-2z M6 5v14l10.5-7z"
                    onClicked: app.nextTrack()
                }

                IconButton {
                    active: app.repeatMode
                    iconSize: 14
                    iconPath: "M17 2l4 4-4 4 M3 11v-1a4 4 0 0 1 4-4h14 M7 22l-4-4 4-4 M21 13v1a4 4 0 0 1-4 4H3"
                    onClicked: app.repeatMode = !app.repeatMode
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: 480
                Layout.alignment: Qt.AlignHCenter
                spacing: 8

                Text {
                    text: app.formatTime(app.positionMs)
                    color: Theme.textDim
                    font.pixelSize: 11
                    font.features: ({ "tnum": 1 })
                }

                SlimSlider {
                    Layout.fillWidth: true
                    value: app.durationMs > 0 ? (app.positionMs / app.durationMs) : 0.0
                    onMoved: (v) => {
                        if (app.durationMs > 0) app.seekMs(Math.round(v * app.durationMs))
                    }
                }

                Text {
                    text: app.formatTime(app.durationMs)
                    color: Theme.textDim
                    font.pixelSize: 11
                    font.features: ({ "tnum": 1 })
                }
            }
        }

        // Right: Quality + Lyrics / Queue / Enjoy / Volume / Mini
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 4

            Rectangle {
                visible: root.width > 940 && app.hasActiveTrack
                height: 20
                implicitWidth: qualText.implicitWidth + 12
                radius: 4
                color: Theme.surface
                border.width: 1
                border.color: Theme.border
                Text {
                    id: qualText
                    anchors.centerIn: parent
                    text: app.qualityLabel
                    color: Theme.textMuted
                    font.pixelSize: 10
                    font.weight: Font.Medium
                }
            }

            IconButton {
                active: root.drawerTab === "lyrics"
                iconSize: 15
                iconPath: "M4 6h16 M4 12h10 M4 18h14 M19 11v6 M17 17a2 2 0 1 0 0-4 2 2 0 0 0 0 4z"
                onClicked: root.toggleLyrics()
            }

            IconButton {
                active: root.drawerTab === "queue"
                iconSize: 15
                iconPath: "M4 6h16 M4 12h16 M4 18h10 M18 15v6 M15 18h6"
                onClicked: root.toggleQueue()
            }

            IconButton {
                active: root.enjoyMode
                iconSize: 15
                iconPath: "M15 3h6v6 M9 21H3v-6 M21 3l-7 7 M3 21l7-7"
                onClicked: root.toggleEnjoyMode()
            }

            IconButton {
                iconSize: 15
                iconPath: "M3 5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M13 13h6v6h-6z"
                onClicked: root.toggleMiniPlayer()
            }

            RowLayout {
                visible: root.width > 820
                spacing: 4
                Layout.leftMargin: 4
                VectorIcon {
                    width: 14
                    height: 14
                    iconColor: Theme.textMuted
                    pathData: "M11 5L6 9H2v6h4l5 4V5z M15.5 8.5a5 5 0 0 1 0 7"
                }
                SlimSlider {
                    Layout.preferredWidth: 72
                    fillColor: Theme.textMuted
                    barHeight: 3
                    value: app.volume
                    onMoved: (v) => app.volume = v
                }
            }
        }
    }

    // COMPACT 1/8-SCREEN LAYOUT (<= 680px wide)
    RowLayout {
        visible: root.compactMode
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 8

        CoverArt {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            cornerRadius: 6
            source: app.currentTrack.artworkUrl || ""
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.toggleEnjoyMode()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            Text {
                Layout.fillWidth: true
                text: app.hasActiveTrack ? (app.currentTrack.title || "") : "Orchard"
                color: Theme.text
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: app.hasActiveTrack ? (app.currentTrack.artist || "") : "Bereit"
                color: Theme.textMuted
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }

        IconButton {
            implicitWidth: 28
            implicitHeight: 28
            active: root.drawerTab === "lyrics"
            iconSize: 14
            iconPath: "M4 6h16 M4 12h10 M4 18h14"
            onClicked: root.toggleLyrics()
        }

        IconButton {
            implicitWidth: 28
            implicitHeight: 28
            active: root.enjoyMode
            iconSize: 14
            iconPath: "M15 3h6v6 M9 21H3v-6 M21 3l-7 7 M3 21l7-7"
            onClicked: root.toggleEnjoyMode()
        }

        Rectangle {
            width: 30
            height: 30
            radius: 15
            color: Theme.text
            VectorIcon {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: app.isPlaying ? 0 : 1
                width: 13
                height: 13
                filled: true
                iconColor: Theme.bg
                pathData: app.isPlaying
                    ? "M6 5h4v14H6z M14 5h4v14h-4z"
                    : "M7 4l13 8-13 8z"
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: app.togglePlayPause()
            }
        }

        IconButton {
            implicitWidth: 28
            implicitHeight: 28
            iconSize: 14
            filled: true
            iconColor: Theme.text
            iconPath: "M16 5h2v14h-2z M6 5v14l10.5-7z"
            onClicked: app.nextTrack()
        }
    }
}
