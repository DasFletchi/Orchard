import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"

Rectangle {
    id: root
    signal closeRequested()

    readonly property bool stacked: width < 760
    readonly property string trackBg: app.currentTrack.bgColor || ""
    color: Theme.bg

    // Quality is metadata, not a headline. Keep it beside the track line instead
    // of floating alone in the top-left corner of the player.
    function metadataLine(parts) {
        return parts.filter(Boolean).join(" – ")
    }

    component QualityBadge: Rectangle {
        property string label: app.qualityLabel
        visible: app.hasActiveTrack && label !== ""
        implicitWidth: qualityText.implicitWidth + 12
        implicitHeight: 18
        Layout.preferredHeight: 18
        radius: 4
        color: Theme.surface
        border.width: 1
        border.color: Theme.borderSubtle
        Text {
            id: qualityText
            anchors.centerIn: parent
            text: parent.label
            color: Theme.textDim
            font.pixelSize: 11
            font.weight: Font.Medium
            font.features: ({ "tnum": 1 })
        }
    }

    // Subtle GPU gradient tinted by Apple's dominant cover color (0% CPU)
    Rectangle {
        anchors.fill: parent
        opacity: root.trackBg !== "" ? 0.24 : 0.08
        Behavior on opacity {
            enabled: !app.reduceMotion
            NumberAnimation { duration: 400 }
        }
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.trackBg !== "" ? root.trackBg : Theme.accent }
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
            iconPath: "M8 3v3a2 2 0 0 1-2 2H3 M21 8h-3a2 2 0 0 1-2-2V3 M3 16h3a2 2 0 0 1 2 2v3 M16 21v-3a2 2 0 0 1 2-2h3"
            onClicked: root.closeRequested()
        }
    }

    // Content Split (Wide / Fullscreen) OR Stacked (1/8 - 1/4 width)
    GridLayout {
        anchors.fill: parent
        anchors.topMargin: 54
        anchors.bottomMargin: 24
        anchors.leftMargin: root.stacked ? 18 : Math.max(36, root.width * 0.06)
        anchors.rightMargin: root.stacked ? 18 : Math.max(36, root.width * 0.06)
        columns: root.stacked ? 1 : 2
        columnSpacing: 48
        rowSpacing: 18

        // Left / Top: Artwork + Controls
        ColumnLayout {
            Layout.fillWidth: root.stacked
            Layout.preferredWidth: root.stacked ? -1 : Math.min(420, root.width * 0.40)
            Layout.alignment: root.stacked ? Qt.AlignTop : Qt.AlignVCenter
            spacing: root.stacked ? 10 : 18

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                CoverArt {
                    id: heroCover
                    readonly property int wideSize: Math.min(380, Math.min(root.width * 0.36, root.height * 0.50))
                    Layout.preferredWidth: root.stacked ? 88 : Math.max(200, wideSize)
                    Layout.preferredHeight: Layout.preferredWidth
                    Layout.alignment: root.stacked ? Qt.AlignVCenter : Qt.AlignHCenter
                    cornerRadius: root.stacked ? 10 : 14
                    source: app.currentTrack.highResArtworkUrl || app.currentTrack.artworkUrl || ""
                }

                // Inline title on stacked narrow mode
                ColumnLayout {
                    visible: root.stacked
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        Layout.fillWidth: true
                        text: app.currentTrack.title || "Orchard"
                        color: Theme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: app.currentTrack.artist || ""
                        color: Theme.textMuted
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            Layout.fillWidth: true
                            text: app.currentTrack.album || ""
                            color: Theme.textDim
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        QualityBadge { Layout.alignment: Qt.AlignVCenter }
                    }
                }
            }

            // Full-width title under cover on wide/fullscreen
            ColumnLayout {
                visible: !root.stacked
                Layout.fillWidth: true
                spacing: 3
                Text {
                    Layout.fillWidth: true
                    text: app.currentTrack.title || "Nichts wird abgespielt"
                    color: Theme.text
                    font.pixelSize: 22
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: root.metadataLine([app.currentTrack.artist, app.currentTrack.album])
                        color: Theme.textMuted
                        font.pixelSize: 15
                        elide: Text.ElideRight
                    }
                    QualityBadge { Layout.alignment: Qt.AlignVCenter }
                }
            }

            // Scrubber + Transport inside Enjoy Mode
            ColumnLayout {
                Layout.fillWidth: true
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
                    spacing: 20

                    IconButton {
                        active: app.shuffleMode
                        iconSize: 15
                        iconPath: "M16 3h5v5 M4 20L21 3 M21 16v5h-5 M15 15l6 6 M4 4l5 5"
                        onClicked: app.shuffleMode = !app.shuffleMode
                    }
                    IconButton {
                        iconSize: 18
                        filled: true
                        iconColor: Theme.text
                        iconPath: "M6 5h2v14H6z M9.5 12L20 19V5z"
                        onClicked: app.previousTrack()
                    }
                    PlayCircleButton {
                        buttonSize: 40
                        onClicked: app.togglePlayPause()
                    }
                    IconButton {
                        iconSize: 18
                        filled: true
                        iconColor: Theme.text
                        iconPath: "M16 5h2v14h-2z M6 5v14l10.5-7z"
                        onClicked: app.nextTrack()
                    }
                    IconButton {
                        active: app.repeatMode
                        iconSize: 15
                        iconPath: "M17 2l4 4-4 4 M3 11v-1a4 4 0 0 1 4-4h14 M7 22l-4-4 4-4 M21 13v1a4 4 0 0 1-4 4H3"
                        onClicked: app.repeatMode = !app.repeatMode
                    }
                }
            }
        }

        // Right / Bottom: Large Time-Synced Lyrics
        LyricsPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            largeMode: !root.stacked
        }
    }
}
