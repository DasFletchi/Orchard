#!/usr/bin/env bash
# Rebuilds the portable AppImage from an existing AppDir and an AppImage runtime.
#
#   packaging/appimage.sh <appdir> <runtime-file> [output]
#
# The AppDir holds the bundled Qt; this script refreshes the binary, the icon
# theme tree (so panels find the current icon) and the launcher, then packs.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPDIR="${1:?usage: packaging/appimage.sh <appdir> <runtime-file> [output]}"
RUNTIME="${2:?usage: packaging/appimage.sh <appdir> <runtime-file> [output]}"
OUT="${3:-$ROOT/Orchard-x86_64.AppImage}"
ASSETS="$ROOT/qml/assets"

[ -x "$APPDIR/usr/bin/orchard" ] || { echo "no binary in $APPDIR/usr/bin" >&2; exit 1; }

install -Dm755 "$ROOT/build/bin/orchard" "$APPDIR/usr/bin/orchard"
if command -v patchelf >/dev/null 2>&1; then
  patchelf --remove-rpath "$APPDIR/usr/bin/orchard"
fi
install -Dm755 "$ROOT/packaging/AppRun" "$APPDIR/AppRun"
install -Dm644 "$ROOT/packaging/orchard.desktop" "$APPDIR/orchard.desktop"
install -Dm644 "$ROOT/packaging/orchard.desktop" "$APPDIR/usr/share/applications/orchard.desktop"

# The desktop entry says Icon=orchard; every size must be present so the panel
# picks a sharp one instead of upscaling the 32 px file.
for size in 32 64 128 256; do
  install -Dm644 "$ASSETS/apple-music-icon-$size.png" \
    "$APPDIR/usr/share/icons/hicolor/${size}x${size}/apps/orchard.png"
done
install -Dm644 "$ASSETS/apple-music-icon.svg" \
  "$APPDIR/usr/share/icons/hicolor/scalable/apps/orchard.svg"
install -Dm644 "$ASSETS/apple-music-icon-256.png" "$APPDIR/orchard.png"
install -Dm644 "$ASSETS/apple-music-icon.svg" "$APPDIR/orchard.svg"
ln -sfn orchard.png "$APPDIR/.DirIcon"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mksquashfs "$APPDIR" "$TMP/root.squashfs" -noappend -comp zstd \
  -Xcompression-level 15 -root-owned -quiet
cat "$RUNTIME" "$TMP/root.squashfs" > "$TMP/Orchard.AppImage"
chmod +x "$TMP/Orchard.AppImage"
mv "$TMP/Orchard.AppImage" "$OUT"
echo "wrote $OUT ($(stat -c %s "$OUT") bytes)"
