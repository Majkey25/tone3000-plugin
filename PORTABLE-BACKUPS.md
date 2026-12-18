# Carry a show to another computer

[All contributions](README.md) · [Backup PR #407](https://github.com/tone-3000/tone3000-plugin/pull/407) · [Format, limits and recovery](https://github.com/Majkey25/tone3000-plugin/blob/04d25092201edba0f8567663894c32fae3b57498/plugin/docs/preset-backups.md)

A player can move saved rigs to an offline computer with one ZIP. The destination keeps its existing presets. A second import adds another copy.

1. Store the [scenes](integration/scenes.md) you want to keep, then **save or update the named preset**. Wait for the amp and cabinet to load before saving.
2. With [Live](integration/live.md) available, check the order in a named setlist. The backup includes referenced factory sounds. It keeps missing positions in place.
3. Choose **Plugin Settings → Export Presets**. Use a fresh filename and read the result. A warning about a missing model means the settings travelled but the sound may still need a download.
4. Choose **Plugin Settings → Import Presets** on the other computer. Reopen Live and select the imported list. Disconnect the network and play the first, repeated and final entries. Try the scene switches and check MIDI assignments before the show.

Keep the old backup until the new one plays. The ZIP excludes unsaved edits, audio recordings, DAW sessions, device settings, calibration profiles, MIDI mappings and account data. A build without Scenes can transport the stored bank but can lose it on resave. Live and Scenes each need their own feature code for playback.

```mermaid
flowchart LR
    V["Verse preset with scenes"] --> B["Export Presets"]
    C["Chorus preset"] --> B
    S["Setlist: Verse, Chorus, Verse"] --> B
    B --> Z["ZIP on a USB drive"]
    Z --> I["Import Presets"]
    I --> A["Verse (2)"]
    I --> D["Chorus"]
    P["Positions 1 and 3"] --> A
    Q["Position 2"] --> D
```

In this example the destination already has a preset named Verse. The importer assigns fresh IDs and points both verse positions at Verse (2). The original Verse stays unchanged. A missing song keeps its name and position until you replace it.

## Moving an installed effect

Save the named preset first. A ZIP carries the settings the effect provided, including opaque binary data. It cannot install or license the effect. Install a compatible version separately and reconnect a missing slot to an approved local copy. When space permits, `backup.json` lists VST3 names in `requiredVst3` and other formats in `otherPlugins`. An absent checklist does not mean the rig has no dependencies.

[Watch the Bass Foundry transfer](https://github.com/tone-3000/tone3000-plugin/pull/407). In a Windows integration test the plug-in was unavailable during a second export. Its 4,691-byte state survived both transfers byte for byte. After reconnecting, Clean Input read 0.219048, just as it did after a direct recall. This checks preset data. A loop or take still needs its own audio export.

## What ran

| Check | Result and boundary |
| --- | --- |
| [Windows, release build](https://github.com/tone-3000/tone3000-plugin/pull/407) | 390 processor tests, including 23 backup tests, and 2,523 UI assertions passed. Two extra local probes verified a second process trying to write during commit and a locked order file. Both preserved the existing library. |
| [Scenes plus backup](https://github.com/Majkey25/tone3000-plugin/actions/runs/50073557284/job/154375127923) | 41 tests passed. The test exported a preset with two scenes, imported it into an empty library, loaded the amp and cabinet and recalled both levels. |
| [Live plus backup](https://github.com/Majkey25/tone3000-plugin/actions/runs/50075935121/job/154383506245) | 28 targeted processor tests and 2,848 UI assertions passed. The real Live reader in the testbed read the JSON from two imports. It kept the positions, names, distinct copies and Program Change mode. The testbed uses a mock backend. |
| [Android to Windows](android-documents/README.md#tablet-emulator) | A version 1 ZIP made on an Android 15 emulator loaded the amp and cabinet on Windows. The original index reader accepted the re-exported version 1 ZIP. This tested the file boundary between two builds. |
| [Apple Silicon](https://github.com/Majkey25/tone3000-plugin/actions/runs/50073557284/job/154375127223) and [Ubuntu](https://github.com/Majkey25/tone3000-plugin/actions/runs/50073557284/job/154375127803) | Each passed 390 processor tests, native UI tests, EQ gestures and strictness 10 VST3 validation. AU passed on macOS. Ardour 9 passed LV2 and VST3 audio and VST3 parameter reload on Linux. |
| [iPad simulator](https://github.com/Majkey25/tone3000-plugin/actions/runs/50073557284/job/154375127627) | The app and AUv3 compiled. The simulator build did not exercise the share sheet or a physical audio interface. |

Linux validation still reports the 299 metadata errors and 93 failing lint checks seen in the [release comparison](https://github.com/Majkey25/tone3000-plugin/actions/runs/49661046042/job/152959413070). CLAP warned about accepting invalid state on all three desktop platforms. The host fixes are independent. The tests cover reported write failures. A crash between separate settings and library writes can still require recovery.

## One archive with Live and Scenes

A [separate Linux run](https://github.com/Majkey25/tone3000-plugin/actions/runs/50084774232/job/154414715454) combined the backup implementation at `74e01de` with the [existing integration build](https://github.com/Majkey25/tone3000-plugin/commit/9e0073dfd38fee116288f2038f4327453a55fd09). That build already connects Live to Scenes. The [test workflow](https://github.com/Majkey25/tone3000-plugin/blob/78fa6123b90613c04ebf705a072fea4063a73437/.github/workflows/portable-show.yml) includes the four conflict resolutions and the test source.

1. Save Quiet and Loud in a Verse preset with an embedded NAM amp and cabinet IR. Export **Verse → Bridge → Verse** with setlist Program Change mode enabled.
2. Destroy the source processor. Import the ZIP into an empty library on a second processor. Verify new preset IDs, the repeated Verse ID and the Program Change preference.
3. While a synthetic 250 Hz signal runs through the processor, preload each restored preset and play the first verse with Quiet, the bridge without a scene and the final verse with Loud. Check both models, the active scene, normalized output values of 0.45 and 0.65 for the verses and non-silent output at every stop.

The scenario passed three consecutive runs, then passed again with all 48 selected tests. This exercises the Live processor calls directly. The separate editor test covers the setlist reader. The combined run did not drive a pedal, click the editor or load the plugin into a DAW.

## Combining revisions

The base for each pair is `39e0060`. The table lists files in conflict with [the backup revision](https://github.com/Majkey25/tone3000-plugin/commit/74e01de0cebd71d2d9b2695e42e10f4347f8a34c) using `git merge-tree --write-tree --name-only --no-messages`. A clean text merge does not establish runtime compatibility. The pair tests use the individual feature revisions. A combined build also needs the [Live and Scenes handoff](INTEGRATION.md#combining-selected-changes).

| Second change | Revision | Conflicting files |
| --- | --- | --- |
| [#389 Input profiles](https://github.com/tone-3000/tone3000-plugin/pull/389) | [2f2e4ea](https://github.com/Majkey25/tone3000-plugin/commit/2f2e4ea1d024894c00a992a214bf5122b478439a) | `UiPrefs.cpp`, `UiPrefs.h` |
| [#390 Recorder](https://github.com/tone-3000/tone3000-plugin/pull/390) | [89c37b5](https://github.com/Majkey25/tone3000-plugin/commit/89c37b5ad4808f4df2f7bb93a0f27f3f99461037) | `ProcessorBackend.cpp` |
| [#391 Scenes](https://github.com/tone-3000/tone3000-plugin/pull/391) | [e1969f7](https://github.com/Majkey25/tone3000-plugin/commit/e1969f7b430df35d5884917c1c192e7fae85172c) | None |
| [#392 Live](https://github.com/tone-3000/tone3000-plugin/pull/392) | [932e300](https://github.com/Majkey25/tone3000-plugin/commit/932e300c6eaad32f684f92034e7e2847b595cfb9) | `UiPrefs.cpp`, `UiPrefs.h` |
| [#393 Frequency Split](https://github.com/tone-3000/tone3000-plugin/pull/393) | [12e5e53](https://github.com/Majkey25/tone3000-plugin/commit/12e5e5323608c54ac4d1e574d37393374a7dc2c2) | None |
| [#394 Match](https://github.com/tone-3000/tone3000-plugin/pull/394) | [828cffd](https://github.com/Majkey25/tone3000-plugin/commit/828cffd579446b7d46d09de662cc080c5ed6fc61) | `Processor.cpp` |
| [#396 Host fixes](https://github.com/tone-3000/tone3000-plugin/pull/396) | [deb6ad2](https://github.com/Majkey25/tone3000-plugin/commit/deb6ad232d4485e15d92672fbbcc973d66f3d840) | None |
| [#398 Profiler report](https://github.com/tone-3000/tone3000-plugin/pull/398) | [a0a2abe](https://github.com/Majkey25/tone3000-plugin/commit/a0a2abead7d19483ee99c2319e2c04633c888dbf) | None |
| [#399 Balance](https://github.com/tone-3000/tone3000-plugin/pull/399) | [8d5de5a](https://github.com/Majkey25/tone3000-plugin/commit/8d5de5afc5b13b5c58d43a83349f154cf0abb52d) | None |
| [#400 Gate](https://github.com/tone-3000/tone3000-plugin/pull/400) | [21d2f6a](https://github.com/Majkey25/tone3000-plugin/commit/21d2f6ac8cf071c654fc9005f1d35d46104ba5de) | `NativeEditor.h` |
| [#401 Editor refresh](https://github.com/tone-3000/tone3000-plugin/pull/401) | [916f79c](https://github.com/Majkey25/tone3000-plugin/commit/916f79c917a96cad1345e08a87939a75ba2494ca) | None |
| [#402 T3K FX](https://github.com/tone-3000/tone3000-plugin/pull/402) | [c1fadb5](https://github.com/Majkey25/tone3000-plugin/commit/c1fadb55f2c7fc1df5666999e1a9f112963ae511) | None |
| [#405 Update controls](https://github.com/tone-3000/tone3000-plugin/pull/405) | [513bbd9](https://github.com/Majkey25/tone3000-plugin/commit/513bbd902cf22d2d288b78f9a0159d420bbb707f) | `NativeEditor.cpp`, `UiPrefs.cpp`, `UiPrefs.h` |
| [#406 Android documents](https://github.com/tone-3000/tone3000-plugin/pull/406) | [1f8b580](https://github.com/Majkey25/tone3000-plugin/commit/1f8b5808b8f4fa7ac8c7e5cae7a73d1b296ed35a) | `NativeEditor.cpp`, `ProcessorBackend.cpp`, `PluginSettingsPage.cpp` |

The Android PR targets the existing tablet branch. Its comparison includes the port itself. When combining it with the backup work, retain the document picker grants and the worker's close-error handling. For Windows updates, keep the success result of `UiPrefs::sync()` so a failed refresh cannot authorize installation.

### Reproduce a tested pair

Use a fresh clone of the fork with the listed commits available. Run one of the following recipes per clean checkout. They leave the result staged for inspection. The expected tree IDs cover the source before the runner adds test probes.

**Scenes.** The [workflow](https://github.com/Majkey25/tone3000-plugin/blob/66d1cae770233a26077d2a70a3d550fd6449f7c0/.github/workflows/portable-backup.yml) also shows how to extend the scene test for an empty destination library.

```sh
git switch --detach 74e01de0cebd71d2d9b2695e42e10f4347f8a34c
git merge --no-ff --no-commit e1969f7b430df35d5884917c1c192e7fae85172c
test "$(git write-tree)" = 44f80670ece4380a5372cc0127490cd82ab144b4
```

**Live.** The original test merge dropped `kShowLiveMode`. Retain that key in the header. Picking our side for the conflicting lines alone still leaves a second definition of `replaceIfCurrent` in the implementation. Restore the backup implementation as shown below. This recipe applies only to these two commits. The [Live workflow](https://github.com/Majkey25/tone3000-plugin/blob/00a1c977704d9e3ace0bf9902cb12676748d55e8/.github/workflows/verify-portable-live.yml) applies the same changes from a patch and adds a duplicate-import test.

```sh
git switch --detach 74e01de0cebd71d2d9b2695e42e10f4347f8a34c
git merge --no-ff --no-commit -Xours 932e300c6eaad32f684f92034e7e2847b595cfb9
git restore --source=HEAD --staged --worktree -- plugin/ui/services/UiPrefs.cpp
test "$(git write-tree)" = 08067fe1cec683fd242ad1cc495567ab637a4460
```

After either check, build with `-DT3K_BUILD_UI_TESTBED=ON`, run `DspTests` and `UiTestbed --selftest`, then repeat the player steps above with a disposable library.
