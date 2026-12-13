import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    signal artistOpened(string name)

    // Every band in the library, built from the songs and albums that are
    // already loaded. Songs come first so a band without a library album still
    // gets a portrait, and each name is counted once per track and album.
    readonly property var artists: {
        const byKey = ({})
        const list = []
        const songs = app.librarySongs || []

        function entryFor(name) {
            const key = name.toLocaleLowerCase()
            if (!byKey[key]) {
                byKey[key] = { name: name, artworkUrl: "", bgColor: "", songs: 0, albums: 0 }
                list.push(byKey[key])
            }
            return byKey[key]
        }

        for (let i = 0; i < songs.length; ++i) {
            const track = songs[i] || ({})
            const name = (track.artist || "").trim()
            if (name === "") continue
            const entry = entryFor(name)
            entry.songs += 1
            if (entry.artworkUrl === "") {
                entry.artworkUrl = track.artworkUrl || ""
                entry.bgColor = track.bgColor || ""
            }
        }

        const albums = app.libraryAlbums || []
        for (let j = 0; j < albums.length; ++j) {
            const album = albums[j] || ({})
            const name = (album.subtitle || "").trim()
            if (name === "") continue
            const entry = entryFor(name)
            entry.albums += 1
            if (entry.artworkUrl === "") {
                entry.artworkUrl = album.artworkSmallUrl || album.artworkUrl || ""
                entry.bgColor = album.bgColor || ""
            }
        }

        list.sort(function (a, b) { return a.name.localeCompare(b.name) })
        return list
    }

    readonly property int contentMargin: 24
    readonly property int contentWidth: Math.max(0, width - contentMargin * 2)
    readonly property int columns: Math.max(2, Math.floor(contentWidth / 168))
    readonly property int tileWidth: Math.max(96, Math.floor(
        (contentWidth - (columns - 1) * 16) / columns))
    readonly property int portraitSize: Math.min(tileWidth, 168)

    // One model entry per visual row, so the ListView only builds the tiles
    // near the viewport instead of one tile per artist in the library.
    readonly property var artistRows: {
        const source = artists || []
        const rows = []
        for (let i = 0; i < source.length; i += columns)
            rows.push(source.slice(i, i + columns))
        return rows
    }

    component ArtistTile: Item {
        id: tile
        property var artist: ({})
        width: root.tileWidth
        height: root.portraitSize + 46
        activeFocusOnTab: true

        CoverArt {
            id: portrait
            width: root.portraitSize
            height: root.portraitSize
            anchors.horizontalCenter: parent.horizontalCenter
            cornerRadius: 12
            source: tile.artist.artworkUrl || ""
            animated: false

            Rectangle {
                anchors.fill: parent
                radius: 12
                visible: tileHover.hovered || tile.activeFocus
                color: Theme.text
                opacity: tileHover.hovered ? 0.08 : 0.0
                Behavior on opacity { NumberAnimation { duration: 110 } }
            }
        }

        ColumnLayout {
            anchors.top: portrait.bottom
            anchors.topMargin: 10
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 1

            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: tile.artist.name || ""
                color: Theme.text
                font.pixelSize: 13
                font.weight: tileHover.hovered || tile.activeFocus ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: {
                    const songs = (tile.artist.songs || 0) + ((tile.artist.songs || 0) === 1 ? " song" : " songs")
                    const albums = tile.artist.albums || 0
                    return albums > 0
                           ? songs + " · " + albums + (albums === 1 ? " album" : " albums")
                           : songs
                }
                color: Theme.textMuted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        HoverHandler { id: tileHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.artistOpened(tile.artist.name)
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                root.artistOpened(tile.artist.name)
                event.accepted = true
            }
        }

        FocusRing { target: tile; targetRadius: Theme.radiusMd }
    }

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        topMargin: root.contentMargin
        bottomMargin: root.contentMargin
        leftMargin: root.contentMargin
        rightMargin: root.contentMargin
        model: root.artistRows
        spacing: 22
        cacheBuffer: 600
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        header: ColumnLayout {
            width: list.width - root.contentMargin * 2
            spacing: 22

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                Text {
                    Layout.fillWidth: true
                    text: "Artists"
                    color: Theme.text
                    font.pixelSize: 22
                    font.weight: Font.Bold
                }
                Text {
                    Layout.fillWidth: true
                    text: root.artists.length === 0
                          ? "Artists from the songs and albums in your library"
                          : root.artists.length + (root.artists.length === 1 ? " artist" : " artists")
                    color: Theme.textMuted
                    font.pixelSize: 13
                }
            }

            Text {
                Layout.fillWidth: true
                visible: app.libraryLoading && root.artists.length === 0
                text: "Loading…"
                color: Theme.textMuted
                font.pixelSize: 13
            }

            Text {
                Layout.fillWidth: true
                visible: !app.libraryLoading && root.artists.length === 0
                text: app.signedIn
                      ? "No artists yet. Songs in your library fill this page."
                      : "Sign in to see the artists in your library."
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
        }

        delegate: Item {
            width: list.width - root.contentMargin * 2
            height: root.portraitSize + 46

            Row {
                width: parent.width
                spacing: 16

                Repeater {
                    model: modelData
                    delegate: ArtistTile { artist: modelData || ({}) }
                }
            }
        }
    }
}
