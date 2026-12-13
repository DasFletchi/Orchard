import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string activeNav: "library"
    property bool compactRail: false

    signal navSelected(string navId)
    signal playlistOpened(var collection)
    signal settingsClicked()
    signal loginClicked()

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
        activeFocusOnTab: true
        Behavior on color { ColorAnimation { duration: 90 } }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.compactRail ? 0 : 12
            anchors.rightMargin: root.compactRail ? 0 : 12
            spacing: 10

            VectorIcon {
                Layout.alignment: root.compactRail ? Qt.AlignHCenter : Qt.AlignVCenter
                Layout.fillWidth: root.compactRail
                width: 16
                height: 16
                iconColor: ni.isSelected ? Theme.accent : (niHover.hovered || ni.activeFocus ? Theme.text : Theme.textMuted)
                pathData: ni.iconPath
            }

            Text {
                visible: !root.compactRail
                Layout.fillWidth: true
                text: ni.label
                color: ni.isSelected ? Theme.text : (niHover.hovered || ni.activeFocus ? Theme.text : Theme.textMuted)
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

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                root.navSelected(ni.navId)
                event.accepted = true
            }
        }

        FocusRing { target: ni; targetRadius: ni.radius }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.compactRail ? 8 : 12
        spacing: 16

        // Official Apple Music wordmark (or Apple mark on narrow rail)
        Item {
            Layout.fillWidth: true
            Layout.leftMargin: root.compactRail ? 0 : 8
            Layout.topMargin: 2
            height: 24

            Image {
                visible: !root.compactRail
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: 102
                height: 19
                source: "qrc:/qml/assets/apple-music-logo.svg"
                sourceSize: Qt.size(204, 38)
                smooth: true
            }

            Image {
                visible: root.compactRail
                anchors.centerIn: parent
                width: 16
                height: 19
                source: "qrc:/qml/assets/apple-mark.svg"
                sourceSize: Qt.size(32, 38)
                smooth: true
            }
        }

        // Core Navigation
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            NavItem {
                navId: "library"
                label: "Library"
                iconPath: "M12 8v4l3 2 M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18z"
            }
            NavItem {
                navId: "songs"
                label: "All Songs"
                iconPath: "M9 18V5l12-2v13 M6 21a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M18 19a3 3 0 1 0 0-6 3 3 0 0 0 0 6z"
            }
            NavItem {
                navId: "liked"
                label: "Liked"
                iconPath: "M20.8 4.6a5.5 5.5 0 0 0-7.8 0L12 5.7l-1-1.1a5.5 5.5 0 0 0-7.8 7.8l1 1.1L12 21l7.8-7.5 1-1.1a5.5 5.5 0 0 0 0-7.8z"
            }
            NavItem {
                navId: "artists"
                label: "Artists"
                iconPath: "M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2 M9 11a4 4 0 1 0 0-8 4 4 0 0 0 0 8z M22 21v-2a4 4 0 0 0-3-3.87 M16 3.13a4 4 0 0 1 0 7.75"
            }
            NavItem {
                navId: "discover"
                label: "Discover"
                iconPath: "M3 10.5L12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z"
            }
        }

        // Playlists
        ColumnLayout {
            visible: !root.compactRail && app.signedIn
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 4

            Text {
                Layout.leftMargin: 12
                text: "Playlists"
                color: Theme.textMuted
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: app.libraryPlaylists
                reuseItems: true
                cacheBuffer: 400
                ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

                delegate: Rectangle {
                    id: plRow
                    width: ListView.view.width
                    height: 32
                    radius: Theme.radiusSm
                    color: plHover.hovered ? Theme.surfaceHover : "transparent"
                    activeFocusOnTab: true

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        text: modelData.title || ""
                        color: plHover.hovered || plRow.activeFocus ? Theme.text : Theme.textMuted
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    HoverHandler { id: plHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.playlistOpened(modelData)
                    }

                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            root.playlistOpened(modelData)
                            event.accepted = true
                        }
                    }

                    FocusRing { target: plRow; targetRadius: plRow.radius }
                }
            }
        }

        Item {
            visible: root.compactRail || !app.signedIn
            Layout.fillHeight: true
        }

        // Bottom-left corner: settings always, sign-in only while signed out.
        // One column on the 56px rail, one row on the full sidebar.
        GridLayout {
            Layout.alignment: root.compactRail ? Qt.AlignHCenter : Qt.AlignLeft
            columns: root.compactRail ? 1 : 2
            columnSpacing: 2
            rowSpacing: 2

            IconButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSize: 15
                iconPath: "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.85 1 1.51 1H21a2 2 0 1 1 0 4h-.09c-.66 0-1.25.4-1.51 1z"
                onClicked: root.settingsClicked()
            }

            Rectangle {
                id: loginButton
                visible: !app.signedIn && !root.compactRail
                implicitWidth: loginLabel.implicitWidth + 18
                height: 26
                radius: Theme.radiusSm
                color: loginHover.hovered ? Theme.surfaceHover : "transparent"
                activeFocusOnTab: true

                Text {
                    id: loginLabel
                    anchors.centerIn: parent
                    text: app.authHelperAvailable ? "Sign In" : "Token"
                    color: loginHover.hovered || loginButton.activeFocus ? Theme.text : Theme.textMuted
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
                HoverHandler { id: loginHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.loginClicked()
                }

                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                        root.loginClicked()
                        event.accepted = true
                    }
                }

                FocusRing { target: loginButton; targetRadius: loginButton.radius }
            }

            // Narrow rail cannot fit the label, so sign-in becomes an icon.
            IconButton {
                visible: !app.signedIn && root.compactRail
                implicitWidth: 30
                implicitHeight: 30
                iconSize: 15
                iconPath: "M15 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2 M9 11a4 4 0 1 0 0-8 4 4 0 0 0 0 8z M19 8v6 M22 11h-6"
                onClicked: root.loginClicked()
            }
        }
    }
}
