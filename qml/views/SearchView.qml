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

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            IconBadge {
                size: 38
                iconSize: 19
                iconPath: Icons.iconSearch
            }
            Text {
                Layout.fillWidth: true
                text: app.searchQuery === "" ? "Search" : ("Results for \"" + app.searchQuery + "\"")
                color: Theme.text
                font.pixelSize: 22
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
        }

        RowLayout {
            visible: app.searchQuery === "" && !app.searchLoading
            spacing: 7
            VectorIcon {
                width: 14
                height: 14
                iconColor: Theme.textDim
                pathData: Icons.iconInfo
            }
            Text {
                Layout.fillWidth: true
                text: "Search for songs, albums, artists, or playlists."
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
        }

        Row {
            visible: app.searchLoading && app.searchAlbums.length === 0
            spacing: 16
            Repeater {
                model: 3
                delegate: SkeletonTile { coverSize: 138 }
            }
        }

        RowLayout {
            visible: app.searchLoading
            spacing: 6
            VectorIcon {
                width: 13
                height: 13
                iconColor: Theme.textMuted
                pathData: Icons.iconRefresh
            }
            Text {
                text: "Searching…"
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }

        // Artists come first: a search for a band name should lead to the
        // artist page, not only to one of their albums.
        ColumnLayout {
            visible: app.searchArtists.length > 0
            Layout.fillWidth: true
            spacing: 12

            RowLayout {
                spacing: 7
                VectorIcon {
                    width: 15
                    height: 15
                    iconColor: Theme.accent
                    pathData: Icons.iconMic
                }
                Text {
                    text: "Artists"
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
            }

            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: 176
                contentWidth: artistRow.implicitWidth
                contentHeight: 176
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.horizontal: AppScrollBar { orientation: Qt.Horizontal }

                Row {
                    id: artistRow
                    spacing: 18

                    Repeater {
                        model: app.searchArtists

                        delegate: Item {
                            id: artistCard
                            width: 150
                            height: 176
                            activeFocusOnTab: true

                            ArtistAvatar {
                                id: artistAvatar
                                width: 120
                                height: 120
                                anchors.horizontalCenter: parent.horizontalCenter
                                // A round portrait, the same shape as on the
                                // artist page. Without artwork a person glyph
                                // shows instead of an album cover.
                                source: modelData.artworkUrl || ""
                            }

                            Text {
                                anchors.top: artistAvatar.bottom
                                anchors.topMargin: 8
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                text: modelData.name || ""
                                color: cardHover.hovered || artistCard.activeFocus
                                       ? Theme.accentText : Theme.text
                                font.pixelSize: 13
                                font.weight: cardHover.hovered || artistCard.activeFocus
                                             ? Font.DemiBold : Font.Medium
                                elide: Text.ElideRight
                            }

                            Text {
                                anchors.top: artistAvatar.bottom
                                anchors.topMargin: 25
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                visible: (modelData.genre || "") !== ""
                                text: modelData.genre || ""
                                color: Theme.textMuted
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }

                            HoverHandler { id: cardHover }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.artistOpened(modelData.name || "")
                            }
                            Keys.onPressed: (event) => {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                    root.artistOpened(modelData.name || "")
                                    event.accepted = true
                                }
                            }
                            FocusRing { target: artistCard; targetRadius: 10 }
                        }
                    }
                }
            }
        }

        CollectionShelf {
            title: "Albums"
            iconPath: Icons.iconDisc
            collections: app.searchAlbums
            onCollectionOpened: (c) => root.collectionOpened(c)
            onCollectionPlayNow: (c) => root.collectionPlayNow(c)
        }

        CollectionShelf {
            title: "Playlists"
            iconPath: Icons.iconPlaylist
            collections: app.searchPlaylists
            onCollectionOpened: (c) => root.collectionOpened(c)
            onCollectionPlayNow: (c) => root.collectionPlayNow(c)
        }

        // Tracks results
        ColumnLayout {
            visible: app.searchTracks.length > 0
            Layout.fillWidth: true
            spacing: 8

            RowLayout {
                spacing: 7
                VectorIcon {
                    width: 15
                    height: 15
                    iconColor: Theme.accent
                    pathData: Icons.iconSongs
                }
                Text {
                    text: "Songs"
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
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

            RowLayout {
                spacing: 7
                VectorIcon {
                    width: 14
                    height: 14
                    iconColor: Theme.warning
                    pathData: Icons.iconAlert
                }
                Text {
                    text: "Search failed."
                    color: Theme.textMuted
                    font.pixelSize: 13
                }
            }

            Rectangle {
                id: searchRetry
                implicitWidth: searchRetryRow.implicitWidth + 28
                height: 32
                radius: Theme.radiusSm
                color: searchRetryHover.hovered ? Theme.surfaceHover : Theme.surface
                border.width: 1
                border.color: Theme.border
                activeFocusOnTab: true

                RowLayout {
                    id: searchRetryRow
                    anchors.centerIn: parent
                    spacing: 6
                    VectorIcon {
                        width: 13
                        height: 13
                        iconColor: Theme.accentText
                        pathData: Icons.iconRefresh
                    }
                    Text {
                        id: searchRetryTxt
                        text: "Search again"
                        color: Theme.text
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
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

        RowLayout {
            visible: app.searchQuery !== "" && !app.searchLoading && !app.searchError
                     && app.searchTracks.length === 0 && app.searchAlbums.length === 0
                     && app.searchPlaylists.length === 0 && app.searchArtists.length === 0
            spacing: 7
            VectorIcon {
                width: 14
                height: 14
                iconColor: Theme.textDim
                pathData: Icons.iconInfo
            }
            Text {
                text: "No results found."
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }
    }
}
