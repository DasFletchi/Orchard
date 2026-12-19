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

    // Defaults match the Red preset. Main.qml binds these to the accent
    // palette selected in Settings, so every component updates at runtime.
    property color accent: "#FA2D48"
    property color accentText: "#FF6B7F"
    property color accentFill: "#C81C34"
    property color accentFillHover: "#D01F38"
    readonly property color success: "#34D399"
    readonly property color warning: "#FBBF24"
    readonly property color danger: "#F87171"

    property color focusRing: "#FA2D48"
    readonly property color focusRingOnAccent: "#FFFFFF"

    readonly property string fontSans: Qt.application.font.family
    readonly property int radiusSm: 6
    readonly property int radiusMd: 8
    readonly property int radiusLg: 12
}
