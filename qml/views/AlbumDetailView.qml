import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    property var collection: app.activeCollection
    readonly property var trackList: collection.tracks || []
    readonly property bool narrow: width < 540

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        clip: true
        topMargin: 16
        bottomMargin: 28
        model: root.trackList

        header: ColumnLayout {
            width: list.width
            spacing: 16

            GridLayout {
                Layout.fillWidth: true
                columns: root.narrow ? 1 : 2
                columnSpacing: 20
                rowSpacing: 14

                CoverArt {
                    Layout.preferredWidth: root.narrow ? 128 : 168
                    Layout.preferredHeight: root.narrow ? 128 : 168
                    cornerRadius: Theme.radiusLg
                    source: root.collection.artworkUrl || ""
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBottom
                    spacing: 4

                    Text {
                        visible: (root.collection.genre || "") !== "" || (root.collection.releaseYear || "") !== ""
                        text: [root.collection.genre, root.collection.releaseYear].filter(Boolean).join(" · ")
                        color: Theme.accent
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: root.collection.title || "Lade…"
                        color: Theme.text
                        font.pixelSize: root.narrow ? 18 : 22
                        font.weight: Font.Bold
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        Layout.fillWidth: true
                        text: root.collection.subtitle || ""
                        color: Theme.textMuted
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.topMargin: 8
                        spacing: 10

                        Rectangle {
                            implicitWidth: playLbl.implicitWidth + 28
                            height: 32
                            radius: Theme.radiusSm
                            color: pHov.hovered ? "#ff3b56" : Theme.accent
                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 6
                                VectorIcon {
                                    width: 12
                                    height: 12
                                    filled: true
                                    iconColor: Theme.text
                                    pathData: "M6 4l14 8-14 8z"
                                }
                                Text {
                                    id: playLbl
                                    text: "Abspielen"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                            }
                            HoverHandler { id: pHov }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.playCollection(root.collection, false)
                            }
                        }

                        Rectangle {
                            implicitWidth: shufLbl.implicitWidth + 24
                            height: 32
                            radius: Theme.radiusSm
                            color: sHov.hovered ? Theme.surfaceHover : Theme.surface
                            border.width: 1
                            border.color: Theme.border
                            Text {
                                id: shufLbl
                                anchors.centerIn: parent
                                text: "Zufällig"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                            HoverHandler { id: sHov }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.playCollection(root.collection, true)
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.bottomMargin: 8
                height: 1
                color: Theme.borderSubtle
            }
        }

        delegate: TrackRow {
            width: list.width
            trackData: modelData
            indexNumber: modelData.trackNumber > 0 ? modelData.trackNumber : (index + 1)
            showCover: root.collection.isPlaylist || false
            showAlbum: (root.collection.isPlaylist || false) && root.width > 580
            isCurrent: app.currentTrack.id === modelData.id
            isPlaying: app.isPlaying
            onPlayClicked: app.playTrackFromList(root.trackList, index)
            onQueueAddClicked: app.addToQueue(modelData)
        }
    }
}
