#!/usr/bin/env bash
# Build a snap package from an existing Tandem build.
# Usage: build-snap.sh <build-dir> <output-dir>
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

STAGE="$OUT_DIR/snap-stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/bin" "$STAGE/usr/lib" "$STAGE/meta/gui"

install -m 755 "$BINARY" "$STAGE/bin/Tandem"
if command -v strip >/dev/null 2>&1; then
    strip --strip-unneeded "$STAGE/bin/Tandem" || true
fi

if [ -n "$LIB_DIR" ]; then
    for name in libfreetype.so.6 libfontconfig.so.1 libasound.so.2 \
                libpng16.so.16 libexpat.so.1 libz.so.1; do
        if [ -e "$LIB_DIR/$name" ]; then
            cp -L "$LIB_DIR/$name" "$STAGE/usr/lib/$name"
        fi
    done
fi

cat > "$STAGE/bin/tandem" <<'EOF'
#!/bin/sh
export LD_LIBRARY_PATH="$SNAP/usr/lib:$SNAP/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$SNAP/bin/Tandem" "$@"
EOF
chmod 755 "$STAGE/bin/tandem"

sed -e 's/^Exec=Tandem/Exec=tandem/' -e 's/^Icon=.*/Icon=tandem/' \
    "$ROOT/packaging/linux/com.tandem.audio.Tandem.desktop" \
    > "$STAGE/meta/gui/tandem.desktop"
chmod 644 "$STAGE/meta/gui/tandem.desktop"
install -m 644 "$ROOT/packaging/icons/tandem-256.png" "$STAGE/meta/gui/tandem.png"

cat > "$STAGE/meta/snap.yaml" <<EOF
name: tandem
version: '${VERSION}'
summary: Audio workstation for arranging, recording and mixing
description: |
  Tandem is a native audio workstation for arranging clips, recording audio,
  editing piano rolls and mixing tracks.
grade: stable
confinement: strict
base: core24
architectures:
  - build-on: amd64
apps:
  tandem:
    command: bin/tandem
    desktop: meta/gui/tandem.desktop
    plugs:
      - audio-playback
      - audio-record
      - home
      - x11
      - wayland
      - opengl
      - desktop
      - desktop-legacy
EOF

MKSQUASHFS="$(command -v mksquashfs || true)"
if [ -z "$MKSQUASHFS" ]; then
    if [ -x "$ROOT/../tools/packenv/bin/mksquashfs" ]; then
        export PATH="$ROOT/../tools/packenv/bin:$PATH"
        export LD_LIBRARY_PATH="$ROOT/../tools/packenv/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
        MKSQUASHFS="$ROOT/../tools/packenv/bin/mksquashfs"
    fi
fi

if [ -z "$MKSQUASHFS" ]; then
    echo "mksquashfs not found. Install squashfs-tools." >&2
    exit 1
fi

TARGET="$OUT_DIR/tandem_${VERSION}_amd64.snap"
rm -f "$TARGET"
"$MKSQUASHFS" "$STAGE" "$TARGET" -noappend -comp xz -no-xattrs -all-root >/dev/null

echo "Snap: $TARGET"
