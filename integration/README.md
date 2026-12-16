# TONE3000 · Six tools for playing and recording

Each row is a separate contribution. Open its guide for the player workflow, keyboard and pedal controls, saved state, limitations, implementation diagram and checks. The [integration guide](../INTEGRATION.md) lists the exact source revisions and conflict locations for maintainers who want only some features.

| What you want to do | Guide | Watch | Listen | PR |
| --- | --- | --- | --- | --- |
| Get consistent input headroom without guessing a hardware reference | [Input profiles](profiles.md) | [Video](profiles.mp4) · [GIF](profiles.gif) | [Before](../profiles/before.wav) · [After](../profiles/after.wav) | [389](https://github.com/tone-3000/tone3000-plugin/pull/389) |
| Save the last riff or start a fixed take with a pedal | [Recorder](record.md) | [History](record.mp4) · [Four bars with sound](bars.mp4) · [GIF](bars.gif) | [Monitor](monitor.wav) · [DI](DI.wav) · [Processed](Processed.wav) | [390](https://github.com/tone-3000/tone3000-plugin/pull/390) |
| Switch between sections of one song without loading another amp | [Scenes](scenes.md) | [Video](scenes.mp4) · [GIF](scenes.gif) | [Verse](../scenes/before.wav) · [Chorus](../scenes/after.wav) | [391](https://github.com/tone-3000/tone3000-plugin/pull/391) |
| Check a set offline and play it in a different order from the library | [Live mode](live.md) | [Video](live.mp4) · [GIF](live.gif) | [Changes](../live/switches.wav) | [392](https://github.com/tone-3000/tone3000-plugin/pull/392) |
| Keep a clean bottom end and distort the attack | [Frequency Split](split.md) | [Video](split.mp4) · [GIF](split.gif) | [Low](../split/low.wav) · [High](../split/high.wav) · [Sum](../split/joined.wav) | [393](https://github.com/tone-3000/tone3000-plugin/pull/393) |
| Compare cabinets or amps at a similar perceived level | [Loudness Match](match.md) | [Video](match.mp4) · [GIF](match.gif) | [Reference](../match/reference.wav) · [Before](../match/before.wav) · [After](../match/after.wav) | [394](https://github.com/tone-3000/tone3000-plugin/pull/394) |

[Host compatibility](host.md) covers the separate [latency and CLAP restore fix](https://github.com/tone-3000/tone3000-plugin/pull/396). It has no new UI. Use the pulse chart and [host transcript](host-probe.txt) to check it.

## What changes in the editor

| Default view | Extra controls enabled |
| --- | --- |
| ![Editor with the optional controls hidden](simple.png) | ![A loaded rig with scenes and the recorder](idle.png) |

[Display settings](display.png) · [Plugin settings](preferences.png) · [Settings GIF](settings.gif) · [Minimum-height Live view](live-minimum.png)

Keep the main screen simple by leaving Recorder, Scenes and Match hidden until needed. Existing saved settings can bring controls back. Split lives at the branch point. Live is available from the account menu and can be hidden. Its larger buttons are for use on stage.

## A four-bar take

![Recorder count-in, four bars and automatic save](bars.gif)

1. Choose four bars at 120 BPM in 4/4. Enable a one-bar count-in and the optional playing click. Pick a destination.
2. Watch [the 16-second video with sound](bars.mp4). Setup takes the first four seconds. The monitor plays four clicks, then eight seconds of synthetic bass. The final two seconds show confirmation.
3. Compare [what reached the monitor](monitor.wav) with the two exports. The first downbeat is at 2 seconds in the monitor and at frame zero in [DI](DI.wav) and [Processed](Processed.wav). Both exports have 384,000 stereo frames at 48 kHz. The DI samples matched the input exactly. Subtracting the processed take from the aligned monitor isolated the running click in 16 beat windows.

The driver sent CC79 to Start Recording, supplied the chosen folder at the native picker boundary and let the real export worker write the take. A second completed take also saved when the editor closed before its next timer tick. A separate Windows test opened the native folder picker, selected the isolated destination and verified the returned path before checking both WAVs. The [pedal test](record.md) also covered an interrupted recording with the Live tuner open. Keep the editor open for manual saves.

## Where the demonstrations came from

The Windows Release [combined editor](https://github.com/Majkey25/tone3000-plugin/tree/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4) ran the production processor and native JUCE views against isolated settings and synthetic inputs. The images, GIFs and MP4s come from that revision except for the [muted tuner confirmation](record.md), captured separately after the Live feedback change. One run captured the VST3 view. A second exercised MIDI programs, scenes, automatic recording and a preset reload. Scenes and Recorder inside Live require the integration code. The comparison files in sibling directories are earlier independent examples.

The Bars video uses 80 native captures taken every 6,000 samples and the monitor output from that run, with setup and confirmation held for readability. The other MP4s and GIFs are edited sequences of captured states. They omit waits and have no audio. Use the timing measurements below to judge switching speed. Download the original files if the GitHub viewer shows only a file icon.

Listen to the [synthetic guitar and bass input](before.wav) and [processed output](after.wav) at the same playback volume. They span the same 9.6 seconds in the CLAP harness, after the MIDI sequence selected Twin cab and Solo. Neither clip was independently normalized. No audio from a microphone or the user's interface was used.

## Measurements

### Cross-platform build at 7542baa

Windows x64 Release at [7542baa](https://github.com/Majkey25/tone3000-plugin/tree/7542baa29f7f0c7e1c36fd7aa3023dc8ab55abd4) passed 485 GoogleTests in 57 suites, EQ gesture tests, 379 native editor test groups and VST3 pluginval at strictness 10. The first editor run missed one click on the existing amp toggle while a VST3 editor test was also running. The cause was not established. The full `UiTestbed --selftest` run passed in isolation on the same binary. No input assertion changed. The three capture comparisons below use the same scenarios and scale. The settings page shows the new visibility switches.

| UiTestbed scenario | Main | Final | Pixel mismatch |
| --- | --- | --- | ---: |
| Empty editor | [Before](base-main-empty.png) | [After](combined-main-empty.png) | 0.00% |
| Branch and merge | [Before](base-main-stereo-branch-merge.png) | [After](combined-main-stereo-branch-merge.png) | 0.01% |
| Plugin settings | [Before](base-settings-plugin.png) | [After](combined-settings-plugin.png) | 1.58% |

The [last CLAP run](host-final.txt) confirmed state rejection, sample offsets, MIDI CC80 gate switching and CLAP gain automation. One of 27,000 empty-rig calls at 96 kHz / 64 ran for 842.4 µs. At 48 kHz / 128 all 6,750 calls were within budget. The [loaded retest](stress-final.csv) repeated the 25 rate and buffer combinations below. It matched every earlier peak, RMS, tail and latency measurement at the precision logged. It recorded 375 over-budget calls out of 142,954 in an accelerated render. All 25 signal checks passed. The 192 kHz runs accounted for 348 of the 375 late calls, including 300 with varying block sizes. The varying pattern included seven-frame blocks, with a 36.5 µs budget at 192 kHz. A late call in this unpaced test is not a measured audio dropout.

### Benchmark revisions

The benchmark and paced MIDI results below used a Ryzen 5 3600 on Windows x64 and the combined source at [86f2825](https://github.com/Majkey25/tone3000-plugin/tree/86f2825f5fce8c6a036f13962f5814ef9dbfa9c0). [Later changes](https://github.com/Majkey25/tone3000-plugin/compare/86f2825...7542baa) cover editor feedback, MIDI routing for VST3, tests and documentation. No audio processing code changed between those runs and the final editor verification.

### Audio processing time

![Callback timing comparison](timing.svg)

Each build processed two stereo lanes with a NAM and an IR on each. Trials rotated the build order. Each trial used one second of warm-up and six measured seconds. The table shows medians across three runs at 96 kHz / 64 frames, except for the maximum and the count over the 666.7 µs budget. CPU is process time divided by rendered duration. Memory is process working set and private bytes, including the test host. The baseline uses [39e0060](https://github.com/tone-3000/tone3000-plugin/tree/39e00606870ef0532c8020a029fde9e1d922106f). Match alone uses [828cffd](https://github.com/Majkey25/tone3000-plugin/tree/828cffd579446b7d46d09de662cc080c5ed6fc61).

| Build | Mode | p99 µs | Max µs | Over / 27,000 | CPU % | Working MiB | Private MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Main | Off | 54.5 | 624.4 | 0 | 8.07 | 35.36 | 76.81 |
| Match | Off | 57.5 | 357.9 | 0 | 9.11 | 35.34 | 76.26 |
| Match | −6 dB | 66.7 | 639.2 | 0 | 8.07 | 35.47 | 76.27 |
| Match | −6 dB + meter | 54.7 | 615.6 | 0 | 8.07 | 35.67 | 77 |
| Combined | Off | 52.7 | 590.3 | 0 | 8.07 | 35.38 | 76.76 |
| Combined | −6 dB | 127.1 | 1058.7 | 2 | 8.59 | 35.63 | 76.75 |
| Combined | −6 dB + meter | 51.8 | 501.8 | 0 | 8.59 | 35.66 | 76.79 |

[All 42 trials, including 48 kHz / 128](callbacks.csv) · [Earlier comparison](callbacks-previous.csv) · [First comparison](callbacks-earlier.csv)

The output hashes agree across builds with Match off. In this series two callbacks with a fixed trim ran long. Other trials saw isolated overruns on main and with Match off or metering. The spread between runs is larger than many differences between modes. These results do not establish a speed advantage or guarantee glitch-free playback.

### Switching and MIDI

![Gaps during scene changes and preset bursts](switching.svg)

A native CLAP host sent 274 MIDI messages per paced run. Four single scene presses were followed by eight bursts of eleven Program Changes, each paired with a scene. We checked the target parameter combination after each event and the final preset name and measured quiet intervals below −120 dBFS on a continuous signal. Each sample rate ran three times.

| Host rate and buffer | Processing overruns | Late deliveries | Longest scene gap ≥ 1 ms | Longest preset gap |
| --- | ---: | ---: | ---: | ---: |
| 48 kHz / 128 | 0 of 20,757 | 0 | None | 28.708 ms |
| 96 kHz / 64 | 2 of 83,028 | 249 | None | 20.719 ms |

[Event windows](changes.csv) · [Callback timing, including start delays](paced.csv)

None of the 24 individual scene changes had a quiet interval of 1 ms or longer. Of 48 preset bursts, 46 did. The quiet interval measures silence only. It does not measure command-to-sound latency. In the slowest burst at each rate, the host first observed the requested parameter values in block 39 at 48 kHz (about 104 ms into the burst) and block 128 at 96 kHz (about 85 ms). The block index starts at zero and includes host polling time.

A late delivery includes host scheduling. An overrun measures the time inside processing. Neither proves a physical interface dropped samples. Whole-preset changes can still mute briefly. A scene that needs a fresh second voice, a reset or a routing rebuild can also require a short fade. Use scenes with the same prepared rig for tight changes.

### Stress and latency

The [25 loaded renders](stress.csv) used synthetic plucks, strums and deliberately overloaded inputs. They covered 44.1, 48, 88.2, 96 and 192 kHz with 16, 64, 127, 512 and varying frames. Block 0 means varying sizes. The host sent 8,000 automation events and 1,600 MIDI messages. All rows passed signal checks with zero output overs. In accelerated rendering, 416 of 142,954 callbacks exceeded their individual nominal period, on 16, 64 or varying frames. That test measures processing time without pacing.

In the [25 dry measurements](latency.csv), the reported host offset matched the pulse peak on both channels. The [compatibility guide](host.md) explains the 96 kHz change and the invalid-state tests.

![Host latency and measured peak](latency.svg)

## Each PR on its own

These Linux x64 runs each built one PR against the same upstream base. The #396 row covers the earlier Linux revision. See the [subsequent Windows checks](host.md#test-coverage) for the MIDI Learn and restart changes. Follow the counts to see the unabridged logs. The numbers count GoogleTests. Each job also ran editor tests, then played audio through VST3 and LV2 at 48 kHz in Ardour 9 and reloaded a VST3 session. Passing those steps does not imply a green workflow. See [Limits](#limits) for the validator results.

| Change | Source | GoogleTests |
| --- | --- | ---: |
| [#389 · Input profiles](https://github.com/tone-3000/tone3000-plugin/pull/389) | [`2f2e4ea`](https://github.com/Majkey25/tone3000-plugin/tree/2f2e4ea1d024894c00a992a214bf5122b478439a) | [380 passed](https://github.com/Majkey25/tone3000-plugin/actions/runs/49657520253/job/152946897393) |
| [#390 · Recorder](https://github.com/tone-3000/tone3000-plugin/pull/390) | [`89c37b5`](https://github.com/Majkey25/tone3000-plugin/tree/89c37b5ad4808f4df2f7bb93a0f27f3f99461037) | [394 passed](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856052) |
| [#391 · Scenes](https://github.com/tone-3000/tone3000-plugin/pull/391) | [`e1969f7`](https://github.com/Majkey25/tone3000-plugin/tree/e1969f7b430df35d5884917c1c192e7fae85172c) | [396 passed](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856100) |
| [#392 · Live](https://github.com/tone-3000/tone3000-plugin/pull/392) | [`932e300`](https://github.com/Majkey25/tone3000-plugin/tree/932e300c6eaad32f684f92034e7e2847b595cfb9) | [378 passed](https://github.com/Majkey25/tone3000-plugin/actions/runs/49673974251/job/153005306366) |
| [#393 · Crossover](https://github.com/tone-3000/tone3000-plugin/pull/393) | [`7f7353b`](https://github.com/Majkey25/tone3000-plugin/tree/7f7353bb1321aa3785f26f7e292faf8df033b198) | [401 passed](https://github.com/Majkey25/tone3000-plugin/actions/runs/49666441436/job/152978662980) |
| [#394 · Loudness Match](https://github.com/tone-3000/tone3000-plugin/pull/394) | [`828cffd`](https://github.com/Majkey25/tone3000-plugin/tree/828cffd579446b7d46d09de662cc080c5ed6fc61) | [412 passed](https://github.com/Majkey25/tone3000-plugin/actions/runs/49657520253/job/152946896847) |
| [#396 · Host compatibility](https://github.com/tone-3000/tone3000-plugin/pull/396) | [`eb4a883`](https://github.com/Majkey25/tone3000-plugin/tree/eb4a88302b43ff09c8b8a728f3928a3a0ad4cc87) | [379 passed](https://github.com/Majkey25/tone3000-plugin/actions/runs/49666441436/job/152978662516) |

The [Recorder PR tested separately on Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856016) also passed 394 GoogleTests. The [Scenes PR on Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017855681) passed 396. Both runs passed native editor tests and EQ gestures.

## Combined checks

* **Offline repertoire.** The Windows test used a separate data directory populated with the [nine factory presets](factory.txt). It prepared each rig from local data, played the staged rig, checked the active ID and waited for the edit fade to finish. Each rig produced finite, non-silent audio from a stereo 110 Hz tone with a 220 Hz harmonic at 48 kHz and 256 frames per block. This checks availability and rendering. Listen to the presets on the target rig before a show.
* **Timing variability.** The unchanged NAM block-size test exceeded its 2× limit once in [an earlier macOS run](https://github.com/Majkey25/tone3000-plugin/actions/runs/49673438566/job/153003387890). It took 15.39 ms to render a second of audio with the maximum block size set to 4096 and 6.73 ms with 64. The [next macOS build](https://github.com/Majkey25/tone3000-plugin/actions/runs/49673974251/job/153005306943) passed, as did 20 repeats on Windows. The retry cannot rule out scheduling problems.
* **Platform builds at 7542baa.** [Windows x64](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017855975), [Linux x64](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856169) and [Linux ARM64](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856000) passed 485 GoogleTests, EQ gestures and native editor tests. Linux x64 also passed the Ardour checks, VST3 pluginval at strictness 10 and 35 CLAP cases with 9 skipped. Both Linux jobs reported 302 LV2 metadata errors.
* **Live with Recorder.** The [follow-up on the integration branch](https://github.com/Majkey25/tone3000-plugin/commit/9e0073dfd38fee116288f2038f4327453a55fd09) changes editor feedback and tests only. A separate Windows build passed all 485 GoogleTests and 380 UI groups. Its MIDI harness started a take while the tuner was reading a synthetic 110 Hz A, checked the count-in and mute notice, then held a take across a simulated audio restart. The cross-platform jobs above predate this change.

## Limits

* **Host and platform coverage.** The fork tested [Live](https://github.com/Majkey25/tone3000-plugin/actions/runs/49673974251/job/153005306366) and the [Recorder, Scenes and combined sources](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802) separately. The other PRs have separate links in their test plans. Check individual steps because a workflow conclusion also includes metadata validation. Linux DAW tests use Ardour 9 at 48 kHz, with VST3 and LV2 audio and a VST3 project reload. They do not exercise a physical pedal or every editor interaction.
* **Apple.** At `7542baa` the [macOS 26 arm64 job](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856044) passed all 485 GoogleTests, native UI tests, auval and strictness 10 validation for AU and VST3. CLAP recorded 34 passes, 9 skips and one timing warning. Processing subnormal input took 2.22× as long in that run. The [previous run with the same DSP](https://github.com/Majkey25/tone3000-plugin/actions/runs/49673974251/job/153005306943) had 35 passes and no warning. The [iOS simulator](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856147) compiled the app and embedded AUv3. This was compile coverage only.
* **Intel Mac.** The [Intel run](https://github.com/Majkey25/tone3000-plugin/actions/runs/49677545802/job/153017856126) passed 485 GoogleTests, native UI tests, VST3 and AU pluginval at strictness 10, and Apple auval. The [previous run](https://github.com/Majkey25/tone3000-plugin/actions/runs/49673974251/job/153005306728) could not discover the Audio Unit. The new workflow checks registration and refreshes the user registrar only on the disposable Intel runner when needed. CLAP recorded 34 passes, 9 skips and one timing warning on subnormal input (2.33×). The previous Intel run had no CLAP warning.
* **LV2.** Stock lv2lint [timed out on the official release](https://github.com/Majkey25/tone3000-plugin/actions/runs/49658641024). The [separate release diagnostic](https://github.com/Majkey25/tone3000-plugin/actions/runs/49661046042) reported 299 RDF validation errors. The same check reported [300 with Split](https://github.com/Majkey25/tone3000-plugin/actions/runs/49666441436/job/152978662980) and [302 on the combined build](https://github.com/Majkey25/tone3000-plugin/actions/runs/49666888373/job/152980238335). JUCE emits port properties on discrete parameters. The new slope adds an enumeration and Match power adds enumeration and toggle properties. The release already has this pattern. The extra diagnostics remain open. No metadata was stripped to make the checks pass.
* **CLAP.** Feature branches retain the main build's warning on invalid state. The independent [host repair](host.md) returned false for all eight invalid inputs and passed 35 validator cases with nine skipped on Linux.
* **Still manual.** Physical instruments, a Focusrite input, a footswitch, commercial DAWs, AAX hosting, interruption by an iPad call and the iOS share sheet were not exercised. Use a test session at a safe monitor level before taking a rig on stage.

## Independent review

The player workflows were proposed by the contributor and developed with AI assistance from Codex (Astra), Claude Opus and Claude Fable. Reviews led to fixes for stale cues, old cabinet reflections, retained reverb tails, keyboard focus, premature take deletion and host-specific program routing. The [merge guide](../INTEGRATION.md) records where the independent changes meet.
