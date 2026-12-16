import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string title: "Connect Apple Music"
    property string body: "Sign in for your library, playlists, full tracks, and synced lyrics."

    signal loginRequested()

    Layout.fillWidth: true
    implicitHeight: bannerRow.implicitHeight + 24
    radius: Theme.radiusMd
    color: Theme.surface
    border.width: 1
    border.color: Theme.accentBorder

    RowLayout {
        id: bannerRow
        anchors.fill: parent
        anchors.margins: 14
        spacing: 12

        IconBadge {
            Layout.alignment: Qt.AlignVCenter
            size: 38
            iconSize: 19
            iconPath: Icons.iconUser
        }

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
            implicitWidth: loginRow.implicitWidth + 24
            height: 32
            radius: Theme.radiusSm
            color: loginHover.hovered ? Theme.accentFillHover : Theme.accentFill
            activeFocusOnTab: true

            RowLayout {
                id: loginRow
                anchors.centerIn: parent
                spacing: 6
                VectorIcon {
                    width: 13
                    height: 13
                    iconColor: Theme.text
                    pathData: app.authHelperAvailable ? Icons.iconLogin : Icons.iconKey
                }
                Text {
                    id: loginText
                    text: app.authHelperAvailable ? "Sign In" : "Enter Token"
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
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
