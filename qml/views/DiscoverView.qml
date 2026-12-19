import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

Flickable {
    id: root
    signal stationPlayed(var station)
    signal categoryOpened(var category)
    signal loginRequested()

    contentWidth: width
    contentHeight: col.implicitHeight + 48
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: AppScrollBar { orientation: Qt.Vertical }

    readonly property int categoryColumns: Math.max(2, Math.floor((width - 48) / 220))
    readonly property int categoryWidth: Math.floor(
        (width - 48 - (categoryColumns - 1) * 12) / categoryColumns)

    ColumnLayout {
        id: col
        x: 24
        y: 24
        width: root.width - 48
        spacing: 24

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Text {
                Layout.fillWidth: true
                text: "Discover"
                color: Theme.text
                font.pixelSize: 22
                font.weight: Font.Bold
            }
            Text {
                Layout.fillWidth: true
                text: "Stations and Categories"
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }

        SignInBanner {
            visible: !app.signedIn
            body: "You need an Apple Music account for personalized stations."
            onLoginRequested: root.loginRequested()
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 7
                Text {
                    Layout.fillWidth: true
                    text: "Stations"
                    color: Theme.text
                    font.pixelSize: 17
                    font.weight: Font.Bold
                }
                Text {
                    visible: app.stationsLoading
                    text: "Loading…"
                    color: Theme.textMuted
                    font.pixelSize: 12
                }
            }

            Text {
                visible: !app.signedIn
                Layout.fillWidth: true
                text: "Stations appear after signing in."
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }

            Text {
                visible: app.signedIn && !app.stationsLoading && !app.stationsError
                         && app.stations.length === 0
                Layout.fillWidth: true
                text: "No stations available."
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }

            Text {
                visible: app.stationsError
                Layout.fillWidth: true
                text: "Failed to load stations."
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }

            CollectionShelf {
                title: ""
                collections: app.stations
                onCollectionOpened: (s) => root.stationPlayed(s)
                onCollectionPlayNow: (s) => root.stationPlayed(s)
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 7
                Text {
                    Layout.fillWidth: true
                    text: "Categories"
                    color: Theme.text
                    font.pixelSize: 17
                    font.weight: Font.Bold
                }
                Text {
                    visible: app.categoriesLoading && app.categories.length > 0
                    text: "Updating…"
                    color: Theme.textMuted
                    font.pixelSize: 12
                }
            }

            Grid {
                visible: app.categoriesLoading && app.categories.length === 0
                Layout.fillWidth: true
                columns: root.categoryColumns
                columnSpacing: 12
                rowSpacing: 12

                Repeater {
                    model: root.categoryColumns * 2
                    delegate: SkeletonBlock {
                        width: root.categoryWidth
                        height: 88
                        cornerRadius: Theme.radiusMd
                    }
                }
            }

            Grid {
                visible: app.categories.length > 0
                Layout.fillWidth: true
                columns: root.categoryColumns
                columnSpacing: 12
                rowSpacing: 12

                Repeater {
                    model: app.categories
                    delegate: CategoryCard {
                        width: root.categoryWidth
                        category: modelData
                        colorIndex: index
                        onOpened: root.categoryOpened(modelData)
                    }
                }
            }

            Text {
                visible: app.categoriesError && app.categories.length === 0
                Layout.fillWidth: true
                text: "Failed to load categories."
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }

            Text {
                visible: !app.categoriesLoading && !app.categoriesError
                         && app.categories.length === 0
                Layout.fillWidth: true
                text: "No categories available."
                color: Theme.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
        }

        Rectangle {
            id: discoverRetry
            visible: app.stationsError || app.categoriesError
            implicitWidth: discoverRetryRow.implicitWidth + 28
            height: 32
            radius: Theme.radiusSm
            color: discoverRetryHover.hovered ? Theme.surfaceHover : Theme.surface
            border.width: 1
            border.color: Theme.border
            activeFocusOnTab: true

            RowLayout {
                id: discoverRetryRow
                anchors.centerIn: parent
                spacing: 6
                Text {
                    id: discoverRetryText
                    text: "Retry"
                    color: Theme.text
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
            }
            HoverHandler { id: discoverRetryHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: app.loadDiscover()
            }
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                        || event.key === Qt.Key_Space) {
                    app.loadDiscover()
                    event.accepted = true
                }
            }
            FocusRing { target: discoverRetry; targetRadius: discoverRetry.radius }
        }
    }
}
