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
                source: root.collection.artworkUrl || ""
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
                    pathData: "M6 4l14 8-14 8z"
                }

                HoverHandler { id: playBtnHover }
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
