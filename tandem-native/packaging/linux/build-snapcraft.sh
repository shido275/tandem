#!/usr/bin/env bash
# Build the snap with Snapcraft. Needs snapcraft installed.
# Usage: build-snapcraft.sh <build-dir> <output-dir>
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$ROOT/build}"
OUT_DIR="${2:-$ROOT/dist}"
VERSION="${TANDEM_VERSION:-0.1.0}"
OUT_DIR="$(mkdir -p "$OUT_DIR" && cd "$OUT_DIR" && pwd)"

if ! command -v snapcraft >/dev/null 2>&1; then
    echo "snapcraft is not installed. Install it with: sudo snap install snapcraft --classic" >&2
    exit 1
fi

BINARY="${TANDEM_BINARY:-$BUILD_DIR/Tandem_artefacts/Release/Tandem}"
if [ ! -x "$BINARY" ]; then
    echo "Tandem binary not found at $BINARY" >&2
    exit 1
fi

WORK="$OUT_DIR/snapcraft-work"
rm -rf "$WORK"
mkdir -p "$WORK/files/lib"
install -m 755 "$BINARY" "$WORK/files/Tandem"
cat > "$WORK/files/tandem" <<'EOF'
#!/bin/sh
export LD_LIBRARY_PATH="$SNAP/usr/lib:$SNAP/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$SNAP/bin/Tandem" "$@"
EOF
chmod 755 "$WORK/files/tandem"

LIB_DIR="${TANDEM_LIB_DIR:-$ROOT/../tools/env/lib}"
if [ -d "$LIB_DIR" ]; then
    for name in libfreetype.so.6 libfontconfig.so.1 libasound.so.2 \
                libpng16.so.16 libexpat.so.1 libz.so.1; do
        if [ -e "$LIB_DIR/$name" ]; then
            cp -L "$LIB_DIR/$name" "$WORK/files/lib/$name"
        fi
    done
fi

sed -e 's/^Exec=Tandem/Exec=tandem/' -e 's/^Icon=.*/Icon=tandem/' \
    "$ROOT/packaging/linux/com.tandem.audio.Tandem.desktop" \
    > "$WORK/files/tandem.desktop"
chmod 644 "$WORK/files/tandem.desktop"
install -m 644 "$ROOT/packaging/icons/tandem-256.png" "$WORK/files/tandem.png"
sed "s/version: '0.1.0'/version: '${VERSION}'/" "$ROOT/packaging/linux/snapcraft.yaml" > "$WORK/snapcraft.yaml"

(cd "$WORK" && snapcraft pack --output="$OUT_DIR/tandem_${VERSION}_amd64.snap")
echo "Snap: $OUT_DIR/tandem_${VERSION}_amd64.snap"
