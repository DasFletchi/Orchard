import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property var category: ({})
    property int colorIndex: 0

    signal opened()

    height: 88
    radius: Theme.radiusMd
    color: cardPalette.bottom
    border.width: 1
    border.color: cardHover.hovered ? Theme.accent : Theme.accentBorder
    activeFocusOnTab: true
    clip: true

    // Eight blue gradients keep every category distinct inside one palette.
    readonly property var palettes: [
        { top: "#1F6FE5", bottom: "#0B2A5B" },
        { top: "#1757B5", bottom: "#081F45" },
        { top: "#2A7FE8", bottom: "#0C2D63" },
        { top: "#1B64C8", bottom: "#0A224C" },
        { top: "#236FCB", bottom: "#0A274F" },
        { top: "#2058A8", bottom: "#081B3C" },
        { top: "#1A78CB", bottom: "#092744" },
        { top: "#2B4F9E", bottom: "#0A1B42" }
    ]
    readonly property var cardIcons: [
        Icons.iconSparkle,
        Icons.iconHeart,
        Icons.iconMic,
        Icons.iconSongs,
        Icons.iconDisc,
        Icons.iconRadio,
        Icons.iconTrending,
        Icons.iconCompass
    ]
    readonly property var cardPalette: palettes[Math.abs(colorIndex) % palettes.length]
    readonly property string cardIcon: cardIcons[Math.abs(colorIndex) % cardIcons.length]

    gradient: Gradient {
        GradientStop { position: 0.0; color: root.cardPalette.top }
        GradientStop { position: 1.0; color: root.cardPalette.bottom }
    }

    // Oversized translucent glyph gives each tile a category identity.
    VectorIcon {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: -8
        anchors.bottomMargin: -20
        width: 86
        height: 86
        iconColor: Theme.text
        opacity: cardHover.hovered ? 0.22 : 0.14
        pathData: root.cardIcon
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 11

        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            width: 34
            height: 34
            radius: 10
            color: "#33FFFFFF"
            border.width: 1
            border.color: "#55FFFFFF"

            VectorIcon {
                anchors.centerIn: parent
                width: 17
                height: 17
                iconColor: "#FFFFFF"
                pathData: root.cardIcon
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 3

            Text {
                Layout.fillWidth: true
                text: root.category.name || ""
                color: "#F7FBFF"
                font.pixelSize: 17
                font.weight: Font.Bold
                elide: Text.ElideRight
            }

            Text {
                Layout.fillWidth: true
                text: "Category"
                color: "#D5E8FF"
                font.pixelSize: 10
                font.weight: Font.Medium
            }
        }
    }

    HoverHandler { id: cardHover }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.opened()
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                || event.key === Qt.Key_Space) {
            root.opened()
            event.accepted = true
        }
    }

    FocusRing {
        target: root
        targetRadius: root.radius
    }
}
