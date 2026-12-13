import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Flickable {
    id: root
    signal collectionOpened(var collection)
    signal collectionPlayNow(var collection)
    signal artistOpened(string name)

    contentWidth: width
    contentHeight: col.implicitHeight + 48
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

    ColumnLayout {
        id: col
        x: 24
        y: 24
        width: root.width - 48
        spacing: 24

        Text {
            Layout.fillWidth: true
            text: app.searchQuery === "" ? "Search" : ("Results for \"" + app.searchQuery + "\"")
            color: Theme.text
            font.pixelSize: 22
            font.weight: Font.Bold
            elide: Text.ElideRight
        }

        Text {
            visible: app.searchQuery === "" && !app.searchLoading
            text: "Search for songs, albums, or playlists."
            color: Theme.textMuted
            font.pixelSize: 13
        }

        Row {
            visible: app.searchLoading && app.searchAlbums.length === 0
            spacing: 16
            Repeater {
                model: 3
                delegate: SkeletonTile { coverSize: 138 }
            }
        }

        Text {
            visible: app.searchLoading
            text: "Searching…"
            color: Theme.textMuted
            font.pixelSize: 13
        }

        CollectionShelf {
            title: "Albums"
            collections: app.searchAlbums
            onCollectionOpened: (c) => root.collectionOpened(c)
            onCollectionPlayNow: (c) => root.collectionPlayNow(c)
        }

        CollectionShelf {
            title: "Playlists"
            collections: app.searchPlaylists
            onCollectionOpened: (c) => root.collectionOpened(c)
            onCollectionPlayNow: (c) => root.collectionPlayNow(c)
        }

        // Tracks results
        ColumnLayout {
            visible: app.searchTracks.length > 0
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "Songs"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Column {
                id: trackCol
                Layout.fillWidth: true
                spacing: 2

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
                        onArtistClicked: (name) => root.artistOpened(name)
                    }
                }
            }
        }

        ColumnLayout {
            visible: app.searchError
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: "Search failed."
                color: Theme.textMuted
                font.pixelSize: 13
            }

            Rectangle {
                id: searchRetry
                implicitWidth: searchRetryTxt.implicitWidth + 28
                height: 32
                radius: Theme.radiusSm
                color: searchRetryHover.hovered ? Theme.surfaceHover : Theme.surface
                border.width: 1
                border.color: Theme.border
                activeFocusOnTab: true

                Text {
                    id: searchRetryTxt
                    anchors.centerIn: parent
                    text: "Search again"
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
                HoverHandler { id: searchRetryHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.search(app.searchQuery)
                }
                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                        app.search(app.searchQuery)
                        event.accepted = true
                    }
                }
                FocusRing { target: searchRetry; targetRadius: searchRetry.radius }
            }
        }

        Text {
            visible: app.searchQuery !== "" && !app.searchLoading && !app.searchError
                     && app.searchTracks.length === 0 && app.searchAlbums.length === 0
                     && app.searchPlaylists.length === 0
            text: "No results found."
            color: Theme.textMuted
            font.pixelSize: 13
        }
    }
}
