import QtQuick
import "../theme"

/// Rounded blue tile that anchors a heading, section or callout with an icon.
Rectangle {
    id: root
    property string iconPath: ""
    property int size: 34
    property int iconSize: Math.round(size * 0.5)
    property color iconColor: Theme.accentText
    property color fillColor: Theme.accentSoft
    property color borderColor: Theme.accentBorder

    width: size
    height: size
    radius: Math.round(size * 0.3)
    color: fillColor
    border.width: 1
    border.color: borderColor

    VectorIcon {
        anchors.centerIn: parent
        width: root.iconSize
        height: root.iconSize
        iconColor: root.iconColor
        pathData: root.iconPath
    }
}
