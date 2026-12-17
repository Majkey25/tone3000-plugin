# Combining contributions

**Historical comparisons.** This table covers the revisions listed below. For the complete set of 16 contributions, use the [resolved review branches and current checks](REVIEW-BUILDS.md).

[Demos and PR list](README.md) · [Routing, state and MIDI integration notes](INTEGRATION.md#combining-selected-changes)

Each PR is based on [main at 39e0060](https://github.com/tone-3000/tone3000-plugin/commit/39e00606870ef0532c8020a029fde9e1d922106f). You can review or merge one without taking any of the others. If you want more than one, the table below estimates the manual merge work for each pair. The [resolution patches](#reproduce-the-three-host-integrations) and [six-PR build](#six-changes-without-manual-resolution) give two starting points for integration tests.

## Read the table

Git merged **38 of 66 pairs** without a text conflict. A number counts distinct conflicting paths. A dot means no text conflict. Read across from the lower PR number. The table covers only the pinned revisions below. It does not show build status, runtime compatibility or the result of combining three or more changes.

| First PR | 390 | 391 | 392 | 393 | 394 | 396 | 398 | 399 | 400 | 401 | 402 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 389 Input profiles | 3 | 2 | 1 | · | 1 | · | · | · | 1 | · | · |
| 390 Recorder |   | 15 | 7 | 2 | 5 | 1 | · | · | 4 | · | 7 |
| 391 Scenes |   |   | 12 | 4 | 9 | 1 | · | · | 3 | · | 9 |
| 392 Live |   |   |   | · | 3 | · | · | · | 3 | · | 3 |
| 393 Crossover |   |   |   |   | 7 | · | · | · | · | · | 3 |
| 394 Match |   |   |   |   |   | · | · | · | 4 | · | 4 |
| 396 Hosts |   |   |   |   |   |   | · | · | · | · | 2 |
| 398 Profiler |   |   |   |   |   |   |   | · | · | · | · |
| 399 Balance |   |   |   |   |   |   |   |   | · | · | · |
| 400 Gate |   |   |   |   |   |   |   |   |   | · | 4 |
| 401 Editor |   |   |   |   |   |   |   |   |   |   | 2 |

## If you combine features

- For **Recorder and T3K FX**, keep the DI tap before input gain. The processed file should include the effects but exclude the monitor click. Render a counted take with delay active and compare both WAVs. The fixed take ends on its final bar line.
- For **Live and Scenes**, the four scene buttons in the combined demo need the MIDI handoff described in the [integration notes](INTEGRATION.md#combining-selected-changes). In VST3 send a separate scene command after a host program finishes switching.
- For **Scenes and T3K FX**, extend the scene block snapshot to include effect kind and settings. Do not treat a built-in effect as a missing NAM or IR. Test parameter-only recall, moves between lanes and a muted tuner while repeats are pending.
- For **Match, Crossover and T3K FX**, keep AU hints 45 and 46 for Crossover and 47 and 48 for Match. T3K FX adds no global parameters. Test a delay on one frequency band and check Auto-align bypasses its wet path. Let repeats settle before measuring Match.
- For **Live and T3K FX**, preflight native effects without a model ID or file. Resolve the persisted insert plus effectType through chain_snapshot::blockType before validating the rig. Check switching from a setlist with an effect in the shared Tail.
- For **Input profiles and Gate**, test both measurements with a muted standalone input and after a device switch. Verify that learning a threshold changes nothing until Apply. Preserve the visibility preferences when combining settings pages.
- For **Editor and Balance**, the fixes touch separate production components. Run both the isolated Knob readout and Knob wheel groups, then run all editor tests.

## Reproduce the three host integrations

The patches below resolve conflicts only. Each starts from one feature PR, adds #396 and keeps the remaining files Git merged automatically. They introduce no configuration options or dependencies. The object IDs identify the entire staged file tree, including submodule versions.

| Start with | Resolution patch | Expected `git write-tree` | Processor tests |
| --- | --- | --- | --- |
| #390 Recorder | [host-on-390.patch](integration/compatibility/host-on-390.patch) | `484430990d9747431c467bfee523bbb35888655f` | 401 passed |
| #391 Scenes | [host-on-391.patch](integration/compatibility/host-on-391.patch) | `17c94b38ded3851ea9e69d245bf677166b3a0277` | 403 passed |
| #402 T3K FX | [host-on-402.patch](integration/compatibility/host-on-402.patch) | `7573a9243d2486408ad100935d117b7f45c0e686` | 471 passed |

I reconstructed each conflict with `git merge-tree`, exported the patch with Windows line-ending conversion enabled and verified `git apply --index` in isolation. Keep patches in LF format. The local Git attributes in the patch directory enforce this on checkout. All three builds used Windows x64 Release. Each passed 34 CLAP validator checks with 10 skips, zero failures and zero warnings. The counts in the table cover processor and MIDI tests. For the Recorder and Scenes pairs I did not repeat the editor or VST3 tests.

### Apply one resolution

1. Start in a clean, disposable checkout of this fork. Pick one feature commit from [the revision list below](#source-revisions). Save its matching patch outside the checkout using GitHub’s **Raw** button. Read the patch first.
2. With the feature commit checked out, run `git merge --no-ff --no-commit deb6ad232d4485e15d92672fbbcc973d66f3d840`. Expect a conflict. Check `git diff --name-only --diff-filter=U`. The only unresolved path should be `plugin/src/MidiMapper.cpp`. For #402 there is one more, `plugin/src/Processor.cpp`. Stop if the commits or paths differ.
3. For **#390 or #391**, run `git restore --source=HEAD --staged --worktree -- plugin/src/MidiMapper.cpp`. For **#402**, include both files in that command. This restores the feature versions of those files as the starting point for the patch. It replaces any manual edits to them.
4. Run `git apply --index --check ../host-on-390.patch` and then `git apply --index ../host-on-390.patch`, substituting your chosen patch path. Verify the tree ID above with `git write-tree`, inspect `git diff --cached` and run the suites. The merge stays uncommitted. Use `git merge --abort` to end the trial.

### Recorder and Scenes

- **Recorder** keeps its own channel, held-CC, pending command and Learn resets in `MidiMapper::restoreFromValueTree`. Clear queued program, step, block and stereo changes under the same lock. `RecorderRequestsCannotLeakAcrossEditorsOrProjectRestores` checks that Start queued for the old project is discarded and that the next press works.
- **Scenes** keeps the full queue reset from #396 and adds `pendingScene.store(-1)` inside that lock. A discarded program must discard its paired scene. `ScenePressRecallIsDeferredFilteredAndLastPressWins` checks restore before delivery. `SceneAndProgramStayPairedAcrossOverlappingPedalPresses` exercises a second pedal press while the first program is loading.

## Host fixes with T3K FX

I tested [#396](https://github.com/tone-3000/tone3000-plugin/pull/396) on top of [#402](https://github.com/tone-3000/tone3000-plugin/pull/402) in an isolated checkout. The two conflicts cover sample-rate conversion and MIDI Learn. Both PRs also work independently.

1. In `plugin/src/Processor.cpp`, take #396 in both conflicting sections of `prepareToPlay`. Both versions now start a fresh resampler. Keep #396's analytic delay and warm-up bound. Leave all T3K FX changes outside those sections in place.
2. In `plugin/src/MidiMapper.cpp`, start with the whole file from #402. It already cancels Learn under the map lock and clears pending pedal moves. In `restoreFromValueTree`, immediately after `mappings = std::move(restored);`, add the six lines below from #396 inside the same lock.
3. Stage both files and run `git write-tree`. With the pinned sources below the result was `7573a9243d2486408ad100935d117b7f45c0e686`. If your revisions have changed, review all affected code again.

```cpp
    // Drop queued edits for the old rig. The tuner is independent of it.
    pendingProgram.store(-1);
    pendingPresetSteps.store(0);
    pendingBlockToggles.store(0);
    pendingRightBlockToggles.store(0);
    pendingStereoToggles.store(0);
```

Check reactivation at a constant rate and block size. Exercise a preset with pitch effects, a learned pedal, invalid CLAP state and a restored session while MIDI Learn is waiting. I ran the following checks on the combined Windows x64 Release build.

| Check | Result |
| --- | --- |
| Processor, host and MIDI | 471 GoogleTests in 58 suites passed |
| Native editor | 318 test groups and the separate EQ gesture test passed |
| VST3 and CLAP | pluginval passed at strictness 10. CLAP passed 34 checks with 10 skips and no warnings |
| [All 12 effects in VST3](time-effects/README.md#verify-playback-in-a-vst3-host) | All 301 rows matched the [FX-only measurements](time-effects/vst3.csv). The largest difference from reference audio was 0.000000536442 against a limit of 0.00001 |
| [Reactivation](integration/reactivation/README.md) | All 70 rows matched [#396 alone](integration/reactivation/results.csv). Every replay matched sample for sample |

The CLAP invalid-state warning still occurs on T3K FX alone. The combined build was local. These checks cover one choice of merge resolution on Windows and leave the two PRs independent.

## Six changes without manual resolution

I also combined #396 Host compatibility, #392 Live, #393 Crossover, #398 Profiler, #399 Balance and #401 Editor. This is one integration example. You can take a smaller subset. I built from the uncommitted merge in a disposable checkout, without editing the sources or publishing an integration branch.

To reproduce the file tree, fetch the [source revisions](#source-revisions) from this fork. Start with a clean checkout of #396 at `deb6ad2`, then run the following command using the pinned hashes in that checkout.

```sh
git merge --no-ff --no-commit \
  932e300c6eaad32f684f92034e7e2847b595cfb9 \
  7f7353bb1321aa3785f26f7e292faf8df033b198 \
  a0a2abead7d19483ee99c2319e2c04633c888dbf \
  8d5de5afc5b13b5c58d43a83349f154cf0abb52d \
  916f79c917a96cad1345e08a87939a75ba2494ca
git write-tree
```

The expected result is `41285880b5d5ba2ec10e752841a18f9eccae685d`. I checked this against a separate sequence of pairwise merges in the same order. Use `git merge --abort` after testing.

The combined Windows x64 Release build passed 410 GoogleTests in 52 suites, 319 editor groups, the EQ gesture tests and all three profiler tests. The editor tests included setlist conflicts, repeated footswitch commands, page-turner keys, tuner focus and crossover controls. VST3 passed pluginval at strictness 10. CLAP passed 34 checks with 10 skips, no warnings and no failures.

I compiled the [VST3 host](integration/reactivation/README.md) from the supplied source. The 70 reactivation pairs were sample-identical. All rows matched the [#396 results](integration/reactivation/results.csv). The host used an empty rig. This test checks the converter with the additional features present. It does not simulate a full set with a physical controller.

## Source revisions

| Pull request | Head |
| --- | --- |
| [#389 Input profiles](https://github.com/tone-3000/tone3000-plugin/pull/389) | [2f2e4ea](https://github.com/Majkey25/tone3000-plugin/commit/2f2e4ea1d024894c00a992a214bf5122b478439a) |
| [#390 Recorder](https://github.com/tone-3000/tone3000-plugin/pull/390) | [89c37b5](https://github.com/Majkey25/tone3000-plugin/commit/89c37b5ad4808f4df2f7bb93a0f27f3f99461037) |
| [#391 Scenes](https://github.com/tone-3000/tone3000-plugin/pull/391) | [e1969f7](https://github.com/Majkey25/tone3000-plugin/commit/e1969f7b430df35d5884917c1c192e7fae85172c) |
| [#392 Live](https://github.com/tone-3000/tone3000-plugin/pull/392) | [932e300](https://github.com/Majkey25/tone3000-plugin/commit/932e300c6eaad32f684f92034e7e2847b595cfb9) |
| [#393 Crossover](https://github.com/tone-3000/tone3000-plugin/pull/393) | [7f7353b](https://github.com/Majkey25/tone3000-plugin/commit/7f7353bb1321aa3785f26f7e292faf8df033b198) |
| [#394 Match](https://github.com/tone-3000/tone3000-plugin/pull/394) | [828cffd](https://github.com/Majkey25/tone3000-plugin/commit/828cffd579446b7d46d09de662cc080c5ed6fc61) |
| [#396 Hosts](https://github.com/tone-3000/tone3000-plugin/pull/396) | [deb6ad2](https://github.com/Majkey25/tone3000-plugin/commit/deb6ad232d4485e15d92672fbbcc973d66f3d840) |
| [#398 Profiler](https://github.com/tone-3000/tone3000-plugin/pull/398) | [a0a2abe](https://github.com/Majkey25/tone3000-plugin/commit/a0a2abead7d19483ee99c2319e2c04633c888dbf) |
| [#399 Balance](https://github.com/tone-3000/tone3000-plugin/pull/399) | [8d5de5a](https://github.com/Majkey25/tone3000-plugin/commit/8d5de5afc5b13b5c58d43a83349f154cf0abb52d) |
| [#400 Gate](https://github.com/tone-3000/tone3000-plugin/pull/400) | [21d2f6a](https://github.com/Majkey25/tone3000-plugin/commit/21d2f6ac8cf071c654fc9005f1d35d46104ba5de) |
| [#401 Editor](https://github.com/tone-3000/tone3000-plugin/pull/401) | [916f79c](https://github.com/Majkey25/tone3000-plugin/commit/916f79c917a96cad1345e08a87939a75ba2494ca) |
| [#402 T3K FX](https://github.com/tone-3000/tone3000-plugin/pull/402) | [c1fadb5](https://github.com/Majkey25/tone3000-plugin/commit/c1fadb55f2c7fc1df5666999e1a9f112963ae511) |

## Reproduce

Fetch both revisions in one clone. Use the commit IDs in the table for any pair. This example compares Match and T3K FX without modifying the checkout. Exit status 1 means Git found conflicts. The first output line is the resulting tree ID.

```sh
git merge-tree --write-tree --name-only --no-messages 828cffd579446b7d46d09de662cc080c5ed6fc61 c1fadb55f2c7fc1df5666999e1a9f112963ae511
```

<details>
<summary>All pairs with conflicting files</summary>

- **389 + 390**  `README.md`, `plugin/src/Processor.cpp`, `plugin/ui/testbed/SelfTests.cpp`
- **389 + 391**  `README.md`, `plugin/ui/testbed/SelfTests.cpp`
- **389 + 392**  `README.md`
- **389 + 394**  `README.md`
- **389 + 400**  `plugin/src/Processor.cpp`
- **390 + 391**  `README.md`, `plugin/CMakeLists.txt`, `plugin/include/MidiMapper.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/core/MidiCatalog.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/views/PluginRoot.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/CMakeLists.txt`, `test/src/midi_map_tests.cpp`
- **390 + 392**  `README.md`, `plugin/ui/core/Help.h`, `plugin/ui/views/PluginHeader.h`, `plugin/ui/views/PluginRoot.cpp`, `plugin/ui/views/PluginRoot.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **390 + 393**  `plugin/src/ProcessorState.cpp`, `test/CMakeLists.txt`
- **390 + 394**  `README.md`, `plugin/src/ProcessorPresets.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **390 + 396**  `plugin/src/MidiMapper.cpp`
- **390 + 400**  `plugin/src/Processor.cpp`, `plugin/ui/services/UiPrefs.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **390 + 402**  `plugin/include/MidiMapper.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/CMakeLists.txt`
- **391 + 392**  `README.md`, `plugin/include/MidiMapper.h`, `plugin/include/Processor.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/testbed/fixtures/scenarios.json`, `plugin/ui/views/PluginRoot.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/gapless_preset_tests.cpp`
- **391 + 393**  `plugin/src/Processor.cpp`, `plugin/src/ProcessorChain.cpp`, `plugin/src/ProcessorState.cpp`, `test/src/processor_tests.cpp`
- **391 + 394**  `README.md`, `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/processor_tests.cpp`
- **391 + 396**  `plugin/src/MidiMapper.cpp`
- **391 + 400**  `plugin/src/Processor.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **391 + 402**  `plugin/include/MidiMapper.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorHistory.cpp`, `plugin/src/ProcessorModelLoader.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **392 + 394**  `README.md`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **392 + 400**  `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **392 + 402**  `plugin/src/ProcessorPresets.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **393 + 394**  `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/core/MidiCatalog.cpp`, `plugin/ui/testbed/MockBackend.cpp`, `test/src/processor_tests.cpp`
- **393 + 402**  `plugin/src/Processor.cpp`, `plugin/ui/services/ChainStore.cpp`, `test/CMakeLists.txt`
- **394 + 400**  `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **394 + 402**  `plugin/src/Processor.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **396 + 402**  `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`
- **400 + 402**  `plugin/ui/backend/Backend.h`, `plugin/ui/testbed/MockBackend.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **401 + 402**  `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/widgets/ToneImage.cpp`

</details>
