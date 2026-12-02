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
                text: "Entdecken"
                color: Theme.text
                font.pixelSize: 22
                font.weight: Font.Bold
            }
            Text {
                Layout.fillWidth: true
                text: "Sender und Kategorien"
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }

        SignInBanner {
            visible: !app.signedIn
            body: "Für persönliche Sender brauchst du ein Apple-Music-Konto."
            onLoginRequested: root.loginRequested()
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Sender"
                    color: Theme.text
                    font.pixelSize: 17
                    font.weight: Font.Bold
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: app.stationsLoading
                    text: "Wird geladen…"
                    color: Theme.textMuted
                    font.pixelSize: 12
                }
            }

            Text {
                visible: !app.signedIn
                Layout.fillWidth: true
                text: "Sender erscheinen nach der Anmeldung."
                color: Theme.textMuted
                font.pixelSize: 13
            }

            Text {
                visible: app.signedIn && !app.stationsLoading && !app.stationsError
                         && app.stations.length === 0
                Layout.fillWidth: true
                text: "Keine Sender verfügbar."
                color: Theme.textMuted
                font.pixelSize: 13
            }

            Text {
                visible: app.stationsError
                Layout.fillWidth: true
                text: "Sender konnten nicht geladen werden."
                color: Theme.textMuted
                font.pixelSize: 13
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
                Text {
                    text: "Kategorien"
                    color: Theme.text
                    font.pixelSize: 17
                    font.weight: Font.Bold
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: app.categoriesLoading && app.categories.length > 0
                    text: "Wird aktualisiert…"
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
                text: "Kategorien konnten nicht geladen werden."
                color: Theme.textMuted
                font.pixelSize: 13
            }

            Text {
                visible: !app.categoriesLoading && !app.categoriesError
                         && app.categories.length === 0
                Layout.fillWidth: true
                text: "Keine Kategorien verfügbar."
                color: Theme.textMuted
                font.pixelSize: 13
            }
        }

        Rectangle {
            id: discoverRetry
            visible: app.stationsError || app.categoriesError
            implicitWidth: discoverRetryText.implicitWidth + 28
            height: 32
            radius: Theme.radiusSm
            color: discoverRetryHover.hovered ? Theme.surfaceHover : Theme.surface
            border.width: 1
            border.color: Theme.border
            activeFocusOnTab: true

            Text {
                id: discoverRetryText
                anchors.centerIn: parent
                text: "Erneut versuchen"
                color: Theme.text
                font.pixelSize: 13
                font.weight: Font.Medium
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
