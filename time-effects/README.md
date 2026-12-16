# Flanger and digital delay

[Watch with sound](compare.mp4) · [Control ranges and signal path](https://github.com/Majkey25/tone3000-plugin/blob/d23c08a0b8e5216adacf93b545a114d4c387aec2/plugin/docs/time-effects.md) · [Fork checks](https://github.com/Majkey25/tone3000-plugin/actions/runs/49807120625)

Turn on **Show time effects** in Plugin Settings to reveal **FX** next to Output. Open the panel and power on just the sound you need. Both effects start off. Loading a preset that uses them brings the button back even when the preference is off.

[![Four states of the time effects panel](compare.gif)](compare.mp4)

## Listen for the difference

The same phrase plays four times without level normalisation. Listen to the chord at 2.12 seconds and the quiet space after the last note. In the last pass the delay repeats the sweep you already heard.

| Start | Panel | WAV | What to listen for |
| --- | --- | --- | --- |
| 0 s | [Both off](dry.png) | [Dry](dry.wav) | Single attacks, then silence |
| 6 s | [Flanger](flanger.png) | [Sweep](flanger.wav) | A change of colour as the chord rings |
| 12 s | [Delay](delay.png) | [Repeats](delay.wav) | A distinct first echo 375 ms after the note |
| 18 s | [Both on](both.png) | [Combined](both.wav) | The same moving timbre in successive repeats |

![RMS level over six seconds, with a shaded interval after the last note](levels.svg)

[Download the 50 ms RMS readings](levels.csv). The shaded area starts when the synthetic instrument stops. The graph uses the same vertical scale for all four passes. Its display floor is −80 dBFS.

## Recreate the sound

| Section | Settings |
| --- | --- |
| Flanger | Rate 0.25 Hz, Depth 50%, Feedback +25%, Mix 35% |
| Delay | Time 375 ms, Feedback 35%, Mix 25% |

The delay time is in milliseconds. At 120 BPM the default matches a dotted eighth note. For other tempos divide 45,000 by BPM. For a short slap, set Time to 95 ms, Feedback to 0% and Mix to 15%.

```mermaid
flowchart LR
    Rig["Rig output"] --> F["Flanger"]
    F --> D["Digital delay"]
    D --> EQ["Tone controls"]
    EQ --> Level["Output"]
```

[Default editor](plain.png) · [Both effects with Gate and Pitch visible](full.png) · [Plugin Settings](settings.png)

## How the demo was made

Windows Release at [`d23c08a`](https://github.com/Majkey25/tone3000-plugin/commit/d23c08a0b8e5216adacf93b545a114d4c387aec2). The native UiTestbed drove the power switches by keyboard. The video pairs its panel captures with separate processor renders. The on-screen meters belong to the fixture and do not measure the WAV files.

A six-second synthetic plucked-string phrase with decaying harmonics went into both channels of a fresh processor for each pass. The rack was empty, the gate was off and the effects used the settings above. Each WAV contains one channel of the result, 288,000 samples at 48 kHz, exported as 24-bit PCM. The MP4 uses AAC. No microphone, external effects or recorded performance were used.

The default delay's first repeat starts 18,000 samples after its source. Before WAV encoding, the first two 375 ms windows matched the expected dry and first-repeat gains within 0.00001 in linear sample value.

## Render the four WAVs

The [optional listening test](render.cpp) makes the input from eight plucked notes. It drives the normal processor callback and writes four six-second, little-endian float files. It does not use a sound card. The test only runs when selected explicitly.

1. In a disposable checkout of [the effects branch at 95b6deb](https://github.com/Majkey25/tone3000-plugin/tree/95b6debb547f7622b443b3c2c8bcf77a7c804cd9), configure a Release build as described in the project README.
2. Download [render.cpp](render.cpp) and append its contents to the end of `test/src/time_effects_processor_tests.cpp`, after the closing namespace. Rebuild the `DspTests` target. This changes only the test translation unit in your checkout.
3. From an empty directory, run the following commands with the built test executable and FFmpeg on your path. The test refuses to overwrite an existing `time-effects-demo` directory. The loop uses a POSIX shell.

```sh
DspTests --gtest_also_run_disabled_tests --gtest_filter=TimeEffectsDemo.DISABLED_Render
cd time-effects-demo
for pass in dry flanger delay both
do
  ffmpeg -n -f f32le -ar 48000 -ac 1 -i "$pass.f32" -c:a pcm_s24le "$pass.wav"
done
```

I repeated the render on Windows at `95b6deb` after adding the tuner and alignment fixes. All four raw float files and all four WAVs were byte-identical to the original run on the same machine. On other builds, compare sample counts and timing first. Floating-point rounding and WAV metadata can vary.

## Reproduce the checks

- Run `DspTests --gtest_filter=TimeEffects*`. This covers bypass, interpolation, stereo isolation, timing, rapid changes, old sessions, MIDI, the tuner and the alignment probe. The processor comparison checks the full wet waveform against a delayed dry reference at 44.1, 48 and 96 kHz in mono and stereo. A single-sample stimulus can fall between decimation phases at 96 kHz. The final regression uses a raised cosine.
- Run `UiTestbed --selftest` and `UiTestbed --capture shots chrome-time-effects`. With **Show time effects** off, turn on Delay from the host. **FX** must appear. Open it, turn Delay off and press Escape. The button stays while focused and disappears after focus moves.
- Try **MIDI Learn** on Delay Power and Feedback. Bypass the host, then resume processing. A bypass callback or a transport reset clears the old echoes. A host that sends neither signal can pause and later resume the delay history.

These are post-rig effects with a fixed order. Time is set manually. A physical pedal, a real instrument and dynamic tempo changes are outside the recorded demo.
