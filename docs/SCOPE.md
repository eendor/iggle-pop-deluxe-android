# Source scope

- The Android Activity and text-input bridge live in android/.
- perf/fast/ contains port-side touch, sprite-span, upload and frame-hint code.
- tools/iggle_story.py contains the user-input hook into the original Story Screen.

These files are only parts of the port. A complete build needs matching
licensed Windows game input, a local static translator and runtime,
generated ARM objects, the Android SDK/NDK and a JDK. The Windows program,
game data, APK binaries, lifted code, inherited runtime and signing material
are not included in Git. The Android APK is distributed separately under Releases.

Copyright remains with the respective owners. No additional license is
stated here for the port-specific files. The notices file lists applicable
terms for third-party components used in the APK and does not relicense
the original game.
