# Changelog

Features by date, newest first. Bug fixes are not listed. Times are US Eastern.

## 2026-12-20

- 08:46 EST: feat(macos): build and run natively on macOS. A Cocoa window drives the shared software canvas, audio is CoreAudio, MIDI is CoreMIDI, and VST3 bundles load through the SDK's macOS loader. CI builds, tests, and packages a macOS tarball.
- 08:32 EST: feat: merge upstream decksounds13/GHOVLZ-DAW#4 (pass 3 engine P0s and warm UI restyle). Brings the shared_ptr graph publish, device reuse across republish, the audio settings file, device recovery, undo and redo, ASan and TSan CI jobs, and the warm UI restyle.

## 2026-11-19

- 00:12 EST: feat: GHOVLZ! DAW v0.1, JUCE-free, with ASIO fetched at build time (decksounds13/GHOVLZ-DAW#1).
