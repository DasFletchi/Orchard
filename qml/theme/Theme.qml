pragma Singleton
import QtQuick

QtObject {
    readonly property color bg: "#0B0C0F"
    readonly property color sidebar: "#111318"
    readonly property color surface: "#171A21"
    readonly property color surfaceHover: "#1F232C"
    readonly property color surfaceActive: "#252A35"
    readonly property color border: "#2A303C"
    readonly property color borderSubtle: "#20242E"

    readonly property color text: "#F2F4F8"
    // Small metadata must stay >= 4.5:1 on surfaceActive (was 2.4:1).
    readonly property color textMuted: "#A6ADBC"
    readonly property color textDim: "#8C94A6"

    // Brand red for icons/now-playing; the darker fill pairs with white text
    // at 5.2:1 instead of the 3.45:1 of the old filled buttons.
    readonly property color accent: "#FA2D48"
    // Red text on the active row needs 4.5:1; the brand red only reaches 3.7:1.
    readonly property color accentText: "#FF6B7F"
    readonly property color accentFill: "#C81C34"
    readonly property color accentFillHover: "#D01F38"
    readonly property color success: "#34D399"
    readonly property color warning: "#FBBF24"
    readonly property color danger: "#F87171"

    readonly property color focusRing: "#FA2D48"
    readonly property color focusRingOnAccent: "#FFFFFF"

    readonly property string fontSans: Qt.application.font.family
    readonly property int radiusSm: 6
    readonly property int radiusMd: 8
    readonly property int radiusLg: 12
}
