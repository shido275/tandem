#!/usr/bin/env bash
# Install the build and packaging dependencies on Ubuntu/Debian.
# Usage: sudo bash packaging/linux/install-deps-ubuntu.sh
set -euo pipefail

if [ "$(id -u)" -ne 0 ]; then
    echo "Run this script with sudo." >&2
    exit 1
fi

apt-get update
apt-get install -y \
    cmake ninja-build g++ git \
    libfreetype6-dev libfontconfig1-dev libasound2-dev \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxinerama-dev \
    libxrender-dev libxfixes-dev libxcomposite-dev \
    libgl1-mesa-dev libglu1-mesa-dev libcurl4-openssl-dev \
    rpm dpkg-dev fakeroot patchelf squashfs-tools zstd \
    desktop-file-utils appstream

if [ ! -x "$(dirname "$0")/../../../tools/pack/appimagetool.AppImage" ]; then
    mkdir -p "$(dirname "$0")/../../../tools/pack"
    curl -L --fail -o "$(dirname "$0")/../../../tools/pack/appimagetool.AppImage" \
        https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
    chmod +x "$(dirname "$0")/../../../tools/pack/appimagetool.AppImage"
fi

echo "Core dependencies installed."
echo "Optional Flatpak: apt-get install -y flatpak flatpak-builder elfutils"
echo "Optional Snapcraft: snap install snapcraft --classic"
