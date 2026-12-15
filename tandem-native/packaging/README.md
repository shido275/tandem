# Tandem packaging

All installers and packages come from the same CMake build and the files in
this folder.

| Platform | Formats | Generator / script |
| --- | --- | --- |
| Windows | `Tandem-<version>-win64.exe` (NSIS installer), `.zip` | CPack `NSIS`, `ZIP` |
| macOS | `Tandem-<version>-Darwin.dmg`, `.tar.gz` | CPack `DragNDrop`, `TGZ` |
| Linux | `.deb`, `.rpm`, `.tar.gz`, `.tar.xz`, `.tar.bz2`, `.zip` | CPack `DEB`, `RPM`, `TGZ`, `TXZ`, `TBZ2`, `ZIP` |
| Linux | `.AppImage` | `linux/build-appimage.sh` |
| Linux | `.snap` | `linux/build-snap.sh` (or `build-snapcraft.sh`) |
| Linux | `pkg.tar.zst` for Arch | `linux/build-arch.sh` |
| Linux | `.flatpak` | `linux/build-flatpak.sh` |

The Windows installer and the macOS DMG must be built on their own operating
systems because they use NSIS/Windows resources and `hdiutil`. The workflow in
`.github/workflows/packages.yml` builds all of them on GitHub runners.

## Dependencies

### Windows (windows-latest)

- CMake 3.22 or newer
- Visual Studio 2022 with the C++ desktop workload
- NSIS (`choco install nsis`)
- Git (for CMake FetchContent to download JUCE 8.0.15)

### macOS (macos-latest)

- CMake 3.22 or newer
- Xcode command line tools
- Git

### Linux (Ubuntu 24.04)

```sh
sudo apt-get update
sudo apt-get install -y \
  cmake ninja-build g++ git \
  libfreetype6-dev libfontconfig1-dev libasound2-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxinerama-dev \
  libxrender-dev libxfixes-dev libxcomposite-dev \
  libgl1-mesa-dev libglu1-mesa-dev libcurl4-openssl-dev \
  rpm dpkg-dev fakeroot patchelf squashfs-tools zstd \
  desktop-file-utils appstream
```

Optional formats:

- AppImage: `appimagetool` (the build script also looks for
  `tools/pack/appimagetool.AppImage`)
- Flatpak: `flatpak flatpak-builder` plus
  `org.freedesktop.Platform//24.08` and `org.freedesktop.Sdk//24.08`
- Snap with Snapcraft: `snap install snapcraft --classic`

## Build and package

```sh
cmake -S tandem-native -B tandem-native/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build tandem-native/build -j 4

# Linux: deb, rpm, tar.gz, tar.xz, zip, AppImage, snap, Arch package
bash tandem-native/packaging/linux/build-all.sh tandem-native/build tandem-native/dist

# Flatpak (needs the Flatpak runtime)
bash tandem-native/packaging/linux/build-flatpak.sh tandem-native/build tandem-native/dist
```

On Windows:

```powershell
cmake -S tandem-native -B tandem-native/build -G "Visual Studio 17 2022" -A x64
cmake --build tandem-native/build --config Release
cd tandem-native/build
cpack -C Release -G NSIS
cpack -C Release -G ZIP
```

On macOS:

```sh
cmake -S tandem-native -B tandem-native/build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build tandem-native/build --config Release -j 4
cd tandem-native/build
cpack -C Release -G DragNDrop
```

## Notes

- The Linux binary links `libfreetype`, `libfontconfig` and `libasound`; the
  deb and rpm declare these dependencies. The AppImage, snap and Flatpak bundle
  the matching library files.
- The AppImage, snap and Flatpak are unsigned. The Windows installer and macOS
  DMG are unsigned unless a certificate is supplied in the build environment.
- Regenerate icons with `python3 tandem-native/packaging/make-icons.py`.
