#!/usr/bin/env bash
# Build a self-contained AppImage from an existing Tandem build.
# Usage: build-appimage.sh <build-dir> <output-dir>
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$ROOT/build}"
OUT_DIR="${2:-$ROOT/dist}"
VERSION="${TANDEM_VERSION:-0.1.0}"
OUT_DIR="$(mkdir -p "$OUT_DIR" && cd "$OUT_DIR" && pwd)"

BINARY="${TANDEM_BINARY:-$BUILD_DIR/Tandem_artefacts/Release/Tandem}"
if [ ! -x "$BINARY" ]; then
    echo "Tandem binary not found at $BINARY" >&2
    exit 1
fi

LIB_DIR="${TANDEM_LIB_DIR:-}"
if [ -z "$LIB_DIR" ]; then
    for candidate in "$ROOT/../tools/env/lib" "/usr/lib/x86_64-linux-gnu" "/usr/lib64" "/usr/lib"; do
        if [ -e "$candidate/libfreetype.so.6" ]; then
            LIB_DIR="$candidate"
            break
        fi
    done
fi

APP="$OUT_DIR/AppDir"
rm -rf "$APP"
mkdir -p "$APP/usr/bin" "$APP/usr/lib" \
         "$APP/usr/share/applications" \
         "$APP/usr/share/metainfo" \
         "$APP/usr/share/icons/hicolor/128x128/apps" \
         "$APP/usr/share/icons/hicolor/256x256/apps" \
         "$APP/usr/share/icons/hicolor/512x512/apps" \
         "$APP/usr/share/icons/hicolor/scalable/apps"

install -m 755 "$BINARY" "$APP/usr/bin/Tandem"

if command -v strip >/dev/null 2>&1; then
    strip --strip-unneeded "$APP/usr/bin/Tandem" || true
fi

# Bundle the non-glibc libraries that the build links against.
# X11, OpenGL and stdc++ stay on the host as required by AppImage guidelines.
if [ -n "$LIB_DIR" ]; then
    for name in libfreetype.so.6 libfontconfig.so.1 libasound.so.2 \
                libpng16.so.16 libexpat.so.1 libz.so.1; do
        if [ -e "$LIB_DIR/$name" ]; then
            cp -L "$LIB_DIR/$name" "$APP/usr/lib/$name"
        fi
    done
fi

install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.desktop" \
    "$APP/usr/share/applications/com.tandem.audio.Tandem.desktop"
install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.metainfo.xml" \
    "$APP/usr/share/metainfo/com.tandem.audio.Tandem.metainfo.xml"
install -m 644 "$ROOT/packaging/icons/tandem.svg" \
    "$APP/usr/share/icons/hicolor/scalable/apps/com.tandem.audio.Tandem.svg"
install -m 644 "$ROOT/packaging/icons/tandem-128.png" \
    "$APP/usr/share/icons/hicolor/128x128/apps/com.tandem.audio.Tandem.png"
install -m 644 "$ROOT/packaging/icons/tandem-256.png" \
    "$APP/usr/share/icons/hicolor/256x256/apps/com.tandem.audio.Tandem.png"
install -m 644 "$ROOT/packaging/icons/tandem-512.png" \
    "$APP/usr/share/icons/hicolor/512x512/apps/com.tandem.audio.Tandem.png"

install -m 755 "$ROOT/packaging/linux/AppRun" "$APP/AppRun"
install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.desktop" \
    "$APP/com.tandem.audio.Tandem.desktop"
install -m 644 "$ROOT/packaging/icons/tandem-256.png" "$APP/com.tandem.audio.Tandem.png"
ln -sf com.tandem.audio.Tandem.png "$APP/.DirIcon"

TOOL="${APPIMAGETOOL:-}"
if [ -z "$TOOL" ]; then
    for candidate in "$ROOT/../tools/pack/appimagetool.AppImage" \
                     "$(command -v appimagetool || true)"; do
        if [ -n "$candidate" ] && [ -x "$candidate" ]; then
            TOOL="$candidate"
            break
        fi
    done
fi

if [ -z "$TOOL" ]; then
    echo "appimagetool not found. Set APPIMAGETOOL or install appimagetool." >&2
    exit 1
fi

TARGET="$OUT_DIR/Tandem-${VERSION}-x86_64.AppImage"
rm -f "$TARGET"
if ! ARCH=x86_64 "$TOOL" --no-appstream "$APP" "$TARGET"; then
    APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$TOOL" --no-appstream "$APP" "$TARGET"
fi

echo "AppImage: $TARGET"
