import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import "theme"
import "components"
import "views"

Window {
    id: win
    width: 1120
    height: 740
    minimumWidth: 420
    minimumHeight: 440
    visible: true
    color: Theme.bg
    title: app.hasActiveTrack
           ? (app.currentTrack.title + " — " + app.currentTrack.artist + " · Orchard")
           : "Orchard"

    // Responsive breakpoints:
    // isTiny    -> ~1/8 display (< 560px)
    // isCompact -> ~1/4 display (560..919px)
    // isWide    -> desktop (>= 920px)
    readonly property bool isTiny: width < 560
    readonly property bool isCompact: width >= 560 && width < 920
    readonly property bool isWide: width >= 920

    property string currentPage: "library"   // "library" | "discover" | "songs" | "album" | "search"
    property var navHistory: []
    property string drawerTab: ""            // "" | "lyrics" | "queue"
    property bool enjoyMode: false
    property bool settingsOpen: false
    property bool miniMode: false

    Component.onCompleted: {
        app.bootstrap()
    }

    Connections {
        target: app
        function onRaiseRequested() {
            win.show()
            win.raise()
            win.requestActivate()
        }
        function onQuitRequested() {
            Qt.quit()
        }
        function onAuthChanged() {
            if (app.signedIn && win.currentPage === "discover" && app.recentLibrary.length === 0) {
                win.currentPage = "library"
            }
        }
    }

    onClosing: (close) => {
        close.accepted = true
        Qt.quit()
    }

    function navigateTo(page) {
        if (page === "discover" && app.chartAlbums.length === 0) {
            app.loadDiscover()
        }
        if (page !== currentPage) {
            navHistory.push(currentPage)
            currentPage = page
        }
        enjoyMode = false
    }

    function navigateBack() {
        if (enjoyMode) {
            enjoyMode = false
            return
        }
        if (navHistory.length > 0) {
            currentPage = navHistory.pop()
        } else {
            currentPage = "library"
        }
    }

    function openCollectionItem(col) {
        if (!col || !col.id) return
        app.openCollection(col.id, !!col.isPlaylist, !!col.isLibrary)
        navigateTo("album")
    }

    function toggleDrawer(tab) {
        drawerTab = (drawerTab === tab) ? "" : tab
    }

    function toggleFullscreen() {
        if (win.visibility === Window.FullScreen) {
            win.showNormal()
        } else {
            win.showFullScreen()
        }
    }

    function setMiniMode(enabled) {
        miniMode = enabled
        if (enabled) {
            win.hide()
            miniPlayer.show()
            miniPlayer.raise()
        } else {
            miniPlayer.hide()
            win.show()
            win.raise()
        }
    }

    // Global Keyboard Shortcuts
    Shortcut { sequence: "Ctrl+K"; onActivated: searchBox.forceActiveFocus() }
    Shortcut { sequence: "/"; enabled: !searchBox.activeFocus; onActivated: searchBox.forceActiveFocus() }
    Shortcut { sequence: "Space"; enabled: !searchBox.activeFocus && !settingsOpen; onActivated: app.togglePlayPause() }
    Shortcut { sequence: "Ctrl+L"; onActivated: toggleDrawer("lyrics") }
    Shortcut { sequence: "Ctrl+Q"; onActivated: toggleDrawer("queue") }
    Shortcut { sequence: "Ctrl+E"; onActivated: enjoyMode = !enjoyMode }
    Shortcut { sequence: "F11"; onActivated: toggleFullscreen() }
    Shortcut { sequence: "Ctrl+M"; onActivated: setMiniMode(!miniMode) }
    Shortcut { sequence: "Escape"; onActivated: {
        if (settingsOpen) settingsOpen = false
        else if (enjoyMode) enjoyMode = false
        else if (drawerTab !== "" && !isWide) drawerTab = ""
        else if (win.visibility === Window.FullScreen) win.showNormal()
    }}

    MiniPlayerWindow {
        id: miniPlayer
        visible: false
        onRestoreMainRequested: win.setMiniMode(false)
        onClosing: {
            if (win.miniMode) win.setMiniMode(false)
        }
    }

    // MAIN SHELL
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Content Area (hidden when Enjoy Mode takes full stage)
        Item {
            id: stageArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            z: 1

            RowLayout {
                anchors.fill: parent
                spacing: 0

                // Left Sidebar (full 212px on wide, 56px icon rail on 1/4 width, hidden on 1/8 tiny)
                Sidebar {
                    visible: !win.isTiny && !win.enjoyMode
                    Layout.fillHeight: true
                    Layout.preferredWidth: win.isCompact ? 56 : 212
                    compactRail: win.isCompact
                    activeNav: win.currentPage === "album" ? "library" : win.currentPage
                    onNavSelected: (navId) => win.navigateTo(navId)
                    onPlaylistOpened: (col) => win.openCollectionItem(col)
                    onSettingsClicked: win.settingsOpen = true
                }

                // Center Column: Header Bar + Optional Tiny Top Strip + Active Page
                ColumnLayout {
                    visible: !win.enjoyMode
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 0

                    // Slim Top Toolbar
                    Rectangle {
                        Layout.fillWidth: true
                        height: 46
                        color: Theme.bg

                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1
                            color: Theme.borderSubtle
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 8

                            IconButton {
                                iconSize: 15
                                iconPath: "M15 18l-6-6 6-6"
                                onClicked: win.navigateBack()
                            }

                            // Instant Search Input
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.maximumWidth: win.isTiny ? 9999 : 340
                                height: 30
                                radius: Theme.radiusSm
                                color: Theme.surface
                                border.width: 1
                                border.color: searchBox.activeFocus ? Theme.accent : Theme.border

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 9
                                    anchors.rightMargin: 8
                                    spacing: 6

                                    VectorIcon {
                                        width: 13
                                        height: 13
                                        iconColor: Theme.textDim
                                        pathData: "M11 19a8 8 0 1 0 0-16 8 8 0 0 0 0 16z M21 21l-4.3-4.3"
                                    }

                                    TextInput {
                                        id: searchBox
                                        Layout.fillWidth: true
                                        color: Theme.text
                                        font.pixelSize: 13
                                        clip: true
                                        selectByMouse: true
                                        onTextChanged: {
                                            searchDebounce.restart()
                                        }
                                        Keys.onEscapePressed: {
                                            text = ""
                                            focus = false
                                        }

                                        Text {
                                            anchors.fill: parent
                                            verticalAlignment: Text.AlignVCenter
                                            visible: searchBox.text === ""
                                            text: win.isTiny ? "Suchen…" : "Titel, Alben, Playlists suchen… (Ctrl+K)"
                                            color: Theme.textDim
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }

                                    IconButton {
                                        visible: searchBox.text !== ""
                                        implicitWidth: 20
                                        implicitHeight: 20
                                        iconSize: 11
                                        iconPath: "M18 6L6 18 M6 6l12 12"
                                        onClicked: {
                                            searchBox.text = ""
                                            app.search("")
                                            win.navigateBack()
                                        }
                                    }
                                }
                            }

                            Timer {
                                id: searchDebounce
                                interval: 220
                                onTriggered: {
                                    if (searchBox.text.trim() !== "") {
                                        app.search(searchBox.text)
                                        if (win.currentPage !== "search") win.navigateTo("search")
                                    } else if (win.currentPage === "search") {
                                        win.navigateBack()
                                    }
                                }
                            }

                            Item { visible: !win.isTiny; Layout.fillWidth: true }

                            IconButton {
                                visible: !win.isTiny
                                iconSize: 15
                                iconPath: "M21 12a9 9 0 1 1-2.64-6.36 M21 3v6h-6"
                                onClicked: app.refreshAll()
                            }

                            IconButton {
                                visible: win.isTiny
                                iconSize: 15
                                iconPath: "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.85 1 1.51 1H21a2 2 0 1 1 0 4h-.09c-.66 0-1.25.4-1.51 1z"
                                onClicked: win.settingsOpen = true
                            }
                        }
                    }

                    // Compact Tab Strip ONLY on 1/8 screen (< 560px)
                    Rectangle {
                        visible: win.isTiny
                        Layout.fillWidth: true
                        height: 36
                        color: Theme.sidebar

                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1
                            color: Theme.borderSubtle
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 6

                            Repeater {
                                model: [
                                    { id: "library", label: "Mediathek" },
                                    { id: "songs", label: "Titel" },
                                    { id: "discover", label: "Entdecken" }
                                ]
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    height: 26
                                    radius: 5
                                    readonly property bool act: win.currentPage === modelData.id
                                    color: act ? Theme.surfaceActive : "transparent"
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: act ? Theme.text : Theme.textMuted
                                        font.pixelSize: 12
                                        font.weight: act ? Font.DemiBold : Font.Medium
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.navigateTo(modelData.id)
                                    }
                                }
                            }
                        }
                    }

                    // Page Router
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        CollectionGridView {
                            anchors.fill: parent
                            visible: win.currentPage === "discover"
                            heading: "Entdecken & Charts"
                            subheading: app.storefront.toUpperCase()
                            collections: app.chartAlbums
                            tracks: app.chartTracks
                            showAuthBanner: true
                            onCollectionOpened: (c) => win.openCollectionItem(c)
                            onCollectionPlayNow: (c) => win.openCollectionItem(c)
                            onTrackPlayed: (l, i) => app.playTrackFromList(l, i)
                            onLoginRequested: app.loginWithApple()
                        }

                        CollectionGridView {
                            anchors.fill: parent
                            visible: win.currentPage === "library"
                            heading: "Zuletzt hinzugefügt"
                            subheading: app.signedIn ? (app.libraryAlbums.length + " Alben") : ""
                            collections: app.recentLibrary.length > 0 ? app.recentLibrary : app.libraryAlbums
                            tracks: []
                            showAuthBanner: true
                            onCollectionOpened: (c) => win.openCollectionItem(c)
                            onCollectionPlayNow: (c) => win.openCollectionItem(c)
                            onLoginRequested: app.loginWithApple()
                        }

                        SongsListView {
                            anchors.fill: parent
                            visible: win.currentPage === "songs"
                        }

                        AlbumDetailView {
                            anchors.fill: parent
                            visible: win.currentPage === "album"
                        }

                        SearchView {
                            anchors.fill: parent
                            visible: win.currentPage === "search"
                            onCollectionOpened: (c) => win.openCollectionItem(c)
                            onCollectionPlayNow: (c) => win.openCollectionItem(c)
                        }
                    }
                }

                // Docked Right Drawer on Wide Desktop (>= 920px)
                Rectangle {
                    visible: win.isWide && win.drawerTab !== "" && !win.enjoyMode
                    Layout.fillHeight: true
                    Layout.preferredWidth: 300
                    color: Theme.sidebar

                    Rectangle {
                        width: 1
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        color: Theme.border
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Drawer Tab Header
                        Rectangle {
                            Layout.fillWidth: true
                            height: 46
                            color: "transparent"
                            Rectangle {
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.right: parent.right
                                height: 1
                                color: Theme.borderSubtle
                            }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 10
                                spacing: 6

                                Rectangle {
                                    height: 26
                                    implicitWidth: lyrHdr.implicitWidth + 18
                                    radius: 5
                                    color: win.drawerTab === "lyrics" ? Theme.surfaceActive : "transparent"
                                    Text {
                                        id: lyrHdr
                                        anchors.centerIn: parent
                                        text: "Lyrics"
                                        color: win.drawerTab === "lyrics" ? Theme.text : Theme.textMuted
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.drawerTab = "lyrics"
                                    }
                                }

                                Rectangle {
                                    height: 26
                                    implicitWidth: queHdr.implicitWidth + 18
                                    radius: 5
                                    color: win.drawerTab === "queue" ? Theme.surfaceActive : "transparent"
                                    Text {
                                        id: queHdr
                                        anchors.centerIn: parent
                                        text: "Warteschlange"
                                        color: win.drawerTab === "queue" ? Theme.text : Theme.textMuted
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.drawerTab = "queue"
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                IconButton {
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    iconSize: 14
                                    iconPath: "M18 6L6 18 M6 6l12 12"
                                    onClicked: win.drawerTab = ""
                                }
                            }
                        }

                        LyricsPanel {
                            visible: win.drawerTab === "lyrics"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                        }
                        QueuePanel {
                            visible: win.drawerTab === "queue"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                        }
                    }
                }
            }

            // Overlay Sheet Drawer on Narrow / 1/4 Width (< 920px)
            Rectangle {
                visible: !win.isWide && win.drawerTab !== "" && !win.enjoyMode
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                width: Math.min(340, parent.width)
                color: Theme.sidebar
                border.width: 1
                border.color: Theme.border
                z: 20

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    Rectangle {
                        Layout.fillWidth: true
                        height: 44
                        color: Theme.surface
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 6
                            Text {
                                Layout.fillWidth: true
                                text: win.drawerTab === "lyrics" ? "Lyrics" : "Warteschlange"
                                color: Theme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            IconButton {
                                implicitWidth: 26
                                implicitHeight: 26
                                iconSize: 14
                                iconPath: "M18 6L6 18 M6 6l12 12"
                                onClicked: win.drawerTab = ""
                            }
                        }
                    }

                    LyricsPanel {
                        visible: win.drawerTab === "lyrics"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                    QueuePanel {
                        visible: win.drawerTab === "queue"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            // Spinning real vinyl disc peeking cleanly behind PlayerBar's top hairline
            Item {
                id: peekingVinyl
                visible: app.vinylEnabled && !win.enjoyMode && playerBar.visible
                readonly property int discSize: win.width < 680 ? Math.min(88, app.vinylSize) : app.vinylSize
                readonly property int peekPx: Math.round(discSize * 0.25)
                width: discSize
                height: discSize
                x: Math.round(playerBar.playButtonCenterX - width / 2)
                y: stageArea.height - peekPx
                z: 15

                Image {
                    anchors.fill: parent
                    source: "qrc:/qml/assets/vinyl-record.png"
                    sourceSize: Qt.size(256, 256)
                    smooth: true
                    mipmap: true
                    antialiasing: true
                    fillMode: Image.PreserveAspectFit

                    NumberAnimation on rotation {
                        from: 0
                        to: 360
                        duration: 4200
                        loops: Animation.Infinite
                        running: peekingVinyl.visible
                        paused: !app.isPlaying
                    }
                }
            }

            // Dedicated Fullscreen / Enjoy Listening Stage
            EnjoyModeView {
                anchors.fill: parent
                visible: win.enjoyMode
                z: 30
                onCloseRequested: win.enjoyMode = false
            }

            // Transient non-intrusive toast notification
            Rectangle {
                visible: app.statusMessage !== ""
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottomMargin: 14
                implicitWidth: Math.min(parent.width - 32, toastTxt.implicitWidth + 28)
                height: 34
                radius: Theme.radiusMd
                color: Theme.surfaceActive
                border.width: 1
                border.color: Theme.border
                z: 40

                Text {
                    id: toastTxt
                    anchors.centerIn: parent
                    width: parent.width - 20
                    horizontalAlignment: Text.AlignHCenter
                    text: app.statusMessage
                    color: Theme.text
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
        }

        // Persistent Bottom Player Bar (hidden inside Enjoy Mode since Enjoy Mode has its own hero controls)
        PlayerBar {
            id: playerBar
            z: 10
            visible: !win.enjoyMode
            Layout.fillWidth: true
            compactMode: win.width < 680
            drawerTab: win.drawerTab
            enjoyMode: win.enjoyMode
            onToggleLyrics: win.toggleDrawer("lyrics")
            onToggleQueue: win.toggleDrawer("queue")
            onToggleEnjoyMode: win.enjoyMode = !win.enjoyMode
            onToggleMiniPlayer: win.setMiniMode(true)
            onCoverClicked: win.enjoyMode = true
        }
    }

    SettingsModal {
        visible: win.settingsOpen
        onCloseRequested: win.settingsOpen = false
    }
}
