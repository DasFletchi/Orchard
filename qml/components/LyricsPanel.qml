import QtQuick
import QtQuick.Layouts
import "../theme"

Item {
    id: root
    property bool largeMode: false

    ListView {
        id: listView
        anchors.fill: parent
        clip: true
        spacing: root.largeMode ? 14 : 8
        topMargin: root.largeMode ? 48 : 14
        bottomMargin: root.largeMode ? 80 : 28
        model: app.lyrics

        highlightMoveDuration: 280
        preferredHighlightBegin: height * 0.34
        preferredHighlightEnd: height * 0.45
        highlightRangeMode: app.lyricsSynced ? ListView.ApplyRange : ListView.NoHighlightRange
        currentIndex: app.activeLyricIndex

        delegate: Item {
            width: listView.width
            height: lyricText.implicitHeight + (root.largeMode ? 10 : 6)

            readonly property bool isActive: app.lyricsSynced && index === app.activeLyricIndex
            readonly property bool isPast: app.lyricsSynced && app.activeLyricIndex >= 0 && index < app.activeLyricIndex

            Text {
                id: lyricText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: root.largeMode ? 12 : 16
                anchors.rightMargin: root.largeMode ? 12 : 16
                anchors.verticalCenter: parent.verticalCenter
                wrapMode: Text.WordWrap
                text: modelData.text || ""
                font.pixelSize: root.largeMode ? (isActive ? 26 : 21) : (isActive ? 16 : 13.5)
                font.weight: isActive ? Font.Bold : Font.Medium
                lineHeight: 1.25
                color: isActive ? Theme.text : (isPast ? Theme.textDim : Theme.textMuted)
                opacity: isActive ? 1.0 : (lineHover.hovered ? 0.92 : (isPast ? 0.52 : 0.76))

                Behavior on color { ColorAnimation { duration: 180 } }
                Behavior on opacity { NumberAnimation { duration: 180 } }
            }

            HoverHandler { id: lineHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: (modelData.startMs >= 0) ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: {
                    if (modelData.startMs >= 0) {
                        app.seekMs(modelData.startMs)
                    }
                }
            }
        }
    }

    // Empty state
    ColumnLayout {
        anchors.centerIn: parent
        width: parent.width - 40
        visible: app.lyrics.length === 0
        spacing: 6

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: app.hasActiveTrack ? "Keine Lyrics verfügbar" : "Nichts wird abgespielt"
            color: Theme.textMuted
            font.pixelSize: root.largeMode ? 16 : 13
            font.weight: Font.Medium
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            visible: !app.signedIn && app.hasActiveTrack
            text: "Für vollständige Lyrics mit Apple Music anmelden."
            color: Theme.textDim
            font.pixelSize: 12
        }
    }
}
