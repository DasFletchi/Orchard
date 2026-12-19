import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    signal closeRequested()

    // Without the login helper (slim AppImage) the token field is the sign-in
    // path, so it opens right away instead of the dead "Anmelden" button.
    property bool advancedOpen: !app.authHelperAvailable

    color: "#AA000000"
    anchors.fill: parent
    z: 50
    focus: visible

    Keys.onEscapePressed: root.closeRequested()

    // Eat background clicks
    MouseArea {
        anchors.fill: parent
        onClicked: root.closeRequested()
    }

    component ToggleSwitch: Rectangle {
        id: toggle
        property bool checked: false
        signal toggled()

        width: 38
        height: 20
        radius: 10
        color: toggle.checked ? Theme.success : Theme.surface
        border.width: 1
        border.color: toggle.checked ? Theme.success : Theme.border
        activeFocusOnTab: true

        Rectangle {
            width: 14
            height: 14
            radius: 7
            y: 2
            x: toggle.checked ? 21 : 3
            color: toggle.checked ? Theme.bg : Theme.textMuted
            Behavior on x {
                enabled: !app.reduceMotion
                NumberAnimation { duration: 120 }
            }
            VectorIcon {
                anchors.centerIn: parent
                width: 9
                height: 9
                visible: toggle.checked
                strokeW: 3.2
                iconColor: Theme.success
                pathData: Icons.iconCheck
            }
        }
        MouseArea {
            anchors.fill: parent
            enabled: toggle.enabled
            cursorShape: Qt.PointingHandCursor
            onClicked: toggle.toggled()
        }
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                toggle.toggled()
                event.accepted = true
            }
        }
        FocusRing { target: toggle; targetRadius: toggle.radius }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(440, parent.width - 32)
        height: Math.min(parent.height - 28, cardCol.implicitHeight + 48)
        radius: Theme.radiusLg
        color: Theme.sidebar
        border.width: 1
        border.color: Theme.border
        clip: true

        MouseArea { anchors.fill: parent } // block click-through

        Flickable {
            anchors.fill: parent
            anchors.margins: 24
            contentWidth: width
            contentHeight: cardCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

            ColumnLayout {
                id: cardCol
                // Leave a gutter so the overlay scrollbar never covers buttons.
                width: Math.max(0, parent.width - 12)
                spacing: 16

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    IconBadge {
                        size: 32
                        iconSize: 16
                        iconPath: Icons.iconSliders
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Settings"
                        color: Theme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                    }
                    IconButton {
                        iconSize: 15
                        iconPath: Icons.iconClose
                        accessibleName: "Close settings"
                        onClicked: root.closeRequested()
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Accent Color
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        Text {
                            Layout.fillWidth: true
                            text: "Accent color"
                            color: Theme.textMuted
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: {
                                const presets = app.accentPresets || []
                                for (let i = 0; i < presets.length; ++i) {
                                    if (presets[i].id === app.accentPreset) return presets[i].name
                                }
                                return ""
                            }
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: app.accentPresets
                            delegate: Rectangle {
                                id: swatch
                                readonly property bool selected: app.accentPreset === modelData.id
                                width: 30
                                height: 30
                                radius: 15
                                color: modelData.accent
                                border.width: selected ? 2 : 1
                                border.color: selected ? Theme.text : Theme.border
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.name + " accent"

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: app.accentPreset = modelData.id
                                }
                                Keys.onPressed: (event) => {
                                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                                            || event.key === Qt.Key_Space) {
                                        app.accentPreset = modelData.id
                                        event.accepted = true
                                    }
                                }
                                FocusRing { target: swatch; targetRadius: swatch.radius }
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Apple Account Status
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLayout {
                        spacing: 7
                        VectorIcon {
                            width: 14
                            height: 14
                            iconColor: Theme.accent
                            pathData: Icons.iconUser
                        }
                        Text {
                            text: "Apple Music Account"
                            color: Theme.textMuted
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            text: app.signedIn ? "Signed in" : "Not signed in"
                            color: Theme.text
                            font.pixelSize: 13
                        }

                        Rectangle {
                            id: authBtn
                            implicitWidth: authRow.implicitWidth + 22
                            height: 30
                            radius: Theme.radiusSm
                            color: app.signedIn
                                   ? (authHover.hovered ? Theme.surfaceHover : Theme.surface)
                                   : (authHover.hovered ? Theme.accentFillHover : Theme.accentFill)
                            border.width: app.signedIn ? 1 : 0
                            border.color: Theme.border
                            activeFocusOnTab: true
                            visible: app.signedIn || app.authHelperAvailable

                            RowLayout {
                                id: authRow
                                anchors.centerIn: parent
                                spacing: 6
                                VectorIcon {
                                    width: 13
                                    height: 13
                                    iconColor: Theme.text
                                    pathData: app.signedIn ? Icons.iconLogout : Icons.iconLogin
                                }
                                Text {
                                    id: authBtnTxt
                                    text: app.signedIn ? "Sign Out" : "Sign In"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                            }
                            HoverHandler { id: authHover }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (app.signedIn) {
                                        app.signOut()
                                    } else {
                                        app.loginWithApple()
                                        root.closeRequested()
                                    }
                                }
                            }
                            Keys.onPressed: (event) => {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                    if (app.signedIn) {
                                        app.signOut()
                                    } else {
                                        app.loginWithApple()
                                        root.closeRequested()
                                    }
                                    event.accepted = true
                                }
                            }
                            FocusRing {
                                target: authBtn
                                targetRadius: authBtn.radius
                                ringColor: app.signedIn ? Theme.focusRing : Theme.focusRingOnAccent
                            }
                        }
                    }

                    // Manual token escape hatch lives behind "Erweitert".
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        VectorIcon {
                            width: 14
                            height: 14
                            iconColor: Theme.accentText
                            pathData: Icons.iconKey
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "Advanced"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        IconButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            iconSize: 13
                            iconPath: root.advancedOpen ? Icons.iconChevronUp : Icons.iconChevronDown
                            accessibleName: root.advancedOpen ? "Collapse advanced settings" : "Expand advanced settings"
                            onClicked: root.advancedOpen = !root.advancedOpen
                        }
                    }

                    ColumnLayout {
                        visible: root.advancedOpen
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            text: "Manual music token. Only needed if sign-in fails; copy the media-user-token cookie/header from music.apple.com DevTools (Network → media-user-token)."
                            color: Theme.textMuted
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                height: 30
                                radius: Theme.radiusSm
                                color: Theme.bg
                                border.width: 1
                                border.color: tokenInput.activeFocus ? Theme.accent : Theme.border

                                VectorIcon {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 9
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 13
                                    height: 13
                                    iconColor: Theme.textDim
                                    pathData: Icons.iconKey
                                }
                                TextInput {
                                    id: tokenInput
                                    anchors.fill: parent
                                    anchors.leftMargin: 28
                                    anchors.rightMargin: 8
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: Theme.text
                                    font.pixelSize: 13
                                    clip: true
                                    selectByMouse: true
                                    echoMode: TextInput.Password
                                    onAccepted: {
                                        app.setManualUserToken(text)
                                        text = ""
                                    }
                                    Text {
                                        anchors.fill: parent
                                        anchors.leftMargin: 28
                                        verticalAlignment: Text.AlignVCenter
                                        visible: tokenInput.text === ""
                                        text: "Paste music token…"
                                        color: Theme.textDim
                                        font.pixelSize: 13
                                    }
                                }
                            }

                            Rectangle {
                                id: tokenSetBtn
                                implicitWidth: tokenRow.implicitWidth + 20
                                height: 30
                                radius: Theme.radiusSm
                                color: tokenHover.hovered ? Theme.surfaceHover : Theme.surface
                                border.width: 1
                                border.color: Theme.border
                                activeFocusOnTab: true

                                RowLayout {
                                    id: tokenRow
                                    anchors.centerIn: parent
                                    spacing: 5
                                    VectorIcon {
                                        width: 12
                                        height: 12
                                        iconColor: Theme.accentText
                                        pathData: Icons.iconSave
                                    }
                                    Text {
                                        text: "Save"
                                        color: Theme.text
                                        font.pixelSize: 13
                                    }
                                }
                                HoverHandler { id: tokenHover }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        app.setManualUserToken(tokenInput.text)
                                        tokenInput.text = ""
                                    }
                                }
                                Keys.onPressed: (event) => {
                                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                        app.setManualUserToken(tokenInput.text)
                                        tokenInput.text = ""
                                        event.accepted = true
                                    }
                                }
                                FocusRing { target: tokenSetBtn; targetRadius: tokenSetBtn.radius }
                            }
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Audio & Widevine Status
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 7
                    VectorIcon {
                        width: 14
                        height: 14
                        iconColor: Theme.accent
                        pathData: Icons.iconVolume
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Audio"
                        color: Theme.textMuted
                        font.pixelSize: 13
                    }
                    RowLayout {
                        spacing: 5
                        VectorIcon {
                            width: 13
                            height: 13
                            iconColor: app.hasWidevine ? Theme.success : Theme.warning
                            pathData: app.hasWidevine ? Icons.iconCheck : Icons.iconAlert
                        }
                        Text {
                            text: app.hasWidevine ? "Ready" : "Widevine missing"
                            color: app.hasWidevine ? Theme.success : Theme.warning
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Sound-FX: bass shelf plus optional transient compression.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        VectorIcon {
                            width: 14
                            height: 14
                            iconColor: Theme.accent
                            pathData: Icons.iconSliders
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "Sound-FX"
                            color: Theme.textMuted
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Rectangle {
                            id: krankChip
                            Layout.preferredWidth: 62
                            height: 20
                            radius: 10
                            activeFocusOnTab: app.soundFxAvailable
                            enabled: app.soundFxAvailable
                            opacity: app.soundFxAvailable ? 1 : 0.45
                            color: app.bassBoost >= 0.99 && app.punchEnabled
                                   ? Theme.accent : Theme.surface
                            border.width: 1
                            border.color: app.bassBoost >= 0.99 && app.punchEnabled
                                          ? Theme.accent : Theme.border
                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 3
                                VectorIcon {
                                    width: 11
                                    height: 11
                                    filled: true
                                    iconColor: app.bassBoost >= 0.99 && app.punchEnabled
                                               ? Theme.bg : Theme.textMuted
                                    pathData: Icons.iconBolt
                                }
                                Text {
                                    text: "Max"
                                    color: app.bassBoost >= 0.99 && app.punchEnabled
                                           ? Theme.bg : Theme.textMuted
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: krankChip.enabled
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    app.bassBoost = 1.0
                                    app.punchEnabled = true
                                }
                            }
                            Keys.onPressed: (event) => {
                                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                                        || event.key === Qt.Key_Space) {
                                    app.bassBoost = 1.0
                                    app.punchEnabled = true
                                    event.accepted = true
                                }
                            }
                            FocusRing { target: krankChip; targetRadius: krankChip.radius }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        VectorIcon {
                            width: 14
                            height: 14
                            iconColor: Theme.accentText
                            pathData: Icons.iconBass
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "Bass Boost"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        Text {
                            text: Math.round(app.bassBoost * 100) + " %"
                            color: app.bassBoost > 0 ? Theme.accent : Theme.textMuted
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            font.features: ({ "tnum": 1 })
                        }
                    }

                    SlimSlider {
                        Layout.fillWidth: true
                        fillColor: Theme.accent
                        live: true
                        enabled: app.soundFxAvailable
                        opacity: app.soundFxAvailable ? 1 : 0.45
                        value: app.bassBoost
                        onMoved: (v) => app.bassBoost = v
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        VectorIcon {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 2
                            width: 15
                            height: 15
                            iconColor: Theme.accentText
                            pathData: Icons.iconPulse
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: "Punch"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                            Text {
                                text: "Compressor for tighter drums and transients"
                                color: Theme.textMuted
                                font.pixelSize: 13
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                        ToggleSwitch {
                            checked: app.punchEnabled
                            enabled: app.soundFxAvailable
                            opacity: app.soundFxAvailable ? 1 : 0.45
                            onToggled: app.punchEnabled = !app.punchEnabled
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "More depth, more punch. Headroom and a limiter catch peaks."
                        color: Theme.textDim
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !app.soundFxAvailable && !app.soundFxProbing
                        text: "Sound-FX unavailable: gst-plugins-good (equalizer, audiodynamic) is missing."
                        color: Theme.warning
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Rotating Vinyl around Play Button
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        VectorIcon {
                            width: 14
                            height: 14
                            iconColor: Theme.accentText
                            pathData: Icons.iconVinyl
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "Vinyl disc in player"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        ToggleSwitch {
                            checked: app.vinylEnabled
                            onToggled: app.vinylEnabled = !app.vinylEnabled
                        }
                    }

                    RowLayout {
                        visible: app.vinylEnabled
                        Layout.fillWidth: true
                        spacing: 10
                        Text {
                            text: "Size " + app.vinylSize + " px"
                            color: Theme.textMuted
                            font.pixelSize: 13
                            font.features: ({ "tnum": 1 })
                        }
                        SlimSlider {
                            Layout.fillWidth: true
                            fillColor: Theme.accent
                            value: (app.vinylSize - 64) / 76.0
                            onMoved: (v) => app.vinylSize = Math.round(64 + v * 76)
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Discord Rich Presence
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        VectorIcon {
                            width: 14
                            height: 14
                            iconColor: Theme.accentText
                            pathData: Icons.iconGamepad
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "Discord Rich Presence"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        ToggleSwitch {
                            checked: app.discordEnabled
                            onToggled: app.discordEnabled = !app.discordEnabled
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            Layout.fillWidth: true
                            height: 30
                            radius: Theme.radiusSm
                            color: Theme.bg
                            border.width: 1
                            border.color: discordIdInput.activeFocus ? Theme.accent : Theme.border

                            VectorIcon {
                                anchors.left: parent.left
                                anchors.leftMargin: 9
                                anchors.verticalCenter: parent.verticalCenter
                                width: 13
                                height: 13
                                iconColor: Theme.textDim
                                pathData: Icons.iconGamepad
                            }
                            TextInput {
                                id: discordIdInput
                                anchors.fill: parent
                                anchors.leftMargin: 28
                                anchors.rightMargin: 8
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.text
                                font.pixelSize: 13
                                clip: true
                                selectByMouse: true
                                text: app.discordClientId
                                onEditingFinished: app.discordClientId = text
                                onAccepted: app.discordClientId = text
                                Text {
                                    anchors.fill: parent
                                    anchors.leftMargin: 28
                                    verticalAlignment: Text.AlignVCenter
                                    visible: discordIdInput.text === ""
                                    text: "Custom Application ID (optional)"
                                    color: Theme.textDim
                                    font.pixelSize: 13
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        VectorIcon {
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 2
                            width: 13
                            height: 13
                            iconColor: app.discordStatus !== "Connected"
                                       ? Theme.textMuted : Theme.success
                            pathData: app.discordStatus !== "Connected"
                                      ? Icons.iconInfo : Icons.iconCheck
                        }
                        Text {
                            Layout.fillWidth: true
                            text: app.discordClientId.trim() === ""
                                  ? ("Status: " + app.discordStatus + " (uses Orchard's built-in Discord app)")
                                  : ("Status: " + app.discordStatus)
                            color: app.discordStatus !== "Connected"
                                   ? Theme.textMuted : Theme.success
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }
    }
}
