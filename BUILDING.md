# Building GHOVLZ! DAW

This is a CMake project. There is no Projucer file and there is no JUCE module path to set. CMake downloads the libraries it is allowed to fetch (Catch2, nlohmann/json, RtMidi, miniaudio, stb, and the VST3 SDK). You do not install those by hand.

Windows playback defaults to WASAPI. ASIO is optional and is not stored in this repository. See the ASIO section below.

## What to install

1. **Visual Studio 2022**, with the workload **Desktop development with C++**. That provides the MSVC compiler, the Windows SDK (Direct2D, DirectWrite, D3D11, DXGI, WIC, WASAPI), and CMake if you tick it in the installer.
2. **CMake 3.24 or newer.** Visual Studio 2022 ships a new enough CMake. You can also install CMake from https://cmake.org/download/ and leave "Add CMake to the system PATH" on.
3. **Git**, from https://git-scm.com/download/win. Take the defaults so `git` works in a terminal.

Confirm the three tools in **x64 Native Tools Command Prompt for VS 2022** or in a normal terminal where those programs are on the PATH:

```bat
git --version
cmake --version
cl
```

`cl` prints the MSVC version. If `cl` is not found, open the x64 Native Tools prompt from the Start menu instead of a plain Command Prompt.

## Clone

```bat
git clone https://github.com/levensailor/GHOVLZ-DAW.git
cd GHOVLZ-DAW
```

This is a fork of [decksounds13/GHOVLZ-DAW](https://github.com/decksounds13/GHOVLZ-DAW). The steps after the clone are the same for either repository.

## Configure

From the repository root:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
```

The first configure compiles nothing. It downloads dependencies and writes `build\GHOVLZ-DAW.sln`. Wait until it prints "Generating done".

## Open it in Visual Studio

Either of these works:

- **File > Open > Folder** and choose the repository root. Visual Studio uses the CMakeLists.txt directly. When it asks for a kit, choose the x64 kit.
- Or double-click `build\GHOVLZ-DAW.sln` (or use **File > Open > Project/Solution**).

The startup project is **GhovlzDAW**. CMake sets that. If Visual Studio starts a different target, right-click **GhovlzDAW** in Solution Explorer and choose **Set as Startup Project**.

## Build and run

In the toolbar set the configuration to **Release** and the platform to **x64**. Then **Build > Build Solution**, or press F5 to build and run.

The program you launch is:

```text
build\bin\RELEASE\GHOVLZ DAW.exe
```

That path is under the `build` directory you created with `-B build`. The folder name is `RELEASE` in capitals because the CMake output directories are set that way for every configuration.

Two VST3 bundles are built next to it for tests and the generic plugin window:

```text
build\VST3\Release\GHOVLZ Test Gain.vst3
build\VST3\Release\GHOVLZ Crash.vst3
```

Each `.vst3` path is a folder. The Windows binary inside the gain plugin is:

```text
build\VST3\Release\GHOVLZ Test Gain.vst3\Contents\x86_64-win\GHOVLZ Test Gain.vst3
```

The crash plugin is only there so the out-of-process scanner can prove it blacklists a plugin that aborts. Do not load it in a host you care about.

The test program and the scanner are:

```text
build\bin\RELEASE\GhovlzTests.exe
build\bin\RELEASE\GhovlzPluginScan.exe
```

From the build directory you can run the tests with:

```bat
ctest --test-dir build -C Release --output-on-failure
```

## Linux

The Linux build is for development and for the screenshot pass. It uses the same sources. Direct2D is Windows-only; Linux draws with the software canvas and opens an X11 window.

```bash
sudo apt-get install -y ninja-build pkg-config g++ cmake libasound2-dev libx11-dev libxext-dev xvfb fonts-liberation
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build
ctest --test-dir build --output-on-failure
```

The executable is:

```text
build/bin/RELEASE/GHOVLZ DAW
```

Screenshots of every main view. Linux writes the software canvas. On Windows the same flag goes through `openRenderer`: hardware D3D11, then WARP, then software. `--force-warp` skips the hardware device and fails if the backend is not `WARP`. The PNG is read back from the Direct2D target.

```bash
"./build/bin/RELEASE/GHOVLZ DAW" --screenshot docs/screenshots
```

## macOS

macOS 11 or newer, on Apple silicon or Intel. The window is Cocoa and draws the same software canvas as Linux, scaled to fit the window. Audio is CoreAudio through miniaudio, MIDI is CoreMIDI through RtMidi, and VST3 bundles load through the SDK's macOS module loader.

Install the Xcode command line tools, CMake, and Ninja:

```bash
xcode-select --install
brew install cmake ninja
```

Configure, build, and test from the repository root:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Run it:

```bash
"./build/bin/RELEASE/GHOVLZ DAW"
```

The audio device opens duplex, so macOS asks for microphone access the first time, on behalf of the terminal you launched from. If you decline, playback still works and recorded takes are silent.

Keys: Space plays and stops, 1 to 8 switch views, Cmd+Z undoes, Shift+Cmd+Z redoes, and Esc or Cmd+Q quits.

The test plug-ins are bundles under `build/VST3/Release/`. Plug-in editors (`NSView`) are not embedded on macOS yet, so the plug-in page shows the host's parameter list, and the HOST-07 editor test is skipped on macOS.

### Run a CI build without compiling

Every push to `main` builds `GHOVLZ-DAW-macos-arm64.tar.gz` in the `macos-app` artifact. It holds the app, its `assets` folder, the plug-in scanner, and the test gain plug-in. With the GitHub CLI:

```bash
run=$(gh run list --repo levensailor/GHOVLZ-DAW --workflow CI --branch main --status success --limit 1 --json databaseId --jq '.[0].databaseId')
gh run download "$run" --repo levensailor/GHOVLZ-DAW --name macos-app
tar -xzf GHOVLZ-DAW-macos-arm64.tar.gz
cd GHOVLZ-DAW-macos-arm64
"./GHOVLZ DAW"
```

The binary is ad hoc signed, not notarized. `gh` does not quarantine what it downloads. If you download the artifact through a browser instead, run `xattr -dr com.apple.quarantine GHOVLZ-DAW-macos-arm64` before launching.

## Releases

Pushing a tag such as `v0.2.0` runs `.github/workflows/release.yml` on a GitHub macOS runner. It builds a universal (`arm64;x86_64`) Release tree, runs the tests, packages `GHOVLZ DAW.app`, signs it with the Developer ID certificate and the hardened runtime, notarizes and staples both the app and the DMG, and publishes `GHOVLZ-DAW-<version>.dmg` on the Releases page. The release notes are the newest section of `CHANGELOG.md`.

```bash
git tag v0.2.0
git push origin v0.2.0
```

To release a commit without pushing a tag, run `gh workflow run release.yml -f tag=v0.2.0`. The workflow creates the tag on that commit.

The app bundle holds the executable and `GhovlzPluginScan` in `Contents/MacOS`, the `assets` folder in `Contents/Resources`, and the test gain plug-in in `Contents/PlugIns`. Its entitlements (`tools/macos/GHOVLZ-DAW.entitlements`) allow audio input and turn off library validation so third-party VST3 plug-ins load. The bundle id is `com.levensailor.ghovlz-daw`.

The workflow reads these repository secrets. A release fails rather than publishing an unsigned DMG if any are missing.

| Secret | Value |
| --- | --- |
| `DEVELOPER_ID_IDENTITY` | Name or team id that matches the "Developer ID Application" certificate |
| `DEVELOPER_ID_CERT_P12` | `base64 -i cert.p12` of that certificate and its private key |
| `DEVELOPER_ID_CERT_PASSWORD` | The `.p12` export password |
| `APPLE_ID`, `APPLE_NOTARIZATION_PASSWORD`, `APPLE_TEAM_ID` | Apple ID, an app-specific password, and the team id, for `notarytool` |

`tools/macos/make-dmg.sh <version> build` packages a local Release build the same way. Without the signing variables it makes an ad hoc signed DMG that is not notarized.

## ASIO

The Steinberg ASIO SDK is not in this repository. Its terms do not allow us to commit the headers, the sources, or a vendored copy. CMake downloads `ASIO-SDK_2.3.4_2025-10-15.zip` into the `build` directory when you configure on Windows. `GHOVLZ_WITH_ASIO` defaults to ON on Windows and OFF everywhere else. The download stays in the build tree.

If you already have the SDK, point CMake at it and it will not download anything:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DGHOVLZ_ASIO_SDK_DIR=C:\SDKs\ASIOSDK
```

The directory must contain `common\asio.h`. Turn the backend off with `-DGHOVLZ_WITH_ASIO=OFF`. The app then uses WASAPI only.

In the running app, WASAPI is the default. Choose ASIO by passing an `AudioSettings` whose `backend` is `"asio"` (shared or exclusive WASAPI uses `"wasapi"`). A closed-source release that links ASIO still needs Steinberg's proprietary licence. CI fails if `asio.h`, `iasiodrv.h`, `asiodrivers.cpp`, or the other SDK filenames are ever committed. The check is `python tools/check_no_asio_sdk.py`.

## Licenses that affect the build

- **VST3 SDK 3.8.1** (tag `v3.8.1_build_84`) is fetched by CMake. That tag is MIT, Copyright (c) 2026 Steinberg Media Technologies GmbH. This tree does not use the older 3.7 SDK, which is proprietary or GPL.
- **ASIO SDK 2.3.4** is fetched into the build tree on Windows, or read from `GHOVLZ_ASIO_SDK_DIR`. It is not committed. See `src/audio/AsioBackend.h` and `third_party/NOTICE.md`.
- This is an internal build. Do not redistribute the VST3 SDK or an ASIO-linked binary without checking Steinberg's terms.
