import QtQuick
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    property var songs: app.librarySongs

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        clip: true
        topMargin: 16
        bottomMargin: 28
        model: root.songs

        header: RowLayout {
            width: list.width
            height: 44
            Text {
                Layout.fillWidth: true
                text: "Titel in deiner Mediathek"
                color: Theme.text
                font.pixelSize: 20
                font.weight: Font.Bold
            }
            Text {
                text: root.songs.length + " Titel"
                color: Theme.textDim
                font.pixelSize: 12
                font.features: ({ "tnum": 1 })
            }
        }

        delegate: TrackRow {
            width: list.width
            trackData: modelData
            indexNumber: index + 1
            showCover: true
            showAlbum: root.width > 580
            isCurrent: app.currentTrack.id === modelData.id
            isPlaying: app.isPlaying
            onPlayClicked: app.playTrackFromList(root.songs, index)
            onQueueAddClicked: app.addToQueue(modelData)
        }
    }

    Text {
        anchors.centerIn: parent
        visible: root.songs.length === 0
        text: app.signedIn ? "Lade Titel…" : "Bitte mit Apple Music anmelden, um deine Titel zu sehen."
        color: Theme.textMuted
        font.pixelSize: 13
    }
}
