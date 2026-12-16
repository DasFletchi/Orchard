import QtQuick
import QtQuick.Layouts
import "../theme"

Item {
    id: root
    property var collection: ({})
    property int coverSize: 156

    signal opened()
    signal playNow()

    width: coverSize
    height: coverSize + 44
    activeFocusOnTab: true

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: root.coverSize

            CoverArt {
                id: cover
                anchors.fill: parent
                cornerRadius: Theme.radiusMd
                interactive: true
                animated: false
                // Grid tiles are at most 276 px on a 2x display. A 320 px
                // source is still sharp there, while the 480 px hero was over
                // twice the pixels each tile can show. Detail keeps artworkUrl.
                source: root.collection.artworkSmallUrl
                        || root.collection.artworkUrl || ""
            }

            // Small blue type badge keeps every tile identifiable at rest.
            Rectangle {
                width: 24
                height: 24
                radius: 8
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 8
                color: "#D90B1B33"
                border.width: 1
                border.color: Theme.accentBorder

                VectorIcon {
                    anchors.centerIn: parent
                    width: 13
                    height: 13
                    iconColor: Theme.accentText
                    pathData: root.collection.isPlaylist ? Icons.iconPlaylist : Icons.iconDisc
                }
            }

            // Subtle crisp play button on cover hover
            Rectangle {
                visible: cardHover.hovered || playBtnHover.hovered
                width: 34
                height: 34
                radius: 17
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 8
                color: playBtnHover.hovered ? Theme.accentFill : Theme.text
                opacity: cardHover.hovered || playBtnHover.hovered ? 0.96 : 0.0
                Behavior on color { ColorAnimation { duration: 100 } }

                VectorIcon {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 1
                    width: 14
                    height: 14
                    filled: true
                    iconColor: playBtnHover.hovered ? Theme.text : Theme.bg
                    pathData: Icons.iconPlay
                }

                HoverHandler { id: playBtnHover }
                HoverWarm {
                    hovered: playBtnHover.hovered
                    ready: (root.collection.tracks || []).length > 0
                    onWarmed: {
                        const tracks = root.collection.tracks || []
                        if (tracks.length > 0) app.prefetchTrack(tracks[0])
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.playNow()
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            Text {
                Layout.fillWidth: true
                text: root.collection.title || ""
                color: Theme.text
                font.pixelSize: 13
                font.weight: Font.Medium
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: root.collection.subtitle || ""
                color: Theme.textMuted
                font.pixelSize: 13
                elide: Text.ElideRight
            }
        }
    }

    HoverHandler { id: cardHover }

    MouseArea {
        anchors.fill: parent
        z: -1
        cursorShape: Qt.PointingHandCursor
        onClicked: root.opened()
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.opened()
            event.accepted = true
        } else if (event.key === Qt.Key_Space) {
            root.playNow()
            event.accepted = true
        }
    }

    FocusRing {
        target: root
        targetRadius: Theme.radiusMd
    }
}
