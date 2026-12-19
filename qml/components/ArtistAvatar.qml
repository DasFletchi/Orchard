import QtQuick
import "../theme"

/// Round artist portrait. The art provider cuts the image into a circle, so
/// the transparent corners come from the provider and need no shader or
/// Canvas workaround. Without artwork a glyph or initial shows instead of an
/// album cover.
Item {
    id: root
    property string source: ""
    property string fallbackText: ""

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: Theme.surface
    }

    Image {
        id: portrait
        anchors.fill: parent
        visible: status === Image.Ready
        source: root.source !== "" ? ("image://art/round:" + root.source) : ""
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        sourceSize: Qt.size(Math.min(640, Math.max(64, width * 2)),
                            Math.min(640, Math.max(64, height * 2)))
        opacity: status === Image.Ready ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 160 } }
    }

    VectorIcon {
        anchors.centerIn: parent
        visible: portrait.status !== Image.Ready && root.fallbackText === ""
        width: Math.min(parent.width, parent.height) * 0.38
        height: width
        iconColor: Theme.textDim
        pathData: Icons.iconUser
    }

    Text {
        anchors.centerIn: parent
        visible: portrait.status !== Image.Ready && root.fallbackText !== ""
        text: root.fallbackText
        color: Theme.textMuted
        font.pixelSize: Math.min(parent.width, parent.height) * 0.36
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    // Hairline ring above the image, same radius as the base circle.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: 1
        border.color: Theme.borderSubtle
    }
}
