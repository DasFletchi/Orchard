<div align="center">

<img src="packaging/orchard.svg" alt="Orchard icon" width="84" />

# Orchard

**A fast, native Qt 6 / QML Apple Music desktop client for Linux (no electron)**

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Qt 6](https://img.shields.io/badge/Qt-6%20%2F%20QML-41CD52.svg)](https://www.qt.io/)
[![Platform: Linux](https://img.shields.io/badge/Platform-Linux%20(Wayland%20%2F%20X11)-FCC624.svg)](https://github.com/DasFletchi/Orchard/releases)
[![Release](https://img.shields.io/github/v/release/DasFletchi/Orchard?label=Download%20AppImage&color=fa2d48)](https://github.com/DasFletchi/Orchard/releases/latest)

</div>

---

> [!NOTE]
> ### Project Disclaimer
> **I did not write this app by hand.** Orchard was built using AI coding tools as a **casual side hobby project over a few evenings** alongside my main work on [**FLUX**](https://github.com/DasFletchi/FLUX), simply because there wasn't really a great, lightweight, native Apple Music client for Linux.
>
> I'm genuinely happy with how it turned out and use it daily as my own personal music player — so I decided to clean it up and share it publicly in case anyone else on Linux wants a snappy native Apple Music client too. Expect occasional quirks, and feel free to fork or open PRs!
>
> *Orchard is an unofficial third-party client and is not affiliated with or endorsed by Apple Inc. Full-track playback requires an active Apple Music subscription and a locally installed Widevine CDM library (`libwidevinecdm.so`).*

---

## Why Orchard?

Most desktop Apple Music options on Linux wrap a full Chromium/Electron web app or leave you living inside a browser tab. **Orchard** is a native **C++20 + Qt Quick (QML)** application that streams directly through **GStreamer → PipeWire**, keeps idle RAM and CPU low, and integrates cleanly with KDE Plasma and tiling/Wayland desktops.

### Key Features

- **Native Qt 6 / QML UI** — Custom dark design system (`QtQuick` + `QtQuick.Shapes`, `Basic` style) with compiled QML bytecode, virtualized grids, and zero Electron/Chromium UI overhead.
- **Responsive from 1/8-Screen Tiling to Fullscreen** — Adapts seamlessly from compact tiling strips (`< 560 px`), rail + overlay drawers (`560–919 px`), and wide desktop layouts up to **Enjoy Mode** (`Ctrl+E`) with cover-tinted ambient backdrop and large lyrics.
- **Native Widevine + PipeWire Playback** — In-process C++ Widevine CDM bridge (`libwidevinecdm.so` via `cdm::Host_11` / `ContentDecryptionModule_10`) and ISO-BMFF fMP4 decryptor feeding AAC frames straight into **GStreamer → PipeWire** (`pipewiresink`), with automatic 30s preview fallback if a track isn't licensed.
- **Time-Synced Lyrics & Endless Stations** — Click-to-seek TTML synced lyrics, Apple's personal stations & Made-for-You mixes, an Up next / Recently played panel (`Ctrl+Q`), band/artist pages with bio and discography, likes and dislikes (stored in the app and sent to Apple Music), and a floating **Mini-Player** (`Ctrl+M`).
- **One-Shot Sign-In (`orchard-auth`)** — A tiny `QtWebEngine` helper runs *only* during Apple ID login to capture `media-user-token`, then exits immediately so zero browser processes stay in memory. A manual token option is also available under **Settings → Advanced**.
- **Linux Desktop Integrations** — Native MPRIS2 (`org.mpris.MediaPlayer2.orchard` via `QtDBus`), hardware media keys, SQLite metadata cache, optional rotating vinyl player art, GStreamer Sound-FX (**Bass Boost** + **Punch** compressor) with a built-in safety limiter, and out-of-the-box **Discord Rich Presence** (with optional custom Application ID override in Settings).

---

## Download & Install

### Option 1: AppImage (Recommended — Any Distro)

Grab the latest build from [**GitHub Releases**](https://github.com/DasFletchi/Orchard/releases/latest):

| Build | Auth Method | Size |
| --- | --- | --- |
| **`Orchard-x86_64.AppImage`** | Includes `orchard-auth` (embedded Apple sign-in window) | Full |
| **`Orchard-x86_64-slim.AppImage`** | Manual token paste via **Settings → Advanced** (no QtWebEngine) | ~1/3 size |

```bash
chmod +x Orchard-x86_64.AppImage
./Orchard-x86_64.AppImage
```

**Host runtime requirements:** GStreamer (with good/bad plugins for AAC & Sound-FX) and `fuse2` (for AppImage execution):

```bash
# Arch Linux / CachyOS
sudo pacman -S gstreamer gst-plugins-base gst-plugins-good gst-plugins-bad fuse2

# Debian / Ubuntu
sudo apt install libgstreamer1.0-0 gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad libfuse2
```

### Option 2: Arch Linux / CachyOS (`PKGBUILD`)

A native Arch package definition is included in [`packaging/PKGBUILD`](packaging/PKGBUILD):

```bash
git clone https://github.com/DasFletchi/Orchard.git
cd Orchard
makepkg -si -p packaging/PKGBUILD
```

### Option 3: Build from Source

Dependencies: Qt 6 (`qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-webengine`, `qt6-tools`), `gstreamer`, `gst-plugins-base`, `gst-plugins-good`, `gst-plugins-bad`, `gst-plugin-pipewire`, `libcurl`, `sqlite3`.

```bash
git clone https://github.com/DasFletchi/Orchard.git
cd Orchard
mkdir -p build && cd build
qmake6 ../Orchard.pro
make -j"$(nproc)"
```

Binaries are written to `build/bin/orchard` and `build/bin/orchard-auth`.

Run the unit tests:

```bash
./tests/run_tests.sh
```

---

## Widevine CDM Setup (Full-Track Playback)

Orchard does **not** bundle proprietary Widevine binaries. Without `libwidevinecdm.so`, Orchard still lets you browse and play 30-second track previews.

To enable full-track playback, Orchard automatically searches for `libwidevinecdm.so` in:

- `~/.local/share/Orchard/WidevineCdm/`
- `~/.config/google-chrome/WidevineCdm/`
- `~/.config/BraveSoftware/Brave-Browser/WidevineCdm/`
- `~/.config/chromium/WidevineCdm/`
- `/opt/google/chrome/WidevineCdm/`
- `/usr/lib/chromium/WidevineCdm/`
- `/opt/brave-bin/WidevineCdm/`

If you already use Chrome or Brave on Linux, Widevine is typically detected automatically. Otherwise, place your `libwidevinecdm.so` inside `~/.local/share/Orchard/WidevineCdm/`.

---

## Packaging AppImages

[`packaging/appimage.sh`](packaging/appimage.sh) refreshes the binaries and icons inside a deployed Qt AppDir, strips unused Qt plugins/styles via [`packaging/slim-appdir.sh`](packaging/slim-appdir.sh), and packs the image:

```bash
# Full AppImage (with orchard-auth)
packaging/appimage.sh <appdir> <runtime-file> Orchard-x86_64.AppImage

# Slim AppImage (without QtWebEngine / orchard-auth)
ORCHARD_SLIM_APPIMAGE=1 packaging/appimage.sh <appdir> <runtime-file> Orchard-x86_64-slim.AppImage
```

If the host `mksquashfs` cannot write xz, the script falls back to zstd, which an older runtime cannot read. In that case pack with `appimagetool`, which embeds a zstd runtime:

```bash
ARCH=x86_64 appimagetool <appdir> Orchard-x86_64.AppImage
```

---

## Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Space` | Play / Pause |
| `Ctrl+K` or `/` | Focus Search |
| `Ctrl+L` | Toggle Lyrics |
| `Ctrl+Q` | Toggle Listening (up next + recently played) |
| `Ctrl+E` | Toggle Enjoy Mode |
| `Ctrl+M` | Toggle Mini-Player |
| `F11` | Toggle Fullscreen |
| `Esc` | Exit modal / Enjoy Mode / drawer |

---

## License

Orchard is licensed under the [MIT License](LICENSE). Third-party Chromium CDM headers in [`third_party/cdm/`](third_party/cdm/) remain under their respective [BSD-style license](third_party/cdm/LICENSE).
