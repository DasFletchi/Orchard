import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"

Flickable {
    id: root
    signal collectionOpened(var collection)
    signal collectionPlayNow(var collection)

    contentWidth: width
    contentHeight: col.implicitHeight + 36
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    ColumnLayout {
        id: col
        x: 18
        y: 16
        width: root.width - 36
        spacing: 20

        Text {
            Layout.fillWidth: true
            text: app.searchQuery === "" ? "Suche" : ("Ergebnisse für „" + app.searchQuery + "“")
            color: Theme.text
            font.pixelSize: 20
            font.weight: Font.Bold
            elide: Text.ElideRight
        }

        // Albums horizontal shelf
        ColumnLayout {
            visible: app.searchAlbums.length > 0
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: "Alben"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: 190
                contentWidth: albRow.implicitWidth
                contentHeight: 190
                clip: true

                Row {
                    id: albRow
                    spacing: 14
                    Repeater {
                        model: app.searchAlbums
                        delegate: AlbumCard {
                            collection: modelData
                            coverSize: 138
                            onOpened: root.collectionOpened(modelData)
                            onPlayNow: root.collectionPlayNow(modelData)
                        }
                    }
                }
            }
        }

        // Tracks results
        ColumnLayout {
            visible: app.searchTracks.length > 0
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "Titel"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Rectangle {
                Layout.fillWidth: true
                height: trackCol.implicitHeight + 8
                radius: Theme.radiusMd
                color: Theme.surface
                border.width: 1
                border.color: Theme.borderSubtle

                Column {
                    id: trackCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 4

                    Repeater {
                        model: app.searchTracks
                        delegate: TrackRow {
                            trackData: modelData
                            indexNumber: index + 1
                            showCover: true
                            showAlbum: root.width > 580
                            isCurrent: app.currentTrack.id === modelData.id
                            isPlaying: app.isPlaying
                            onPlayClicked: app.playTrackFromList(app.searchTracks, index)
                            onQueueAddClicked: app.addToQueue(modelData)
                        }
                    }
                }
            }
        }

        Text {
            visible: app.searchQuery !== "" && app.searchTracks.length === 0 && app.searchAlbums.length === 0
            text: "Keine Treffer gefunden."
            color: Theme.textMuted
            font.pixelSize: 13
        }
    }
}
