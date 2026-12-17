# Effects

[PR #402](https://github.com/tone-3000/tone3000-plugin/pull/402) adds twelve built-in effects. You can use them without installing a VST3 or adding [the separate Plug-ins host](https://github.com/tone-3000/tone3000-plugin/pull/409). The menu is now **Effects**. Some earlier recordings and test logs below show the original name. [Compare the two workflows](../INDEPENDENT.md#effects-or-plug-ins).

[Player guide and control ranges](https://github.com/Majkey25/tone3000-plugin/blob/ba3da25b3a3f78b373639f0f0692b8a41faf0367/plugin/docs/chain-effects.md) · [Editor test](#editor-and-processor-together) · [Bass rig](#bass-rig-with-four-effects) · [Source tour](#review-the-routing-and-state) · [Test results](#platform-results) · [CPU and memory](#oversampling-cost) · [Watch the 30-second placement test](compare.mp4) · [Hear all twelve effects](library.mp4)

**Switch sounds while the riff plays.** [Open the offline player file](listen.html) and choose **Download raw file** on GitHub. Open the saved file in a browser with FLAC support. Press **Play**, then **A** or **B** for the two delay positions. **R** switches to the amp alone and back. You can also choose any of the twelve effects. The single HTML file includes the same 15 stereo WAV renders, compressed losslessly. No microphone, account or network connection is needed for playback.

**What happens if you move a delay in front of a driven amp?** The repeats hit the amp together with the next attack. Put the delay after the amp and it echoes the already distorted note. The second and third clips below let you hear the difference using the same phrase, model and gain.

[![Five signal paths with the same test amp, including Delay before and after the amp](compare.gif)](compare.mp4)

| Start | Chain and screenshot | Stereo WAV | Listen for |
| --- | --- | --- | --- |
| 0 s | [Amp only](dry.png) | [Reference](dry.wav) | The short plucks, then the held chord and the rest at the end. |
| 6 s | [Delay → Amp](before.png) | [Before](before.wav) | Echoes interacting with the next note at the amp input. |
| 12 s | [Amp → Delay](after.png) | [After](after.wav) | The amplified attack recurring every 375 ms. |
| 18 s | [Amp → Flanger](flanger.png) | [Flanger](flanger.wav) | A slow moving notch across the chord. |
| 24 s | [Amp → Delay → Flanger](both.png) | [Both](both.wav) | The sweep moving through the repeats. |

## Try it in the standalone app

1. Enable [**Show Effects**](settings.png) under **Plugin Settings → Display**. It starts off. [The default editor](plain.png) keeps its original controls.
2. Select an empty **+** and open [**Effects** on Select tone](browser.png). These effects are built in. [The picker works offline](offline.png).
3. Pick **Delay**, drag the tile across the amp and use its power switch to compare. For a slapback, set Time to 95 ms, Feedback to 0% and Mix to 15%.
4. Choose **Advanced** to [filter the echoes or follow the song tempo](sync.png). Try a dotted eighth at 120 BPM. For a different texture add **Flanger** and [adjust its centre time, stereo phase and cuts](negative.png).
5. Save your preset. Hiding the picker leaves existing blocks audible and editable. To remove an effect, remove its tile.

![Three groups in the native effect picker](picker.png)

## Twelve effects in 72 seconds

[Play the video with sound](library.mp4). Each six-second passage starts with a basic view, then shows the advanced controls without changing the sound. Use the WAV links for lossless audio. All twelve passes put the effect after the test amp.

| Start | Effect | Try this | Controls | Audio |
| --- | --- | --- | --- | --- |
| 0 s | **Delay** | Sync a repeat to the song, then use Duck to leave space for the attack. | [Basic](basic-after.png) · [Advanced](advanced-after.png) | [WAV](after.wav) |
| 6 s | **Tape Echo** | Darken the repeats with High cut and add a little Flutter. | [Basic](basic-echo.png) · [Advanced](advanced-echo.png) | [WAV](echo.wav) |
| 12 s | **Reverb** | Separate the pick attack from the room with Pre-delay. | [Basic](basic-reverb.png) · [Advanced](advanced-reverb.png) | [WAV](reverb.wav) |
| 18 s | **Chorus** | Widen a held chord with a slow Rate and a stereo Phase offset. | [Basic](basic-chorus.png) · [Advanced](advanced-chorus.png) | [WAV](chorus.wav) |
| 24 s | **Flanger** | Change Delay to move the comb notches, then reverse the sign of Feedback. | [Basic](basic-flanger.png) · [Advanced](advanced-flanger.png) | [WAV](flanger.wav) |
| 30 s | **Phaser** | Increase Stages for more notches and set the sweep Centre. | [Basic](basic-phaser.png) · [Advanced](advanced-phaser.png) | [WAV](phaser.wav) |
| 36 s | **Tremolo** | Move Shape from smooth pulses towards a square wave. | [Basic](basic-tremolo.png) · [Advanced](advanced-tremolo.png) | [WAV](tremolo.wav) |
| 42 s | **Rotary** | Change Speed and let Ramp control how fast the horn catches up. | [Basic](basic-rotary.png) · [Advanced](advanced-rotary.png) | [WAV](rotary.wav) |
| 48 s | **Octaver** | Drop a bass line an octave. Try a longer Window on low notes. | [Basic](basic-octaver.png) · [Advanced](advanced-octaver.png) | [WAV](octaver.wav) |
| 54 s | **Harmonizer** | Balance two fixed intervals with Blend. The voices do not follow a musical key. | [Basic](basic-harmonizer.png) · [Advanced](advanced-harmonizer.png) | [WAV](harmonizer.wav) |
| 60 s | **Pitch Pedal** | Move an expression pedal from unison to an octave up and back. | [Basic](basic-whammy.png) · [Advanced](advanced-whammy.png) | [WAV](whammy.wav) |
| 66 s | **Envelope Filter** | Play harder to move Cutoff. Use Release to set the return speed. | [Basic](basic-envelope.png) · [Advanced](advanced-envelope.png) | [WAV](envelope.wav) |

<details>
<summary>Preview the basic controls without sound</summary>

[![Twelve effects shown in the native editor testbed](library.gif)](library.mp4)

</details>

For **Pitch Pedal**, learn a continuous CC at the block's position in MIDI Mapping. The audio sweeps CC11 on channel 1 from 0 to 127 between 0.7 and 1.7 seconds, holds it and returns from 2.6 to 3.6 seconds. The screenshot shows the heel position. Check the mapping after reordering. The **Harmonizer** uses 50% Blend. Other effect values use the defaults.

## Editor and processor together

These four images come from the Windows Release editor at [c1fadb5](https://github.com/Majkey25/tone3000-plugin/commit/c1fadb55f2c7fc1df5666999e1a9f112963ae511), attached to the production processor. The editor runs in an isolated window without starting the audio device. The host test below covers audio separately.

| 1. Choose an effect | 2. Open the block |
| --- | --- |
| [![Time, Modulation and Pitch & Tracking groups](native-picker.png)](native-picker.png) | [![Delay set to 375 ms before edits](native-basic.png)](native-basic.png) |
| **3. Change Sync to 1/2 and open Advanced** | **4. Restore the state in a new processor** |
| [![Advanced delay page with Host, Tempo, cuts, Bounce and Duck](native-advanced.png)](native-advanced.png) | [![New editor shows the restored Delay at 1/2](native-reopen.png)](native-reopen.png) |

[The Windows driver](native.cpp) uses the earlier **Show T3K FX** label, picks each effect, and tests both pages. It checks that each control accepts a hit at its centre, uses Home or End on 70 knobs and changes four dropdowns. The code reads the values back from the processor, saves host state, then verifies each block ID, type and setting in a fresh processor. [All 74 values matched](native.txt). The extreme settings are for testing storage. Keep the output muted if repeating this test.

The test points the API at a closed loopback port and redirects application data to a scratch profile. The normal connection warning covered a control during the first run. The driver now presses **Dismiss** on the connection dialog when shown. Built-in effects remain available.

<details>
<summary>Reproduce the Windows editor pass</summary>

Use a disposable Windows Release build with the same source revision, no API credentials and network services disabled. Redirect JUCE user and common application data and local app data to a fresh `sandbox/AppData` folder, and home, documents and temporary paths to sibling folders. The driver checks the data path before constructing a processor. Use a new empty directory for the four PNGs and capture stdout for the log.

Compile `native.cpp` with the same definitions, includes and runtime library as `plugin/ui/NativeEditor.cpp`. Include the project’s [Drive.cpp](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/ui/testbed/Drive.cpp) helper definitions up to, but excluding, `void wait(int ms)`. Close the drive namespace. The driver supplies the message pump because this target disables JUCE modal loops. Link as a console executable with the standalone target’s shared code and libraries, omitting the standalone entry point. The wrapper type selects VST3 editor behaviour. The [SDK test](#verify-playback-in-a-vst3-host) loads the built module itself.

</details>

## Platform results

The [macOS 15 Apple Silicon rerun](https://github.com/Majkey25/tone3000-plugin/actions/runs/50080831678/job/154400812672) at `c1fadb5` passed the Chain effects suite in three fresh processes. The complete editor run then passed 3,438 assertions in 318 groups. This checks the queued click on the architecture where it previously failed.

The [build and test run](https://github.com/Majkey25/tone3000-plugin/actions/runs/49843009429) used [dd35a47](https://github.com/Majkey25/tone3000-plugin/commit/dd35a47eca515bea540018a725b665ac66345e6e). Only the guide and one UI test changed between that run and [c1fadb5](https://github.com/Majkey25/tone3000-plugin/compare/dd35a47eca515bea540018a725b665ac66345e6e...c1fadb55f2c7fc1df5666999e1a9f112963ae511). The checks ran on the fork.

| Platform | Verified | Limits and follow-up |
| --- | --- | --- |
| [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/49843009429/job/153581393296) | 464 processor tests and 318 UI groups passed. Locally, VST3 passed pluginval at strictness 10. | The complete native UI suite passed again locally on c1fadb5. The SDK test below runs the actual VST3 module without an audio device. |
| [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/49843009429/job/153581392458) | 464 processor tests, UI tests and VST3 pluginval passed. [Ardour 9 at c1fadb5](https://github.com/Majkey25/tone3000-plugin/actions/runs/49850997672/job/153609912858) passed default-rig playback at 48 kHz through LV2 and VST3. The VST3 setting came back at 0.725 after reopening the session. | The first attempt to install Ardour hit an Ubuntu mirror error. LV2 metadata validation remains red. The [unmodified baseline](https://github.com/Majkey25/tone3000-plugin/actions/runs/49786176626/job/153381723298) had the same 299 validation errors by count and the same 93 lv2lint diagnostics by category and count. |
| [macOS 26 ARM](https://github.com/Majkey25/tone3000-plugin/actions/runs/49843009429/job/153581392983) | 464 processor tests passed. AU and VST3 passed pluginval. AAX built. | The picker test checked a setting before JUCE delivered its queued click. One assertion failed. I reproduced this on Windows, then fixed the test to wait for the setting to change. |
| [iOS simulator](https://github.com/Majkey25/tone3000-plugin/actions/runs/49843009429/job/153581393091) | The standalone app and AUv3 compiled for the ARM64 simulator. | Build only. |

GitHub could not assign a runner for the [macOS 26 ARM](https://github.com/Majkey25/tone3000-plugin/actions/runs/49850997672/job/153609913410) and [macOS 15 ARM](https://github.com/Majkey25/tone3000-plugin/actions/runs/49853796451/job/153619960824) UI retries. [macOS 26 Intel](https://github.com/Majkey25/tone3000-plugin/actions/runs/49854416024/job/153622160009) passed all 318 editor groups on c1fadb5. The updated picker test also passed all 15 assertions in each of three fresh processes.

CLAP reported the existing warning for invalid state on Windows, macOS and Linux. A [separate Windows build with #396](../COMBINING.md#host-fixes-with-t3k-fx) passed 471 processor tests, 318 UI groups and 34 CLAP checks with 10 skips and no warnings. All 301 VST3 comparison rows matched the FX-only run. These checks do not cover a physical pedal, a real instrument through an interface, an iPad, AAX or a commercial DAW.

## Review the routing and state

The links below point to [c1fadb5](https://github.com/Majkey25/tone3000-plugin/commit/c1fadb55f2c7fc1df5666999e1a9f112963ae511). Start with a Delay and the test amp. Then use an effect on only one branch. Finally try a Pitch Pedal in the shared tail.

| Check | Source | Listen or look for |
| --- | --- | --- |
| Pick and move | [Picker](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/ui/views/browser/ToneBrowser.cpp#L42) · [Control ranges](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/include/ChainEffect.h) | The picker starts hidden. An effect already in a rig stays editable. Drag it across the amp and check Undo. |
| Stereo and bypass | [Processor](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/src/Processor.cpp) · [Block tests](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/test/src/time_effects_processor_tests.cpp) | A mono guitar can bounce between two outputs. A mono amp receives both sides. Dual Mono keeps the two players separate. Listen for old repeats after bypass, mute and Auto-align. |
| Processing | [Engine selection](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/src/TimeEffects.cpp) · [Delay and chorus](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/include/TapEffects.h) · [Reverb](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/include/ReverbEffect.h) · [Modulation](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/include/ModulationEffects.h) · [Pitch](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/include/PitchEffects.h) | Duplicate two effects, vary their controls independently and check the measured tails. Check the last echo before moving a block. Structural edits can cut a tail. |
| MIDI | [Mapper](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/src/MidiMapper.cpp) · [Tests](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/test/src/midi_map_tests.cpp) | Sweep CC11, reorder the pedal and verify its position mapping. Undo a manual edit and check the previous MIDI value stays cleared. |
| Save and reload | [State](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/src/ProcessorState.cpp) · [Restore tests](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/test/src/chain_snapshot_migration_tests.cpp) | Save the rig, close and reopen. Check effect type, position, parameters and the first repeat. Earlier builds show empty slots and discard the effect on resave. Use a copy. |

**Smaller rollout.** To offer a shorter menu, restrict only the choices in the picker and its keyboard tests. Keep the full set of IDs and processors when existing presets must remain readable. The [first six commits](https://github.com/Majkey25/tone3000-plugin/compare/39e00606870ef0532c8020a029fde9e1d922106f...1fadb275e02bdcf84e9577aa928eafbc8ccbca53) illustrate the original Delay and Flanger design. Later commits fix stereo routing, startup and project restore. The results here cover the complete branch.

[Combining with the other contributions](../COMBINING.md) includes the exact resolution tested with the CLAP and latency fixes.

## Signal and measurement

```mermaid
flowchart LR
    phrase["Same synthesized phrase"] --> pre["Delay"] --> amp1["NAM amp"] --> a["before.wav"]
    phrase --> amp2["NAM amp"] --> post["Delay"] --> b["after.wav"]
    a --> rms["Stereo RMS per 50 ms"]
    b --> rms
```

![Measured level of both delay placements over six seconds](levels.svg)

[Measured levels](levels.csv) use both channels. The plot stops at −80 dBFS. The WAVs retain the original gain, including differences in loudness. No normalisation, extra fades or added effects were applied after rendering.

The testbed screenshots, videos, [first timing run](callback.csv) and listening clips come from [5060a99](https://github.com/Majkey25/tone3000-plugin/commit/5060a99b3914caf68f20ff610e3797cb3fd10862). JUCE UiTestbed rendered the gallery with repeatable fixture data. The four images in [Editor and processor together](#editor-and-processor-together) use the production backend. The videos pair those stills with separate audio renders through the actual processor and the bundled test amp. Screen meters are illustrative. At [dd35a47](https://github.com/Majkey25/tone3000-plugin/commit/dd35a47eca515bea540018a725b665ac66345e6e) I re-rendered 45 gallery captures and 16 editor scenarios. The images matched the earlier files byte for byte. Both repeat renders of all 15 audio passes matched the original floating-point output exactly. No physical instrument, audio interface or commercial DAW was used.

### Reproduce the audio

1. Check out [dd35a47](https://github.com/Majkey25/tone3000-plugin/commit/dd35a47eca515bea540018a725b665ac66345e6e). In a disposable checkout, append [render.cpp](render.cpp) to `test/src/time_effects_processor_tests.cpp` and rebuild `DspTests` in Release. This only adds a disabled test. Run it from a new empty directory.
2. Use the following commands with the executable on your path. The test creates a new `chain-effects-demo` directory and refuses to replace an earlier run.

```sh
DspTests --gtest_also_run_disabled_tests --gtest_filter=TimeEffectsDemo.DISABLED_Render
cd chain-effects-demo
ffmpeg -f f32le -ar 48000 -ac 2 -i before.f32 -c:a pcm_s24le before.wav
```

3. Repeat the last command for each render. Each file contains 288,000 stereo frames. The amp plays half a second of silence before the six-second phrase to settle the rig. The gate is off. The test moves the same type of block with the normal chain reorder operation.

The [first run on dd35a47](callback-final.csv) and [repeat run](callback-repeat.csv) each cover 4,500 calls per pass at 48 kHz and 64 frames per call. The single-buffer budget is 1,333 μs. Times include the full rig. All 67,500 calls in each run finished within that budget. The longest call took 1,284.2 μs in the first run, while other test activity was in progress, and 467.8 μs in the repeat. These are elapsed times from an unpaced offline run and include scheduling delays. They cannot establish a safe live buffer size on another machine.

### Oversampling cost

The [timings and memory samples](profile.csv) cover 52 separate Windows Release processes on a Ryzen 5 3600. Each played the same six-second phrase without an amp or audio device. I tested an empty rig and each of the twelve effects at all four settings. Each measurement includes the whole processor callback. Pitch Pedal was at 75% and Harmonizer used a 50/50 voice blend. The gate was off.

![Median callback duration at each oversampling setting. With oversampling off, Delay took 4.2 microseconds and Harmonizer 23.7. At 8× the same rigs took 37 and 98.8 microseconds.](oversampling.png)

All 234,000 calls returned within 1,333 μs in this unpaced run. The slowest took 783.9 μs. Every render had finite, audible output and reported zero host latency at 48 kHz. Live playing also depends on the audio driver, scheduling, other blocks and host load. Check your busiest preset on your own rig.

**How to read memory.** The three byte counts are Windows private committed memory for the whole test process. I sampled it with the empty rig warmed up, after adding the effect and warming up again, and after the phrase. The last two readings matched in every process. Sampling these points cannot catch short-lived allocations. Adding one Delay changed private commit by about 0.83 MiB with oversampling off and 5.97 MiB at 8×. The [player guide](https://github.com/Majkey25/tone3000-plugin/blob/c1fadb55f2c7fc1df5666999e1a9f112963ae511/plugin/docs/chain-effects.md#cpu-and-memory) lists the buffer size alone.

**Repeat on Windows.** In the disposable checkout used above, append [profile.cpp](profile.cpp) below [render.cpp](render.cpp) and rebuild the Release tests. From this demo directory, run the [driver](profile_fx.py) with Python 3.9 or later and a fresh CSV filename. It starts a new process for each configuration.

```bat
python profile_fx.py "C:\work\tone3000-plugin\build\test\DspTests_artefacts\Release\DspTests.exe" results.csv
```

### Bass rig with four effects

The [stress test](bass.cpp) starts from the shipped **Ampeg Bass Drive** preset. It builds and saves the following rig, then opens a new processor for each pass and reloads the preset from disk.

```mermaid
flowchart LR
  P[Pitch Pedal] --> S[Sansamp] --> A[Ampeg SVT CL] --> C[2×15 cabinet IR]
  C --> H[Chorus] --> D[Delay] --> R[Reverb]
  M[CC11] -.-> P
```

The six-second input includes a low B, a double stop and a rest. The first pass leaves Pitch Pedal at the heel. The second sends CC11 up to a fifth and back. The two performances must agree before the first move and differ afterwards. The chorus has a 90° stereo offset, Delay uses 40% Duck and Reverb has 1.9 s Decay.

[All 36 passes](bass.csv) at [c1fadb5](https://github.com/Majkey25/tone3000-plugin/commit/c1fadb55f2c7fc1df5666999e1a9f112963ae511) passed on Windows. The 18 sweeps delivered 4,432 CC messages across 44.1, 48 and 96 kHz, mono and stereo, with 64, 256 or varying block sizes. All samples were finite. Peak magnitude stayed below 0.109 and each render retained signal in the last two seconds. Every sweep changed the first channel by at least 0.133 in peak absolute sample difference.

For an instant comparison, [download the bass player](bass.html) with **Download raw file**. Open it locally and press **A** or **B** to switch in time. Listen to [Pitch Pedal at the heel](bass-heel.wav) and [the same rig with a CC11 sweep](bass-sweep.wav). Both are six-second, 24-bit stereo renders at 48 kHz with 64-frame buffers. The pedal starts moving at 0.4 s, reaches a fifth at 1.4 s and returns from 2.3 to 3.3 s. The first 0.4 s match sample for sample. The peak difference reaches 0.134. The gain is unchanged between files.

I timed 120,424 unpaced calls per run. In the [first run](bass.csv) every full 64- or 256-frame block in the fixed-size passes finished within its nominal duration. In the [repeat with audio export](bass-repeat.csv), one 64-frame call in mono at 96 kHz took 842.7 μs against a 666.7 μs budget. Peak, tail RMS and maximum difference from the control agreed at the precision recorded in both CSV files. The variable sequence includes single-sample calls to test packet boundaries. Blank deadline cells mean those calls were excluded from budget checks.

**96 kHz follow-up.** I alternated the stock preset and the four-effect rig for [ten rounds at each buffer size](bass-timing.csv) on the same PC. The input was mono, the pedal stayed at the heel, and oversampling was off. The table shows medians of the ten run medians and the single longest callback for each setup. Times include scheduling delays.

| Buffer | Rig | Typical call | Longest call | Calls over budget |
| --- | --- | ---: | ---: | ---: |
| 64 frames | Factory | 46.1 μs | 674.1 μs | 1 of 90,000 |
| 64 frames | Four effects | 53.35 μs | 804.3 μs | 2 of 90,000 |
| 128 frames | Factory | 79.7 μs | 607.3 μs | 0 of 45,000 |
| 128 frames | Four effects | 93.1 μs | 790.8 μs | 0 of 45,000 |

Both rigs exceeded the 64-frame budget occasionally. These offline timings cannot identify the cause of an individual spike or establish whether a live driver would drop audio. At 96 kHz I would start a soundcheck with 128 frames and verify the actual device before trying 64.

To repeat, use a disposable checkout. Append [bass.cpp](bass.cpp) to `test/src/time_effects_processor_tests.cpp`, rebuild DspTests in Release, then start the test from an empty directory with isolated application data. The test creates a local preset store, writes one new preset and outputs `bass.csv` plus two interleaved stereo files. To reproduce the 96 kHz follow-up, use [bass-timing.cpp](bass-timing.cpp) instead of `bass.cpp`, start in a fresh directory, and use the filter `TimeEffectsDemo.DISABLED_BassTiming`.

```bat
set "FX_BASS_PRESET=%SOURCE%\resources\factory-presets\Ampeg Bass Drive.t3kpreset"
"%SOURCE%\build\test\DspTests_artefacts\Release\DspTests.exe" --gtest_also_run_disabled_tests --gtest_filter=TimeEffectsDemo.DISABLED_BassRig
ffmpeg -f f32le -ar 48000 -ac 2 -i bass-heel.f32 -c:a pcm_s24le -bitexact bass-heel.wav
ffmpeg -f f32le -ar 48000 -ac 2 -i bass-sweep.f32 -c:a pcm_s24le -bitexact bass-sweep.wav
```

### Verify playback in a VST3 host

The [small Windows SDK host](vst3.cpp) loads the Release module, connects the controller and audio component, restores each effect, and checks the effect identifier on readback. It activates the buses, plays half a second of silence followed by the same 288,000 input frames, stops processing and deactivates the component before the next case. This exercises the VST3 audio path without opening an editor or audio device. The host supplies the same samples at each rate, so the phrase lasts a different amount of time at each rate.

[Results for dd35a47](vst3.csv) cover 361 renders and 301 comparisons. Each rig has one effect and no amp. The block-size tests keep Pitch Pedal at 75%. This isolates wrapper, restore and timing differences from model loading.

- At 48 kHz stereo with 64 frames, compare all twelve effects against their direct processor renders, sample by sample.
- At 44.1, 48 and 96 kHz, in mono and stereo, compare each effect with its own 64-frame VST3 render. Test 16, 257 and 512 frames and a variable sequence of 1, 17, 127, 3, 257, 64 and 512. The variable run follows the 512-frame run with the same advertised maximum.
- At 48 kHz stereo with 64 frames, send the same CC11 sweep through two routes. The direct processor receives raw MIDI. The SDK host asks the controller for the CC11 parameter and sends the gesture through VST3 parameter queues. The direct sweep must differ from the static pedal before comparing both routes.
- Reject any non-finite result, a peak below or equal to 0.0001, or an absolute sample difference of 0.00001 or more.

**What the test caught.** [Before the restart fix](vst3-before.csv) at 5060a99, 24 of 300 comparisons exceeded the tolerance. All involved reactivating the processor at 44.1 kHz using the same maximum block size. The largest error was 0.180054 on Pitch Pedal. Reinitialising the rate converter on prepare gives it a fresh fractional sample position and enough startup space even at 16 frames. A separate regression test feeds a note during the host's program-change notification and checks that a late reset cannot erase the first repeat.

**Result at dd35a47.** All 301 comparisons passed. The largest absolute sample difference was 0.000000536442. Direct processor and VST3 output matched exactly for all twelve stereo references and for the additional CC11 sweep.

Run these commands from a Visual Studio x64 developer prompt in the directory containing the demo sources. Use a disposable user profile and the same checkout for both builds. The flag acknowledges that you isolated the profile yourself. It does not sandbox the module. Replace the three paths with the checkout, demo and generated audio directories.

```bat
set "SOURCE=C:\work\tone3000-plugin"
set "DEMO=C:\work\time-effects"
set "AUDIO=C:\work\renders\chain-effects-demo"
set "SDK=%SOURCE%\libs\juce\modules\juce_audio_processors_headless\format_types\VST3_SDK"
set "MODULE=%SOURCE%\build\plugin\TONE3000_artefacts\Release\VST3\TONE3000.vst3\Contents\x86_64-win\TONE3000.vst3"
cl /nologo /std:c++20 /EHsc /O2 /I"%SDK%" /Fe:fx-host.exe vst3.cpp ole32.lib user32.lib
cd /d "%AUDIO%"
"%DEMO%\fx-host.exe" --isolated-profile "%MODULE%" > vst3.csv
```

The test prints **Clean shutdown PASS** after all comparisons and module teardown. The local build disabled network services and redirected JUCE's application data and document paths to scratch directories. The test does not cover a commercial DAW's MIDI translation or behaviour when a host stops sending callbacks without deactivating the processor.
