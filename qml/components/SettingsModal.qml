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
                width: parent.width
                spacing: 16

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: "Einstellungen"
                        color: Theme.text
                        font.pixelSize: 18
                        font.weight: Font.Bold
                    }
                    IconButton {
                        iconSize: 15
                        iconPath: "M18 6L6 18 M6 6l12 12"
                        onClicked: root.closeRequested()
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Apple Account Status
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        text: "Apple Music Konto"
                        color: Theme.textMuted
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            text: app.signedIn ? "Angemeldet" : "Nicht angemeldet"
                            color: Theme.text
                            font.pixelSize: 13
                        }

                        Rectangle {
                            id: authBtn
                            implicitWidth: authBtnTxt.implicitWidth + 20
                            height: 30
                            radius: Theme.radiusSm
                            color: app.signedIn
                                   ? (authHover.hovered ? Theme.surfaceHover : Theme.surface)
                                   : (authHover.hovered ? Theme.accentFillHover : Theme.accentFill)
                            border.width: app.signedIn ? 1 : 0
                            border.color: Theme.border
                            activeFocusOnTab: true
                            visible: app.signedIn || app.authHelperAvailable

                            Text {
                                id: authBtnTxt
                                anchors.centerIn: parent
                                text: app.signedIn ? "Abmelden" : "Anmelden"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.Medium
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

                        Text {
                            Layout.fillWidth: true
                            text: "Erweitert"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        IconButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            iconSize: 13
                            iconPath: root.advancedOpen ? "M18 15l-6-6-6 6" : "M6 9l6 6 6-6"
                            onClicked: root.advancedOpen = !root.advancedOpen
                        }
                    }

                    ColumnLayout {
                        visible: root.advancedOpen
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            text: "Manueller Music-Token. Nur nötig, wenn die Anmeldung nicht funktioniert; den Wert liefert music.apple.com in den Entwicklertools (Netzwerk → media-user-token)."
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

                                TextInput {
                                    id: tokenInput
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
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
                                        verticalAlignment: Text.AlignVCenter
                                        visible: tokenInput.text === ""
                                        text: "Music-Token einfügen…"
                                        color: Theme.textDim
                                        font.pixelSize: 13
                                    }
                                }
                            }

                            Rectangle {
                                id: tokenSetBtn
                                implicitWidth: 74
                                height: 30
                                radius: Theme.radiusSm
                                color: tokenHover.hovered ? Theme.surfaceHover : Theme.surface
                                border.width: 1
                                border.color: Theme.border
                                activeFocusOnTab: true

                                Text {
                                    anchors.centerIn: parent
                                    text: "Setzen"
                                    color: Theme.text
                                    font.pixelSize: 13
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
                    Text {
                        Layout.fillWidth: true
                        text: "Audio"
                        color: Theme.textMuted
                        font.pixelSize: 13
                    }
                    Text {
                        text: app.hasWidevine ? "Bereit" : "Widevine fehlt"
                        color: app.hasWidevine ? Theme.success : Theme.warning
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

                // Sound-FX: bass shelf plus optional transient compression.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: "Sound-FX"
                            color: Theme.textMuted
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Rectangle {
                            id: krankChip
                            Layout.preferredWidth: 54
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
                            Text {
                                anchors.centerIn: parent
                                text: "Krank"
                                color: app.bassBoost >= 0.99 && app.punchEnabled
                                       ? Theme.bg : Theme.textMuted
                                font.pixelSize: 12
                                font.weight: Font.Medium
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
                                text: "Kompressor für dichtere Drums und Transienten"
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
                        text: "Mehr Tiefe, mehr Druck. Headroom und ein Limiter fangen Spitzen ab."
                        color: Theme.textDim
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !app.soundFxAvailable && !app.soundFxProbing
                        text: "Sound-FX nicht verfügbar: gst-plugins-good (equalizer, audiodynamic, replaygain) fehlt."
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
                        Text {
                            Layout.fillWidth: true
                            text: "Schallplatte im Player"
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
                            text: "Größe " + app.vinylSize + " px"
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

                            TextInput {
                                id: discordIdInput
                                anchors.fill: parent
                                anchors.leftMargin: 8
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
                                    verticalAlignment: Text.AlignVCenter
                                    visible: discordIdInput.text === ""
                                    text: "Discord Application-ID (erforderlich)"
                                    color: Theme.textDim
                                    font.pixelSize: 13
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: app.discordClientId.trim() === ""
                              ? "Zum Verbinden eine eigene Discord-App unter discord.com/developers/applications anlegen und deren Application-ID hier eintragen."
                              : "Status: " + app.discordStatus
                        color: app.discordClientId.trim() === "" || app.discordStatus !== "Verbunden"
                               ? Theme.textMuted : Theme.success
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }
}
