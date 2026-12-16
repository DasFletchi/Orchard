import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Item {
    id: root
    property string heading: ""
    property string headingIcon: Icons.iconLibrary
    property string subheading: ""
    property string emptyText: ""
    property string loadErrorText: "Failed to load library."
    property var collections: []
    property bool showAuthBanner: false
    property bool loading: false
    property bool loadError: false

    signal collectionOpened(var collection)
    signal retryRequested()
    signal collectionPlayNow(var collection)
    signal loginRequested()

    readonly property int contentMargin: 24
    readonly property int contentGap: 24
    readonly property int contentWidth: Math.max(0, width - contentMargin * 2)
    readonly property int cols: Math.max(2, Math.floor(contentWidth / 168))
    readonly property int tileW: Math.max(96, Math.floor((contentWidth - (cols - 1) * 16) / cols))

    // The old Flickable + Grid had to instantiate every tile (and every
    // artwork request) up front. A ListView only creates the rows near the
    // viewport, and recycles them while flicking. Each model entry is one
    // visual row of at most `cols` tiles.
    readonly property var collectionRows: {
        const src = collections || []
        const rows = []
        for (let i = 0; i < src.length; i += cols)
            rows.push(src.slice(i, i + cols))
        return rows
    }

    ListView {
        id: list
        // Keep the viewport full-page (old Flickable behaviour): the scrollbar
        // stays in the 24 px gutter and wheel events over the margins scroll.
        // Only the content is inset, not the scroll surface.
        anchors.fill: parent
        clip: true
        topMargin: root.contentMargin
        bottomMargin: root.contentMargin
        leftMargin: root.contentMargin
        rightMargin: root.contentMargin
        model: root.collectionRows
        spacing: root.contentGap
        cacheBuffer: 400
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

        // ListView spacing does not add a gap after the header, so the header
        // carries the same gap as bottom padding itself.
        header: Item {
            width: list.width - root.contentMargin * 2
            height: headerColumn.implicitHeight + root.contentGap

            ColumnLayout {
                id: headerColumn
                width: parent.width
                height: implicitHeight
                spacing: root.contentGap

                // Clean Apple Music login callout when not signed in.
                SignInBanner {
                    visible: root.showAuthBanner && !app.signedIn
                    onLoginRequested: root.loginRequested()
                }

                // Heading
                RowLayout {
                    visible: root.collections.length > 0 || root.heading !== ""
                    Layout.fillWidth: true
                    spacing: 12
                    IconBadge {
                        size: 38
                        iconSize: 19
                        iconPath: root.headingIcon
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.heading
                        color: Theme.text
                        font.pixelSize: 22
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: root.subheading !== ""
                        text: root.subheading
                        color: Theme.textMuted
                        font.pixelSize: 13
                    }
                }

                // Loading skeletons instead of a blank page on first library sync.
                RowLayout {
                    visible: root.loading && root.collections.length === 0
                    spacing: 6
                    VectorIcon {
                        width: 13
                        height: 13
                        iconColor: Theme.textMuted
                        pathData: Icons.iconRefresh
                    }
                    Text {
                        text: "Loading…"
                        color: Theme.textMuted
                        font.pixelSize: 13
                    }
                }

                Grid {
                    visible: root.loading && root.collections.length === 0
                    Layout.fillWidth: true
                    columns: root.cols
                    columnSpacing: 16
                    rowSpacing: 24

                    Repeater {
                        model: root.cols * 2
                        delegate: SkeletonTile { coverSize: root.tileW }
                    }
                }
            }
        }

        delegate: Item {
            width: list.width - root.contentMargin * 2
            height: root.tileW + 44

            Row {
                width: parent.width
                spacing: 16

                Repeater {
                    model: modelData
                    delegate: AlbumCard {
                        collection: modelData
                        coverSize: root.tileW
                        onOpened: root.collectionOpened(modelData)
                        onPlayNow: root.collectionPlayNow(modelData)
                    }
                }
            }
        }

        footer: ColumnLayout {
            width: list.width - root.contentMargin * 2
            spacing: root.contentGap

            ColumnLayout {
                visible: root.loadError && root.collections.length === 0
                Layout.fillWidth: true
                Layout.topMargin: 8
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 7
                    VectorIcon {
                        Layout.alignment: Qt.AlignTop
                        Layout.topMargin: 2
                        width: 14
                        height: 14
                        iconColor: Theme.warning
                        pathData: Icons.iconAlert
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.loadErrorText
                        color: Theme.textMuted
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                }

                Rectangle {
                    id: libraryRetry
                    implicitWidth: libraryRetryRow.implicitWidth + 28
                    height: 32
                    radius: Theme.radiusSm
                    color: libraryRetryHover.hovered ? Theme.surfaceHover : Theme.surface
                    border.width: 1
                    border.color: Theme.border
                    activeFocusOnTab: true

                    RowLayout {
                        id: libraryRetryRow
                        anchors.centerIn: parent
                        spacing: 6
                        VectorIcon {
                            width: 13
                            height: 13
                            iconColor: Theme.accentText
                            pathData: Icons.iconRefresh
                        }
                        Text {
                            id: libraryRetryTxt
                            text: "Retry"
                            color: Theme.text
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                    }
                    HoverHandler { id: libraryRetryHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.retryRequested()
                    }
                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            root.retryRequested()
                            event.accepted = true
                        }
                    }
                    FocusRing { target: libraryRetry; targetRadius: libraryRetry.radius }
                }
            }

            RowLayout {
                visible: root.emptyText !== ""
                         && root.collections.length === 0
                         && !root.loadError
                         && !root.loading
                Layout.fillWidth: true
                Layout.topMargin: 8
                spacing: 8
                VectorIcon {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: 2
                    width: 15
                    height: 15
                    iconColor: Theme.accent
                    pathData: root.headingIcon
                }
                Text {
                    Layout.fillWidth: true
                    text: root.emptyText
                    color: Theme.textMuted
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
