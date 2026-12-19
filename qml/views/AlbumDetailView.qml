import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    signal artistOpened(string name)
    property var collection: app.activeCollection
    readonly property var trackList: collection.tracks || []
    readonly property bool narrow: width < 540
    readonly property bool loading: collection.loading === true && collection.error !== true

    // Ambient tint from the album's dominant cover color, behind the header.
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Math.min(320, parent.height * 0.55)
        opacity: (collection.bgColor || "") !== "" ? 0.16 : 0.0
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: (collection.bgColor || "") !== "" ? collection.bgColor : Theme.bg
            }
            GradientStop { position: 1.0; color: Theme.bg }
        }
    }

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        clip: true
        topMargin: 24
        bottomMargin: 32
        visible: !root.loading
        model: root.trackList
        // Long albums playlists scroll smoothly only when delegates are
        // recycled instead of rebuilt for every title entering the viewport.
        reuseItems: true
        cacheBuffer: 800
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        header: ColumnLayout {
            width: list.width
            spacing: 16

            GridLayout {
                Layout.fillWidth: true
                columns: root.narrow ? 1 : 2
                columnSpacing: 24
                rowSpacing: 16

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
                        Layout.fillWidth: true
                        text: root.collection.error === true
                              ? "Album unavailable"
                              : (root.collection.title || "")
                        color: root.collection.error === true ? Theme.danger : Theme.text
                        font.pixelSize: root.narrow ? 18 : 22
                        font.weight: Font.Bold
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: (root.collection.subtitle || "") !== ""
                        text: root.collection.subtitle || ""
                        color: artistHover.hovered && !root.collection.isPlaylist
                               ? Theme.text : Theme.textMuted
                        font.pixelSize: 15
                        font.underline: artistHover.hovered && !root.collection.isPlaylist
                        elide: Text.ElideRight

                        HoverHandler {
                            id: artistHover
                            enabled: !root.collection.isPlaylist
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: !root.collection.isPlaylist
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.artistOpened(root.collection.subtitle || "")
                        }
                    }

                    // Type, genre and year belong under the title, not as an eyebrow.
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        VectorIcon {
                            width: 13
                            height: 13
                            iconColor: Theme.accentText
                            pathData: root.collection.isPlaylist ? Icons.iconPlaylist : Icons.iconDisc
                        }
                        Text {
                            Layout.fillWidth: true
                            text: [root.collection.isPlaylist ? "Playlist" : "Album",
                                   root.collection.genre, root.collection.releaseYear]
                                  .filter(Boolean).join(" · ")
                            color: Theme.textMuted
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                    }

                    RowLayout {
                        Layout.topMargin: 12
                        spacing: 12

                        Rectangle {
                            id: playBtn
                            implicitWidth: playLbl.implicitWidth + 28
                            height: 32
                            radius: Theme.radiusSm
                            color: pHov.hovered ? Theme.accentFillHover : Theme.accentFill
                            activeFocusOnTab: true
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
                                    id: playLbl
                                    text: "Play"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                            }
                            HoverHandler {
                                id: pHov
                                // Warm the first title while the pointer is
                                // still on the button, not after the click has
                                // already started a cold licence round trip.
                                onHoveredChanged: {
                                    if (pHov.hovered && root.trackList.length > 0)
                                        app.prefetchTrack(root.trackList[0])
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.playCollection(root.collection, false)
                            }
                            Keys.onPressed: (event) => {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                    app.playCollection(root.collection, false)
                                    event.accepted = true
                                }
                            }
                            FocusRing {
                                target: playBtn
                                targetRadius: playBtn.radius
                                ringColor: Theme.focusRingOnAccent
                            }
                        }

                        RatingButtons {
                            // Playlists have no song/album rating in this app.
                            visible: !root.collection.isPlaylist && (root.collection.id || "") !== ""
                            item: root.collection
                            kind: "album"
                            iconSize: 16
                            Layout.leftMargin: 4
                            Layout.alignment: Qt.AlignVCenter
                        }

                        Rectangle {
                            id: shuffleBtn
                            implicitWidth: shufRow.implicitWidth + 28
                            height: 32
                            radius: Theme.radiusSm
                            color: sHov.hovered ? Theme.surfaceHover : Theme.surface
                            border.width: 1
                            border.color: Theme.border
                            activeFocusOnTab: true
                            RowLayout {
                                id: shufRow
                                anchors.centerIn: parent
                                spacing: 6
                                VectorIcon {
                                    width: 13
                                    height: 13
                                    iconColor: Theme.accentText
                                    pathData: Icons.iconShuffle
                                }
                                Text {
                                    id: shufLbl
                                    text: "Shuffle"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                            }
                            HoverHandler { id: sHov }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.playCollection(root.collection, true)
                            }
                            Keys.onPressed: (event) => {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                    app.playCollection(root.collection, true)
                                    event.accepted = true
                                }
                            }
                            FocusRing { target: shuffleBtn; targetRadius: shuffleBtn.radius }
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
            trackData: modelData || ({})
            indexNumber: (modelData && modelData.trackNumber > 0) ? modelData.trackNumber : (index + 1)
            showCover: root.collection.isPlaylist || false
            showAlbum: (root.collection.isPlaylist || false) && root.width > 580
            isCurrent: !!app.currentTrack.id && !!modelData && app.currentTrack.id === modelData.id
            isPlaying: app.isPlaying
            onPlayClicked: app.playTrackFromList(root.trackList, index)
            onQueueAddClicked: if (modelData) app.addToQueue(modelData)
            onArtistClicked: (name) => root.artistOpened(name)
        }
    }

    // Skeleton header while the album request is in flight.
    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        anchors.topMargin: 24
        spacing: 16
        visible: root.loading

        RowLayout {
            spacing: 6
            VectorIcon {
                width: 13
                height: 13
                iconColor: Theme.textMuted
                pathData: Icons.iconRefresh
            }
            Text {
                text: "Loading album…"
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }

        RowLayout {
            spacing: 24
            SkeletonBlock {
                Layout.preferredWidth: root.narrow ? 128 : 168
                Layout.preferredHeight: root.narrow ? 128 : 168
                cornerRadius: Theme.radiusLg
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                SkeletonBlock { Layout.fillWidth: true; Layout.maximumWidth: 320; Layout.preferredHeight: 24; cornerRadius: 4 }
                SkeletonBlock { Layout.preferredWidth: 180; Layout.preferredHeight: 14; cornerRadius: 4 }
                SkeletonBlock { Layout.preferredWidth: 120; Layout.preferredHeight: 11; cornerRadius: 4 }
                SkeletonBlock { Layout.topMargin: 8; Layout.preferredWidth: 132; Layout.preferredHeight: 32; cornerRadius: Theme.radiusSm }
            }
        }

        Repeater {
            model: 7
            delegate: RowLayout {
                Layout.fillWidth: true
                height: 44
                spacing: 12
                SkeletonBlock { Layout.preferredWidth: 20; Layout.preferredHeight: 10; cornerRadius: 4 }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    SkeletonBlock { Layout.preferredWidth: Math.round(parent.width * 0.32); Layout.preferredHeight: 12; cornerRadius: 4 }
                    SkeletonBlock { Layout.preferredWidth: Math.round(parent.width * 0.2); Layout.preferredHeight: 10; cornerRadius: 4 }
                }
                SkeletonBlock { Layout.preferredWidth: 34; Layout.preferredHeight: 10; cornerRadius: 4 }
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(340, parent.width - 40)
        spacing: 10
        visible: root.collection.error === true

        IconBadge {
            Layout.alignment: Qt.AlignHCenter
            size: 40
            iconSize: 20
            iconPath: Icons.iconAlert
            iconColor: Theme.warning
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: "Failed to load album."
            color: Theme.textMuted
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        Rectangle {
            id: retryBtn
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: retryRow.implicitWidth + 28
            height: 32
            radius: Theme.radiusSm
            color: retryHover.hovered ? Theme.surfaceHover : Theme.surface
            border.width: 1
            border.color: Theme.border
            activeFocusOnTab: true

            RowLayout {
                id: retryRow
                anchors.centerIn: parent
                spacing: 6
                VectorIcon {
                    width: 13
                    height: 13
                    iconColor: Theme.accentText
                    pathData: Icons.iconRefresh
                }
                Text {
                    id: retryTxt
                    text: "Retry"
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
            }
            HoverHandler { id: retryHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: app.openCollection(root.collection.id,
                                              !!root.collection.isPlaylist,
                                              !!root.collection.isLibrary)
            }
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                    app.openCollection(root.collection.id,
                                       !!root.collection.isPlaylist,
                                       !!root.collection.isLibrary)
                    event.accepted = true
                }
            }
            FocusRing { target: retryBtn; targetRadius: retryBtn.radius }
        }
    }
}
