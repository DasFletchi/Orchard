import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"

Item {
    id: root

    // Everything after the current queue entry. Bindings on app.queue and
    // app.queueIndex rebuild the slice, so a skip, a jump or a new album
    // updates the panel without a manual refresh.
    readonly property var upNext: {
        const queue = app.queue || []
        // Nothing playing yet: the whole queue is still ahead.
        const start = app.queueIndex < 0 ? 0 : app.queueIndex + 1
        if (start >= queue.length) return []
        return queue.slice(start)
    }
    readonly property var recent: app.history || []

    component SectionTitle: RowLayout {
        id: titleRoot
        property string text: ""
        property string iconPath: ""
        Layout.fillWidth: true
        spacing: 6
        VectorIcon {
            width: 12
            height: 12
            iconColor: Theme.accent
            pathData: titleRoot.iconPath
        }
        Text {
            Layout.fillWidth: true
            text: titleRoot.text
            color: Theme.textDim
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.letterSpacing: 1.3
        }
    }

    component TrackLine: Rectangle {
        id: line
        property var track: ({})
        property int number: -1
        property bool current: false
        property string trailing: ""
        signal jump()
        signal removeRequested()

        Layout.fillWidth: true
        height: 52
        radius: Theme.radiusSm
        color: line.current ? Theme.surfaceActive
                            : (lineHover.hovered ? Theme.surfaceHover : "transparent")
        activeFocusOnTab: true

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 9

            Text {
                visible: line.number > 0
                Layout.preferredWidth: 14
                horizontalAlignment: Text.AlignRight
                text: line.number > 0 ? String(line.number) : ""
                color: Theme.textDim
                font.pixelSize: 11
                font.features: ({ "tnum": 1 })
            }

            CoverArt {
                Layout.preferredWidth: 36
                Layout.preferredHeight: 36
                cornerRadius: 5
                animated: false
                source: line.track.artworkUrl || line.track.artworkSmallUrl || ""
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: line.track.title || line.track.name || ""
                    color: line.current ? Theme.accentText : Theme.text
                    font.pixelSize: 13
                    font.weight: line.current ? Font.DemiBold : Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: line.track.artist || line.track.subtitle || ""
                    color: Theme.textMuted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }

            IconButton {
                id: actionBtn
                visible: line.trailing !== "" && (lineHover.hovered || line.activeFocus || actionBtn.activeFocus)
                implicitWidth: 24
                implicitHeight: 24
                iconSize: 12
                iconPath: line.trailing
                accessibleName: "Remove from recently played"
                onClicked: line.removeRequested()
            }

            RowLayout {
                visible: line.current
                spacing: 4
                VectorIcon {
                    width: 11
                    height: 11
                    iconColor: Theme.accent
                    pathData: Icons.iconEqualizer
                }
                Text {
                    text: "Playing"
                    color: Theme.accentText
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
        }

        HoverHandler { id: lineHover }
        MouseArea {
            anchors.fill: parent
            // Leave the trailing button reachable: the row handler sits above
            // the layout, so it must stop short of the button's 24 px slot.
            anchors.rightMargin: actionBtn.visible ? 32 : 0
            cursorShape: Qt.PointingHandCursor
            onClicked: line.jump()
        }

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                line.jump()
                event.accepted = true
            }
        }

        FocusRing { target: line; targetRadius: line.radius }
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        contentWidth: width
        contentHeight: col.implicitHeight + 24
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        ColumnLayout {
            id: col
            x: 8
            y: 8
            width: Math.max(0, parent.width - 16)
            spacing: 6

            // NOW PLAYING -----------------------------------------------------
            SectionTitle { text: "NOW PLAYING"; iconPath: Icons.iconEqualizer }

            TrackLine {
                visible: app.hasActiveTrack
                current: true
                track: app.currentTrack
                onJump: app.togglePlayPause()
            }

            RowLayout {
                visible: !app.hasActiveTrack
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 6
                VectorIcon {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 2
                    width: 13
                    height: 13
                    iconColor: Theme.textDim
                    pathData: Icons.iconInfo
                }
                Text {
                    Layout.fillWidth: true
                    text: "Nothing playing."
                    color: Theme.textMuted
                    font.pixelSize: 13
                }
            }

            Item { Layout.preferredHeight: 6 }

            // UP NEXT ---------------------------------------------------------
            RowLayout {
                Layout.fillWidth: true
                SectionTitle { Layout.fillWidth: true; text: "UP NEXT"; iconPath: Icons.iconList }
                Text {
                    visible: root.upNext.length > 0
                    text: root.upNext.length
                    color: Theme.textDim
                    font.pixelSize: 11
                }
            }

            Repeater {
                model: root.upNext
                delegate: TrackLine {
                    track: modelData || ({})
                    number: app.queueIndex + 2 + index
                    trailing: Icons.iconClose
                    onJump: app.jumpToQueueIndex(app.queueIndex + 1 + index)
                    onRemoveRequested: app.removeFromQueue(app.queueIndex + 1 + index)
                }
            }

            RowLayout {
                visible: root.upNext.length === 0
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 6
                VectorIcon {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 2
                    width: 13
                    height: 13
                    iconColor: Theme.textDim
                    pathData: app.stationMode ? Icons.iconRadio : Icons.iconList
                }
                Text {
                    Layout.fillWidth: true
                    text: app.stationMode ? "The station picks the next tracks as it goes."
                                          : "Nothing queued after this track."
                    color: Theme.textMuted
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
            }

            Item { Layout.preferredHeight: 10 }

            // RECENTLY PLAYED -------------------------------------------------
            RowLayout {
                Layout.fillWidth: true
                SectionTitle { Layout.fillWidth: true; text: "RECENTLY PLAYED"; iconPath: Icons.iconHistory }

                Rectangle {
                    id: clearHistoryBtn
                    visible: root.recent.length > 0
                    implicitWidth: clearHistoryRow.implicitWidth + 14
                    height: 22
                    radius: 5
                    color: clearHistoryHover.hovered || clearHistoryBtn.activeFocus
                           ? Theme.surfaceHover : "transparent"
                    activeFocusOnTab: visible

                    RowLayout {
                        id: clearHistoryRow
                        anchors.centerIn: parent
                        spacing: 4
                        VectorIcon {
                            width: 11
                            height: 11
                            iconColor: clearHistoryHover.hovered || clearHistoryBtn.activeFocus
                                       ? Theme.accentText : Theme.textDim
                            pathData: Icons.iconTrash
                        }
                        Text {
                            text: "Clear"
                            color: clearHistoryHover.hovered || clearHistoryBtn.activeFocus
                                   ? Theme.text : Theme.textDim
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                    }

                    HoverHandler { id: clearHistoryHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.clearHistory()
                    }
                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            app.clearHistory()
                            event.accepted = true
                        }
                    }
                    FocusRing { target: clearHistoryBtn; targetRadius: clearHistoryBtn.radius }
                }
            }

            Repeater {
                model: root.recent
                delegate: TrackLine {
                    track: modelData || ({})
                    current: !!(modelData && app.currentTrack.id
                                && app.currentTrack.id === modelData.id)
                    onJump: app.playTrackMap(modelData)
                }
            }

            RowLayout {
                visible: root.recent.length === 0
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 6
                VectorIcon {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 2
                    width: 13
                    height: 13
                    iconColor: Theme.textDim
                    pathData: Icons.iconHistory
                }
                Text {
                    Layout.fillWidth: true
                    text: "Nothing played yet."
                    color: Theme.textMuted
                    font.pixelSize: 13
                }
            }
        }
    }
}
