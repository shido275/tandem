#!/usr/bin/env bash
# Build a Flatpak bundle from an existing Tandem build.
# Needs flatpak, flatpak-builder and the org.freedesktop.Sdk 24.08 runtime.
# Usage: build-flatpak.sh <build-dir> <output-dir>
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

for tool in flatpak flatpak-builder; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "$tool is not installed." >&2
        echo "Ubuntu: sudo apt-get install flatpak flatpak-builder" >&2
        echo "Then: flatpak remote-add --if-not-exists --user flathub https://flathub.org/repo/flathub.flatpakrepo" >&2
        echo "      flatpak install --user -y flathub org.freedesktop.Platform//24.08 org.freedesktop.Sdk//24.08" >&2
        exit 1
    fi
done

MANIFEST_DIR="$ROOT/packaging/linux/flatpak"
FILES="$MANIFEST_DIR/files"
WORK="$OUT_DIR/flatpak-build"
REPO="$OUT_DIR/flatpak-repo"
rm -rf "$FILES" "$WORK" "$REPO"
mkdir -p "$FILES/lib"

install -m 755 "$BINARY" "$FILES/Tandem"
if command -v strip >/dev/null 2>&1; then
    strip --strip-unneeded "$FILES/Tandem" || true
fi

cat > "$FILES/tandem-wrapper" <<'EOF'
#!/bin/sh
export LD_LIBRARY_PATH="/app/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec /app/bin/Tandem "$@"
EOF
chmod 755 "$FILES/tandem-wrapper"

LIB_DIR="${TANDEM_LIB_DIR:-}"
if [ -z "$LIB_DIR" ]; then
    for candidate in "$ROOT/../tools/env/lib" "/usr/lib/x86_64-linux-gnu" "/usr/lib64" "/usr/lib"; do
        if [ -e "$candidate/libfreetype.so.6" ]; then
            LIB_DIR="$candidate"
            break
        fi
    done
fi

if [ -n "$LIB_DIR" ]; then
    for name in libfreetype.so.6 libfontconfig.so.1 libasound.so.2 \
                libpng16.so.16 libexpat.so.1 libz.so.1; do
        if [ -e "$LIB_DIR/$name" ]; then
            cp -L "$LIB_DIR/$name" "$FILES/lib/$name"
        fi
    done
fi

install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.desktop" "$FILES/"
install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.metainfo.xml" "$FILES/"
install -m 644 "$ROOT/packaging/linux/com.tandem.audio.Tandem.xml" "$FILES/"
install -m 644 "$ROOT/packaging/icons/tandem.svg" "$FILES/"
install -m 644 "$ROOT/packaging/icons/tandem-256.png" "$FILES/"
install -m 644 "$ROOT/packaging/icons/tandem-512.png" "$FILES/"

flatpak-builder --disable-rofiles-fuse --force-clean --repo="$REPO" "$WORK" \
    "$MANIFEST_DIR/com.tandem.audio.Tandem.yaml"

TARGET="$OUT_DIR/Tandem-${VERSION}-x86_64.flatpak"
rm -f "$TARGET"
flatpak build-bundle "$REPO" "$TARGET" com.tandem.audio.Tandem
echo "Flatpak: $TARGET"
