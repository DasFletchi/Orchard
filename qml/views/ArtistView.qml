import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    signal albumOpened(var collection)
    signal artistOpened(string name)

    readonly property var profile: app.artistProfile || ({})
    readonly property var songs: profile.songs || []
    readonly property var albums: profile.albums || []
    readonly property bool loading: profile.loading === true
    readonly property bool failed: profile.error === true
    readonly property bool narrow: width < 720
    readonly property string tint: profile.bgColor || ""

    readonly property int contentMargin: 24
    readonly property int contentWidth: Math.max(0, width - contentMargin * 2)
    readonly property int albumColumns: Math.max(2, Math.floor(contentWidth / 168))
    readonly property int albumWidth: Math.max(96, Math.floor(
        (contentWidth - (albumColumns - 1) * 16) / albumColumns))
    readonly property var topSongs: songs.slice(0, 10)

    function metaLine() {
        return [root.profile.genre, root.profile.origin].filter(Boolean).join(" · ")
    }

    function statsLine() {
        const parts = []
        if (root.songs.length > 0) parts.push(root.songs.length + (root.songs.length === 1 ? " song" : " songs"))
        if (root.albums.length > 0) parts.push(root.albums.length + (root.albums.length === 1 ? " album" : " albums"))
        return parts.join(" · ")
    }

    // Cover-tinted hero light. It fades into the page, so the portrait and the
    // name stay the only loud elements.
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Math.min(460, parent.height * 0.72)
        opacity: root.tint !== "" ? 0.30 : 0.0
        Behavior on opacity { NumberAnimation { duration: 400 } }
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: root.tint !== "" ? root.tint : Theme.surface
            }
            GradientStop { position: 0.62; color: Theme.bg }
        }
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        contentWidth: width
        contentHeight: col.implicitHeight + root.contentMargin * 2
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        ColumnLayout {
            id: col
            x: root.contentMargin
            y: root.contentMargin
            width: root.contentWidth
            spacing: 30

            // HERO -----------------------------------------------------------------
            GridLayout {
                Layout.fillWidth: true
                columns: root.narrow ? 1 : 2
                columnSpacing: 28
                rowSpacing: 18

                CoverArt {
                    id: portrait
                    readonly property int size: root.narrow
                        ? Math.min(140, Math.round(root.width * 0.36))
                        : Math.max(160, Math.min(248, Math.round(root.height * 0.30)))
                    Layout.preferredWidth: size
                    Layout.preferredHeight: size
                    Layout.alignment: Qt.AlignHCenter | Qt.AlignTop
                    cornerRadius: 14
                    source: root.profile.artworkUrl || ""
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: root.narrow ? Qt.AlignHCenter : Qt.AlignVCenter
                    spacing: 6

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: root.narrow ? Text.AlignHCenter : Text.AlignLeft
                        text: "ARTIST"
                        color: Theme.textDim
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.6
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: root.narrow ? Text.AlignHCenter : Text.AlignLeft
                        text: root.profile.name || "Artist"
                        color: Theme.text
                        font.pixelSize: root.narrow ? 26 : Math.max(28, Math.min(40, root.width * 0.038))
                        font.weight: Font.Bold
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: root.narrow ? Text.AlignHCenter : Text.AlignLeft
                        visible: root.metaLine() !== ""
                        text: root.metaLine()
                        color: Theme.textMuted
                        font.pixelSize: 15
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.topMargin: root.profile.bio ? 6 : 0
                        Layout.maximumWidth: 620
                        Layout.alignment: root.narrow ? Qt.AlignHCenter : Qt.AlignLeft
                        horizontalAlignment: root.narrow ? Text.AlignHCenter : Text.AlignLeft
                        visible: (root.profile.bio || "") !== ""
                        text: root.profile.bio || ""
                        color: Theme.textMuted
                        font.pixelSize: 13
                        lineHeight: 1.35
                        wrapMode: Text.WordWrap
                        maximumLineCount: root.narrow ? 4 : 5
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: root.narrow ? Text.AlignHCenter : Text.AlignLeft
                        visible: root.statsLine() !== ""
                        text: root.statsLine()
                        color: Theme.textDim
                        font.pixelSize: 13
                    }

                    RowLayout {
                        Layout.topMargin: 10
                        Layout.alignment: root.narrow ? Qt.AlignHCenter : Qt.AlignLeft
                        spacing: 12

                        Rectangle {
                            id: playBtn
                            enabled: root.songs.length > 0
                            implicitWidth: playLabel.implicitWidth + 30
                            height: 34
                            radius: Theme.radiusSm
                            opacity: enabled ? 1.0 : 0.45
                            color: playHover.hovered && enabled ? Theme.accentFillHover : Theme.accentFill
                            activeFocusOnTab: enabled
                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 7
                                VectorIcon {
                                    width: 12
                                    height: 12
                                    filled: true
                                    iconColor: Theme.text
                                    pathData: "M6 4l14 8-14 8z"
                                }
                                Text {
                                    id: playLabel
                                    text: "Play"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                            }
                            HoverHandler { id: playHover }
                            MouseArea {
                                anchors.fill: parent
                                enabled: playBtn.enabled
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
                                target: playBtn
                                targetRadius: playBtn.radius
                                ringColor: Theme.focusRingOnAccent
                            }
                        }

                        Rectangle {
                            id: shuffleBtn
                            enabled: root.songs.length > 1
                            implicitWidth: shuffleLabel.implicitWidth + 26
                            height: 34
                            radius: Theme.radiusSm
                            opacity: enabled ? 1.0 : 0.45
                            color: shuffleHover.hovered && enabled ? Theme.surfaceHover : Theme.surface
                            border.width: 1
                            border.color: Theme.border
                            activeFocusOnTab: enabled
                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 7
                                VectorIcon {
                                    width: 12
                                    height: 12
                                    iconColor: Theme.text
                                    pathData: "M16 3h5v5 M4 20L21 3 M21 16v5h-5 M15 15l6 6 M4 4l5 5"
                                }
                                Text {
                                    id: shuffleLabel
                                    text: "Shuffle"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                            }
                            HoverHandler { id: shuffleHover }
                            MouseArea {
                                anchors.fill: parent
                                enabled: shuffleBtn.enabled
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.playCollection({ tracks: root.songs }, true)
                            }
                            Keys.onPressed: (event) => {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                    app.playCollection({ tracks: root.songs }, true)
                                    event.accepted = true
                                }
                            }
                            FocusRing { target: shuffleBtn; targetRadius: shuffleBtn.radius }
                        }
                    }
                }
            }

            // TOP SONGS -----------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                visible: root.topSongs.length > 0

                Text {
                    text: "Top songs"
                    color: Theme.text
                    font.pixelSize: 17
                    font.weight: Font.Bold
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Repeater {
                        model: root.topSongs
                        delegate: TrackRow {
                            Layout.fillWidth: true
                            trackData: modelData || ({})
                            indexNumber: index + 1
                            showCover: true
                            showAlbum: root.width > 620
                            isCurrent: !!app.currentTrack.id && !!modelData
                                       && app.currentTrack.id === modelData.id
                            isPlaying: app.isPlaying
                            onPlayClicked: app.playTrackFromList(root.songs, index)
                            onQueueAddClicked: if (modelData) app.addToQueue(modelData)
                            onArtistClicked: (name) => root.artistOpened(name)
                        }
                    }
                }
            }

            // DISCOGRAPHY ---------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 12
                visible: root.albums.length > 0

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: "Albums"
                        color: Theme.text
                        font.pixelSize: 17
                        font.weight: Font.Bold
                    }
                    Text {
                        text: root.albums.length
                        color: Theme.textDim
                        font.pixelSize: 13
                    }
                }

                Grid {
                    Layout.fillWidth: true
                    columns: root.albumColumns
                    columnSpacing: 16
                    rowSpacing: 24

                    Repeater {
                        model: root.albums
                        delegate: AlbumCard {
                            collection: modelData || ({})
                            coverSize: root.albumWidth
                            onOpened: root.albumOpened(modelData)
                            onPlayNow: root.albumOpened(modelData)
                        }
                    }
                }
            }

            // STATES --------------------------------------------------------------
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                spacing: 10
                visible: root.topSongs.length === 0 && root.albums.length === 0

                Text {
                    Layout.fillWidth: true
                    text: root.loading ? "Loading artist…"
                                       : (root.failed ? "Could not load this artist."
                                                      : "Nothing by this artist in your library or the catalog yet.")
                    color: Theme.textMuted
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    id: retryBtn
                    visible: root.failed
                    implicitWidth: retryLabel.implicitWidth + 28
                    height: 32
                    radius: Theme.radiusSm
                    color: retryHover.hovered ? Theme.surfaceHover : Theme.surface
                    border.width: 1
                    border.color: Theme.border
                    activeFocusOnTab: visible

                    Text {
                        id: retryLabel
                        anchors.centerIn: parent
                        text: "Retry"
                        color: Theme.text
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
                    HoverHandler { id: retryHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.openArtist(root.profile.name || "")
                    }
                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            app.openArtist(root.profile.name || "")
                            event.accepted = true
                        }
                    }
                    FocusRing { target: retryBtn; targetRadius: retryBtn.radius }
                }
            }
        }
    }
}
