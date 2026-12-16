import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property bool compactMode: false   // true on <= 680px (1/8 - 1/4 width)
    property string drawerTab: ""
    property bool enjoyMode: false
    property real playButtonCenterX: width / 2
    // Equal side cells keep the transport on the window centre; the right
    // cluster's implicit width wins so its controls cannot spill into it.
    readonly property int wideCenterWidth: 480
    readonly property real wideSideWidth: Math.max(Math.min(320, width * 0.28), wideRightRow.implicitWidth)

    signal toggleLyrics()
    signal toggleListening()
    signal toggleEnjoyMode()
    signal toggleMiniPlayer()
    signal coverClicked()
    signal artistClicked(string name)

    function updatePlayCenterX() {
        const btn = compactMode ? compactPlayBtn : widePlayBtn
        if (btn && width > 0) {
            playButtonCenterX = btn.mapToItem(root, btn.width / 2, 0).x
        }
    }

    onWidthChanged: Qt.callLater(updatePlayCenterX)
    onCompactModeChanged: Qt.callLater(updatePlayCenterX)
    Component.onCompleted: Qt.callLater(updatePlayCenterX)

    height: compactMode ? 66 : 74
    color: Theme.sidebar

    // Blue ambience behind the left half of the player. The tint is
    // decorative and sits under the controls, so contrast stays intact.
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Math.min(340, parent.width * 0.42)
        opacity: app.hasActiveTrack ? 0.20 : 0.0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.accent }
            GradientStop { position: 1.0; color: Theme.sidebar }
        }
        Behavior on opacity { NumberAnimation { duration: 400 } }
    }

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
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 16

        // Left: Artwork + Track Info
        RowLayout {
            Layout.preferredWidth: root.wideSideWidth
            Layout.minimumWidth: root.wideSideWidth
            Layout.maximumWidth: root.wideSideWidth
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
                    text: app.hasActiveTrack ? (app.currentTrack.title || "") : "Ready"
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    id: wideArtistText
                    Layout.fillWidth: true
                    text: app.hasActiveTrack
                          ? (app.currentTrack.artist || "")
                          : (app.hasWidevine ? "Ready to play" : "Preview only (Widevine missing)")
                    color: app.hasActiveTrack && wideArtistHover.hovered ? Theme.text : Theme.textMuted
                    font.pixelSize: 13
                    elide: Text.ElideRight

                    HoverHandler {
                        id: wideArtistHover
                        enabled: app.hasActiveTrack && (app.currentTrack.artist || "") !== ""
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: app.hasActiveTrack && (app.currentTrack.artist || "") !== ""
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.artistClicked(app.currentTrack.artist || "")
                    }
                }

                // Quality chip sits under the metadata so it stays visible
                // once the wide layout appears, not only on very wide windows.
                Rectangle {
                    visible: app.hasActiveTrack && root.width >= 900
                    Layout.preferredHeight: 18
                    Layout.preferredWidth: qualRow.implicitWidth + 14
                    Layout.alignment: Qt.AlignLeft
                    radius: 4
                    color: Theme.accentSoft
                    border.width: 1
                    border.color: Theme.accentBorder
                    RowLayout {
                        id: qualRow
                        anchors.centerIn: parent
                        spacing: 4
                        VectorIcon {
                            width: 10
                            height: 10
                            iconColor: Theme.accent
                            pathData: Icons.iconSparkle
                        }
                        Text {
                            id: qualText
                            text: app.qualityLabel
                            color: Theme.accentText
                            font.pixelSize: 10
                            font.weight: Font.Medium
                        }
                    }
                }
            }
        }

        // Center: Transport + Scrubber. The wrapper isolates the ColumnLayout
        // from its own implicit maximum width. Without it the scrubber's cap
        // also limited the centre cell, so the left block absorbed the surplus
        // and the play button drifted far to the right.
        Item {
            Layout.fillWidth: true
            Layout.preferredWidth: root.wideCenterWidth
            Layout.alignment: Qt.AlignVCenter
            implicitHeight: wideCenterCol.implicitHeight

            ColumnLayout {
                id: wideCenterCol
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(root.wideCenterWidth, parent.width)
                spacing: 4
                onXChanged: Qt.callLater(root.updatePlayCenterX)
                onWidthChanged: Qt.callLater(root.updatePlayCenterX)

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 12
                    onXChanged: Qt.callLater(root.updatePlayCenterX)
                    onWidthChanged: Qt.callLater(root.updatePlayCenterX)

                    IconButton {
                        // A station is already endless; shuffling would only replay
                        // the buffered slice, so the mode is disabled while one runs.
                        enabled: !app.stationMode
                        active: app.shuffleMode
                        iconSize: 14
                        iconPath: Icons.iconShuffle
                        accessibleName: "Shuffle"
                        onClicked: app.shuffleMode = !app.shuffleMode
                    }

                    IconButton {
                        iconSize: 15
                        filled: true
                        iconColor: Theme.text
                        iconPath: Icons.iconPrev
                        accessibleName: "Previous track"
                        onClicked: app.previousTrack()
                    }

                    PlayCircleButton {
                        id: widePlayBtn
                        buttonSize: 32
                        onXChanged: Qt.callLater(root.updatePlayCenterX)
                        onClicked: app.togglePlayPause()
                    }

                    IconButton {
                        iconSize: 15
                        filled: true
                        iconColor: Theme.text
                        iconPath: Icons.iconNext
                        accessibleName: "Next track"
                        onClicked: app.nextTrack()
                    }

                    IconButton {
                        enabled: !app.stationMode
                        active: app.repeatMode
                        iconSize: 14
                        iconPath: Icons.iconRepeat
                        accessibleName: "Repeat"
                        onClicked: app.repeatMode = !app.repeatMode
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: root.wideCenterWidth
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 8

                    Text {
                        text: app.formatTime(app.positionMs)
                        color: Theme.textMuted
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
                        color: Theme.textMuted
                        font.pixelSize: 11
                        font.features: ({ "tnum": 1 })
                    }
                }
            }
        }

        // Right: Quality + Lyrics / Queue / Enjoy / Volume / Mini
        RowLayout {
            id: wideRightRow
            Layout.preferredWidth: root.wideSideWidth
            Layout.minimumWidth: root.wideSideWidth
            Layout.maximumWidth: root.wideSideWidth
            Layout.alignment: Qt.AlignRight
            spacing: 4

            // Empty filler keeps the controls right-aligned in the cell.
            Item { Layout.fillWidth: true }

            RatingButtons {
                item: app.currentTrack
                kind: "track"
                iconSize: 15
                visible: app.hasActiveTrack && (app.currentTrack.id || "") !== ""
            }

            IconButton {
                active: root.drawerTab === "lyrics"
                iconSize: 15
                iconPath: Icons.iconLyrics
                accessibleName: "Show lyrics"
                onClicked: root.toggleLyrics()
            }

            IconButton {
                active: root.drawerTab === "listening"
                iconSize: 15
                // List + clock: what plays next, what played last.
                iconPath: Icons.iconListening
                accessibleName: "Show listening queue"
                onClicked: root.toggleListening()
            }

            IconButton {
                active: root.enjoyMode
                iconSize: 15
                iconPath: Icons.iconExpand
                accessibleName: "Enjoy mode"
                onClicked: root.toggleEnjoyMode()
            }

            IconButton {
                iconSize: 15
                iconPath: Icons.iconMiniPlayer
                accessibleName: "Mini player"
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
                    pathData: Icons.iconVolumeSimple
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
                text: app.hasActiveTrack ? (app.currentTrack.artist || "") : "Ready"
                color: compactArtistHover.hovered && app.hasActiveTrack ? Theme.text : Theme.textMuted
                font.pixelSize: 11
                elide: Text.ElideRight

                HoverHandler {
                    id: compactArtistHover
                    enabled: app.hasActiveTrack && (app.currentTrack.artist || "") !== ""
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: app.hasActiveTrack && (app.currentTrack.artist || "") !== ""
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.artistClicked(app.currentTrack.artist || "")
                }
            }
        }

        IconButton {
            implicitWidth: 28
            implicitHeight: 28
            active: root.drawerTab === "lyrics"
            iconSize: 14
            iconPath: Icons.iconLyricLines
            accessibleName: "Show lyrics"
            onClicked: root.toggleLyrics()
        }

        IconButton {
            implicitWidth: 28
            implicitHeight: 28
            active: root.drawerTab === "listening"
            iconSize: 14
            iconPath: Icons.iconListening
            accessibleName: "Show listening queue"
            onClicked: root.toggleListening()
        }

        IconButton {
            implicitWidth: 28
            implicitHeight: 28
            active: root.enjoyMode
            iconSize: 14
            iconPath: Icons.iconExpand
            accessibleName: "Enjoy mode"
            onClicked: root.toggleEnjoyMode()
        }

        PlayCircleButton {
            id: compactPlayBtn
            buttonSize: 30
            onXChanged: Qt.callLater(root.updatePlayCenterX)
            onClicked: app.togglePlayPause()
        }

        IconButton {
            implicitWidth: 28
            implicitHeight: 28
            iconSize: 14
            filled: true
            iconColor: Theme.text
            iconPath: Icons.iconNext
            accessibleName: "Next track"
            onClicked: app.nextTrack()
        }
    }
}
