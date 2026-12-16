# Tandem

Tandem is a native audio workstation for arranging clips, recording audio, editing piano rolls, mixing tracks and modulating parameters. It hosts VST3 and CLAP instrument and effect plug-ins on Windows, macOS and Linux, plus Audio Units on macOS. ARA-capable VST3 and AU plug-ins can run as ARA effects. AAX plug-ins cannot be loaded directly; Tandem offers the installed VST3, AU or CLAP version of an installed AAX plug-in. DirectX plug-ins are not supported.

Tandem also runs Lua ReaScripts and installs Lua ReaPack add-ons. JSFX effects, themes, EEL2/Python scripts and compiled REAPER extensions are not supported.

The native app uses C++17 and JUCE 8.0.15. Its source is in `tandem-native/`. The older React prototype in `src/` is not part of the native build.

## Project data and notes

Open the **PROJECT DATA** tab in the dock. It combines a Studio One-style Song Information form with Sonar-style project notes.

- **SONG INFORMATION** edits title, artist, album, genre, year, key and copyright. The track, item, marker and length totals update with the song.
- **PROJECT NOTES** has two tabs: **NOTES** and **LYRICS**. Both save with the project. ReaScripts can read and write notes with `reaper.GetSetProjectNotes`.
- **MUSICBRAINZ MATCH** searches the public MusicBrainz database for a song (recording) or an album (release). Select a result and press **USE MATCH** to fill Artist, Album, Year and Genre and save the MusicBrainz ID and link. A song match also fills Title; an album match keeps the current title. **OPEN** opens the result on musicbrainz.org.
- MusicBrainz search needs network access and the system `curl` command. Tandem sends a descriptive User-Agent and one request at a time.

## ReaScripts and REAPER add-ons

Open the **SCRIPTS** tab in the dock. Tandem runs Lua ReaScripts with a REAPER-compatible `reaper.*` API and the legacy `RPR_*` names. It also scans REAPER's Scripts folder and installs Lua packages from ReaPack repositories.

### Scripts

- Tandem embeds Lua 5.4.7 (MIT license) in `tandem-native/ThirdParty/lua`.
- Tandem scripts live in `Documents/Tandem/Scripts` (`~/Documents/Tandem/Scripts` on Linux and macOS, `%USERPROFILE%\Documents\Tandem\Scripts` on Windows). Use **INSTALL...** to copy a `.lua` file there, or **OPEN FOLDER** to manage files yourself.
- Tandem also scans the REAPER resource folder: `~/.config/REAPER/Scripts` on Linux, `~/Library/Application Support/REAPER/Scripts` on macOS and `%APPDATA%\REAPER\Scripts` on Windows. Set `TANDEM_REAPER_PATH` or `REAPER_RESOURCE_PATH` to use another resource folder.
- Select a script and press **RUN SCRIPT**. Console output and errors appear in the panel. `reaper.ShowConsoleMsg` and `print` write to it.
- Scripts can read and change tracks, items, takes, MIDI notes, markers, loop points, tempo, transport and project or track ext state. Changes are saved with the session and can be undone.
- `reaper.APIExists` returns false for functions Tandem does not implement. Unsupported calls are absent, so a script fails with a clear Lua error instead of silently doing nothing.

### ReaPack add-ons

- Open **REAPACK** in the SCRIPTS tab, press **ADD REPOSITORY...**, and enter a ReaPack `index.xml` URL or a local path.
- Tandem lists every package. It installs `type="script"` packages that use Lua, including extra `<source file="...">` files next to the main script. Installed files go to `Documents/Tandem/Scripts/Add-ons/<repository>/<category>/<script>/`.
- JSFX effects, themes, language packs, EEL2/Python scripts and compiled REAPER extensions (such as SWS) are listed but cannot be installed or run. Tandem shows the reason in the panel.

### Limits

- Only Lua ReaScripts run. There is no JSFX/EEL2 engine, no theme loader and no native REAPER extension ABI.
- The API is a subset. FX, chunk, time-selection, recording and save-as APIs are not available. Tandem supports up to 16 tracks, markers but not regions, and quarter-note beats with 960 PPQ.
- Remote repository downloads use the system `curl` command.

## Requirements

The first CMake configure downloads JUCE 8.0.15, so you need network access and Git.

### Linux

Tandem is built and packaged on Ubuntu 24.04. Run this command from the repository root to install the build and packaging tools:

```sh
sudo bash tandem-native/packaging/linux/install-deps-ubuntu.sh
```

You can also install the dependencies by hand:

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

The dependency script also downloads `appimagetool` to `tools/pack/appimagetool.AppImage`.

### Windows

- Windows 10 or newer, 64-bit
- Visual Studio 2022 with the "Desktop development with C++" workload
- CMake 3.22 or newer
- Git
- NSIS, to build the `.exe` installer

To install the tools with Chocolatey, run this command from an elevated PowerShell prompt in the repository root:

```powershell
powershell -ExecutionPolicy Bypass -File tandem-native\packaging\windows\install-deps.ps1
```

### macOS

- Xcode Command Line Tools
- CMake 3.22 or newer
- Git

With Homebrew, run this from the repository root:

```sh
bash tandem-native/packaging/macos/install-deps.sh
```

## Build from source

### Linux

```sh
cmake -S tandem-native -B tandem-native/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build tandem-native/build -j 4
```

Run the app from the build folder:

```sh
./tandem-native/build/Tandem_artefacts/Release/Tandem
```

To run a headless render check:

```sh
./tandem-native/build/Tandem_artefacts/Release/Tandem --selftest
```

To check ReaScript and ReaPack support:

```sh
./tandem-native/build/Tandem_artefacts/Release/Tandem --scripttest
```

### Windows

Run these commands from the repository root in a Developer PowerShell prompt:

```powershell
cmake -S tandem-native -B tandem-native/build -G "Visual Studio 17 2022" -A x64
cmake --build tandem-native/build --config Release
```

Run the app:

```powershell
.\tandem-native\build\Tandem_artefacts\Release\Tandem.exe
```

### macOS

```sh
cmake -S tandem-native -B tandem-native/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build tandem-native/build --config Release -j 4
open tandem-native/build/Tandem_artefacts/Release/Tandem.app
```

The macOS command above builds a universal app for Apple silicon and Intel Macs.

## Build packages

### Linux

After the build, run this from the repository root:

```sh
bash tandem-native/packaging/linux/build-all.sh tandem-native/build tandem-native/dist
```

This creates these packages in `tandem-native/dist/`:

- `tandem_0.1.0_amd64.deb` for Debian and Ubuntu
- `tandem-0.1.0-1.x86_64.rpm` for Fedora and RHEL
- `Tandem-0.1.0-Linux.tar.gz`, `.tar.xz`, `.tar.bz2` and `.zip` archives
- `Tandem-0.1.0-x86_64.AppImage` (needs `appimagetool`; set `APPIMAGETOOL` if it is not in `tools/pack/` or `PATH`)
- `tandem_0.1.0_amd64.snap`
- `tandem-0.1.0-1-x86_64.pkg.tar.zst` for Arch Linux

To build a Flatpak, install `flatpak` and `flatpak-builder`, add the runtime, then run the script:

```sh
flatpak remote-add --if-not-exists --user flathub https://flathub.org/repo/flathub.flatpakrepo
flatpak install --user -y flathub org.freedesktop.Platform//24.08 org.freedesktop.Sdk//24.08
bash tandem-native/packaging/linux/build-flatpak.sh tandem-native/build tandem-native/dist
```

This creates `tandem-native/dist/Tandem-0.1.0-x86_64.flatpak`.

### Windows

Run these commands from the repository root in a Developer PowerShell prompt. NSIS must be in `PATH`:

```powershell
cd tandem-native\build
cpack -C Release -G NSIS
cpack -C Release -G ZIP
```

The commands create the NSIS installer (`Tandem-0.1.0-win64.exe`) and a `.zip` archive in `tandem-native/build/`.

### macOS

Run these commands from the repository root:

```sh
cd tandem-native/build
cpack -C Release -G DragNDrop
cpack -C Release -G TGZ
```

The commands create `Tandem-0.1.0-Darwin.dmg` and `Tandem-0.1.0-Darwin.tar.gz` in `tandem-native/build/`.

### GitHub Actions

The workflow in `.github/workflows/packages.yml` builds the packages on GitHub runners. Windows and macOS packages must be built on their own operating systems, so use this workflow or a matching machine for those formats.

## Landing page and release notes

The static landing page lives in `docs/` and is ready to host with GitHub Pages:

- `docs/index.html` shows the DAW features, screenshots and the latest release notes.
- `docs/downloads.html` lists downloads for Windows, macOS and Linux with install notes.
- `docs/data/releases.json` stores the published releases and release assets for both pages.

To publish the site, open Settings > Pages, set the source to **Deploy from a branch**, choose branch `main` and folder `/docs`, then save. The site URL is `https://shido275.github.io/tandem/`. A private repository needs a GitHub plan that supports Pages for private repositories; otherwise make the repository public first.

Release notes stay in sync in two ways:

- The release job in `.github/workflows/packages.yml` creates or updates the GitHub release with generated notes, runs `.github/scripts/sync-release-notes.py`, and commits the updated `docs/data/releases.json` to `main`.
- `.github/workflows/sync-releases.yml` runs when a release is published, edited or deleted on GitHub, and can also be run by hand. It runs the same sync script and commits `docs/data/releases.json`.

The landing page and downloads page read `docs/data/releases.json`. To preview the site locally, run this from the repository root and open `http://localhost:8000/`:

```sh
python3 -m http.server 8000 --directory docs
```

## Install packages

### Linux

The `.deb` and `.rpm` packages declare the needed runtime libraries. The AppImage, snap and Flatpak bundle them.

Debian and Ubuntu:

```sh
sudo apt install ./tandem_0.1.0_amd64.deb
```

Start Tandem from the application menu, or run `Tandem`.

Fedora and RHEL:

```sh
sudo dnf install ./tandem-0.1.0-1.x86_64.rpm
```

Start Tandem from the application menu, or run `Tandem`.

Arch Linux:

```sh
sudo pacman -U ./tandem-0.1.0-1-x86_64.pkg.tar.zst
```

Start Tandem from the application menu, or run `Tandem`.

AppImage:

```sh
chmod +x Tandem-0.1.0-x86_64.AppImage
./Tandem-0.1.0-x86_64.AppImage
```

Snap:

```sh
sudo snap install --dangerous ./tandem_0.1.0_amd64.snap
snap run tandem
```

The snap is unsigned, so `--dangerous` is required for a local install.

Flatpak:

```sh
flatpak install --user ./Tandem-0.1.0-x86_64.flatpak
flatpak run com.tandem.audio.Tandem
```

Tar archives:

```sh
tar -xzf Tandem-0.1.0-Linux.tar.gz
./Tandem-0.1.0-Linux/usr/bin/Tandem
```

To install the tar archive files to `/usr`:

```sh
sudo tar -xzf Tandem-0.1.0-Linux.tar.gz -C / --strip-components=1
Tandem
```

The `.zip` archive has the same layout as the `.tar.gz` archive. Extract it, then run `Tandem-0.1.0-Linux/usr/bin/Tandem`.

A raw Linux binary needs `libfreetype6`, `libfontconfig1`, and `libasound2` (`libasound2t64` on Ubuntu 24.04), plus the X11 and OpenGL libraries from the dependency list above.

### Windows

Run `Tandem-0.1.0-win64.exe` and follow the installer. The installer adds Start Menu and desktop shortcuts and an uninstall entry. ASIO audio devices are supported when an ASIO driver is installed.

To use the ZIP file instead, extract it and run `Tandem.exe`.

The installer and ZIP are unsigned unless a certificate is supplied at build time. Windows SmartScreen may show a warning for an unsigned build.

### macOS

Open `Tandem-0.1.0-Darwin.dmg` and drag `Tandem.app` to the Applications folder. You can also extract the `.tar.gz` archive and move `Tandem.app` to Applications.

The DMG is unsigned unless a certificate is supplied at build time. If macOS blocks the first launch, right-click `Tandem.app` and choose Open, or allow it in System Settings > Privacy & Security.
