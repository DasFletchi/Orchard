pragma Singleton
import QtQuick

QtObject {
    readonly property color bg: "#0B0C0F"
    readonly property color sidebar: "#111318"
    readonly property color surface: "#171A21"
    readonly property color surfaceHover: "#1F232C"
    readonly property color surfaceActive: "#252A35"
    readonly property color border: "#262B36"
    readonly property color borderSubtle: "#1D212A"

    readonly property color text: "#F2F4F8"
    readonly property color textMuted: "#8E96A8"
    readonly property color textDim: "#5C6373"

    readonly property color accent: "#FA2D48"
    readonly property color accentSoft: "#2AFD2D48"
    readonly property color success: "#34D399"

    readonly property string fontSans: Qt.application.font.family
    readonly property int radiusSm: 6
    readonly property int radiusMd: 8
    readonly property int radiusLg: 12
}
