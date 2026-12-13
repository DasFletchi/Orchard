import QtQuick
import QtQuick.Layouts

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
        Accessible.name: root.rating === 1 ? "Remove like" : "Like"
        active: root.rating === 1
        filled: root.rating === 1
        iconSize: root.iconSize
        iconPath: "M20.8 4.6a5.5 5.5 0 0 0-7.8 0L12 5.7l-1-1.1a5.5 5.5 0 0 0-7.8 7.8l1 1.1L12 21l7.8-7.5 1-1.1a5.5 5.5 0 0 0 0-7.8z"
        onClicked: root.apply(root.rating === 1 ? 0 : 1)
    }

    IconButton {
        implicitWidth: root.iconSize + 14
        implicitHeight: root.iconSize + 14
        Accessible.name: root.rating === -1 ? "Remove dislike" : "Dislike"
        active: root.rating === -1
        filled: root.rating === -1
        iconSize: root.iconSize
        iconPath: "M10 15v4a3 3 0 0 0 3 3l4-9V2H5.7a2 2 0 0 0-2 1.7l-1.4 9A2 2 0 0 0 4.3 15H10z M17 2h2.7A2.3 2.3 0 0 1 22 4.3v7A2.3 2.3 0 0 1 19.7 13H17"
        onClicked: root.apply(root.rating === -1 ? 0 : -1)
    }
}
