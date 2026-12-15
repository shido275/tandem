#!/usr/bin/env bash
# Build an Arch Linux package from an existing Tandem build.
# Usage: build-arch.sh <build-dir> <output-dir>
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

STAGE="$OUT_DIR/arch-stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/usr/bin" \
         "$STAGE/usr/share/applications" \
         "$STAGE/usr/share/metainfo" \
         "$STAGE/usr/share/mime/packages" \
         "$STAGE/usr/share/icons/hicolor/128x128/apps" \
         "$STAGE/usr/share/icons/hicolor/256x256/apps" \
         "$STAGE/usr/share/icons/hicolor/512x512/apps" \
         "$STAGE/usr/share/icons/hicolor/scalable/apps"

install -m 755 "$BINARY" "$STAGE/usr/bin/Tandem"
if command -v strip >/dev/null 2>&1; then
    strip --strip-unneeded "$STAGE/usr/bin/Tandem" || true
fi

install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.desktop" \
    "$STAGE/usr/share/applications/com.tandem.audio.Tandem.desktop"
install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.metainfo.xml" \
    "$STAGE/usr/share/metainfo/com.tandem.audio.Tandem.metainfo.xml"
install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.xml" \
    "$STAGE/usr/share/mime/packages/com.tandem.audio.Tandem.xml"
install -m 644 "$ROOT/packaging/icons/tandem.svg" \
    "$STAGE/usr/share/icons/hicolor/scalable/apps/com.tandem.audio.Tandem.svg"
install -m 644 "$ROOT/packaging/icons/tandem-128.png" \
    "$STAGE/usr/share/icons/hicolor/128x128/apps/com.tandem.audio.Tandem.png"
install -m 644 "$ROOT/packaging/icons/tandem-256.png" \
    "$STAGE/usr/share/icons/hicolor/256x256/apps/com.tandem.audio.Tandem.png"
install -m 644 "$ROOT/packaging/icons/tandem-512.png" \
    "$STAGE/usr/share/icons/hicolor/512x512/apps/com.tandem.audio.Tandem.png"

SIZE="$(du -sb "$STAGE/usr" | cut -f1)"
BUILD_DATE="$(date +%s)"

cat > "$STAGE/.PKGINFO" <<EOF
pkgname = tandem
pkgbase = tandem
pkgver = ${VERSION}-1
pkgdesc = Audio workstation for arranging, recording and mixing
url = https://tandem.audio
builddate = ${BUILD_DATE}
packager = Tandem Audio <support@tandem.audio>
size = ${SIZE}
arch = x86_64
license = proprietary
depend = freetype2
depend = fontconfig
depend = alsa-lib
depend = libpng
depend = expat
depend = zlib
EOF

export PATH="$ROOT/../tools/env/bin:$PATH"
TARGET="$OUT_DIR/tandem-${VERSION}-1-x86_64.pkg.tar.zst"
rm -f "$TARGET"
tar --zstd -cf "$TARGET" -C "$STAGE" --owner=0 --group=0 --numeric-owner .PKGINFO usr

echo "Arch package: $TARGET"
