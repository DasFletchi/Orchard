import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"

Rectangle {
    id: root
    signal closeRequested()

    readonly property bool stacked: width < 760
    // The cover is the stage. It grows with both axes but never eats the
    // lyrics column, and it is centred in its half instead of hugging the
    // left edge.
    readonly property int coverSize: root.stacked
        ? Math.max(112, Math.min(root.width - 96, Math.round(root.height * 0.28)))
        : Math.max(220, Math.min(560, Math.min(Math.round(root.width * 0.44),
                                               Math.round(root.height * 0.62))))

    color: Theme.bg

    // Quality is metadata, not a headline. Keep it beside the track line instead
    // of floating alone in the top-left corner of the player.
    function metadataLine(parts) {
        return parts.filter(Boolean).join(" – ")
    }

    component QualityBadge: Rectangle {
        id: qualityBadge
        property string label: app.qualityLabel
        visible: app.hasActiveTrack && label !== ""
        implicitWidth: qualityRow.implicitWidth + 14
        implicitHeight: 20
        Layout.preferredHeight: 20
        radius: 5
        color: Theme.accentSoft
        border.width: 1
        border.color: Theme.accentBorder
        RowLayout {
            id: qualityRow
            anchors.centerIn: parent
            spacing: 4
            VectorIcon {
                width: 11
                height: 11
                iconColor: Theme.accent
                pathData: Icons.iconSparkle
            }
            Text {
                id: qualityText
                text: qualityBadge.label
                color: Theme.accentText
                font.pixelSize: 11
                font.weight: Font.Medium
                font.features: ({ "tnum": 1 })
            }
        }
    }

    // Scrubber + transport, shared by the wide and the narrow stage so the two
    // layouts cannot drift apart.
    component PlayerControls: ColumnLayout {
        id: controls
        property bool small: false

        Layout.fillWidth: true
        Layout.topMargin: small ? 0 : 4
        spacing: 6

        SlimSlider {
            Layout.fillWidth: true
            value: app.durationMs > 0 ? (app.positionMs / app.durationMs) : 0.0
            onMoved: (v) => {
                if (app.durationMs > 0) app.seekMs(Math.round(v * app.durationMs))
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: app.formatTime(app.positionMs)
                color: Theme.textMuted
                font.pixelSize: 11
                font.features: ({ "tnum": 1 })
            }
            Item { Layout.fillWidth: true }
            Text {
                text: app.formatTime(app.durationMs)
                color: Theme.textMuted
                font.pixelSize: 11
                font.features: ({ "tnum": 1 })
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 2
            spacing: controls.small ? 16 : 20

            IconButton {
                active: app.shuffleMode
                iconSize: controls.small ? 14 : 15
                iconPath: Icons.iconShuffle
                accessibleName: "Shuffle"
                onClicked: app.shuffleMode = !app.shuffleMode
            }
            IconButton {
                iconSize: controls.small ? 16 : 18
                filled: true
                iconColor: Theme.text
                iconPath: Icons.iconPrev
                accessibleName: "Previous track"
                onClicked: app.previousTrack()
            }
            PlayCircleButton {
                buttonSize: controls.small ? 36 : 40
                onClicked: app.togglePlayPause()
            }
            IconButton {
                iconSize: controls.small ? 16 : 18
                filled: true
                iconColor: Theme.text
                iconPath: Icons.iconNext
                accessibleName: "Next track"
                onClicked: app.nextTrack()
            }
            IconButton {
                active: app.repeatMode
                iconSize: controls.small ? 14 : 15
                iconPath: Icons.iconRepeat
                accessibleName: "Repeat"
                onClicked: app.repeatMode = !app.repeatMode
            }
        }
    }

    // Subtle blue stage gradient (0% CPU)
    Rectangle {
        anchors.fill: parent
        opacity: 0.24
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.accent }
            GradientStop { position: 0.72; color: Theme.bg }
        }
    }

    // Top bar inside Enjoy Mode
    RowLayout {
        id: topRow
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 16
        z: 2

        Item { Layout.fillWidth: true }

        IconButton {
            iconSize: 16
            iconPath: Icons.iconCollapse
            accessibleName: "Exit enjoy mode"
            onClicked: root.closeRequested()
        }
    }

    // Wide: centred artwork and transport on the left, lyrics on the right.
    RowLayout {
        visible: !root.stacked
        anchors.fill: parent
        anchors.topMargin: 54
        anchors.bottomMargin: 24
        anchors.leftMargin: Math.max(28, root.width * 0.045)
        anchors.rightMargin: Math.max(28, root.width * 0.045)
        spacing: 44

        Item {
            Layout.preferredWidth: Math.max(root.coverSize, Math.min(600, root.width * 0.48))
            Layout.fillHeight: true

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width, root.coverSize + 40)
                spacing: 16

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.coverSize

                    CoverArt {
                        width: root.coverSize
                        height: root.coverSize
                        anchors.horizontalCenter: parent.horizontalCenter
                        cornerRadius: 14
                        source: app.currentTrack.highResArtworkUrl || app.currentTrack.artworkUrl || ""
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: app.currentTrack.title || "Nothing playing"
                        color: Theme.text
                        font.pixelSize: 24
                        font.weight: Font.Bold
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Item { Layout.fillWidth: true }

                        Text {
                            text: root.metadataLine([app.currentTrack.artist, app.currentTrack.album])
                            color: Theme.textMuted
                            font.pixelSize: 14
                            elide: Text.ElideRight
                            Layout.maximumWidth: Math.max(120, root.coverSize - 60)
                        }

                        QualityBadge { Layout.alignment: Qt.AlignVCenter }

                        Item { Layout.fillWidth: true }
                    }
                }

                RatingButtons {
                    Layout.alignment: Qt.AlignHCenter
                    item: app.currentTrack
                    kind: "track"
                    iconSize: 16
                }

                PlayerControls {}
            }
        }

        LyricsPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            largeMode: true
        }
    }

    // Narrow: one centred column, artwork first, lyrics below.
    ColumnLayout {
        visible: root.stacked
        anchors.fill: parent
        anchors.topMargin: 52
        anchors.bottomMargin: 16
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        spacing: 10

        CoverArt {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: root.coverSize
            Layout.preferredHeight: root.coverSize
            cornerRadius: 12
            source: app.currentTrack.highResArtworkUrl || app.currentTrack.artworkUrl || ""
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: app.currentTrack.title || "Nothing playing"
                color: Theme.text
                font.pixelSize: 18
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Item { Layout.fillWidth: true }
                Text {
                    text: root.metadataLine([app.currentTrack.artist, app.currentTrack.album])
                    color: Theme.textMuted
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
                QualityBadge { Layout.alignment: Qt.AlignVCenter }
                Item { Layout.fillWidth: true }
            }
        }

        RatingButtons {
            Layout.alignment: Qt.AlignHCenter
            item: app.currentTrack
            kind: "track"
            iconSize: 15
        }

        PlayerControls { small: true }

        LyricsPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            largeMode: false
        }
    }
}
