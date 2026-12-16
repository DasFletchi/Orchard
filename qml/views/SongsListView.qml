import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    signal artistOpened(string name)
    property var songs: app.librarySongs

    // This page used to be built and its 100 songs fetched on every launch.
    // Load it on first view instead; revisits are instant because the model
    // and page stay alive.
    Component.onCompleted: if (visible) app.ensureSongsLoaded()
    onVisibleChanged: if (visible) app.ensureSongsLoaded()

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        clip: true
        topMargin: 24
        bottomMargin: 32
        model: root.songs
        // Reuse row delegates and build a screen ahead while flicking, so a
        // fast scroll does not create a fresh RowLayout per title on the GUI
        // thread for every frame.
        reuseItems: true
        cacheBuffer: 800
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        header: RowLayout {
            width: list.width
            height: 52
            spacing: 12
            IconBadge {
                size: 36
                iconSize: 18
                iconPath: Icons.iconSongs
            }
            Text {
                Layout.fillWidth: true
                text: "Songs in your Library"
                color: Theme.text
                font.pixelSize: 22
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
            Text {
                text: root.songs.length + " songs"
                color: Theme.textMuted
                font.pixelSize: 13
                font.features: ({ "tnum": 1 })
            }
        }

        delegate: TrackRow {
            width: list.width
            trackData: modelData || ({})
            indexNumber: index + 1
            showCover: true
            showAlbum: root.width > 580
            isCurrent: !!app.currentTrack.id && !!modelData && app.currentTrack.id === modelData.id
            isPlaying: app.isPlaying
            onPlayClicked: app.playTrackFromList(root.songs, index)
            onQueueAddClicked: if (modelData) app.addToQueue(modelData)
            onArtistClicked: (name) => root.artistOpened(name)
        }
    }

    // Skeleton rows while the first library response is in flight.
    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        anchors.topMargin: 80
        spacing: 8
        visible: root.songs.length === 0 && (app.libraryLoading || app.songsLoading)
                 && !app.libraryError && !app.songsError

        RowLayout {
            width: parent.width
            spacing: 6
            VectorIcon {
                width: 13
                height: 13
                iconColor: Theme.textMuted
                pathData: Icons.iconRefresh
            }
            Text {
                text: "Loading songs…"
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }

        Repeater {
            model: 8
            delegate: RowLayout {
                width: parent.width
                height: 52
                spacing: 12
                SkeletonBlock { Layout.preferredWidth: 36; Layout.preferredHeight: 36; cornerRadius: 5 }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    SkeletonBlock { Layout.preferredWidth: Math.round(parent.width * 0.34); Layout.preferredHeight: 12; cornerRadius: 4 }
                    SkeletonBlock { Layout.preferredWidth: Math.round(parent.width * 0.22); Layout.preferredHeight: 10; cornerRadius: 4 }
                }
                SkeletonBlock { Layout.preferredWidth: 34; Layout.preferredHeight: 10; cornerRadius: 4 }
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(380, parent.width - 48)
        spacing: 12
        visible: root.songs.length === 0 && (app.libraryError || app.songsError)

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
            text: "Failed to load songs."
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
                onClicked: app.refreshAll()
            }
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                    app.refreshAll()
                    event.accepted = true
                }
            }
            FocusRing { target: retryBtn; targetRadius: retryBtn.radius }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(380, parent.width - 48)
        spacing: 12
        visible: root.songs.length === 0 && !app.libraryLoading && !app.songsLoading
                 && !app.libraryError && !app.songsError

        IconBadge {
            Layout.alignment: Qt.AlignHCenter
            size: 40
            iconSize: 20
            iconPath: app.signedIn ? Icons.iconSongs : Icons.iconLogin
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: app.signedIn
                  ? (app.songsLoaded ? "No songs in your library yet." : "No songs loaded.")
                  : "Sign in to Apple Music to view your songs."
            color: Theme.textMuted
            font.pixelSize: 13
        }
    }
}
