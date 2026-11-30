# Orchard

Fast, native Qt 6 / QML Apple Music client for Arch Linux and KDE Plasma Wayland.

## Goals
- Zero Electron / Chromium UI overhead — pure Qt Quick (QML) GPU-rendered custom design system
- Responsive from 1/8-screen tiling (~440 px) and 1/4-screen up to Fullscreen Enjoy Mode
- Native PipeWire playback via GStreamer + in-process Widevine CDM (`libwidevinecdm.so`)
- One-shot Apple ID auth helper (exits immediately after obtaining session tokens)
- KDE Plasma MPRIS2 (`org.mpris.MediaPlayer2.orchard`), hardware media keys, time-synced TTML lyrics, mini-player, and Discord Rich Presence
