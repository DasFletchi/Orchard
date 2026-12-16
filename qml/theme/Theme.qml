pragma Singleton
import QtQuick

QtObject {
    // Deep navy surfaces and a single azure accent keep the whole shell blue.
    readonly property color bg: "#071224"
    readonly property color sidebar: "#0B1B33"
    readonly property color surface: "#102643"
    readonly property color surfaceHover: "#163458"
    readonly property color surfaceActive: "#1B416E"
    readonly property color border: "#274C7B"
    readonly property color borderSubtle: "#183657"
    readonly property color accentSoft: "#122B50"
    readonly property color accentBorder: "#2B5A94"

    readonly property color text: "#F3F8FF"
    // Small metadata stays >= 4.5:1 on surfaceActive.
    readonly property color textMuted: "#A9C2E6"
    readonly property color textDim: "#86A9D6"

    // Azur for icons/now-playing; the darker fill pairs with white text at 5:1.
    readonly property color accent: "#4DA3FF"
    // Light azure text on the active row reaches 5.8:1.
    readonly property color accentText: "#8CC8FF"
    readonly property color accentFill: "#1A66D6"
    readonly property color accentFillHover: "#1457BF"
    readonly property color success: "#4FD8E8"
    readonly property color warning: "#9CCBFF"
    readonly property color danger: "#A9B8FF"

    readonly property color focusRing: "#5BB3FF"
    readonly property color focusRingOnAccent: "#FFFFFF"

    readonly property string fontSans: Qt.application.font.family
    readonly property int radiusSm: 6
    readonly property int radiusMd: 8
    readonly property int radiusLg: 12
}
