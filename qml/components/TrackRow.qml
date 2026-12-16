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
    signal artistClicked(string name)

    width: parent ? parent.width : 400
    height: showCover ? 52 : 44
    radius: Theme.radiusSm
    color: isCurrent ? Theme.surfaceActive : (hover.hovered ? Theme.surfaceHover : "transparent")
    activeFocusOnTab: true
    Behavior on color { ColorAnimation { duration: 90 } }

    RowLayout {
        // Above the row-wide click area, so the artist name inside it can take
        // its own clicks. Items without a handler still pass clicks through.
        z: 2
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 12

        // Index or playing indicator
        Item {
            Layout.preferredWidth: 22
            Layout.fillHeight: true
            Text {
                anchors.centerIn: parent
                visible: !root.isCurrent && !hover.hovered
                text: String(root.indexNumber)
                color: Theme.textDim
                font.pixelSize: 13
                font.family: Theme.fontSans
            }
            VectorIcon {
                anchors.centerIn: parent
                visible: root.isCurrent || hover.hovered
                width: 13
                height: 13
                filled: true
                iconColor: root.isCurrent ? Theme.accent : Theme.text
                pathData: (root.isCurrent && root.isPlaying)
                          ? Icons.iconPause
                          : Icons.iconPlay
            }
        }

        // Optional cover thumbnail
        CoverArt {
            visible: root.showCover
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            cornerRadius: 5
            animated: false
            // Album pages hide the thumbnail. Never request/decode artwork for
            // rows that do not paint it (up to 100 tracks per album).
            source: root.showCover ? (root.trackData.artworkUrl || "") : ""
        }

        // Title + Artist
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 100
            spacing: 1

            Text {
                Layout.fillWidth: true
                text: root.trackData.title || ""
                color: root.isCurrent ? Theme.accentText : Theme.text
                font.pixelSize: 13
                font.weight: root.isCurrent ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
            }
            Text {
                id: artistLine
                Layout.fillWidth: true
                text: root.trackData.artist || ""
                color: artistHover.hovered && text !== "" ? Theme.text : Theme.textMuted
                font.pixelSize: 13
                font.underline: artistHover.hovered && text !== ""
                elide: Text.ElideRight

                HoverHandler {
                    id: artistHover
                    enabled: artistLine.text !== ""
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: artistLine.text !== ""
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.artistClicked(artistLine.text)
                }
            }
        }

        // Album column (hidden automatically on 1/8 screen narrow widths)
        Text {
            visible: root.showAlbum && (root.trackData.album || "") !== ""
            Layout.preferredWidth: 180
            Layout.maximumWidth: 220
            text: root.trackData.album || ""
            color: Theme.textMuted
            font.pixelSize: 13
            elide: Text.ElideRight
        }

        // Like / dislike on hover, where there is room for them.
        RatingButtons {
            visible: (hover.hovered || root.activeFocus) && root.width > 640
            item: root.trackData
            kind: "track"
            iconSize: 13
        }

        // Quick +Queue button on hover or keyboard focus
        IconButton {
            id: queueBtn
            visible: hover.hovered || root.activeFocus || queueBtn.activeFocus
            implicitWidth: 26
            implicitHeight: 26
            iconSize: 14
            iconPath: Icons.iconPlus
            accessibleName: "Add to queue"
            onClicked: root.queueAddClicked()
        }

        // Duration
        Text {
            Layout.preferredWidth: 42
            horizontalAlignment: Text.AlignRight
            text: app.formatTime(root.trackData.durationMs || 0)
            color: Theme.textMuted
            font.pixelSize: 13
            font.features: ({ "tnum": 1 })
        }
    }

    HoverHandler { id: hover }

    HoverWarm {
        id: hoverWarm
        hovered: hover.hovered
        ready: !!(root.trackData && root.trackData.id)
        onWarmed: app.prefetchTrack(root.trackData)
    }

    ListView.onPooled: hoverWarm.stop()

    MouseArea {
        anchors.fill: parent
        anchors.rightMargin: hover.hovered || root.activeFocus || queueBtn.activeFocus
                             ? (root.width > 640 ? 134 : 74)
                             : 0
        cursorShape: Qt.PointingHandCursor
        onClicked: root.playClicked()
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            root.playClicked()
            event.accepted = true
        }
    }

    FocusRing { target: root; targetRadius: root.radius }
}
