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
    border.color: cardHover.hovered ? Theme.textMuted : Theme.borderSubtle
    activeFocusOnTab: true
    clip: true

    // Eight dark gradients keep every category distinct inside one palette.
    readonly property var palettes: [
        { top: "#7A1626", bottom: "#2A0B10" },
        { top: "#123C63", bottom: "#0B1A2A" },
        { top: "#3B2A68", bottom: "#171026" },
        { top: "#1D4A3A", bottom: "#0C2019" },
        { top: "#5C3A12", bottom: "#241708" },
        { top: "#4A1D4E", bottom: "#1C0A1E" },
        { top: "#2A3A12", bottom: "#121A08" },
        { top: "#4A2020", bottom: "#1B0B0B" }
    ]
    readonly property var cardPalette: palettes[Math.abs(colorIndex) % palettes.length]

    gradient: Gradient {
        GradientStop { position: 0.0; color: root.cardPalette.top }
        GradientStop { position: 1.0; color: root.cardPalette.bottom }
    }

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3

        Text {
            Layout.fillWidth: true
            text: root.category.name || ""
            color: "#F7F7FA"
            font.pixelSize: 17
            font.weight: Font.Bold
            elide: Text.ElideRight
        }

        Text {
            Layout.fillWidth: true
            text: "Category"
            color: "#D9D2D8"
            font.pixelSize: 10
            font.weight: Font.Medium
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
