# Android document access

The [tablet port](https://github.com/tone-3000/tone3000-plugin/pull/403)
already shares its editor and audio engine with the iPad app. This
[follow-up](https://github.com/Majkey25/tone3000-plugin/compare/5d1f22a40370a1cdd76a3975af1fe0fd937abb99...1f8b5808b8f4fa7ac8c7e5cae7a73d1b296ed35a)
lets a player pick local models and move preset backups through Android
Files without an account or a broad storage permission.

## What to try

1. In a tile menu, use **Load File** for one A2 NAM or WAV impulse response.
   Use **Load Folder** to choose several files together. Android may show
   unrelated files. The app checks names and contents after selection.
2. In **Plugin Settings**, use **Export Presets**. Wait for the confirmation.
   A failed export can leave an incomplete ZIP. Save again under a fresh name.
3. Use **Import Presets** to load either a backup ZIP or a `.t3kpreset`.
   Check the [tablet test plan](https://github.com/Majkey25/tone3000-plugin/blob/1f8b5808b8f4fa7ac8c7e5cae7a73d1b296ed35a/docs/android.md#tablet-smoke-test)
   before relying on a backup.

```mermaid
sequenceDiagram
    actor Player
    participant Editor
    participant Files as Android Files
    participant Worker
    Player->>Editor: Load File on a tile
    Editor->>Editor: Remember rig and tile
    Editor->>Files: Open document picker
    Files-->>Editor: Selected document URI
    Editor->>Worker: Read with picker permission
    Worker->>Worker: Check type, byte limit and contents
    Worker-->>Editor: Return validated models or error
    alt Same destination and valid selection
        Editor->>Editor: Load through the existing chain
    else Changed rig or unreadable file
        Editor-->>Player: Explain why the selection was skipped
    end
```

## Tablet emulator

The [Android follow-up](https://github.com/tone-3000/tone3000-plugin/pull/406) at
`1f8b580` ran on an Android 15 Pixel Tablet emulator at 1600 × 1000.
The x86_64 image translated the ARM64 debug APK. The test used the Android
Files picker and local synthetic fixtures. Hardware latency, a physical ARM
tablet, USB audio, a footswitch and cloud providers remain unverified.

1. Load a NAM and a cabinet WAV, save **Tablet Rig** and export the ZIP.
   The ZIP passed CRC checks and contained both files byte for byte.
2. Import an individual preset. Select Model 10 and Model 2 together in reverse
   order. The picker result displayed Model 2 first and switched to Model 10.
3. Reinstall with empty app storage, import the ZIP and open **Tablet Rig**.
   Both blocks loaded. Cancelling a subsequent picker left the rig unchanged.
4. Import that ZIP into a fresh [Windows library](../PORTABLE-BACKUPS.md#what-ran).
   The amp and cabinet loaded. The original preset-only index reader accepted
   the re-exported archive.

On Linux, the pinned toolchain built and integrity-checked the ARM64 release
APK for the [base](https://github.com/Majkey25/tone3000-plugin/actions/runs/50065815346/job/154348121695)
and the [follow-up](https://github.com/Majkey25/tone3000-plugin/actions/runs/50065815346/job/154348122223).
Release lint failed on both with 31 errors and 28 warnings. JUCE MIDI accounts
for 30 permission diagnostics and ComponentPeerView for one constant diagnostic.

## Repeat the ZIP writer checks

This directory is an independent Gradle test project. The build copies the
selected checkout's [PresetDocuments.java](https://github.com/Majkey25/tone3000-plugin/blob/1f8b5808b8f4fa7ac8c7e5cae7a73d1b296ed35a/android/app/src/main/java/com/TONE3000/TONE3000/PresetDocuments.java)
into its own generated sources. The app does not depend on Robolectric.

From this directory, with Java 17, Android SDK 36 and Gradle 9.8.2, point
`pluginRoot` to the checkout of the follow-up.

```sh
gradle --no-daemon -PpluginRoot=/absolute/path/to/tone3000-plugin testDebugUnitTest
```

The [six tests](src/test/java/com/TONE3000/TONE3000/PresetDocumentsTest.java)
ran under Robolectric 4.18 at API 29. They use a generated ZIP with
deterministic bytes and a simulated Android resolver.

| Case | Expected outcome | Result |
| --- | --- | --- |
| Valid destination | Every byte matches after copying | Pass |
| Write fails | Failure reported, retry succeeds | Pass |
| Closing the stream fails | Failure reported even after a successful write | Pass |
| Provider denies access | Failure returned to the caller | Pass |
| Empty or missing source | No bytes written | Pass |
| Non-provider URL | Destination rejected | Pass |

These are JVM tests. They do not open Files, call through JNI or validate
hardware audio. The [native regression tests](https://github.com/Majkey25/tone3000-plugin/blob/1f8b5808b8f4fa7ac8c7e5cae7a73d1b296ed35a/test/src/local_load_tests.cpp)
cover the separate model-loading path.
