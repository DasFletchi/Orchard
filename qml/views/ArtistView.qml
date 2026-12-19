import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    signal albumOpened(var collection)

    readonly property var profile: app.artistProfile || ({})
    readonly property var songs: profile.songs || []
    readonly property var albums: profile.albums || []
    // The catalog's chart arrives separately from the playable list. Until it
    // does, the library seed keeps the column filled instead of blank.
    readonly property var chartSongs: profile.topSongs || []
    readonly property bool loading: profile.loading === true
    readonly property bool failed: profile.error === true
    readonly property bool wide: width >= 880
    readonly property string tint: profile.bgColor || ""
    readonly property var topSongs: chartSongs.length > 0 ? chartSongs.slice(0, 10)
                                                         : songs.slice(0, 10)

    readonly property int sideMargin: width < 480 ? 16 : 24
    readonly property int contentWidth: Math.max(0, Math.min(980, width - sideMargin * 2))
    readonly property int contentX: Math.round((width - contentWidth) / 2)
    readonly property int avatarSize: wide ? 176 : (width < 420 ? 120 : 148)
    readonly property int columnGap: 36

    function metaLine() {
        return [root.profile.genre, root.profile.origin].filter(Boolean).join(" · ")
    }

    function statsLine() {
        const parts = []
        if (root.songs.length > 0) parts.push(root.songs.length + (root.songs.length === 1 ? " song" : " songs"))
        if (root.albums.length > 0) parts.push(root.albums.length + (root.albums.length === 1 ? " album" : " albums"))
        return parts.join(" · ")
    }

    // One row of the popular chart. The big rank and the missing album column
    // separate it from the plain playlist rows used on album pages.
    component ChartRow: Rectangle {
        id: row
        property var trackData: ({})
        property int rank: 1
        property bool current: false
        signal played()

        width: parent ? parent.width : 420
        height: 54
        radius: Theme.radiusSm
        color: rowHover.hovered || row.activeFocus ? Theme.surfaceHover : "transparent"
        activeFocusOnTab: true
        Behavior on color { ColorAnimation { duration: 90 } }

        RowLayout {
            // Above the row-wide click area, so the rating buttons inside it
            // keep their own clicks. Same layering as TrackRow.
            z: 2
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 10
            spacing: 12

            Text {
                Layout.preferredWidth: 26
                horizontalAlignment: Text.AlignHCenter
                text: row.rank
                color: row.current ? Theme.accentText : Theme.textDim
                font.pixelSize: 16
                font.weight: Font.DemiBold
                font.features: ({ "tnum": 1 })
            }

            CoverArt {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 38
                cornerRadius: 6
                animated: false
                source: row.trackData.artworkUrl || ""
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 80
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: row.trackData.title || ""
                    color: row.current ? Theme.accentText : Theme.text
                    font.pixelSize: 13
                    font.weight: row.current ? Font.DemiBold : Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: row.trackData.album || ""
                    color: Theme.textMuted
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
            }

            RatingButtons {
                visible: (rowHover.hovered || row.activeFocus) && row.width > 520
                item: row.trackData
                kind: "track"
                iconSize: 13
            }

            Text {
                Layout.preferredWidth: 42
                horizontalAlignment: Text.AlignRight
                text: app.formatTime(row.trackData.durationMs || 0)
                color: Theme.textMuted
                font.pixelSize: 13
                font.features: ({ "tnum": 1 })
            }
        }

        HoverHandler { id: rowHover }

        HoverWarm {
            hovered: rowHover.hovered
            ready: !!(row.trackData && row.trackData.id)
            onWarmed: app.prefetchTrack(row.trackData)
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: row.played()
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                row.played()
                event.accepted = true
            }
        }

        FocusRing { target: row; targetRadius: row.radius }
    }

    // Discography entry: a wide row with the cover on the left. Album pages
    // use a cover grid, so the two surfaces do not look the same.
    component AlbumRow: Rectangle {
        id: albumRow
        property var album: ({})

        width: parent ? parent.width : 320
        height: 64
        radius: Theme.radiusSm
        color: albumHover.hovered || albumRow.activeFocus ? Theme.surfaceHover : "transparent"
        activeFocusOnTab: true
        Behavior on color { ColorAnimation { duration: 90 } }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 8
            spacing: 12

            CoverArt {
                Layout.preferredWidth: 48
                Layout.preferredHeight: 48
                cornerRadius: 6
                animated: false
                source: albumRow.album.artworkSmallUrl || albumRow.album.artworkUrl || ""
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 80
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: albumRow.album.title || ""
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: [albumRow.album.releaseYear, albumRow.album.genre].filter(Boolean).join(" · ")
                    visible: text !== ""
                    color: Theme.textMuted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }

            VectorIcon {
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                iconColor: albumHover.hovered ? Theme.text : Theme.textDim
                pathData: Icons.iconChevronRight
            }
        }

        HoverHandler { id: albumHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.albumOpened(albumRow.album)
        }
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                root.albumOpened(albumRow.album)
                event.accepted = true
            }
        }
        FocusRing { target: albumRow; targetRadius: albumRow.radius }
    }

    // Cover-tinted light behind the portrait. It fades into the page, so the
    // round portrait and the name stay the only loud elements.
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Math.min(520, parent.height * 0.74)
        opacity: root.tint !== "" ? 0.22 : 0.0
        Behavior on opacity { NumberAnimation { duration: 400 } }
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: root.tint !== "" ? root.tint : Theme.bg
            }
            GradientStop { position: 1.0; color: Theme.bg }
        }
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        contentWidth: width
        contentHeight: page.height + 56
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        Column {
            id: page
            x: root.contentX
            y: 28
            width: root.contentWidth
            spacing: 30

            // HERO -------------------------------------------------------------
            Column {
                id: hero
                width: parent.width
                spacing: 7

                Item {
                    width: parent.width
                    height: root.avatarSize + 24

                    Rectangle {
                        anchors.centerIn: parent
                        width: root.avatarSize + 26
                        height: width
                        radius: width / 2
                        color: root.tint !== "" ? root.tint : Theme.surface
                        opacity: 0.24
                    }

                    ArtistAvatar {
                        anchors.centerIn: parent
                        width: root.avatarSize
                        height: root.avatarSize
                        // A round portrait is the strongest difference from
                        // the square album header.
                        source: root.profile.artworkUrl || ""
                    }
                }

                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6
                    VectorIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 12
                        height: 12
                        iconColor: Theme.accent
                        pathData: Icons.iconMic
                    }
                    Text {
                        text: "ARTIST"
                        color: Theme.textDim
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 2.2
                    }
                }

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: root.profile.name || "Artist"
                    color: Theme.text
                    font.pixelSize: root.wide ? 42 : (root.width < 420 ? 28 : 34)
                    font.weight: Font.Bold
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    visible: root.metaLine() !== ""
                    text: root.metaLine()
                    color: Theme.textMuted
                    font.pixelSize: 14
                    elide: Text.ElideRight
                }

                Item {
                    width: parent.width
                    height: bioText.implicitHeight + (bioText.visible ? 6 : 0)
                    visible: (root.profile.bio || "") !== ""

                    Text {
                        id: bioText
                        width: Math.min(parent.width, 640)
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.profile.bio || ""
                        color: Theme.textMuted
                        font.pixelSize: 13
                        lineHeight: 1.4
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        maximumLineCount: root.wide ? 5 : 4
                        elide: Text.ElideRight
                    }
                }

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    visible: root.statsLine() !== ""
                    text: root.statsLine()
                    color: Theme.textDim
                    font.pixelSize: 13
                }

                Row {
                    id: actions
                    x: Math.round((parent.width - width) / 2)
                    spacing: 12

                    Rectangle {
                        id: playBtn
                        enabled: root.songs.length > 0
                        implicitWidth: playLabel.implicitWidth + 38
                        height: 36
                        radius: 18
                        opacity: enabled ? 1.0 : 0.45
                        color: playHover.hovered && enabled ? Theme.accentFillHover : Theme.accentFill
                        activeFocusOnTab: enabled

                        Row {
                            anchors.centerIn: parent
                            spacing: 7
                            VectorIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 12
                                height: 12
                                filled: true
                                iconColor: Theme.text
                                pathData: Icons.iconPlay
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
                        implicitWidth: shuffleLabel.implicitWidth + 34
                        height: 36
                        radius: 18
                        opacity: enabled ? 1.0 : 0.45
                        color: shuffleHover.hovered && enabled ? Theme.surfaceHover : Theme.surface
                        border.width: 1
                        border.color: Theme.border
                        activeFocusOnTab: enabled

                        Row {
                            anchors.centerIn: parent
                            spacing: 7
                            VectorIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 12
                                height: 12
                                iconColor: Theme.text
                                pathData: Icons.iconShuffle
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

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.borderSubtle
            }

            // POPULAR CHART + DISCOGRAPHY --------------------------------------
            GridLayout {
                width: page.width
                columns: root.wide ? 2 : 1
                columnSpacing: root.columnGap
                rowSpacing: 30

                ColumnLayout {
                    id: popularCol
                    visible: root.topSongs.length > 0
                    Layout.fillWidth: true
                    Layout.preferredWidth: root.wide
                                            ? Math.round((page.width - root.columnGap) * 0.57)
                                            : page.width
                    Layout.alignment: Qt.AlignTop
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.bottomMargin: 4
                        spacing: 7
                        VectorIcon {
                            width: 16
                            height: 16
                            iconColor: Theme.accent
                            pathData: root.chartSongs.length > 0 ? Icons.iconTrending : Icons.iconSongs
                        }
                        Text {
                            Layout.fillWidth: true
                            // Without the catalog chart the column shows the
                            // playable list, so it must not claim to be the
                            // popularity ranking.
                            text: root.chartSongs.length > 0 ? "Popular" : "Songs"
                            color: Theme.text
                            font.pixelSize: 17
                            font.weight: Font.Bold
                        }
                        Text {
                            text: root.topSongs.length
                            color: Theme.textDim
                            font.pixelSize: 13
                        }
                    }

                    Repeater {
                        model: root.topSongs
                        delegate: ChartRow {
                            Layout.fillWidth: true
                            rank: index + 1
                            trackData: modelData || ({})
                            current: !!app.currentTrack.id && !!modelData
                                     && app.currentTrack.id === modelData.id
                            onPlayed: app.playTrackFromList(root.topSongs, index)
                        }
                    }
                }

                ColumnLayout {
                    id: albumsCol
                    visible: root.albums.length > 0
                    Layout.fillWidth: true
                    Layout.preferredWidth: root.wide
                                            ? Math.round((page.width - root.columnGap) * 0.43)
                                            : page.width
                    Layout.alignment: Qt.AlignTop
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.bottomMargin: 4
                        spacing: 7
                        VectorIcon {
                            width: 16
                            height: 16
                            iconColor: Theme.accent
                            pathData: Icons.iconDisc
                        }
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

                    Repeater {
                        model: root.albums
                        delegate: AlbumRow {
                            Layout.fillWidth: true
                            album: modelData || ({})
                        }
                    }
                }
            }

            // STATES -----------------------------------------------------------
            ColumnLayout {
                width: page.width
                visible: root.songs.length === 0 && root.albums.length === 0
                spacing: 12

                IconBadge {
                    Layout.alignment: Qt.AlignHCenter
                    size: 40
                    iconSize: 20
                    iconPath: root.failed ? Icons.iconAlert : (root.loading ? Icons.iconRefresh : Icons.iconMic)
                    iconColor: root.failed ? Theme.warning : Theme.accentText
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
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
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: retryRow.implicitWidth + 30
                    height: 32
                    radius: 16
                    color: retryHover.hovered ? Theme.surfaceHover : Theme.surface
                    border.width: 1
                    border.color: Theme.border
                    activeFocusOnTab: visible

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
                            id: retryLabel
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
