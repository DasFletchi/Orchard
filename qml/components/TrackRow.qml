import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property var trackData: ({})
    property int indexNumber: 1
    property bool isCurrent: false
    property bool isPlaying: false
    property bool showCover: true
    property bool showAlbum: true

    signal playClicked()
    signal queueAddClicked()

    width: parent ? parent.width : 400
    height: showCover ? 52 : 44
    radius: Theme.radiusSm
    color: isCurrent ? Theme.surfaceActive : (hover.hovered ? Theme.surfaceHover : "transparent")
    Behavior on color { ColorAnimation { duration: 90 } }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 12
        spacing: 10

        // Index or playing indicator
        Item {
            Layout.preferredWidth: 22
            Layout.fillHeight: true
            Text {
                anchors.centerIn: parent
                visible: !hover.hovered || root.isCurrent
                text: root.isCurrent ? (root.isPlaying ? "▶" : "❚❚") : String(root.indexNumber)
                color: root.isCurrent ? Theme.accent : Theme.textDim
                font.pixelSize: root.isCurrent ? 11 : 12
                font.weight: root.isCurrent ? Font.DemiBold : Font.Normal
                font.family: Theme.fontSans
            }
            VectorIcon {
                anchors.centerIn: parent
                visible: hover.hovered && !root.isCurrent
                width: 13
                height: 13
                filled: true
                iconColor: Theme.text
                pathData: "M6 4l14 8-14 8z"
            }
        }

        // Optional cover thumbnail
        CoverArt {
            visible: root.showCover
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            cornerRadius: 5
            source: root.trackData.artworkUrl || ""
        }

        // Title + Artist
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 100
            spacing: 1

            Text {
                Layout.fillWidth: true
                text: root.trackData.title || ""
                color: root.isCurrent ? Theme.accent : Theme.text
                font.pixelSize: 13
                font.weight: root.isCurrent ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: root.trackData.artist || ""
                color: Theme.textMuted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        // Album column (hidden automatically on 1/8 screen narrow widths)
        Text {
            visible: root.showAlbum && (root.trackData.album || "") !== ""
            Layout.preferredWidth: 180
            Layout.maximumWidth: 220
            text: root.trackData.album || ""
            color: Theme.textMuted
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        // Quick +Queue button on hover
        IconButton {
            visible: hover.hovered
            implicitWidth: 26
            implicitHeight: 26
            iconSize: 14
            iconPath: "M12 5v14 M5 12h14"
            onClicked: root.queueAddClicked()
        }

        // Duration
        Text {
            Layout.preferredWidth: 42
            horizontalAlignment: Text.AlignRight
            text: app.formatTime(root.trackData.durationMs || 0)
            color: Theme.textDim
            font.pixelSize: 12
            font.features: ({ "tnum": 1 })
        }
    }

    HoverHandler { id: hover }

    MouseArea {
        anchors.fill: parent
        anchors.rightMargin: hover.hovered ? 74 : 0
        cursorShape: Qt.PointingHandCursor
        onClicked: root.playClicked()
    }
}
