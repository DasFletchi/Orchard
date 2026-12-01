#!/usr/bin/env bash
# Shrinks a deployed Qt AppDir (linuxdeploy-plugin-qt layout) to what Orchard
# actually loads at runtime.
#
#   packaging/slim-appdir.sh <appdir> [--without-auth]
#
# Qt's deployer copies every Qt module it finds, including QML styles the app
# never selects, SQL/print/embedded plugins and tooling-only files. This script
# removes those, strips ELF files and then checks every bundled ELF file: each
# libQt6*/libicu* it needs must exist in usr/lib.
#
# --without-auth additionally drops the QtWebEngine stack and the orchard-auth
# helper. That build signs in through Settings -> Erweitert -> "Music-Token
# einfügen…" instead of the embedded browser, and is about a third of the size.
#
# The prune deletes files, it does not move them. Keep a deployed AppDir around
# if you want to pack both a full and a slim image.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPDIR="${1:?usage: packaging/slim-appdir.sh <appdir> [--without-auth]}"
WITHOUT_AUTH=0
[ "${2:-}" = "--without-auth" ] && WITHOUT_AUTH=1
[ -x "$APPDIR/usr/bin/orchard" ] || { echo "no binary in $APPDIR/usr/bin" >&2; exit 1; }

before="$(du -sk "$APPDIR" | cut -f1)"

remove() {
  local p
  for p in "$@"; do
    if [ -e "$p" ]; then rm -rf "$p"; fi
  done
}

# qml_module_imported <module> — the source in qml/ is the authority on which
# QML modules the app loads; a module imported there must never be pruned.
qml_module_imported() {
  [ -d "$ROOT/qml" ] || return 1
  grep -rqsE "^[[:space:]]*import[[:space:]]+$1(\.|[[:space:]]|$)" \
    "$ROOT/qml" --include='*.qml'
}

# prune_module <label> <qml-dir> [lib-pattern]... — the patterns are relative
# to usr/lib and expand inside one word, so an AppDir path with a space cannot
# split a pattern into two rm targets.
prune_module() {
  local dir="$2" pattern
  if [[ "$1" == Qt* ]] && qml_module_imported "$1"; then
    echo "slim: keeping $1, qml/ imports it" >&2
    return 0
  fi
  shift 2
  remove "$dir"
  for pattern in "$@"; do
    # shellcheck disable=SC2086  # libQt6*.so* is meant to expand here
    rm -rf "$APPDIR"/usr/lib/$pattern
  done
}

# 1. Tooling and build leftovers from the deploy step.
find "$APPDIR" -type f \( -name '*.prl' -o -name '*.a' -o -name '*.o' \) -delete
find "$APPDIR" -type d -name 'objects-*' -prune -exec rm -rf {} +
find "$APPDIR" -type f -name '*.qmltypes' -delete

# 2. Qt Quick Controls styles. main.cpp sets QQuickStyle "Basic" before the QML
#    engine starts, so no other style plugin is ever loaded. FluentWinUI3 alone
#    carries bundled fonts; the other styles are sizeable QML trees.
for style in FluentWinUI3 Fusion Imagine Material Universal; do
  prune_module "Controls.$style" "$APPDIR/usr/qml/QtQuick/Controls/$style" \
    "libQt6QuickControls2$style*.so*"
done
prune_module Controls.designer "$APPDIR/usr/qml/QtQuick/Controls/designer"

# 3. QML modules the application never imports. Each entry takes its QML tree
#    and the libraries behind it, so nothing is left half-removed.
prune_module Qt.labs "$APPDIR/usr/qml/Qt/labs" 'libQt6Labs*.so*'
prune_module Qt.test "$APPDIR/usr/qml/Qt/test"
prune_module QtTest "$APPDIR/usr/qml/QtTest" 'libQt6QuickTest.so*'
prune_module QtWebEngine "$APPDIR/usr/qml/QtWebEngine"
prune_module QtQuick.Particles "$APPDIR/usr/qml/QtQuick/Particles" \
  'libQt6QuickParticles.so*'
prune_module QtQuick.Dialogs "$APPDIR/usr/qml/QtQuick/Dialogs" \
  'libQt6QuickDialogs2*.so*'
prune_module QtQuick.VectorImage "$APPDIR/usr/qml/QtQuick/VectorImage" \
  'libQt6QuickVectorImage*.so*'
prune_module QtQuick.Shapes.DesignHelpers "$APPDIR/usr/qml/QtQuick/Shapes/DesignHelpers" \
  'libQt6QuickShapesDesignHelpers.so*'
prune_module QtQuick.LocalStorage "$APPDIR/usr/qml/QtQuick/LocalStorage" \
  'libQt6QmlLocalStorage.so*' 'libQt6Sql.so*'
prune_module QtNetwork "$APPDIR/usr/qml/QtNetwork" 'libQt6QmlNetwork.so*'
prune_module QtWebChannel "$APPDIR/usr/qml/QtWebChannel" \
  'libQt6WebChannelQuick.so*'
prune_module QtQml.XmlListModel "$APPDIR/usr/qml/QtQml/XmlListModel" \
  'libQt6QmlXmlListModel.so*'
prune_module QtPositioning "$APPDIR/usr/qml/QtPositioning" \
  'libQt6PositioningQuick.so*'
prune_module QtWayland "$APPDIR/usr/qml/QtWayland"
prune_module WebEngineQuick "" 'libQt6WebEngineQuick*.so*'

# 4. Plugins for subsystems the app does not use: it talks to SQLite through
#    libsqlite3 directly, never prints, and always runs on a desktop (X11 or
#    Wayland), so the SQL, print, embedded and positioning plugins are dead
#    weight. The eglfs/linuxfb/VNC platform plugins go with them; xcb, Wayland,
#    offscreen and minimal stay.
remove "$APPDIR/usr/plugins/sqldrivers" \
       "$APPDIR/usr/plugins/printsupport" \
       "$APPDIR/usr/plugins/generic" \
       "$APPDIR/usr/plugins/egldeviceintegrations" \
       "$APPDIR/usr/plugins/position" \
       "$APPDIR"/usr/plugins/platforms/libqeglfs.so \
       "$APPDIR"/usr/plugins/platforms/libqlinuxfb.so \
       "$APPDIR"/usr/plugins/platforms/libqminimalegl.so \
       "$APPDIR"/usr/plugins/platforms/libqvkkhrdisplay.so \
       "$APPDIR"/usr/plugins/platforms/libqvnc.so
remove "$APPDIR"/usr/lib/libQt6EglFs*.so* \
       "$APPDIR"/usr/lib/libQt6EglFSDeviceIntegration.so* \
       "$APPDIR"/usr/lib/libQt6OpenGLWidgets.so* \
       "$APPDIR"/usr/lib/libQt6SvgWidgets.so* \
       "$APPDIR"/usr/lib/libQt6Concurrent.so* \
       "$APPDIR"/usr/lib/libQt6Xml.so*

# 5. Optional: no embedded login. orchard-auth is a QtWebEngine app and brings
#    Chromium, its ICU data and resources with it; without it the manual token in
#    the settings is the sign-in path.
if [ "$WITHOUT_AUTH" = 1 ]; then
  remove "$APPDIR/usr/bin/orchard-auth" \
         "$APPDIR/usr/libexec/QtWebEngineProcess" \
         "$APPDIR/usr/resources" \
         "$APPDIR/usr/translations"
  remove "$APPDIR"/usr/lib/libQt6WebEngine*.so* \
         "$APPDIR"/usr/lib/libQt6WebChannel*.so* \
         "$APPDIR"/usr/lib/libQt6QuickWidgets.so* \
         "$APPDIR"/usr/lib/libQt6Widgets.so* \
         "$APPDIR"/usr/lib/libQt6PrintSupport.so* \
         "$APPDIR"/usr/lib/libQt6Positioning.so*
fi

# 6. Strip the app binaries too; the bundled Qt libs ship stripped already.
find "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/libexec" -type f \
  -exec strip --strip-unneeded {} + 2>/dev/null || true

find "$APPDIR" -type d -empty -delete

# 7. Every bundled ELF file must find its Qt/ICU libraries inside the bundle.
#    System libraries (X11, GL, GStreamer) are intentionally not bundled, so
#    only libQt6*/libicu* are checked.
status=0
prune_roots=("$APPDIR/usr/bin" "$APPDIR/usr/lib")
for root in "$APPDIR/usr/libexec" "$APPDIR/usr/qml" "$APPDIR/usr/plugins"; do
  [ -d "$root" ] && prune_roots+=("$root")
done
while IFS= read -r -d '' f; do
  case "$(file -b "$f")" in *ELF*) ;; *) continue ;; esac
  while IFS= read -r lib; do
    if [ ! -e "$APPDIR/usr/lib/$lib" ]; then
      echo "slim: ${f#"$APPDIR"/} needs $lib, which is not bundled" >&2
      status=1
    fi
  done < <(readelf -d "$f" 2>/dev/null | sed -n 's/.*NEEDED.*\[\(.*\)\]/\1/p' |
           grep -E '^(libQt6|libicu)')
done < <(find "${prune_roots[@]}" -type f -print0 2>/dev/null)

while IFS= read -r link; do
  echo "slim: dangling symlink ${link#"$APPDIR"/}" >&2
  status=1
done < <(find "$APPDIR/usr" -type l ! -exec test -e {} \; -print 2>/dev/null)
[ "$status" -eq 0 ] || exit 1

after="$(du -sk "$APPDIR" | cut -f1)"
echo "slim: ${before} KiB -> ${after} KiB ($(( (before - after) / 1024 )) MiB removed)"
