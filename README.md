# Iggle Pop Deluxe Android

An unofficial static recompilation of the Windows game for Android ARM64 and ARMv7, with Vulkan presentation, direct touch controls, and an Android keyboard for player names.

## Download

- [Android APK and release notes](https://github.com/eendor/iggle-pop-deluxe-android/releases/tag/v1.0.0)
- Android 8+, a compatible ARM CPU and Vulkan support are required. One APK contains both ABIs.

## Controls

- Tap menus. During a maze, drag anywhere on the playfield to steer.
- Tap briefly to boost, or tap with a second finger while steering.
- Tap **[Esc] to skip.** at the bottom right while a story is playing.
- The mouse pointer is hidden. The game's direction indicators and text caret are unchanged.

The current port fills the landscape window by stretching the original 640 × 480 image. It targets a 60 Hz cadence; actual frame rates depend on the device.

## Scope

This source tree contains selected port layers, not a standalone build. The original Windows program, gameplay assets and generated code are not in Git. The separately published APK is the bundled Android distribution. See [source scope](docs/SCOPE.md) and [third-party notices](THIRD_PARTY_NOTICES.txt).

Iggle Pop Deluxe and its original art, audio and program are the property of their respective owners. This project is not affiliated with or endorsed by PopCap or its publishers.
