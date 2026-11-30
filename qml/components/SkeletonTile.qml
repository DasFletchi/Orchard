import QtQuick
import "../theme"

Item {
    id: root
    property int coverSize: 140
    width: coverSize
    height: coverSize + 44

    SkeletonBlock {
        width: parent.width
        height: root.coverSize
        cornerRadius: Theme.radiusMd
    }
    SkeletonBlock {
        y: root.coverSize + 12
        width: Math.round(parent.width * 0.72)
        height: 12
        cornerRadius: 4
    }
    SkeletonBlock {
        y: root.coverSize + 30
        width: Math.round(parent.width * 0.45)
        height: 10
        cornerRadius: 4
    }
}
