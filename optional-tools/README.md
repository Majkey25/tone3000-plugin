# Optional tools for players

In **Plugin Settings**, **Advanced Tools** starts off. It reveals additional controls. Each action below still needs a decision from the player.

## Smart Noise Gate

The level of idle hum depends on the instrument, cable and input gain. To start from the noise at the instrument input, open **Plugin Settings**, enable **Advanced Tools**, then turn on **Show Smart Noise Gate**. Leave it off to keep the three original knobs even when using the other tools.

If the Gate group is hidden, enable **Show Gate**. Open the Gate panel by right-clicking the knob, holding it on a touchscreen or pressing Shift+F10 with the knob focused. Choose **Learn** and mute the strings for three seconds. Review the measured floor and suggested threshold before choosing **Apply**. The gate stays on or off as you left it. Check the end of a quiet note before raising the threshold further.

[Gate-only changes](https://github.com/Majkey25/tone3000-plugin/compare/39e00606870ef0532c8020a029fde9e1d922106f...21d2f6ac8cf071c654fc9005f1d35d46104ba5de) · [Player and measurement guide](https://github.com/Majkey25/tone3000-plugin/blob/21d2f6ac8cf071c654fc9005f1d35d46104ba5de/plugin/docs/smart-gate.md)

[Watch the controls](gate.mp4) · [Settings](settings.png) · [Original panel](plain.png) · [Learn enabled](learn.png) · [Clipping](clipped.png) · [Preview](preview.png) · [Applied](applied.png)

![From the ordinary panel through Learn and Apply](gate.gif)

```mermaid
flowchart TD
    O[Original Gate panel] -->|Both switches enabled| L[Learn available]
    L -->|Player chooses Learn| M[Measure 30 noise windows]
    M -->|Clipping, no signal or unstable level| R[Explain and offer retry]
    M -->|Stable input| P[Preview noise floor and threshold]
    R -->|Try again| M
    P -->|Apply with current settings| A[One threshold edit]
    P -->|Cancel, hide, close or restart audio| X[Discard without editing]
    M -->|Cancel, hide, close or restart audio| X
    A --> U[Gate power, Release, Hold and Range stay unchanged]
    X --> U
```

**What the demo shows.** The native JUCE UI testbed uses its sample rig and a simulated input. The test drives the actual controls and Gate measurement code. The timing between frames is illustrative. A clipped input prompts a retry. The next measurement uses a synthetic 100 Hz hum at −70 dBFS RMS. The preview adds 9 dB and suggests −61 dB. The example deliberately leaves Gate powered off so you can see that Apply respects the existing power setting.

**Listen with Gate on.** These separate [before](before.wav) and [after](after.wav) renders use the real processor at 48 kHz with the same six-second synthesized bass phrase and hum. The initial threshold is −80 dB. The second render uses the measured −61 dB. Neither file is normalized. Compare the hum between notes and the first attack. There is no captured playing or microphone input. A recommendation based on idle noise cannot predict how long you want a note to sustain.

## Other options

Follow the linked guides for scope, defaults, shortcuts and recovery steps. The [tools branch](https://github.com/Majkey25/tone3000-plugin/tree/9dd54b8f4536da225659017c8c28b32f5cff8f40) contains the following changes. The [integration test build](https://github.com/Majkey25/tone3000-plugin/tree/5544036868d198cdeb5cec238f5ddb2c88283ebb) also includes the independent [latency and state fixes](https://github.com/tone-3000/tone3000-plugin/pull/396).

| Task | How to use it | What stays under your control |
| --- | --- | --- |
| [Tune to a piano or ensemble](https://github.com/Majkey25/tone3000-plugin/blob/9dd54b8f4536da225659017c8c28b32f5cff8f40/plugin/docs/tuner-reference.md) | Set A4 between 415 and 466 Hz. | Default 440 Hz. A changed reference stays visible with Reset. No pitch shifting. |
| [Control several parameters with one pedal](https://github.com/Majkey25/tone3000-plugin/blob/9dd54b8f4536da225659017c8c28b32f5cff8f40/plugin/docs/midi-expression.md) | Assign the same CC to more than one target, choose a range, reverse it or enable pickup. | Existing mappings continue to work when the controls are hidden. |
| [Compare a preset with your edits](https://github.com/Majkey25/tone3000-plugin/blob/9dd54b8f4536da225659017c8c28b32f5cff8f40/docs/preset-edits.md) | Look for the asterisk and choose Revert to load the saved settings. | Undo retrieves the edits. Ordinary mode does no change polling. |
| [Check callback load](https://github.com/Majkey25/tone3000-plugin/blob/9dd54b8f4536da225659017c8c28b32f5cff8f40/plugin/docs/performance-tools.md) | Measure a representative passage for ten seconds. | Preview the local result before copying. The measurement changes no audio settings. |
| [Change standalone monitoring](https://github.com/Majkey25/tone3000-plugin/blob/9dd54b8f4536da225659017c8c28b32f5cff8f40/plugin/docs/monitor.md) | Enable Global Output EQ or use F9 for Emergency Bypass. Restore with Shift+F9 or the header button. | Both start off. An active switch stays accessible when Advanced Tools is hidden. |
| [Recover standalone edits](https://github.com/Majkey25/tone3000-plugin/blob/9dd54b8f4536da225659017c8c28b32f5cff8f40/plugin/docs/standalone-recovery.md) | Enable Back Up Rig Edits and confirm a dated backup before restoring. | Automatic backup starts off. Latest and previous-session copies remain separate. The interval is 15 seconds. |

**Virtual Soundcheck** is a [separate follow-up to the recorder](https://github.com/Majkey25/tone3000-plugin/blob/c6c706bbe3ce9ed6beef83ef98275afd1674f843/README.md#virtual-soundcheck-standalone). With Show Recorder and Advanced Tools enabled in standalone, choose Play DI on a held take. Adjust the rig over a repeating performance. Stop restores live input. The original take is unchanged. This branch includes the recorder code and should be evaluated on top of it.

## For maintainers

[Earlier contributions and their merge boundaries](../INTEGRATION.md) cover the recorder, scenes, Live, calibration, loudness matching, crossover and host fixes. The tools build here is a separate line of work. It does not contain those seven features together. Select a focused diff against the common [upstream base](https://github.com/tone-3000/tone3000-plugin/commit/39e00606870ef0532c8020a029fde9e1d922106f).

| Scope | Review entry point |
| --- | --- |
| Balance scrolling through zero | [#399](https://github.com/tone-3000/tone3000-plugin/pull/399) changes the knob handler and its UI tests. |
| Profiler deadlines for each buffer size | [#398](https://github.com/tone-3000/tone3000-plugin/pull/398) changes the report and its Python tests. |
| Gate only | [Optional Gate](https://github.com/Majkey25/tone3000-plugin/tree/feat/optional-gate-learn) includes both switches, tests and docs. |
| Reference pitch only | [Tuner](https://github.com/Majkey25/tone3000-plugin/tree/feat/advanced-tuner) includes its own Advanced Tools control. If adopting both, keep a single setting and include both test source files. |
| Editor and DSP performance | [Polling, gains and regression tests](https://github.com/Majkey25/tone3000-plugin/tree/perf/reduce-editor-contention) move FFT analysis and meter objects outside the chain lock. Both IR histories still run so stereo transitions retain their tails. |
| Download recovery | [Retry interrupted model transfers](https://github.com/Majkey25/tone3000-plugin/tree/fix/retry-interrupted-downloads) bounds retries and retires superseded requests. |
| CLAP host probe | [Restart test](https://github.com/Majkey25/tone3000-plugin/tree/test/clap-export-restart) exercises playback and offline export. It does not reproduce a specific commercial host. |
| Dependency diagnostics | [Local revision report](https://github.com/Majkey25/tone3000-plugin/tree/build/dependency-report) compares the checkout with the pinned revisions. |

The focused branches are alternatives for review. Avoid merging both the whole tools branch and its individual extracts. After combining UI changes, check the single shared Advanced Tools preference, test registration and any conditional Settings sections together. After combining processor changes, check both prepare and release paths and rerun the real processor tests, UI self-tests and host validation.

## Verification notes

The Gate-only head is [21d2f6a](https://github.com/Majkey25/tone3000-plugin/commit/21d2f6ac8cf071c654fc9005f1d35d46104ba5de). The [four-platform workflow](https://github.com/Majkey25/tone3000-plugin/actions/runs/49788255791) checks out this exact commit. Windows Release verification of the full tools set used the [combined build](https://github.com/Majkey25/tone3000-plugin/commit/5544036868d198cdeb5cec238f5ddb2c88283ebb). The [combined Settings screen](tools-settings.png) uses that build with the optional controls visible. The Gate walkthrough and separate WAVs use the Gate-only branch. The capture harness adds temporary snapshot and render calls to the test executables. No capture hooks ship in the plugin. The UI testbed supplies fixture models and an in-memory settings store. For local checks, JUCE user folders were redirected into a temporary sandbox. The separate CI builds use the project checkout.

- **Gate branch** passed all 386 enabled processor tests and the native UI suite on [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/49788255791/job/153388865108), [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/49788255791/job/153388865685) and [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/49788255791/job/153388865463). The [unsigned iPad app with embedded AUv3](https://github.com/Majkey25/tone3000-plugin/actions/runs/49788255791/job/153388865651) compiled for the simulator. The Windows testbed ran 303 UI groups. The combined build had 119 of 126 captures at 0.00% difference against upstream, including the default Gate. Seven Settings captures differed.
- **Host checks for Gate** passed pluginval strictness 10 for VST3 on Windows, Linux and macOS, and AU on macOS. Ardour 9 on Linux passed VST3 and LV2 audio checks at 48 kHz and a VST3 parameter save and reload. Linux CI is red. The LV2 validator reports a missing Program label, and the same 93 lv2lint failure labels appear in the same order on the [unchanged upstream control](https://github.com/Majkey25/tone3000-plugin/actions/runs/49786176626/job/153381723298). CLAP reported no failed tests and one warning for accepting random state bytes, also present on upstream. These issues are independent of Gate.
- **Combined Windows build** passed all 454 enabled tests in 57 suites, the EQ pinch tests, all 350 UI groups, and VST3 validation at pluginval strictness 10. The CLAP validator reported 34 passes, 10 skips and no warnings or failures on that build. The two disabled timing tests were run separately for the comparison below. Earlier runs had intermittent focus and pointer test failures. An isolated run of a focus test also failed on the upstream checkout.
- **Measurement** ran with 31, 512 and 6,507 frames at 44.1, 48, 96 and 192 kHz. The final sample of the third second completes the measurement. The stereo test selects the right input and checks the output with and without learning for exact equality.
- **Opt-in and recovery** passed 83 assertions across nine UI cases. They cover both switches, cancel, close, Escape, clipping, retry, a host edit, restart and one threshold gesture on Apply. An early version of Learn kept a finished result through a 48 to 96 kHz restart. The regression test failed before the fix and passed in three consecutive runs after it.
- **Host checks** on the combined build used a CLAP test host with CC80, a wrong-channel press, release and repeated presses, level automation, corrupt-state rejection and an impulse latency check. The host reported 45 samples at 96 kHz and 0 at 48 kHz, matching the measured pulses. This build includes #396. Those fixes are separate from Smart Noise Gate.
- **Limits** include no physical instrument, footswitch, interface round trip or live venue test in these measurements. The video strings together real testbed frames. It does not show real-time host playback. The WAVs use the processor on an empty chain, independent of the illustrated rig.

### Reproduce the Gate checks

Build with `T3K_BUILD_UI_TESTBED=ON` and use the built executables for the current platform. Run the full suites in addition to the focused cases before merging.

```sh
DspTests --gtest_filter='GateLearnTest.*' --gtest_repeat=3
T3K_UI_TEST_FILTER='Smart Noise Gate' UiTestbed --selftest
UiTestbed --capture shots/default chrome-gate-deck settings-plugin
UiTestbed --capture shots/advanced --advanced chrome-gate-deck settings-plugin
```

Check that the unmodified panel stays compact, the new row only appears after both switches, and the threshold does not move when cancelling. With the gate off, apply a suggestion, confirm that Gate remains off, then enable it deliberately to audition the result.

### Performance measurements

The [raw timings](measurements.csv) compare the upstream processing code at `39e0060` with the combined tools and host fixes at `5544036` on a Ryzen 5 3600, Windows x64 Release. The baseline uses the same benchmark harness. Times are microseconds per callback. Lower values are faster. These are medians of three trials per build, alternating the order of the builds. The cabinet test takes seven timings per size. The polling test renders 100,000 unpaced 64-frame callbacks per condition after warm-up. It measures a cabinet processor with a concurrent meter and spectrum reader. Continuous polling intentionally overloads that reader. Results include normal desktop scheduling and should not be used to predict a hardware buffer setting.

| Workload | Metric | Upstream | Combined | Change |
| --- | --- | ---: | ---: | ---: |
| Cab, 64 frames | median | 22.87 | 21.43 | -6.3% |
| Cab, 128 frames | median | 45.68 | 46.13 | +1.0% |
| Cab, 512 frames | median | 104.69 | 101.49 | -3.1% |
| Meter and EQ, closed | p50 | 20.70 | 20.50 | -1.0% |
| Meter and EQ, closed | p99 | 43.30 | 42.90 | -0.9% |
| Meter and EQ, closed | p99.9 | 331.30 | 161.80 | -51.2% |
| Meter and EQ, closed | max | 628.40 | 715.70 | +13.9% |
| Meter and EQ, 33 ms | p50 | 20.90 | 20.70 | -1.0% |
| Meter and EQ, 33 ms | p99 | 36.60 | 42.70 | +16.7% |
| Meter and EQ, 33 ms | p99.9 | 173.00 | 192.70 | +11.4% |
| Meter and EQ, 33 ms | max | 755.30 | 847.80 | +12.2% |
| Meter and EQ, continuous | p50 | 26.90 | 23.50 | -12.6% |
| Meter and EQ, continuous | p99 | 66.50 | 43.30 | -34.9% |
| Meter and EQ, continuous | p99.9 | 109.40 | 179.20 | +63.8% |
| Meter and EQ, continuous | max | 461.80 | 843.70 | +82.7% |

Under continuous polling the combined build showed lower median and p99 callback times in this run. At the normal 33 ms cadence p99 and p99.9 increased. The continuous reader also had slower outliers. This comparison changes more than one variable, so it cannot isolate a single optimization. Keep the performance branch separate from the Gate review. Reproduce the timing distribution on the intended hardware before adopting the processing changes.

```sh
DspTests --gtest_also_run_disabled_tests --gtest_filter='IrBlockSizeTest.DISABLED_*Benchmark'
```

### Idle hum and first note

The two renders use the same gain. Values below are RMS in dBFS. The chart uses positive bar heights to show how far each signal sits below full scale. Longer bars mean quieter audio.

```mermaid
xychart-beta
    title "Distance below full scale, before and after Apply"
    x-axis ["Idle before", "Idle after", "Attack before", "Attack after"]
    y-axis "dB below full scale" 0 --> 100
    bar [70.01, 92.66, 18.95, 18.95]
```

The first 100 ms of the first note measured −18.95 dBFS in both files. The last 400 ms measured −70.01 dBFS before and −92.66 dBFS after the change. These figures describe a single example. They are not a guarantee of how the gate will treat a different instrument or the decay of a quiet note.
