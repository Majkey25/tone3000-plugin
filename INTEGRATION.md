# Choosing a TONE3000 contribution

Each pull request targets [upstream main at 39e0060](https://github.com/tone-3000/tone3000-plugin/tree/39e00606870ef0532c8020a029fde9e1d922106f). Pick any one directly. None requires another PR, this branch, a new runtime dependency or a change to the plugin identifiers.

For the latest [pairwise merge table](COMBINING.md) and [host reactivation tests](integration/reactivation/README.md), use the newer #396 revision there. The seven-PR example below is pinned to the original tested revisions.

## Start with one change

| PR | Source | First check | What persists |
| --- | --- | --- | --- |
| [#389](https://github.com/tone-3000/tone3000-plugin/pull/389) | [2f2e4ea](https://github.com/Majkey25/tone3000-plugin/tree/2f2e4ea1d024894c00a992a214bf5122b478439a) | In Plugin Settings, open Input profiles. Compare an estimate with a known 1 kHz reference. | Local profiles. An estimate changes input trim only. |
| [#390](https://github.com/tone-3000/tone3000-plugin/pull/390) | [89c37b5](https://github.com/Majkey25/tone3000-plugin/tree/89c37b5ad4808f4df2f7bb93a0f27f3f99461037) | Enable Show Recorder. Choose History for a rolling buffer or Bars for a counted take. | Explicit exports only. The arm state and folder stay out of presets. |
| [#391](https://github.com/tone-3000/tone3000-plugin/pull/391) | [e1969f7](https://github.com/Majkey25/tone3000-plugin/tree/e1969f7b430df35d5884917c1c192e7fae85172c) | Enable Show Scenes, store two settings on the same rig and recall A or B. | Four slots per preset. A populated bank needs a newer host state. |
| [#392](https://github.com/tone-3000/tone3000-plugin/pull/392) | [932e300](https://github.com/Majkey25/tone3000-plugin/tree/932e300c6eaad32f684f92034e7e2847b595cfb9) | Open Account → Live mode. Add two saved presets, check offline and step forward. | Local setlists. Preset stepping works without Scenes or Recorder. |
| [#393](https://github.com/tone-3000/tone3000-plugin/pull/393) | [7f7353b](https://github.com/Majkey25/tone3000-plugin/tree/7f7353bb1321aa3785f26f7e292faf8df033b198) | Branch a stereo rig and enable the crossover at the fork. Solo LO and HI, then sum them. | Preset routing plus two host parameters. Full range remains the default. |
| [#394](https://github.com/tone-3000/tone3000-plugin/pull/394) | [828cffd](https://github.com/Majkey25/tone3000-plugin/tree/828cffd579446b7d46d09de662cc080c5ed6fc61) | Enable Show Loudness Match. Press Auto Match before each pass. Change rigs and repeat the phrase. | Presets carry trim and enable. The reference follows host state and the machine default. |
| [#396](https://github.com/tone-3000/tone3000-plugin/pull/396) | [eb4a883](https://github.com/Majkey25/tone3000-plugin/tree/eb4a88302b43ff09c8b8a728f3928a3a0ad4cc87) | Compare [broad pulses](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/test/src/processor_tests.cpp) at 96 kHz with the reported 45 samples. A single-sample impulse can disappear under 2:1 decimation. Reject truncated CLAP state and verify that Undo still works. | No new controls or persistent data. |

Each source link opens the exact tree used for the integration check. For a local checkout, start in a clean clone of the upstream repository and substitute the chosen PR number for 390. Fetching a PR head may return newer work, so compare its SHA with the table.

```sh
git fetch origin refs/pull/390/head
git rev-parse FETCH_HEAD
git diff --stat 39e0060...FETCH_HEAD
git switch --detach FETCH_HEAD
git submodule update --init --recursive
```

Follow the root README and `.github/pull_request_template.md` in that checkout. To build the native editor tests alongside the plugin, configure with `-DT3K_BUILD_UI_TESTBED=ON`. See `plugin/ui/README.md` for executable paths. Run the processor suite, EqPinchTests, `UiTestbed --selftest` and the project validators for the target. For sound changes, reload a session and a preset made on main, then compare the same DI with the new tool disabled. Keep the host format, sample rate and block size constant.

## Combining selected changes

The matrix describes merge conflicts. See [measurements](integration/README.md#measurements) for test results. I ran `git merge-tree --write-tree --name-only --no-messages <head-a> <head-b>` for all 21 pairs in one clone containing both commits. The table counts files with conflicts at these exact heads. A dash means the same PR.

| PR | 389 | 390 | 391 | 392 | 393 | 394 | 396 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 389 | — | 3 | 2 | README | Clean | README | Clean |
| 390 | 3 | — | 15 | 7 | 2 | 5 | Clean |
| 391 | 2 | 15 | — | 12 | 4 | 9 | Clean |
| 392 | README | 7 | 12 | — | Clean | 3 | Clean |
| 393 | Clean | 2 | 4 | Clean | — | 7 | Clean |
| 394 | README | 5 | 9 | 3 | 7 | — | Clean |
| 396 | Clean | Clean | Clean | Clean | Clean | Clean | — |

Start with the individual diffs. The [combined checkout](https://github.com/Majkey25/tone3000-plugin/tree/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4) shows one working arrangement of all seven changes. It contains extra wiring for features used together. Copying an entire file from that checkout can pull in controls or dependencies you did not select.

### Presets and automation

The version hint advice below is specific to AUv2. JUCE cannot control AUv3 parameter indices. Check saved automation from the previous release on iPad before releasing added parameters there.

* If Split and Match ship together, retain hints 45/46 for Split and 47/48 for Match in [the parameter list](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/plugin/src/Processor.cpp). If Match ships first, assign Split fresh hints above the highest released hint before shipping Split. JUCE sorts AUv2 parameters by version hint. Inserting a lower hint later can move existing automation in Logic or GarageBand. Never renumber a released parameter.
* Scenes, Split and Match each target a v1 reader. Each uses v2 when a v1 restore could change the sound. If they ship together, combine their conditions in [the state writer](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/plugin/src/ProcessorState.cpp) and keep writing v1 for compatible rigs. For staggered releases, advance the maximum supported version when a prior reader would silently drop a newly required setting. Exercise the new reader with both older and unsupported versions.
* The v2 guard covers host projects. The portable preset and the scene bank still use their own v1 formats. An older reader may quietly ignore newer controls when importing a preset. Test in both directions on copies, keeping originals intact.
* Combining Scenes and Split needs crossover state in scene recall, undo and presets. Clear incompatible parallel IR history before changing the sum rule. Preserve the shared tail. The [split regressions](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/test/src/split_tests.cpp) exercise a delayed reflection and a scene round trip.
* For Scenes and Match, include scene banks in A/B snapshots and invalidate measurements on rig or routing changes. Preserve the input profile when comparing rigs.

### Editor and audio boundaries

* Retain one preferences store. Keep only the selected Settings rows, defaults and subscriptions. Input profiles and Live setlists both preserve concurrent edits through the same preference update contract.
* For **Live + Scenes without Recorder**, start with #392’s `LiveView(Services&)`. Keep its constructor and omit `RecordingButton` and `recorder_` when adding the scene row. Bring over the scene controls, subscriptions and key handling from the combined view. Keep the `onLiveStep(delta, scene) -> bool` contract through MidiMapper, both backend implementations and LiveSet. Pass `playLivePreset(id, scene)` through to ProcessorPresets. Preserve the same callback lifetime for `setLiveProgram` and `setLiveStep`. If Live declines a scene, fall back to `requestMidiScene`. Update the callback lambdas in `test/src/midi_map_tests.cpp` and `plugin/ui/testbed/SelfTests.cpp` as well. These connections include files that Git can merge without a conflict.
* Test a [simultaneous Program Change and scene](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/test/src/gapless_preset_tests.cpp#L280), then a queued setlist step [superseded by an absolute Program Change followed by a scene](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/plugin/ui/testbed/SelfTests.cpp#L4447-L4469). Check the actual preset and scene after staging, including two presses before the worker finishes. Verify that closing Live restores normal preset stepping.
* If combining Live and Scenes, route relative steps through the setlist. Keep VST3 and other host programs on the library. Offer position numbers on named lists outside VST3. This format check cannot tell whether a particular host forwards raw MIDI Program Change. When a raw program and scene arrive in the same MIDI dispatch, carry both values through `onLiveProgram(program, scene)` and apply the scene to the destination preset. Ignore unassigned numbers. The DAW program list stays unchanged. In VST3, wait for the preset to load before sending the scene CC. See [LiveSet](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/plugin/ui/services/LiveSet.cpp) and [MIDI delivery](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/plugin/src/MidiMapper.cpp).
* If combining Live and Recorder, move the existing control between screens. Creating a second recorder risks competing callbacks and loss of the pending take. Route shortcuts only on the active performance screen and keep them away from text editing, the tuner and open menus. Keep MIDI Start and Keep Take connected while the Live tuner temporarily hides the stage. Show the start confirmation below the pitch arrow. The [integration follow-up](https://github.com/Majkey25/tone3000-plugin/commit/9e0073dfd38fee116288f2038f4327453a55fd09) adds this case and a regression test for interruptions immediately before Keep Take. See [PluginRoot](https://github.com/Majkey25/tone3000-plugin/blob/9e0073dfd38fee116288f2038f4327453a55fd09/plugin/ui/views/PluginRoot.cpp).
* With Input profiles and Recorder, inspect clipping on the routed source channels before folding, capture DI after routing but before trim, and capture processed audio after output gain. Add the metronome to monitoring only after copying the processed track. The host can still record that monitor click.
* Preserve both sides of test registration, scenario lists and MIDI target catalogs. Run the [editor tests](https://github.com/Majkey25/tone3000-plugin/blob/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4/plugin/ui/testbed/SelfTests.cpp) again with a small editor, an existing preset, and all optional controls hidden.

<details><summary>Exact conflicting paths by pair</summary>

* 389 and 390 | `README.md`, `plugin/src/Processor.cpp`, `plugin/ui/testbed/SelfTests.cpp`
* 389 and 391 | `README.md`, `plugin/ui/testbed/SelfTests.cpp`
* 389 and 392 | `README.md`
* 389 and 394 | `README.md`
* 390 and 391 | `README.md`, `plugin/CMakeLists.txt`, `plugin/include/MidiMapper.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/core/MidiCatalog.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/views/PluginRoot.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/CMakeLists.txt`, `test/src/midi_map_tests.cpp`
* 390 and 392 | `README.md`, `plugin/ui/core/Help.h`, `plugin/ui/views/PluginHeader.h`, `plugin/ui/views/PluginRoot.cpp`, `plugin/ui/views/PluginRoot.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
* 390 and 393 | `plugin/src/ProcessorState.cpp`, `test/CMakeLists.txt`
* 390 and 394 | `README.md`, `plugin/src/ProcessorPresets.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
* 391 and 392 | `README.md`, `plugin/include/MidiMapper.h`, `plugin/include/Processor.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/testbed/fixtures/scenarios.json`, `plugin/ui/views/PluginRoot.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/gapless_preset_tests.cpp`
* 391 and 393 | `plugin/src/Processor.cpp`, `plugin/src/ProcessorChain.cpp`, `plugin/src/ProcessorState.cpp`, `test/src/processor_tests.cpp`
* 391 and 394 | `README.md`, `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/processor_tests.cpp`
* 392 and 394 | `README.md`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
* 393 and 394 | `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/core/MidiCatalog.cpp`, `plugin/ui/testbed/MockBackend.cpp`, `test/src/processor_tests.cpp`

</details>

## Demonstrations

The [integration captures](integration/) show the native editor with the features together. Individual PRs link to their own earlier comparisons as well. The shared screen includes combinations such as scene buttons inside Live that are absent from the standalone Live PR. The input is synthetic. No hardware recording is implied.
