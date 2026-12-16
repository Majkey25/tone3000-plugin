# Combining contributions

[Demos and PR list](README.md) · [Routing, state and MIDI integration notes](INTEGRATION.md#combining-selected-changes)

Each PR is based on [main at 39e0060](https://github.com/tone-3000/tone3000-plugin/commit/39e00606870ef0532c8020a029fde9e1d922106f). You can review or merge one without taking any of the others. If you want more than one, the table below estimates the manual merge work for each pair.

## Read the table

Git merged **40 of 66 pairs** without a text conflict. A number counts distinct conflicting paths. A dot means no text conflict. Read across from the lower PR number. The table covers only the pinned revisions below. It does not show build status, runtime compatibility or the result of combining three or more changes.

| First PR | 390 | 391 | 392 | 393 | 394 | 396 | 398 | 399 | 400 | 401 | 402 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 389 Input profiles | 3 | 2 | 1 | · | 1 | · | · | · | 1 | · | · |
| 390 Recorder |   | 15 | 7 | 2 | 5 | · | · | · | 4 | · | 7 |
| 391 Scenes |   |   | 12 | 4 | 9 | · | · | · | 3 | · | 9 |
| 392 Live |   |   |   | · | 3 | · | · | · | 3 | · | 3 |
| 393 Crossover |   |   |   |   | 7 | · | · | · | · | · | 3 |
| 394 Match |   |   |   |   |   | · | · | · | 4 | · | 4 |
| 396 Hosts |   |   |   |   |   |   | · | · | · | · | 1 |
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

## Host fixes with T3K FX

I tried [#396](https://github.com/tone-3000/tone3000-plugin/pull/396) on top of [#402](https://github.com/tone-3000/tone3000-plugin/pull/402) in a disposable checkout. The one conflict is in `prepareToPlay` in `plugin/src/Processor.cpp`. Keep both the fresh rate converter from T3K FX and the latency calculation from #396. Reusing the converter can carry its fractional sample position across restarts. A one-sample probe can miss the peak at 96 kHz.

1. Keep #396's removal of the impulse probe. Reset the old converter before branching on the rate, including when returning to 48 kHz.
2. Inside the rate check, create a fresh converter. Keep the warm-up bound shared by the branches. Use #396's analytic delay after calling `Reset`.
3. Test consecutive prepares at the same rate and with the same block size. Exercise 16 and 64 frames at 44.1 and 96 kHz. Also check the first repeat after a session restore and CLAP rejection of invalid state.

<details>
<summary>Resolved section between the boundaryNeeded declaration and the oversampler comment</summary>

```cpp
  // Reset with unchanged dimensions clears the previous samples but keeps
  // the fractional sample position. A fresh transport must start at the
  // same phase, especially for waveform matching in the pitch effects.
  chainBoundary.reset();
  if (boundaryNeeded) {
    chainBoundary = std::make_unique<ChainBoundaryResampler>(kChainBaseSampleRate);
    const double ratio = sampleRate / kChainBaseSampleRate;
    // Reset primes both resamplers using block-sized scratch. At startup
    // GetNumSamplesRequiredFor(n) needs at most A + 2 + n * inRate / outRate
    // samples per stage. Work back from one host output, even for tiny blocks.
    const int warmup =
        static_cast<int>(std::ceil(1.0 + (kBoundaryFilterSize + 2) * (1.0 + ratio)));
    chainBoundary->Reset(sampleRate, juce::jmax(samplesPerBlock, warmup));

    // GetLatency counts the prefill. Each Lanczos ReadSamples adds one
    // sample at its own input rate (one host sample and one 48 kHz sample).
    // A single-sample probe can fall between retained samples at 96 kHz.
    chainBoundaryLatency =
        chainBoundary->GetLatency() + static_cast<int>(std::lround(1.0 + ratio));
  } else {
    chainBoundaryLatency = 0;
  }
```

With the two pinned heads below, `git write-tree` after staging the resolution produced `18ba39473ffb749ecf769b982fdda14b44ca2221`. Use this local tree identifier to check the resolution. I tested this combination with #402 at [dd35a47](https://github.com/Majkey25/tone3000-plugin/commit/dd35a47eca515bea540018a725b665ac66345e6e). I verified that only the player guide and one UI test differ between that tree and this one. The Windows Release build passed 467 tests in 58 suites. The CLAP validator reported 34 passes, 10 skips, no warnings and no failures. T3K FX alone still has the invalid-state warning. The combined run covered the processor suite and CLAP. The [VST3 audio comparisons](time-effects/README.md#verify-playback-in-a-vst3-host) use T3K FX alone.

</details>

## Source revisions

| Pull request | Head |
| --- | --- |
| [#389 Input profiles](https://github.com/tone-3000/tone3000-plugin/pull/389) | [2f2e4ea](https://github.com/Majkey25/tone3000-plugin/commit/2f2e4ea1d024894c00a992a214bf5122b478439a) |
| [#390 Recorder](https://github.com/tone-3000/tone3000-plugin/pull/390) | [89c37b5](https://github.com/Majkey25/tone3000-plugin/commit/89c37b5ad4808f4df2f7bb93a0f27f3f99461037) |
| [#391 Scenes](https://github.com/tone-3000/tone3000-plugin/pull/391) | [e1969f7](https://github.com/Majkey25/tone3000-plugin/commit/e1969f7b430df35d5884917c1c192e7fae85172c) |
| [#392 Live](https://github.com/tone-3000/tone3000-plugin/pull/392) | [932e300](https://github.com/Majkey25/tone3000-plugin/commit/932e300c6eaad32f684f92034e7e2847b595cfb9) |
| [#393 Crossover](https://github.com/tone-3000/tone3000-plugin/pull/393) | [7f7353b](https://github.com/Majkey25/tone3000-plugin/commit/7f7353bb1321aa3785f26f7e292faf8df033b198) |
| [#394 Match](https://github.com/tone-3000/tone3000-plugin/pull/394) | [828cffd](https://github.com/Majkey25/tone3000-plugin/commit/828cffd579446b7d46d09de662cc080c5ed6fc61) |
| [#396 Hosts](https://github.com/tone-3000/tone3000-plugin/pull/396) | [eb4a883](https://github.com/Majkey25/tone3000-plugin/commit/eb4a88302b43ff09c8b8a728f3928a3a0ad4cc87) |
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
- **390 + 400**  `plugin/src/Processor.cpp`, `plugin/ui/services/UiPrefs.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **390 + 402**  `plugin/include/MidiMapper.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/CMakeLists.txt`
- **391 + 392**  `README.md`, `plugin/include/MidiMapper.h`, `plugin/include/Processor.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/testbed/fixtures/scenarios.json`, `plugin/ui/views/PluginRoot.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/gapless_preset_tests.cpp`
- **391 + 393**  `plugin/src/Processor.cpp`, `plugin/src/ProcessorChain.cpp`, `plugin/src/ProcessorState.cpp`, `test/src/processor_tests.cpp`
- **391 + 394**  `README.md`, `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/processor_tests.cpp`
- **391 + 400**  `plugin/src/Processor.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **391 + 402**  `plugin/include/MidiMapper.h`, `plugin/src/MidiMapper.cpp`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorHistory.cpp`, `plugin/src/ProcessorModelLoader.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **392 + 394**  `README.md`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **392 + 400**  `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **392 + 402**  `plugin/src/ProcessorPresets.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **393 + 394**  `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/core/MidiCatalog.cpp`, `plugin/ui/testbed/MockBackend.cpp`, `test/src/processor_tests.cpp`
- **393 + 402**  `plugin/src/Processor.cpp`, `plugin/ui/services/ChainStore.cpp`, `test/CMakeLists.txt`
- **394 + 400**  `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **394 + 402**  `plugin/src/Processor.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **396 + 402**  `plugin/src/Processor.cpp`
- **400 + 402**  `plugin/ui/backend/Backend.h`, `plugin/ui/testbed/MockBackend.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- **401 + 402**  `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/widgets/ToneImage.cpp`

</details>
