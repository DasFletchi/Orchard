import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"

ColumnLayout {
    id: shelf
    property string title: ""
    property string iconPath: Icons.iconMusic
    property var collections: []

    signal collectionOpened(var collection)
    signal collectionPlayNow(var collection)

    visible: collections.length > 0
    Layout.fillWidth: true
    spacing: 12

    RowLayout {
        visible: shelf.title !== ""
        spacing: 7
        VectorIcon {
            width: 15
            height: 15
            iconColor: Theme.accent
            pathData: shelf.iconPath
        }
        Text {
            text: shelf.title
            color: Theme.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
    }

    Flickable {
        Layout.fillWidth: true
        Layout.preferredHeight: 198
        contentWidth: albRow.implicitWidth
        contentHeight: 190
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: AppScrollBar { orientation: Qt.Horizontal }

        Row {
            id: albRow
            spacing: 16
            Repeater {
                model: shelf.collections
                delegate: AlbumCard {
                    collection: modelData
                    coverSize: 138
                    onOpened: shelf.collectionOpened(modelData)
                    onPlayNow: shelf.collectionPlayNow(modelData)
                }
            }
        }
    }
}
