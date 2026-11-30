import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"

Flickable {
    id: root
    property string heading: ""
    property string subheading: ""
    property var collections: []
    property var tracks: []
    property bool showAuthBanner: false

    signal collectionOpened(var collection)
    signal collectionPlayNow(var collection)
    signal trackPlayed(var list, int idx)
    signal loginRequested()

    contentWidth: width
    contentHeight: col.implicitHeight + 36
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    readonly property int cols: Math.max(2, Math.floor((width - 36) / 168))
    readonly property int tileW: Math.floor((width - 36 - (cols - 1) * 16) / cols)

    ColumnLayout {
        id: col
        x: 18
        y: 16
        width: root.width - 36
        spacing: 20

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
                anchors.margins: 14
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        text: "Mit Apple Music verbinden"
                        color: Theme.text
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Für deine Mediathek, Playlists, volle Tracks & Time-Synced Lyrics."
                        color: Theme.textMuted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                }

                Rectangle {
                    implicitWidth: loginTxt.implicitWidth + 24
                    height: 32
                    radius: Theme.radiusSm
                    color: loginHov.hovered ? "#ff3b56" : Theme.accent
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
                }
            }
        }

        // Heading
        RowLayout {
            visible: root.collections.length > 0 || root.tracks.length > 0
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: root.heading
                color: Theme.text
                font.pixelSize: 20
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
            Text {
                visible: root.subheading !== ""
                text: root.subheading
                color: Theme.textDim
                font.pixelSize: 12
            }
        }

        // Responsive Cover Grid
        Grid {
            visible: root.collections.length > 0
            Layout.fillWidth: true
            columns: root.cols
            columnSpacing: 16
            rowSpacing: 18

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
                Layout.topMargin: 6
                text: "Beliebte Titel"
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Rectangle {
                Layout.fillWidth: true
                height: trackRepCol.implicitHeight + 8
                radius: Theme.radiusMd
                color: Theme.surface
                border.width: 1
                border.color: Theme.borderSubtle

                Column {
                    id: trackRepCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 4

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
        }
    }
}
