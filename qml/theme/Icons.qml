pragma Singleton
import QtQuick

/// Single registry for the functional 24x24 SVG glyphs still used by controls.
QtObject {
    readonly property string iconRefresh: "M21 12a9 9 0 1 1-2.64-6.36 M21 3v6h-6"
    readonly property string iconClose: "M18 6L6 18 M6 6l12 12"
    readonly property string iconBack: "M15 18l-6-6 6-6"
    readonly property string iconPlus: "M12 5v14 M5 12h14"
    readonly property string iconPlay: "M6 4l14 8-14 8z"
    readonly property string iconPause: "M6 5h4v14H6z M14 5h4v14h-4z"
    readonly property string iconPrev: "M6 5h2v14H6z M9.5 12L20 19V5z"
    readonly property string iconNext: "M16 5h2v14h-2z M6 5v14l10.5-7z"
    readonly property string iconShuffle: "M16 3h5v5 M4 20L21 3 M21 16v5h-5 M15 15l6 6 M4 4l5 5"
    readonly property string iconRepeat: "M17 2l4 4-4 4 M3 11v-1a4 4 0 0 1 4-4h14 M7 22l-4-4 4-4 M21 13v1a4 4 0 0 1-4 4H3"
    readonly property string iconLibrary: "M12 8v4l3 2 M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18z"
    readonly property string iconSongs: "M9 18V5l12-2v13 M6 21a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M18 19a3 3 0 1 0 0-6 3 3 0 0 0 0 6z"
    readonly property string iconHeart: "M20.8 4.6a5.5 5.5 0 0 0-7.8 0L12 5.7l-1-1.1a5.5 5.5 0 0 0-7.8 7.8l1 1.1L12 21l7.8-7.5 1-1.1a5.5 5.5 0 0 0 0-7.8z"
    readonly property string iconThumbDown: "M10 15v4a3 3 0 0 0 3 3l4-9V2H5.7a2 2 0 0 0-2 1.7l-1.4 9A2 2 0 0 0 4.3 15H10z M17 2h2.7A2.3 2.3 0 0 1 22 4.3v7A2.3 2.3 0 0 1 19.7 13H17"
    readonly property string iconDiscover: "M3 10.5L12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z"
    readonly property string iconUserPlus: "M15 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2 M9 11a4 4 0 1 0 0-8 4 4 0 0 0 0 8z M19 8v6 M22 11h-6"
    readonly property string iconVolumeSimple: "M11 5L6 9H2v6h4l5 4V5z M15.5 8.5a5 5 0 0 1 0 7"
    readonly property string iconLyricLines: "M4 6h16 M4 12h10 M4 18h14"
    readonly property string iconLyrics: "M4 6h16 M4 12h10 M4 18h14 M19 11v6 M17 17a2 2 0 1 0 0-4 2 2 0 0 0 0 4z"
    readonly property string iconListening: "M3 6h9 M3 11h9 M3 16h6 M17 7v5l3 2 M17 21a7 7 0 1 0 0-14 7 7 0 0 0 0 14z"
    readonly property string iconExpand: "M15 3h6v6 M9 21H3v-6 M21 3l-7 7 M3 21l7-7"
    readonly property string iconCollapse: "M8 3v3a2 2 0 0 1-2 2H3 M21 8h-3a2 2 0 0 1-2-2V3 M3 16h3a2 2 0 0 1 2 2v3 M16 21v-3a2 2 0 0 1 2-2h3"
    readonly property string iconMiniPlayer: "M3 5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z M13 13h6v6h-6z"
    readonly property string iconSettings: "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6z M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.85 1 1.51 1H21a2 2 0 1 1 0 4h-.09c-.66 0-1.25.4-1.51 1z"
    readonly property string iconSpinner: "M21 12a9 9 0 1 1-6.36-8.36"
}
