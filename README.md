# Orchard

Fast, native Qt 6 / QML Apple Music client for Arch Linux and KDE Plasma Wayland.

## Architecture
- **UI:** Custom Qt Quick (QML) design system (`QtQuick` + `QtQuick.Shapes`, `Basic` style) with zero Chromium/Electron UI overhead and zero default QtWidgets styling.
- **Responsive Layouts:** Adapts cleanly from 1/8-screen tiling (`< 560 px`, compact top strip + bottom hairline scrubber) and 1/4-screen (`560–919 px`, icon rail + overlay drawer) up to wide desktop and **Fullscreen Enjoy Mode**.
- **Audio & DRM:** In-process C++ Widevine CDM bridge (`libwidevinecdm.so` via `cdm::Host_11` / `ContentDecryptionModule_10`) + ISO-BMFF fMP4 decryptor feeding AAC frames straight into **GStreamer → PipeWire** (`pipewiresink`).
- **One-Shot Login (`orchard-auth`):** Separate tiny `QtWebEngineWidgets` helper launched only during Apple ID sign-in to capture `media-user-token`, then exits immediately so zero browser processes remain in memory.
- **Linux Integrations:** Native KDE Plasma MPRIS2 (`org.mpris.MediaPlayer2.orchard` over `QtDBus`), hardware media keys, SQLite metadata cache, time-synced TTML lyrics, floating Mini-Player (`Ctrl+M`), and optional Discord Rich Presence.

## Build on Arch / CachyOS
```bash
mkdir -p build && cd build
qmake6 ../Orchard.pro
make -j"$(nproc)"
```

Binaries are written to `build/bin/orchard` and `build/bin/orchard-auth`. A native Arch package definition is included in `packaging/PKGBUILD`.

## Keyboard Shortcuts
| Shortcut | Action |
| --- | --- |
| `Space` | Play / Pause |
| `Ctrl+K` or `/` | Focus Search |
| `Ctrl+L` | Toggle Lyrics |
| `Ctrl+Q` | Toggle Queue |
| `Ctrl+E` | Toggle Enjoy Mode |
| `Ctrl+M` | Toggle Mini-Player |
| `F11` | Toggle Fullscreen |
| `Esc` | Exit modal / Enjoy Mode / drawer |
