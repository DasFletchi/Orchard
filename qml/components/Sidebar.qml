import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string activeNav: "library"
    property bool compactRail: false

    signal navSelected(string navId)
    signal playlistOpened(var collection)
    signal settingsClicked()

    color: Theme.sidebar
    border.width: 0

    // Right hairline border
    Rectangle {
        width: 1
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        color: Theme.border
    }

    component NavItem: Rectangle {
        id: ni
        property string navId: ""
        property string label: ""
        property string iconPath: ""
        readonly property bool isSelected: root.activeNav === navId

        Layout.fillWidth: true
        height: 32
        radius: Theme.radiusSm
        color: isSelected ? Theme.surfaceActive : (niHover.hovered ? Theme.surfaceHover : "transparent")
        Behavior on color { ColorAnimation { duration: 90 } }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.compactRail ? 0 : 10
            anchors.rightMargin: root.compactRail ? 0 : 10
            spacing: 10

            VectorIcon {
                Layout.alignment: root.compactRail ? Qt.AlignHCenter : Qt.AlignVCenter
                Layout.fillWidth: root.compactRail
                width: 16
                height: 16
                iconColor: ni.isSelected ? Theme.accent : (niHover.hovered ? Theme.text : Theme.textMuted)
                pathData: ni.iconPath
            }

            Text {
                visible: !root.compactRail
                Layout.fillWidth: true
                text: ni.label
                color: ni.isSelected ? Theme.text : (niHover.hovered ? Theme.text : Theme.textMuted)
                font.pixelSize: 13
                font.weight: ni.isSelected ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
            }
        }

        HoverHandler { id: niHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.navSelected(ni.navId)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.compactRail ? 8 : 10
        spacing: 14

        // App wordmark
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: root.compactRail ? 0 : 6
            spacing: 8

            Rectangle {
                Layout.alignment: root.compactRail ? Qt.AlignHCenter : Qt.AlignVCenter
                width: 22
                height: 22
                radius: 6
                color: Theme.accent
                VectorIcon {
                    anchors.centerIn: parent
                    width: 13
                    height: 13
                    filled: false
                    strokeW: 2.0
                    iconColor: Theme.text
                    pathData: "M9 18V5l12-2v13 M6 21a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M18 19a3 3 0 1 0 0-6 3 3 0 0 0 0 6z"
                }
            }

            Text {
                visible: !root.compactRail
                text: "Orchard"
                color: Theme.text
                font.pixelSize: 14
                font.weight: Font.Bold
            }
        }

        // Core Navigation
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3

            Text {
                visible: !root.compactRail
                Layout.leftMargin: 10
                Layout.bottomMargin: 2
                text: "APPLE MUSIC"
                color: Theme.textDim
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
            }

            NavItem {
                navId: "discover"
                label: "Entdecken"
                iconPath: "M3 10.5L12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z"
            }
            NavItem {
                navId: "library"
                label: "Mediathek"
                iconPath: "M12 8v4l3 2 M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18z"
            }
            NavItem {
                navId: "songs"
                label: "Alle Titel"
                iconPath: "M9 18V5l12-2v13 M6 21a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M18 19a3 3 0 1 0 0-6 3 3 0 0 0 0 6z"
            }
        }

        // Playlists
        ColumnLayout {
            visible: !root.compactRail && app.signedIn
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 4

            Text {
                Layout.leftMargin: 10
                text: "PLAYLISTS"
                color: Theme.textDim
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: app.libraryPlaylists

                delegate: Rectangle {
                    width: ListView.view.width
                    height: 29
                    radius: Theme.radiusSm
                    color: plHover.hovered ? Theme.surfaceHover : "transparent"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        text: modelData.title || ""
                        color: plHover.hovered ? Theme.text : Theme.textMuted
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    HoverHandler { id: plHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.playlistOpened(modelData)
                    }
                }
            }
        }

        Item {
            visible: root.compactRail || !app.signedIn
            Layout.fillHeight: true
        }

        // Bottom account & PipeWire status + settings
        Rectangle {
            Layout.fillWidth: true
            height: 32
            radius: Theme.radiusSm
            color: accHover.hovered ? Theme.surfaceHover : "transparent"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: root.compactRail ? 0 : 8
                anchors.rightMargin: root.compactRail ? 0 : 8
                spacing: 8

                Rectangle {
                    Layout.alignment: root.compactRail ? Qt.AlignHCenter : Qt.AlignVCenter
                    width: 8
                    height: 8
                    radius: 4
                    color: app.signedIn ? Theme.success : Theme.accent
                }

                Text {
                    visible: !root.compactRail
                    Layout.fillWidth: true
                    text: app.signedIn ? ("Konto · " + app.storefront.toUpperCase()) : "Anmelden…"
                    color: Theme.textMuted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }

                VectorIcon {
                    visible: !root.compactRail
                    width: 14
                    height: 14
                    iconColor: Theme.textDim
                    pathData: "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.85 1 1.51 1H21a2 2 0 1 1 0 4h-.09c-.66 0-1.25.4-1.51 1z"
                }
            }
            HoverHandler { id: accHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.settingsClicked()
            }
        }
    }
}
