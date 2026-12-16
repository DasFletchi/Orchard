import QtQuick
import QtQuick.Layouts
import "../theme"

/// Like / don't-like control for one song or album. The state comes from the
/// single ratings map, so every surface showing the same item stays in sync.
RowLayout {
    id: root
    property var item: ({})
    property string kind: "track"     // "track" | "album"
    property int iconSize: 15
    spacing: 2

    // A library song and its catalog twin are one item for the user, so the
    // catalog id wins when the item carries one.
    readonly property string itemId: item
                                     ? String((item.catalogId || "") !== "" ? item.catalogId
                                                                              : (item.id || ""))
                                     : ""
    readonly property int rating: itemId !== ""
                                  ? (app.ratings[root.kind + ":" + itemId] || 0)
                                  : 0
    visible: itemId !== ""

    function apply(next) {
        if (itemId === "") return
        if (root.kind === "track") app.rateTrack(root.item, next)
        else app.rateAlbum(root.item, next)
    }

    IconButton {
        implicitWidth: root.iconSize + 14
        implicitHeight: root.iconSize + 14
        accessibleName: root.rating === 1 ? "Remove like" : "Like"
        active: root.rating === 1
        filled: root.rating === 1
        iconSize: root.iconSize
        iconPath: Icons.iconHeart
        onClicked: root.apply(root.rating === 1 ? 0 : 1)
    }

    IconButton {
        implicitWidth: root.iconSize + 14
        implicitHeight: root.iconSize + 14
        accessibleName: root.rating === -1 ? "Remove dislike" : "Dislike"
        active: root.rating === -1
        filled: root.rating === -1
        iconSize: root.iconSize
        iconPath: Icons.iconThumbDown
        onClicked: root.apply(root.rating === -1 ? 0 : -1)
    }
}
