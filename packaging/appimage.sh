#!/usr/bin/env bash
# Rebuilds the portable AppImage from an existing AppDir and an AppImage runtime.
#
#   packaging/appimage.sh <appdir> <runtime-file> [output]
#
# The AppDir holds the bundled Qt; this script refreshes the binaries, the icon
# theme tree (so panels find the current icon) and the launcher, prunes what the
# app never loads, and packs.
#
# Environment:
#   ORCHARD_SKIP_SLIM=1         pack the AppDir without pruning it first
#   ORCHARD_SLIM_APPIMAGE=1     drop QtWebEngine and orchard-auth; sign-in then
#                               goes through Settings -> Advanced -> "Paste music token…"
#   APPIMAGE_COMP=auto|xz|zstd   compressor, default auto (probes the runtime)
#   APPIMAGE_ZSTD_LEVEL=1..22    zstd level, default 19
#
# The runtime decides which compressors it can read; the probe below refuses to
# write an image the given runtime cannot open again.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPDIR="${1:?usage: packaging/appimage.sh <appdir> <runtime-file> [output]}"
RUNTIME="${2:?usage: packaging/appimage.sh <appdir> <runtime-file> [output]}"
OUT="${3:-$ROOT/Orchard-x86_64.AppImage}"
ASSETS="$ROOT/qml/assets"

[ -x "$APPDIR/usr/bin/orchard" ] || { echo "no binary in $APPDIR/usr/bin" >&2; exit 1; }

install -Dm755 "$ROOT/build/bin/orchard" "$APPDIR/usr/bin/orchard"
# The login helper is a separate binary; ship the current build, not a stale one,
# and skip it for the slim image that removes it a few lines later.
if [ "${ORCHARD_SLIM_APPIMAGE:-0}" != 1 ] && [ -x "$ROOT/build/bin/orchard-auth" ]; then
  install -Dm755 "$ROOT/build/bin/orchard-auth" "$APPDIR/usr/bin/orchard-auth"
fi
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

# Drop what Qt's deployer copied but Orchard never loads; see the script.
if [ "${ORCHARD_SKIP_SLIM:-0}" != 1 ]; then
  SLIM_ARGS=()
  if [ "${ORCHARD_SLIM_APPIMAGE:-0}" = 1 ]; then
    SLIM_ARGS=(--without-auth)
  fi
  "$ROOT/packaging/slim-appdir.sh" "$APPDIR" "${SLIM_ARGS[@]}"
fi

# The runtime decides which compressors it can read: AppImageKit's runtime still
# ships xz, the newer type2-runtime only zlib/zstd. Probe the runtime with a tiny
# image instead of guessing, and fall back to zstd when xz cannot be read.
compressor_readable() {
  local dir rc
  dir="$(mktemp -d)"
  mkdir -p "$dir/root"
  echo probe > "$dir/root/probe.txt"
  mksquashfs "$dir/root" "$dir/root.squashfs" -noappend "$@" -root-owned -quiet || {
    rm -rf "$dir"; return 1; }
  cat "$RUNTIME" "$dir/root.squashfs" > "$dir/probe.AppImage"
  chmod +x "$dir/probe.AppImage"
  ( cd "$dir" && ./probe.AppImage --appimage-extract >/dev/null 2>&1 &&
    [ "$(cat squashfs-root/probe.txt 2>/dev/null)" = probe ] )
  rc=$?
  rm -rf "$dir"
  return $rc
}

COMP="${APPIMAGE_COMP:-auto}"
if [ "$COMP" = auto ]; then
  if compressor_readable -comp xz -b 1M -Xbcj x86; then
    COMP=xz
  else
    COMP=zstd
  fi
fi
case "$COMP" in
  zstd)
    ZSTD_LEVEL="${APPIMAGE_ZSTD_LEVEL:-19}"
    case "$ZSTD_LEVEL" in
      ''|*[!0-9]*) echo "APPIMAGE_ZSTD_LEVEL must be 1..22" >&2; exit 1 ;;
    esac
    if [ "$ZSTD_LEVEL" -lt 1 ] || [ "$ZSTD_LEVEL" -gt 22 ]; then
      echo "APPIMAGE_ZSTD_LEVEL must be 1..22" >&2; exit 1
    fi
    COMP_ARGS=(-comp zstd -Xcompression-level "$ZSTD_LEVEL" -b 1M) ;;
  xz) COMP_ARGS=(-comp xz -b 1M -Xbcj x86) ;;
  *)  echo "unknown APPIMAGE_COMP=$COMP (use zstd or xz)" >&2; exit 1 ;;
esac

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mksquashfs "$APPDIR" "$TMP/root.squashfs" -noappend "${COMP_ARGS[@]}" \
  -root-owned -quiet
cat "$RUNTIME" "$TMP/root.squashfs" > "$TMP/Orchard.AppImage"
chmod +x "$TMP/Orchard.AppImage"

# Read the image back through its runtime before it replaces the output; a
# squashfs the runtime cannot open would only show up when the user starts it.
mkdir -p "$TMP/probe"
if ! ( cd "$TMP/probe" && "$TMP/Orchard.AppImage" --appimage-extract usr/bin/orchard \
         >/dev/null 2>&1 && [ -x squashfs-root/usr/bin/orchard ] ); then
  echo "appimage: $RUNTIME cannot read the packed $COMP image;" \
       "use a runtime that supports $COMP (appimagetool embeds one)" >&2
  exit 1
fi

mv "$TMP/Orchard.AppImage" "$OUT"
echo "wrote $OUT ($(stat -c %s "$OUT") bytes, $COMP)"
