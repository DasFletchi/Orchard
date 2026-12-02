import QtQuick
import QtQuick.Controls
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
        reuseItems: true
        cacheBuffer: 800
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        delegate: Rectangle {
            id: qRow
            width: ListView.view.width
            height: 48
            radius: Theme.radiusSm
            readonly property bool isCur: index === app.queueIndex
            color: isCur ? Theme.surfaceActive : (qHover.hovered ? Theme.surfaceHover : "transparent")
            activeFocusOnTab: true

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 8

                CoverArt {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    cornerRadius: 4
                    animated: false
                    source: modelData.artworkUrl || ""
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Text {
                        Layout.fillWidth: true
                        text: modelData.title || ""
                        color: isCur ? Theme.accentText : Theme.text
                        font.pixelSize: 13
                        font.weight: isCur ? Font.DemiBold : Font.Medium
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData.artist || ""
                        color: Theme.textMuted
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                }

                IconButton {
                    id: removeBtn
                    visible: qHover.hovered || qRow.activeFocus || removeBtn.activeFocus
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
                anchors.rightMargin: qHover.hovered || qRow.activeFocus || removeBtn.activeFocus ? 30 : 0
                cursorShape: Qt.PointingHandCursor
                onClicked: app.jumpToQueueIndex(index)
            }

            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                    app.jumpToQueueIndex(index)
                    event.accepted = true
                }
            }

            FocusRing { target: qRow; targetRadius: qRow.radius }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: app.queue.length === 0
        text: "Warteschlange ist leer"
        color: Theme.textMuted
        font.pixelSize: 13
    }
}
