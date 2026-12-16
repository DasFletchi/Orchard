import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    signal albumOpened(var collection)

    readonly property var songs: app.likedTracks || []
    readonly property var albums: app.likedAlbums || []

    // One list keeps the page cheap: a header row, then its songs or albums.
    // Only the rows near the viewport are built, however many likes exist.
    readonly property var rows: {
        const out = []
        if (root.songs.length > 0) {
            out.push({ kind: "header", label: "Songs", count: root.songs.length, icon: Icons.iconSongs })
            for (let i = 0; i < root.songs.length; ++i)
                out.push({ kind: "song", data: root.songs[i], songIndex: i })
        }
        if (root.albums.length > 0) {
            out.push({ kind: "header", label: "Albums", count: root.albums.length, icon: Icons.iconDisc })
            for (let j = 0; j < root.albums.length; ++j) out.push({ kind: "album", data: root.albums[j] })
        }
        return out
    }

    component LikedRow: Rectangle {
        id: row
        property var entry: ({})
        property int index: 0
        readonly property bool isSong: entry.kind === "song"
        readonly property var entryData: entry.data || ({})

        width: list.width
        height: 54
        radius: Theme.radiusSm
        color: rowHover.hovered ? Theme.surfaceHover : "transparent"
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: (row.entryData.title || "") + (row.isSong ? ", play" : ", open album")

        function activate() {
            if (row.isSong) {
                app.playTrackFromList(root.songs, row.index)
            } else if (row.entryData && row.entryData.id) {
                root.albumOpened(row.entryData)
            }
        }

        RowLayout {
            // Above the row click area so the rating buttons take their clicks.
            z: 2
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 10

            CoverArt {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 38
                cornerRadius: 5
                animated: false
                source: row.entryData.artworkUrl || row.entryData.artworkSmallUrl || ""
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: row.entryData.title || ""
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: row.isSong
                          ? [row.entryData.artist, row.entryData.album].filter(Boolean).join(" – ")
                          : (row.entryData.subtitle || "")
                    color: Theme.textMuted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }

            RatingButtons {
                item: row.entryData
                kind: row.isSong ? "track" : "album"
                iconSize: 13
                visible: rowHover.hovered || row.activeFocus
            }

            Text {
                Layout.preferredWidth: 44
                horizontalAlignment: Text.AlignRight
                text: row.isSong ? app.formatTime(row.entryData.durationMs || 0)
                                 : (row.entryData.releaseYear || "")
                color: Theme.textMuted
                font.pixelSize: 11
                font.features: ({ "tnum": 1 })
            }

            Item {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                VectorIcon {
                    anchors.centerIn: parent
                    width: 14
                    height: 14
                    filled: row.isSong
                    iconColor: rowHover.hovered || row.activeFocus ? Theme.accent : Theme.textMuted
                    pathData: row.isSong ? Icons.iconPlay : Icons.iconChevronRight
                }
            }
        }

        HoverHandler { id: rowHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: row.activate()
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                row.activate()
                event.accepted = true
            }
        }

        FocusRing { target: row; targetRadius: row.radius }
    }

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        topMargin: 24
        bottomMargin: 32
        leftMargin: 24
        rightMargin: 24
        model: root.rows
        spacing: 0
        cacheBuffer: 600
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        header: ColumnLayout {
            width: list.width - 48
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                IconBadge {
                    size: 38
                    iconSize: 19
                    iconPath: Icons.iconHeart
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        Layout.fillWidth: true
                        text: "Liked"
                        color: Theme.text
                        font.pixelSize: 22
                        font.weight: Font.Bold
                    }
                    Text {
                        Layout.fillWidth: true
                        text: {
                            const s = root.songs.length
                            const a = root.albums.length
                            const parts = []
                            if (s > 0) parts.push(s + (s === 1 ? " song" : " songs"))
                            if (a > 0) parts.push(a + (a === 1 ? " album" : " albums"))
                            return parts.length > 0 ? parts.join(" · ") : "Songs and albums you liked"
                        }
                        color: Theme.textMuted
                        font.pixelSize: 13
                    }
                }

                Rectangle {
                    id: playAll
                    visible: root.songs.length > 0
                    implicitWidth: playAllLabel.implicitWidth + 28
                    height: 32
                    radius: Theme.radiusSm
                    color: playAllHover.hovered ? Theme.accentFillHover : Theme.accentFill
                    activeFocusOnTab: visible

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 6
                        VectorIcon {
                            width: 12
                            height: 12
                            filled: true
                            iconColor: Theme.text
                            pathData: Icons.iconPlay
                        }
                        Text {
                            id: playAllLabel
                            text: "Play"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                    }
                    HoverHandler { id: playAllHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.playTrackFromList(root.songs, 0)
                    }
                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            app.playTrackFromList(root.songs, 0)
                            event.accepted = true
                        }
                    }
                    FocusRing {
                        target: playAll
                        targetRadius: playAll.radius
                        ringColor: Theme.focusRingOnAccent
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                visible: root.rows.length === 0
                spacing: 8
                VectorIcon {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 2
                    width: 15
                    height: 15
                    iconColor: Theme.accent
                    pathData: Icons.iconHeart
                }
                Text {
                    Layout.fillWidth: true
                    text: "Nothing liked yet. Use the heart on a song or an album, and a thumbs-down on what you never want to hear again."
                    color: Theme.textMuted
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
            }
        }

        delegate: Item {
            width: list.width - 48
            height: modelData.kind === "header" ? 44 : 54

            Row {
                visible: modelData.kind === "header"
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                spacing: 6
                VectorIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 12
                    height: 12
                    iconColor: Theme.accent
                    pathData: modelData.icon || Icons.iconMusic
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: (modelData.label || "") + "  ·  " + (modelData.count || 0)
                    color: Theme.textDim
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.2
                }
            }

            LikedRow {
                visible: modelData.kind !== "header"
                anchors.fill: parent
                entry: modelData
                index: modelData.kind === "song" ? modelData.songIndex : -1
            }
        }
    }
}
