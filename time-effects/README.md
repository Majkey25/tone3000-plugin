# T3K FX

[Player guide and control ranges](https://github.com/Majkey25/tone3000-plugin/blob/90145d581af415cd5cfe0ec6846b36b52f7db3f4/plugin/docs/chain-effects.md) · [CPU and memory](#oversampling-cost) · [Watch the 30-second placement test](compare.mp4) · [Hear all twelve effects](library.mp4)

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

1. Enable [**Show T3K FX**](settings.png) under **Plugin Settings → Display**. It starts off. [The default editor](plain.png) keeps its original controls.
2. Select an empty **+** and open [**T3K FX** on Select tone](browser.png). These effects are built in. [The picker works offline](offline.png).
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

The Windows Release screenshots, videos, [first timing run](callback.csv) and listening clips come from [5060a99](https://github.com/Majkey25/tone3000-plugin/commit/5060a99b3914caf68f20ff610e3797cb3fd10862). The JUCE testbed rendered the screenshots with repeatable fixture data. The videos pair those stills with separate audio renders through the actual processor and the bundled test amp. Screen meters are illustrative. At [dd35a47](https://github.com/Majkey25/tone3000-plugin/commit/dd35a47eca515bea540018a725b665ac66345e6e) I re-rendered 45 gallery captures and 16 editor scenarios. The images matched the earlier files byte for byte. Both repeat renders of all 15 audio passes matched the original floating-point output exactly. No physical instrument, audio interface or commercial DAW was used.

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

**How to read memory.** The three byte counts are Windows private committed memory for the whole test process. I sampled it with the empty rig warmed up, after adding the effect and warming up again, and after the phrase. The last two readings matched in every process. Sampling these points cannot catch short-lived allocations. Adding one Delay changed private commit by about 0.83 MiB with oversampling off and 5.97 MiB at 8×. The [player guide](https://github.com/Majkey25/tone3000-plugin/blob/90145d581af415cd5cfe0ec6846b36b52f7db3f4/plugin/docs/chain-effects.md#cpu-and-memory) lists the buffer size alone.

**Repeat on Windows.** In the disposable checkout used above, append [profile.cpp](profile.cpp) below [render.cpp](render.cpp) and rebuild the Release tests. From this demo directory, run the [driver](profile_fx.py) with Python 3.9 or later and a fresh CSV filename. It starts a new process for each configuration.

```bat
python profile_fx.py "C:\work\tone3000-plugin\build\test\DspTests_artefacts\Release\DspTests.exe" results.csv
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
