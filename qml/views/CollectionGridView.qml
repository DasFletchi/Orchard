import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Flickable {
    id: root
    property string heading: ""
    property string subheading: ""
    property string emptyText: ""
    property var collections: []
    property var tracks: []
    property var stations: []
    property bool showAuthBanner: false
    property bool loading: false
    property bool loadError: false

    signal collectionOpened(var collection)
    signal stationPlayed(var station)
    signal retryRequested()
    signal collectionPlayNow(var collection)
    signal trackPlayed(var list, int idx)
    signal loginRequested()

    contentWidth: width
    contentHeight: col.implicitHeight + 48
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

    readonly property int cols: Math.max(2, Math.floor((width - 48) / 168))
    readonly property int tileW: Math.floor((width - 48 - (cols - 1) * 16) / cols)

    ColumnLayout {
        id: col
        x: 24
        y: 24
        width: root.width - 48
        spacing: 24

        // Clean Apple Music Login Callout when not signed in
        Rectangle {
            visible: root.showAuthBanner && !app.signedIn
            Layout.fillWidth: true
            height: bannerCol.implicitHeight + 24
            radius: Theme.radiusMd
            color: Theme.surface
            border.width: 1
            border.color: Theme.border

            RowLayout {
                id: bannerCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        text: "Mit Apple Music verbinden"
                        color: Theme.text
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Für deine Mediathek, Playlists, volle Tracks und Songtexte im Takt."
                        color: Theme.textMuted
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                }

                Rectangle {
                    id: loginBtn
                    implicitWidth: loginTxt.implicitWidth + 24
                    height: 32
                    radius: Theme.radiusSm
                    color: loginHov.hovered ? Theme.accentFillHover : Theme.accentFill
                    activeFocusOnTab: true
                    Text {
                        id: loginTxt
                        anchors.centerIn: parent
                        text: "Anmelden"
                        color: Theme.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    HoverHandler { id: loginHov }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.loginRequested()
                    }
                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            root.loginRequested()
                            event.accepted = true
                        }
                    }
                    FocusRing {
                        target: loginBtn
                        targetRadius: loginBtn.radius
                        ringColor: Theme.focusRingOnAccent
                    }
                }
            }
        }

        // Heading
        RowLayout {
            visible: root.collections.length > 0 || root.tracks.length > 0 || root.heading !== ""
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: root.heading
                color: Theme.text
                font.pixelSize: 22
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
            Text {
                visible: root.subheading !== ""
                text: root.subheading
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }

        // Endless Apple Music mixes (Favoriten-Mix, Chill-Mix, personal station).
        CollectionShelf {
            visible: root.stations.length > 0
            title: "Für dich"
            collections: root.stations
            onCollectionOpened: (s) => root.stationPlayed(s)
            onCollectionPlayNow: (s) => root.stationPlayed(s)
        }

        // Loading skeletons instead of a blank page on first library sync.
        Text {
            visible: root.loading && root.collections.length === 0
            text: "Wird geladen…"
            color: Theme.textMuted
            font.pixelSize: 13
        }

        Grid {
            visible: root.loading && root.collections.length === 0
            Layout.fillWidth: true
            columns: root.cols
            columnSpacing: 16
            rowSpacing: 24

            Repeater {
                model: root.cols * 2
                delegate: SkeletonTile { coverSize: root.tileW }
            }
        }

        // Responsive Cover Grid
        Grid {
            visible: root.collections.length > 0
            Layout.fillWidth: true
            columns: root.cols
            columnSpacing: 16
            rowSpacing: 24

            Repeater {
                model: root.collections
                delegate: AlbumCard {
                    collection: modelData
                    coverSize: root.tileW
                    onOpened: root.collectionOpened(modelData)
                    onPlayNow: root.collectionPlayNow(modelData)
                }
            }
        }

        // Optional Top / Quick Tracks section
        ColumnLayout {
            visible: root.tracks.length > 0
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Theme.borderSubtle
            }

            Text {
                Layout.topMargin: 4
                text: "Beliebte Titel"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Column {
                id: trackCol
                Layout.fillWidth: true
                spacing: 2

                Repeater {
                    model: root.tracks
                    delegate: TrackRow {
                        trackData: modelData
                        indexNumber: index + 1
                        showCover: true
                        showAlbum: root.width > 580
                        isCurrent: app.currentTrack.id === modelData.id
                        isPlaying: app.isPlaying
                        onPlayClicked: root.trackPlayed(root.tracks, index)
                        onQueueAddClicked: app.addToQueue(modelData)
                    }
                }
            }
        }

        ColumnLayout {
            visible: root.loadError && root.collections.length === 0
            Layout.fillWidth: true
            Layout.topMargin: 8
            spacing: 12

            Text {
                Layout.fillWidth: true
                text: "Mediathek konnte nicht geladen werden."
                color: Theme.textMuted
                font.pixelSize: 13
            }

            Rectangle {
                id: libraryRetry
                implicitWidth: libraryRetryTxt.implicitWidth + 28
                height: 32
                radius: Theme.radiusSm
                color: libraryRetryHover.hovered ? Theme.surfaceHover : Theme.surface
                border.width: 1
                border.color: Theme.border
                activeFocusOnTab: true

                Text {
                    id: libraryRetryTxt
                    anchors.centerIn: parent
                    text: "Erneut versuchen"
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
                HoverHandler { id: libraryRetryHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.retryRequested()
                }
                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                        root.retryRequested()
                        event.accepted = true
                    }
                }
                FocusRing { target: libraryRetry; targetRadius: libraryRetry.radius }
            }
        }

        Text {
            visible: root.emptyText !== ""
                     && root.collections.length === 0
                     && root.tracks.length === 0
                     && !root.loadError
                     && !root.loading
            Layout.fillWidth: true
            Layout.topMargin: 8
            text: root.emptyText
            color: Theme.textMuted
            font.pixelSize: 13
        }
    }
}
