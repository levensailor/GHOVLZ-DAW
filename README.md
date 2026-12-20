# GHOVLZ! DAW

A C++20 digital audio workstation with no JUCE dependency. It has a transport, arrangement and session views, a mixer, native devices, VST3 hosting, and project folders. It builds on Windows, Linux, and macOS from one CMake tree.

## Author

- Jeff Levensailor ([@levensailor](https://github.com/levensailor)) maintains this fork.
- The original GHOVLZ! DAW is by Decksounds ([decksounds13/GHOVLZ-DAW](https://github.com/decksounds13/GHOVLZ-DAW)).

## Platforms

| Platform | Window and renderer | Audio | MIDI |
| --- | --- | --- | --- |
| Windows | Win32, Direct2D on D3D11, then WARP, then the software canvas | WASAPI through miniaudio, optional ASIO | RtMidi (WinMM) |
| Linux | X11, software canvas | ALSA through miniaudio | RtMidi (ALSA) |
| macOS 11+ | Cocoa, software canvas | CoreAudio through miniaudio | RtMidi (CoreMIDI) |

Drawing goes through a small `Canvas` interface, so one paint function serves every platform. Plug-in hosting talks to the Steinberg VST3 SDK 3.8.1 directly. The ASIO SDK is downloaded into the build tree on Windows and is never committed.

## Download

The signed and notarized macOS DMG (Apple silicon and Intel, macOS 11+) is on the [Releases page](https://github.com/levensailor/GHOVLZ-DAW/releases/latest). Open it and drag **GHOVLZ DAW** to Applications. No account or login is needed.

## Build and deploy

There is nothing to deploy to a server. The app runs locally and needs no login. Every push to `main` builds and tests all three platforms on GitHub Actions. Pushing a `vX.Y.Z` tag publishes a signed DMG to Releases; see [BUILDING.md](BUILDING.md#releases).

Full steps for each platform, including Visual Studio, are in [BUILDING.md](BUILDING.md). The short version on macOS or Linux:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
"./build/bin/RELEASE/GHOVLZ DAW"
```

On Windows the app is `build\bin\RELEASE\GHOVLZ DAW.exe`.

`--screenshot <dir>` paints every view to PNG and exits, which is how CI checks the UI without a display.

## Logs

The app logs to the console and to a per-user file. The file rotates at 1 MB and keeps three backups (`ghovlz.log.1` to `ghovlz.log.3`).

| Platform | Log file |
| --- | --- |
| Windows | `%USERPROFILE%\AppData\Roaming\GHOVLZ\logs\ghovlz.log` |
| macOS | `~/Library/Logs/GHOVLZ/ghovlz.log` (also visible in Console.app) |
| Linux | `~/.config/ghovlz/logs/ghovlz.log` |

Each line reads `2026-12-20 08:46:23.000 EST INFO main.cpp:92 main() message`: a US Eastern timestamp, the level, the source file and line, and the function. The audio thread never logs. `GHOVLZ_LOG_INFO`, `GHOVLZ_LOG_WARN`, and `GHOVLZ_LOG_ERROR` in `src/core/Log.h` drop the message when called from the audio callback.

## Built assets

CI publishes these artifacts on each run of the [CI workflow](https://github.com/levensailor/GHOVLZ-DAW/actions/workflows/ci.yml):

| Artifact | Contents |
| --- | --- |
| [Release](https://github.com/levensailor/GHOVLZ-DAW/releases) `GHOVLZ-DAW-<version>.dmg` | Signed, notarized, universal macOS app, from the [Release workflow](https://github.com/levensailor/GHOVLZ-DAW/actions/workflows/release.yml) |
| `macos-app` | `GHOVLZ-DAW-macos-arm64.tar.gz`: the app, its assets, the plug-in scanner, and the test gain plug-in |
| `macos-frames` | Screenshots of every view from the macOS build |
| `linux-frames` | Screenshots of every view from the Linux build |
| `windows-warp-frames` | Screenshots of every view rendered through Direct2D WARP |

[BUILDING.md](BUILDING.md#run-a-ci-build-without-compiling) shows how to download and run the macOS build with the GitHub CLI.

## What runs today

- Transport, tempo, time signature, metronome, loop, locators
- Audio, MIDI, return, and master tracks, pre/post sends, plugin delay compensation
- Arrangement clips, session scenes, performance pads, mixer, device chain, piano roll, browser
- Undo and redo for project edits
- Native devices ported from the GHOVLZ EQ / DYN / analyzer work: EQ Eight, multiband dynamics, compressor, limiter, gate, saturator, filter, delay, reverb, chorus, flanger, phaser, utility, analyzer, wavetable, sampler, drum rack
- VST3 scan in a separate process, a blacklist, and in-process hosting of a plugin that loads
- Project folders (`project.json` plus 24-bit WAV). See [docs/PROJECT_FORMAT.md](docs/PROJECT_FORMAT.md)
- Offline WAV render
- Themes, including seeded themes from `--theme <seed>`

## Documentation

- [CONTRIBUTING.md](CONTRIBUTING.md): how to propose a change
- [CHANGELOG.md](CHANGELOG.md): features by date
- [docs/JUCE_PORTING_NOTES.md](docs/JUCE_PORTING_NOTES.md): what replaced each JUCE facility, the licenses, and the DSP and UI recipes
- [docs/AUDIO_DEVICE.md](docs/AUDIO_DEVICE.md): audio settings and device fallback
- [docs/SCREENSHOT_AUDIT.md](docs/SCREENSHOT_AUDIT.md): screenshots and a concept comparison
- [third_party/NOTICE.md](third_party/NOTICE.md): third-party notices
