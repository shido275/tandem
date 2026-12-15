#!/usr/bin/env bash
# Install the build and packaging dependencies on macOS.
set -euo pipefail

if ! command -v brew >/dev/null 2>&1; then
    echo "Homebrew is required: https://brew.sh"
    exit 1
fi

brew install cmake ninja
xcode-select --install 2>/dev/null || true
echo "macOS build dependencies installed."
