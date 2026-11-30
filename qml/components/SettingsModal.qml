import QtQuick
import QtQuick.Layouts
import "../theme"

Rectangle {
    id: root
    signal closeRequested()

    color: "#AA000000"
    anchors.fill: parent
    z: 50

    // Eat background clicks
    MouseArea {
        anchors.fill: parent
        onClicked: root.closeRequested()
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(440, parent.width - 32)
        height: Math.min(parent.height - 28, cardCol.implicitHeight + 36)
        radius: Theme.radiusLg
        color: Theme.sidebar
        border.width: 1
        border.color: Theme.border
        clip: true

        MouseArea { anchors.fill: parent } // block click-through

        Flickable {
            anchors.fill: parent
            anchors.margins: 18
            contentWidth: width
            contentHeight: cardCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: cardCol
            width: parent.width
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: "Einstellungen"
                    color: Theme.text
                    font.pixelSize: 16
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
                    text: "APPLE MUSIC KONTO"
                    color: Theme.textDim
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.7
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Rectangle {
                        width: 8
                        height: 8
                        radius: 4
                        color: app.signedIn ? Theme.success : Theme.accent
                    }
                    Text {
                        Layout.fillWidth: true
                        text: app.signedIn
                              ? ("Angemeldet (Storefront: " + app.storefront.toUpperCase() + ")")
                              : "Nicht angemeldet"
                        color: Theme.text
                        font.pixelSize: 13
                    }

                    Rectangle {
                        implicitWidth: authBtnTxt.implicitWidth + 20
                        height: 30
                        radius: Theme.radiusSm
                        color: app.signedIn ? Theme.surface : Theme.accent
                        border.width: app.signedIn ? 1 : 0
                        border.color: Theme.border
                        Text {
                            id: authBtnTxt
                            anchors.centerIn: parent
                            text: app.signedIn ? "Abmelden" : "Anmelden"
                            color: Theme.text
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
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
                    }
                }

                // Manual media-user-token fallback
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
                            font.pixelSize: 12
                            clip: true
                            selectByMouse: true
                            Text {
                                anchors.fill: parent
                                verticalAlignment: Text.AlignVCenter
                                visible: tokenInput.text === ""
                                text: "Optional: media-user-token einfügen…"
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                        }
                    }

                    Rectangle {
                        implicitWidth: 74
                        height: 30
                        radius: Theme.radiusSm
                        color: Theme.surface
                        border.width: 1
                        border.color: Theme.border
                        Text {
                            anchors.centerIn: parent
                            text: "Setzen"
                            color: Theme.text
                            font.pixelSize: 12
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                app.setManualUserToken(tokenInput.text)
                                tokenInput.text = ""
                            }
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
                    text: "Audio · PipeWire & Widevine CDM"
                    color: Theme.textMuted
                    font.pixelSize: 12
                }
                Text {
                    text: app.hasWidevine ? "Bereit" : "libwidevinecdm.so fehlt"
                    color: app.hasWidevine ? Theme.success : Theme.accent
                    font.pixelSize: 12
                    font.weight: Font.Medium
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
                        text: "Schallplatte hinter Player-Leiste"
                        color: Theme.text
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }

                    Rectangle {
                        width: 38
                        height: 20
                        radius: 10
                        color: app.vinylEnabled ? Theme.accent : Theme.surface
                        border.width: 1
                        border.color: app.vinylEnabled ? Theme.accent : Theme.border

                        Rectangle {
                            width: 14
                            height: 14
                            radius: 7
                            y: 2
                            x: app.vinylEnabled ? 21 : 3
                            color: Theme.text
                            Behavior on x { NumberAnimation { duration: 120 } }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: app.vinylEnabled = !app.vinylEnabled
                        }
                    }
                }

                RowLayout {
                    visible: app.vinylEnabled
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        text: "Größe: " + app.vinylSize + " px"
                        color: Theme.textMuted
                        font.pixelSize: 12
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

                    Rectangle {
                        width: 38
                        height: 20
                        radius: 10
                        color: app.discordEnabled ? Theme.accent : Theme.surface
                        border.width: 1
                        border.color: app.discordEnabled ? Theme.accent : Theme.border

                        Rectangle {
                            width: 14
                            height: 14
                            radius: 7
                            y: 2
                            x: app.discordEnabled ? 21 : 3
                            color: Theme.text
                            Behavior on x { NumberAnimation { duration: 120 } }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: app.discordEnabled = !app.discordEnabled
                        }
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
                            font.pixelSize: 12
                            clip: true
                            selectByMouse: true
                            text: app.discordClientId
                            onEditingFinished: app.discordClientId = text
                            Text {
                                anchors.fill: parent
                                verticalAlignment: Text.AlignVCenter
                                visible: discordIdInput.text === ""
                                text: "Discord Application-ID (optional)"
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }
        }
        }
    }
}
