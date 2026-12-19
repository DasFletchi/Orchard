import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import "theme"
import "components"
import "views"

Window {
    id: win
    // Theme is a singleton, so bind the selected accent palette once here.
    Binding { target: Theme; property: "accent"; value: app.accent }
    Binding { target: Theme; property: "accentText"; value: app.accentText }
    Binding { target: Theme; property: "accentFill"; value: app.accentFill }
    Binding { target: Theme; property: "accentFillHover"; value: app.accentFillHover }
    Binding { target: Theme; property: "focusRing"; value: app.focusRing }
    width: 1120
    height: 740
    minimumWidth: 420
    minimumHeight: 440
    visible: true
    color: Theme.bg
    title: app.hasActiveTrack
           ? ("Orchard: " + app.currentTrack.title + " – " + app.currentTrack.artist)
           : "Orchard"

    // Responsive breakpoints:
    // isTiny    -> ~1/8 display (< 560px)
    // isCompact -> ~1/4 display (560..919px)
    // isWide    -> desktop (>= 920px)
    readonly property bool isTiny: width < 560
    readonly property bool isCompact: width >= 560 && width < 920
    readonly property bool isWide: width >= 920

    property string currentPage: "library"   // "library" | "discover" | "songs" | "liked" | "artist" | "album" | "category" | "search"
    property var navHistory: []
    property string drawerTab: ""            // "" | "lyrics" | "listening"
    property bool enjoyMode: false
    property bool settingsOpen: false
    property bool miniMode: false

    // Pages are created on first use and then stay alive, so revisiting one
    // keeps its scroll position. Only the library is built at launch.
    property bool discoverPageLoaded: false
    property bool songsPageLoaded: false
    property bool albumPageLoaded: false
    property bool categoryPageLoaded: false
    property bool searchPageLoaded: false
    property bool likedPageLoaded: false
    property bool artistPageLoaded: false
    property bool enjoyLoaded: false
    property bool settingsLoaded: false

    onCurrentPageChanged: {
        if (currentPage === "discover") discoverPageLoaded = true
        else if (currentPage === "songs") songsPageLoaded = true
        else if (currentPage === "album") albumPageLoaded = true
        else if (currentPage === "category") categoryPageLoaded = true
        else if (currentPage === "search") searchPageLoaded = true
        else if (currentPage === "liked") likedPageLoaded = true
        else if (currentPage === "artist") artistPageLoaded = true
    }
    onEnjoyModeChanged: if (enjoyMode) enjoyLoaded = true
    onSettingsOpenChanged: if (settingsOpen) settingsLoaded = true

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
            // Account switch / sign-out clears the search state in C++ too;
            // keep the visible input from re-issuing the old query.
            if (app.searchQuery === "" && searchBox.text !== "") {
                searchBox.text = ""
                if (win.currentPage === "search") {
                    win.navHistory = []
                    win.currentPage = "library"
                }
            }

            // Account switch / sign-out clears the collection; never leave an
            // empty album page (or Enjoy Mode without a track) behind.
            if (win.currentPage === "album" && (app.activeCollection.id || "") === "") {
                win.navHistory = []
                win.currentPage = "library"
            }
            if (win.enjoyMode && !app.hasActiveTrack) win.enjoyMode = false

            if (win.currentPage === "discover") app.loadDiscover()
        }
    }

    onClosing: (close) => {
        close.accepted = true
        Qt.quit()
    }

    function goHome() {
        navHistory = []
        currentPage = "library"
        enjoyMode = false
    }

    function navigateTo(page) {
        if (page === "discover") app.loadDiscover()
        if (page !== currentPage) {
            // Reassign instead of mutating: QML does not notify bindings for
            // Array.push/pop, which used to leave the back button disabled.
            navHistory = navHistory.concat([currentPage])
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
            const previous = navHistory[navHistory.length - 1]
            navHistory = navHistory.slice(0, navHistory.length - 1)
            currentPage = previous
        } else {
            currentPage = "library"
        }
    }

    function openCollectionItem(col) {
        if (!col || !col.id) return
        app.openCollection(col.id, !!col.isPlaylist, !!col.isLibrary)
        navigateTo("album")
    }

    function openCategory(category) {
        if (!category || !category.id) return
        app.openCategory(category)
        navigateTo("category")
    }

    function openArtist(name) {
        if (!name) return
        app.openArtist(name)
        // Artist pages have no index page of their own. Opening another artist
        // from inside one replaces the profile in place, so Back still returns
        // to the album, search result or list the first page came from.
        if (currentPage !== "artist") navigateTo("artist")
    }

    function toggleDrawer(tab) {
        drawerTab = (drawerTab === tab) ? "" : tab
    }

    function startSignIn() {
        if (app.authHelperAvailable) {
            app.loginWithApple()
        } else {
            settingsOpen = true
        }
    }

    function toggleFullscreen() {
        if (win.visibility === Window.FullScreen) {
            win.showNormal()
        } else {
            win.showFullScreen()
        }
    }

    // A lazy page is a Loader focus scope, so it owns active focus when no
    // button inside it is focused. Space should still toggle playback there,
    // but must stay out of the way of focused buttons and text fields.
    function pageSurfaceHasFocus() {
        const f = win.activeFocusItem
        return f === null || f === win.contentItem
                || f === discoverLoader || f === songsLoader || f === albumLoader
                || f === categoryLoader || f === searchLoader || f === enjoyLoader
                || f === artistLoader || f === likedLoader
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
    Shortcut { sequence: "Ctrl+K"; enabled: !settingsOpen; onActivated: searchBox.forceActiveFocus() }
    Shortcut { sequence: "/"; enabled: !searchBox.activeFocus && !settingsOpen; onActivated: searchBox.forceActiveFocus() }
    Shortcut {
        sequence: "Space"
        // Only when no interactive control owns the keyboard; otherwise Space
        // would activate a focused button and toggle playback at the same time.
        enabled: !searchBox.activeFocus && !settingsOpen && win.pageSurfaceHasFocus()
        onActivated: app.togglePlayPause()
    }
    Shortcut { sequence: "Ctrl+L"; enabled: !settingsOpen; onActivated: toggleDrawer("lyrics") }
    Shortcut { sequence: "Ctrl+Q"; enabled: !settingsOpen; onActivated: toggleDrawer("listening") }
    Shortcut { sequence: "Ctrl+E"; enabled: !settingsOpen; onActivated: enjoyMode = !enjoyMode }
    Shortcut { sequence: "F11"; enabled: !settingsOpen; onActivated: toggleFullscreen() }
    Shortcut { sequence: "Ctrl+M"; enabled: !settingsOpen; onActivated: setMiniMode(!miniMode) }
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
        // Settings is modal: disabling the shell keeps keyboard focus inside it.
        enabled: !win.settingsOpen

        // Top Content Area (hidden when Enjoy Mode takes full stage)
        Item {
            id: stageArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            z: 1

            // Ambient tint from the current cover, under the page content.
            Rectangle {
                anchors.fill: parent
                opacity: app.hasActiveTrack && (app.currentTrack.bgColor || "") !== "" ? 0.10 : 0.0
                gradient: Gradient {
                    GradientStop {
                        position: 0.0
                        color: (app.currentTrack.bgColor || "") !== "" ? app.currentTrack.bgColor : Theme.bg
                    }
                    GradientStop { position: 0.88; color: Theme.bg }
                }
                Behavior on opacity { NumberAnimation { duration: 400 } }
            }

            RowLayout {
                anchors.fill: parent
                spacing: 0

                // Left Sidebar (full 212px on wide, 56px icon rail on 1/4 width, hidden on 1/8 tiny)
                Sidebar {
                    visible: !win.isTiny && !win.enjoyMode
                    Layout.fillHeight: true
                    Layout.preferredWidth: win.isCompact ? 56 : 212
                    compactRail: win.isCompact
                    activeNav: {
                        // An artist page belongs to no sidebar section.
                        if (win.currentPage === "artist") return ""
                        if (win.currentPage === "album" && win.navHistory.length > 0) {
                            const previous = win.navHistory[win.navHistory.length - 1]
                            if (previous === "category") return "discover"
                            return "library"
                        }
                        return win.currentPage === "category" ? "discover" : win.currentPage
                    }
                    onHomeClicked: win.goHome()
                    onNavSelected: (navId) => win.navigateTo(navId)
                    onPlaylistOpened: (col) => win.openCollectionItem(col)
                    onSettingsClicked: win.settingsOpen = true
                    onLoginClicked: win.startSignIn()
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
                        height: 48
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
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 8

                            IconButton {
                                iconSize: 15
                                iconPath: Icons.iconBack
                                accessibleName: "Go back"
                                enabled: win.navHistory.length > 0 || win.enjoyMode
                                onClicked: win.navigateBack()
                            }

                            // Instant Search Input
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.maximumWidth: win.isTiny ? 9999 : 340
                                height: 32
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
                                        pathData: Icons.iconSearch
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
                                        // Typing a full artist name and pressing
                                        // Enter goes straight to the artist page.
                                        Keys.onReturnPressed: {
                                            const query = text.trim().toLowerCase()
                                            if (query === "") return
                                            const hits = app.searchArtists || []
                                            for (let i = 0; i < hits.length; ++i) {
                                                if (String(hits[i].name || "").trim().toLowerCase() === query) {
                                                    win.openArtist(hits[i].name)
                                                    return
                                                }
                                            }
                                        }

                                        Text {
                                            anchors.fill: parent
                                            verticalAlignment: Text.AlignVCenter
                                            visible: searchBox.text === ""
                                            text: win.isTiny ? "Search…" : "Search songs, albums, artists… (Ctrl+K)"
                                            color: Theme.textDim
                                            font.pixelSize: 13
                                            elide: Text.ElideRight
                                        }
                                    }

                                    IconButton {
                                        visible: searchBox.text !== ""
                                        implicitWidth: 20
                                        implicitHeight: 20
                                        iconSize: 11
                                        iconPath: Icons.iconClose
                                        accessibleName: "Clear search"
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
                                iconPath: Icons.iconRefresh
                                accessibleName: "Refresh"
                                onClicked: win.currentPage === "discover" ? app.loadDiscover(true) : app.refreshAll()
                            }

                            IconButton {
                                visible: win.isTiny
                                iconSize: 15
                                iconPath: Icons.iconSettings
                                accessibleName: "Settings"
                                onClicked: win.settingsOpen = true
                            }
                        }
                    }

                    // Compact Tab Strip ONLY on 1/8 screen (< 560px)
                    Rectangle {
                        visible: win.isTiny
                        Layout.fillWidth: true
                        height: 40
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
                                    { id: "library", label: "Library", icon: Icons.iconLibrary },
                                    { id: "songs", label: "Songs", icon: Icons.iconSongs },
                                    { id: "liked", label: "Liked", icon: Icons.iconHeart },
                                    { id: "discover", label: "Discover", icon: Icons.iconDiscover }
                                ]
                                delegate: Rectangle {
                                    id: tabItem
                                    Layout.fillWidth: true
                                    height: 30
                                    radius: Theme.radiusSm
                                    readonly property bool act: win.currentPage === modelData.id
                                    color: act ? Theme.surfaceActive : (tabHover.hovered ? Theme.surfaceHover : "transparent")
                                    activeFocusOnTab: true
                                    RowLayout {
                                        anchors.centerIn: parent
                                        spacing: 5
                                        VectorIcon {
                                            width: 13
                                            height: 13
                                            iconColor: act ? Theme.accent : (tabItem.activeFocus ? Theme.text : Theme.textMuted)
                                            pathData: modelData.icon
                                        }
                                        Text {
                                            text: modelData.label
                                            color: act || tabItem.activeFocus ? Theme.text : Theme.textMuted
                                            font.pixelSize: 13
                                            font.weight: act ? Font.DemiBold : Font.Medium
                                        }
                                    }
                                    HoverHandler { id: tabHover }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.navigateTo(modelData.id)
                                    }
                                    Keys.onPressed: (event) => {
                                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                            win.navigateTo(modelData.id)
                                            event.accepted = true
                                        }
                                    }
                                    FocusRing { target: tabItem; targetRadius: tabItem.radius }
                                }
                            }
                        }
                    }

                    // Page Router
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Loader {
                            id: discoverLoader
                            anchors.fill: parent
                            active: win.discoverPageLoaded
                            visible: win.currentPage === "discover"
                            enabled: visible
                            focus: visible
                            source: "views/DiscoverView.qml"
                            onLoaded: {
                                item.stationPlayed.connect(function(s) { app.playRecommendation(s) })
                                item.categoryOpened.connect(function(c) { win.openCategory(c) })
                                item.loginRequested.connect(function() { win.startSignIn() })
                            }
                        }

                        CollectionGridView {
                            anchors.fill: parent
                            visible: win.currentPage === "library"
                            heading: "Recently Added"
                            subheading: app.signedIn ? (app.libraryAlbums.length + " albums") : ""
                            collections: app.recentLibrary.length > 0 ? app.recentLibrary : app.libraryAlbums
                            showAuthBanner: true
                            loading: app.libraryLoading
                            loadError: app.libraryError
                            emptyText: app.signedIn ? "Nothing in your library yet." : ""
                            onRetryRequested: app.refreshAll()
                            onCollectionOpened: (c) => win.openCollectionItem(c)
                            onCollectionPlayNow: (c) => app.playCollection(c, false)
                            onLoginRequested: win.startSignIn()
                        }

                        Loader {
                            id: songsLoader
                            anchors.fill: parent
                            active: win.songsPageLoaded
                            visible: win.currentPage === "songs"
                            enabled: visible
                            focus: visible
                            source: "views/SongsListView.qml"
                            onLoaded: item.artistOpened.connect(function(name) {
                                win.openArtist(name)
                            })
                        }

                        Loader {
                            id: albumLoader
                            anchors.fill: parent
                            active: win.albumPageLoaded
                            visible: win.currentPage === "album"
                            enabled: visible
                            focus: visible
                            source: "views/AlbumDetailView.qml"
                            onLoaded: item.artistOpened.connect(function(name) {
                                win.openArtist(name)
                            })
                        }

                        Loader {
                            id: likedLoader
                            anchors.fill: parent
                            active: win.likedPageLoaded
                            visible: win.currentPage === "liked"
                            enabled: visible
                            focus: visible
                            source: "views/LikedView.qml"
                            onLoaded: item.albumOpened.connect(function(col) {
                                win.openCollectionItem(col)
                            })
                        }

                        Loader {
                            id: artistLoader
                            anchors.fill: parent
                            active: win.artistPageLoaded
                            visible: win.currentPage === "artist"
                            enabled: visible
                            focus: visible
                            source: "views/ArtistView.qml"
                            onLoaded: item.albumOpened.connect(function(col) {
                                win.openCollectionItem(col)
                            })
                        }

                        Loader {
                            id: categoryLoader
                            anchors.fill: parent
                            active: win.categoryPageLoaded
                            visible: win.currentPage === "category"
                            enabled: visible
                            focus: visible
                            source: "views/CollectionGridView.qml"
                            onLoaded: {
                                item.heading = Qt.binding(function() { return app.activeCategory.name || "Category" })
                                item.headingIcon = Icons.iconGrid
                                item.subheading = "Playlists"
                                item.collections = Qt.binding(function() { return app.categoryPlaylists })
                                item.loading = Qt.binding(function() { return app.categoryLoading })
                                item.loadError = Qt.binding(function() { return app.categoryError })
                                item.loadErrorText = "Failed to load playlists."
                                item.emptyText = "No playlists in this category."
                                item.retryRequested.connect(function() { app.openCategory(app.activeCategory) })
                                item.collectionOpened.connect(function(c) { win.openCollectionItem(c) })
                                item.collectionPlayNow.connect(function(c) { app.playCollection(c, false) })
                            }
                        }

                        Loader {
                            id: searchLoader
                            anchors.fill: parent
                            active: win.searchPageLoaded
                            visible: win.currentPage === "search"
                            enabled: visible
                            // Typing in the top search field opens this page;
                            // taking focus here would stop the next keystroke.
                            focus: visible && !searchBox.activeFocus
                            source: "views/SearchView.qml"
                            onLoaded: {
                                item.collectionOpened.connect(function(c) { win.openCollectionItem(c) })
                                item.collectionPlayNow.connect(function(c) { app.playCollection(c, false) })
                                item.artistOpened.connect(function(name) { win.openArtist(name) })
                            }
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
                                    id: lyricsTab
                                    height: 30
                                    implicitWidth: lyrRow.implicitWidth + 20
                                    radius: Theme.radiusSm
                                    color: win.drawerTab === "lyrics" ? Theme.surfaceActive : "transparent"
                                    activeFocusOnTab: true
                                    RowLayout {
                                        id: lyrRow
                                        anchors.centerIn: parent
                                        spacing: 6
                                        VectorIcon {
                                            width: 13
                                            height: 13
                                            iconColor: win.drawerTab === "lyrics" || lyricsTab.activeFocus ? Theme.accent : Theme.textMuted
                                            pathData: Icons.iconLyrics
                                        }
                                        Text {
                                            id: lyrHdr
                                            text: "Lyrics"
                                            color: win.drawerTab === "lyrics" || lyricsTab.activeFocus ? Theme.text : Theme.textMuted
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.drawerTab = "lyrics"
                                    }
                                    Keys.onPressed: (event) => {
                                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                            win.drawerTab = "lyrics"
                                            event.accepted = true
                                        }
                                    }
                                    FocusRing { target: lyricsTab; targetRadius: lyricsTab.radius }
                                }

                                Rectangle {
                                    id: listeningTab
                                    height: 30
                                    implicitWidth: queRow.implicitWidth + 20
                                    radius: Theme.radiusSm
                                    color: win.drawerTab === "listening" ? Theme.surfaceActive : "transparent"
                                    activeFocusOnTab: true
                                    RowLayout {
                                        id: queRow
                                        anchors.centerIn: parent
                                        spacing: 6
                                        VectorIcon {
                                            width: 13
                                            height: 13
                                            iconColor: win.drawerTab === "listening" || listeningTab.activeFocus ? Theme.accent : Theme.textMuted
                                            pathData: Icons.iconListening
                                        }
                                        Text {
                                            id: queHdr
                                            text: "Listening"
                                            color: win.drawerTab === "listening" || listeningTab.activeFocus ? Theme.text : Theme.textMuted
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.drawerTab = "listening"
                                    }
                                    Keys.onPressed: (event) => {
                                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                                            win.drawerTab = "listening"
                                            event.accepted = true
                                        }
                                    }
                                    FocusRing { target: listeningTab; targetRadius: listeningTab.radius }
                                }

                                Item { Layout.fillWidth: true }

                                IconButton {
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    iconSize: 14
                                    iconPath: Icons.iconClose
                                    accessibleName: "Close panel"
                                    onClicked: win.drawerTab = ""
                                }
                            }
                        }

                        LyricsPanel {
                            visible: win.drawerTab === "lyrics"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                        }
                        ListeningPanel {
                            visible: win.drawerTab === "listening"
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
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7
                                VectorIcon {
                                    width: 14
                                    height: 14
                                    iconColor: Theme.accent
                                    pathData: win.drawerTab === "lyrics" ? Icons.iconLyrics : Icons.iconListening
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: win.drawerTab === "lyrics" ? "Lyrics" : "Listening"
                                    color: Theme.text
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                            }
                            IconButton {
                                implicitWidth: 26
                                implicitHeight: 26
                                iconSize: 14
                                iconPath: Icons.iconClose
                                accessibleName: "Close panel"
                                onClicked: win.drawerTab = ""
                            }
                        }
                    }

                    LyricsPanel {
                        visible: win.drawerTab === "lyrics"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                    ListeningPanel {
                        visible: win.drawerTab === "listening"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            // Glossy vinyl disc peeking from behind the player bar. The art
            // carries its own rim light and reflections; overlaying another
            // tint or ring washed the record out and made it read as a grey dome.
            Item {
                id: peekingVinyl
                // Reduced motion only stops the rotation: hiding the record made
                // the setting look broken on desktops that disable animations.
                visible: app.vinylEnabled && app.hasActiveTrack
                         && !win.enjoyMode && playerBar.visible
                readonly property int discSize: app.vinylSize
                // Show the upper 46% of the disc: enough for the rim light,
                // grooves and the top of the red label to read as a record.
                readonly property int peekPx: Math.round(discSize * 0.46)
                width: discSize
                height: discSize
                // Compact mode puts the transport at the right edge. Keep the
                // disc inside the stage there instead of clipping it.
                x: Math.round(Math.min(Math.max(8, playerBar.playButtonCenterX - width / 2),
                                       stageArea.width - width - 8))
                y: stageArea.height - peekPx
                z: 15

                // If the record art ever fails to load, a plain disc still shows
                // up, so the setting can never silently do nothing.
                Rectangle {
                    anchors.fill: parent
                    visible: vinylDisc.status !== Image.Ready
                    radius: width / 2
                    color: "#16171C"
                    border.width: Math.max(1, Math.round(width * 0.007))
                    border.color: "#33FFFFFF"
                }

                Image {
                    id: vinylDisc
                    anchors.fill: parent
                    source: "qrc:/qml/assets/vinyl-record.png"
                    sourceSize: Qt.size(512, 512)
                    smooth: true
                    mipmap: true
                    antialiasing: true
                    fillMode: Image.PreserveAspectFit

                    // The artwork's rim light and crescent reflections give the
                    // disc its gloss. Slow enough to read as a spinning record.
                    property real spinStart: 0

                    RotationAnimator on rotation {
                        from: vinylDisc.spinStart
                        to: vinylDisc.spinStart + 360
                        duration: 5600
                        loops: Animation.Infinite
                        running: peekingVinyl.visible && app.isPlaying && !app.reduceMotion
                        onStopped: vinylDisc.spinStart = vinylDisc.rotation % 360
                    }
                }
            }

            // Dedicated Fullscreen / Enjoy Listening Stage. The vinyl stage is
            // only built the first time it is opened, not for every launch.
            Loader {
                id: enjoyLoader
                anchors.fill: parent
                z: 30
                active: win.enjoyLoaded
                visible: win.enjoyMode
                enabled: visible
                focus: visible
                source: "views/EnjoyModeView.qml"
                onLoaded: item.closeRequested.connect(function() { win.enjoyMode = false })
            }

            // Transient non-intrusive toast notification. A refused license
            // names the id, the PSSH source and the CDM build, so the pill grows
            // with its text (up to three wrapped lines) instead of trimming the
            // one diagnostic the user can report.
            Rectangle {
                visible: app.statusMessage !== ""
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottomMargin: 14
                implicitWidth: toastRow.implicitWidth + 28
                implicitHeight: toastRow.implicitHeight + 18
                radius: Theme.radiusMd
                color: Theme.surfaceActive
                border.width: 1
                border.color: Theme.border
                z: 40

                TextMetrics {
                    id: toastMetrics
                    font: toastTxt.font
                    text: app.statusMessage
                }

                RowLayout {
                    id: toastRow
                    anchors.centerIn: parent
                    spacing: 8
                    VectorIcon {
                        Layout.alignment: Qt.AlignTop
                        Layout.topMargin: 2
                        width: 15
                        height: 15
                        iconColor: Theme.accent
                        pathData: Icons.iconInfo
                    }
                    Text {
                        id: toastTxt
                        width: Math.min(toastMetrics.advanceWidth, win.width - 88)
                        horizontalAlignment: Text.AlignLeft
                        text: app.statusMessage
                        color: Theme.text
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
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
            onToggleListening: win.toggleDrawer("listening")
            onToggleEnjoyMode: win.enjoyMode = !win.enjoyMode
            onToggleMiniPlayer: win.setMiniMode(true)
            onCoverClicked: win.enjoyMode = true
            onArtistClicked: (name) => win.openArtist(name)
        }
    }

    Loader {
        id: settingsLoader
        anchors.fill: parent
        active: win.settingsLoaded
        visible: win.settingsOpen
        enabled: visible
        focus: visible
        source: "components/SettingsModal.qml"
        onLoaded: item.closeRequested.connect(function() { win.settingsOpen = false })
    }
}
