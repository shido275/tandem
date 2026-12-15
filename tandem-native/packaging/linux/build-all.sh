#!/usr/bin/env bash
# Build the Linux packages from an existing Tandem build.
# Usage: build-all.sh <build-dir> <output-dir>
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$ROOT/build}"
OUT_DIR="${2:-$ROOT/dist}"
VERSION="${TANDEM_VERSION:-0.1.0}"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"
OUT_DIR="$(mkdir -p "$OUT_DIR" && cd "$OUT_DIR" && pwd)"

# Make rpmbuild and the packaging helpers visible when they live in tools/.
if [ -d "$ROOT/../tools/packenv/bin" ]; then
    export PATH="$ROOT/../tools/packenv/bin:$PATH"
    export LD_LIBRARY_PATH="$ROOT/../tools/packenv/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
if [ -d "$ROOT/../tools/env/bin" ]; then
    export PATH="$ROOT/../tools/env/bin:$PATH"
fi

if [ ! -f "$BUILD_DIR/CPackConfig.cmake" ]; then
    echo "CPackConfig.cmake not found in $BUILD_DIR. Configure and build first." >&2
    exit 1
fi

cd "$BUILD_DIR"
for generator in DEB RPM TGZ TXZ TBZ2 ZIP; do
    echo "== CPack: $generator =="
    cpack -G "$generator" -B "$OUT_DIR"
done

TANDEM_VERSION="$VERSION" bash "$ROOT/packaging/linux/build-appimage.sh" "$BUILD_DIR" "$OUT_DIR"
TANDEM_VERSION="$VERSION" bash "$ROOT/packaging/linux/build-snap.sh" "$BUILD_DIR" "$OUT_DIR"
TANDEM_VERSION="$VERSION" bash "$ROOT/packaging/linux/build-arch.sh" "$BUILD_DIR" "$OUT_DIR"

echo "Linux packages are in $OUT_DIR"
