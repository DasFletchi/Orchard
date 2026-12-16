import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import "../theme"

Window {
    id: miniWin
    width: 380
    height: 144
    minimumWidth: 320
    minimumHeight: 132
    maximumHeight: 170
    flags: Qt.Window | Qt.WindowStaysOnTopHint
    color: Theme.bg
    title: app.hasActiveTrack ? ("Orchard: " + app.currentTrack.title) : "Orchard Mini"

    signal restoreMainRequested()

    Rectangle {
        anchors.fill: parent
        color: Theme.sidebar
        border.width: 1
        border.color: Theme.border

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                CoverArt {
                    Layout.preferredWidth: 64
                    Layout.preferredHeight: 64
                    cornerRadius: 8
                    source: app.currentTrack.artworkUrl || ""
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: app.hasActiveTrack ? (app.currentTrack.title || "") : "No track"
                            color: Theme.text
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        IconButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            iconSize: 13
                            iconPath: Icons.iconExpand
                            accessibleName: "Restore main window"
                            onClicked: miniWin.restoreMainRequested()
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: app.currentTrack.artist || "Orchard"
                        color: Theme.textMuted
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: app.activeLyricIndex >= 0 && app.lyrics.length > app.activeLyricIndex
                        text: (app.activeLyricIndex >= 0 && app.lyrics.length > app.activeLyricIndex)
                              ? (app.lyrics[app.activeLyricIndex].text || "")
                              : ""
                        color: Theme.accentText
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    text: app.formatTime(app.positionMs)
                    color: Theme.textMuted
                    font.pixelSize: 11
                    font.features: ({ "tnum": 1 })
                }

                SlimSlider {
                    Layout.fillWidth: true
                    barHeight: 3
                    value: app.durationMs > 0 ? (app.positionMs / app.durationMs) : 0.0
                    onMoved: (v) => {
                        if (app.durationMs > 0) app.seekMs(Math.round(v * app.durationMs))
                    }
                }

                RowLayout {
                    spacing: 4
                    IconButton {
                        implicitWidth: 26
                        implicitHeight: 26
                        iconSize: 13
                        filled: true
                        iconColor: Theme.text
                        iconPath: Icons.iconPrev
                        accessibleName: "Previous track"
                        onClicked: app.previousTrack()
                    }
                    Rectangle {
                        id: miniPlay
                        width: 28
                        height: 28
                        radius: 14
                        color: Theme.text
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: app.isPlaying ? "Pause" : "Play"
                        VectorIcon {
                            anchors.centerIn: parent
                            anchors.horizontalCenterOffset: app.isPlaying ? 0 : 1
                            width: 12
                            height: 12
                            filled: true
                            iconColor: Theme.bg
                            pathData: app.isPlaying
                                ? Icons.iconPause
                                : Icons.iconPlay
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: app.togglePlayPause()
                        }
                        Keys.onPressed: (event) => {
                            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                app.togglePlayPause()
                                event.accepted = true
                            }
                        }
                        FocusRing { target: miniPlay; targetRadius: miniPlay.radius }
                    }
                    IconButton {
                        implicitWidth: 26
                        implicitHeight: 26
                        iconSize: 13
                        filled: true
                        iconColor: Theme.text
                        iconPath: Icons.iconNext
                        accessibleName: "Next track"
                        onClicked: app.nextTrack()
                    }
                }
            }
        }
    }
}
