import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    property string activeNav: "library"
    property bool compactRail: false

    signal homeClicked()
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
            id: homeLogo
            Layout.fillWidth: true
            Layout.leftMargin: root.compactRail ? 0 : 8
            Layout.topMargin: 2
            height: 24
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: "Go to home"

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

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.homeClicked()
            }
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                    root.homeClicked()
                    event.accepted = true
                }
            }
            FocusRing { target: homeLogo; targetRadius: Theme.radiusSm }
        }

        // Core Navigation
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            NavItem {
                navId: "library"
                label: "Library"
                iconPath: Icons.iconLibrary
            }
            NavItem {
                navId: "songs"
                label: "All Songs"
                iconPath: Icons.iconSongs
            }
            NavItem {
                navId: "liked"
                label: "Liked"
                iconPath: Icons.iconHeart
            }
            NavItem {
                navId: "discover"
                label: "Discover"
                iconPath: Icons.iconDiscover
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

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 8
                        Text {
                            Layout.fillWidth: true
                            verticalAlignment: Text.AlignVCenter
                            text: modelData.title || ""
                            color: plHover.hovered || plRow.activeFocus ? Theme.text : Theme.textMuted
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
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

            Rectangle {
                id: settingsButton
                visible: !root.compactRail
                implicitWidth: settingsLabel.implicitWidth + 20
                height: 28
                radius: Theme.radiusSm
                color: settingsHover.hovered ? Theme.surfaceHover : "transparent"
                activeFocusOnTab: visible
                Accessible.role: Accessible.Button
                Accessible.name: "Settings"

                Text {
                    id: settingsLabel
                    anchors.centerIn: parent
                    text: "Settings"
                    color: settingsHover.hovered || settingsButton.activeFocus ? Theme.text : Theme.textMuted
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
                HoverHandler { id: settingsHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.settingsClicked()
                }
                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                        root.settingsClicked()
                        event.accepted = true
                    }
                }
                FocusRing { target: settingsButton; targetRadius: settingsButton.radius }
            }

            IconButton {
                visible: root.compactRail
                implicitWidth: 30
                implicitHeight: 30
                iconSize: 15
                iconPath: Icons.iconSettings
                accessibleName: "Settings"
                onClicked: root.settingsClicked()
            }

            Rectangle {
                id: loginButton
                visible: !app.signedIn && !root.compactRail
                implicitWidth: loginRow.implicitWidth + 20
                height: 28
                radius: Theme.radiusSm
                color: loginHover.hovered ? Theme.surfaceHover : "transparent"
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: app.authHelperAvailable ? "Sign in" : "Enter token"

                RowLayout {
                    id: loginRow
                    anchors.centerIn: parent
                    spacing: 6
                    Text {
                        id: loginLabel
                        text: app.authHelperAvailable ? "Sign In" : "Token"
                        color: loginHover.hovered || loginButton.activeFocus ? Theme.text : Theme.textMuted
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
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
                iconPath: Icons.iconUserPlus
                accessibleName: "Sign in"
                onClicked: root.loginClicked()
            }
        }
    }
}
