import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string title: "Mit Apple Music verbinden"
    property string body: "Für deine Mediathek, Playlists, volle Tracks und Songtexte im Takt."

    signal loginRequested()

    Layout.fillWidth: true
    implicitHeight: bannerRow.implicitHeight + 24
    radius: Theme.radiusMd
    color: Theme.surface
    border.width: 1
    border.color: Theme.border

    RowLayout {
        id: bannerRow
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: root.title
                color: Theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                text: root.body
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
        }

        Rectangle {
            id: loginBtn
            implicitWidth: loginText.implicitWidth + 24
            height: 32
            radius: Theme.radiusSm
            color: loginHover.hovered ? Theme.accentFillHover : Theme.accentFill
            activeFocusOnTab: true

            Text {
                id: loginText
                anchors.centerIn: parent
                text: app.authHelperAvailable ? "Anmelden" : "Token eingeben"
                color: Theme.text
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
            HoverHandler { id: loginHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.loginRequested()
            }
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                        || event.key === Qt.Key_Space) {
                    root.loginRequested()
                    event.accepted = true
                }
            }
            FocusRing {
                target: loginBtn
                targetRadius: loginBtn.radius
                ringColor: Theme.focusRingOnAccent
            }
        }
    }
}
