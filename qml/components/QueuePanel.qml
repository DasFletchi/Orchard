import QtQuick
import QtQuick.Layouts
import "../theme"

Item {
    id: root

    ListView {
        anchors.fill: parent
        anchors.margins: 8
        clip: true
        spacing: 2
        model: app.queue

        delegate: Rectangle {
            width: ListView.view.width
            height: 48
            radius: Theme.radiusSm
            readonly property bool isCur: index === app.queueIndex
            color: isCur ? Theme.surfaceActive : (qHover.hovered ? Theme.surfaceHover : "transparent")

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 8

                CoverArt {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    cornerRadius: 4
                    source: modelData.artworkUrl || ""
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Text {
                        Layout.fillWidth: true
                        text: modelData.title || ""
                        color: isCur ? Theme.accent : Theme.text
                        font.pixelSize: 13
                        font.weight: isCur ? Font.DemiBold : Font.Medium
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData.artist || ""
                        color: Theme.textMuted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }

                IconButton {
                    visible: qHover.hovered
                    implicitWidth: 24
                    implicitHeight: 24
                    iconSize: 12
                    iconPath: "M18 6L6 18 M6 6l12 12"
                    onClicked: app.removeFromQueue(index)
                }
            }

            HoverHandler { id: qHover }
            MouseArea {
                anchors.fill: parent
                anchors.rightMargin: qHover.hovered ? 30 : 0
                cursorShape: Qt.PointingHandCursor
                onClicked: app.jumpToQueueIndex(index)
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: app.queue.length === 0
        text: "Warteschlange ist leer"
        color: Theme.textDim
        font.pixelSize: 13
    }
}
