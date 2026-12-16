# Recorder

[All features](README.md) · [Integration guide](../INTEGRATION.md) · [PR #390](https://github.com/tone-3000/tone3000-plugin/pull/390)

Use **History** to rescue a riff or **Bars** to record a phrase hands-free. Enable **Plugin Settings → Show Recorder** and open the waveform beside the tuner. Recording starts only when armed. Keep the editor open through saving.

## Catch a riff

Choose **History** and select 15, 30, 60, 120 or 180 seconds. Press **Start recording** before you play. With 60 selected, **Save take** becomes **Save last 60 seconds** once the buffer fills. Saving stops capture. Start again for the next riff.

[History video](record.mp4) · [History GIF](record.gif)

## Record four bars after four clicks

![Native Recorder showing four bars at 120 BPM in 4/4 with a one-bar count-in, before enabling click and auto-save](bars.png)

1. Select **Bars**. Set **4** bars, **120** BPM, **4/4** and **Count-in → 1 bar**.
2. Enable **Click while playing**, then **Choose folder** for automatic saving this session. In the iPad app, use **Save to Files**. AUv3 requires manual export.
3. Press **Start recording**. Four yellow countdown beats give you two seconds to pick up the instrument. Play for eight seconds as the red bar number advances. Leave room for effect tails before the last boundary.

[Bars video](bars.mp4) · [Count-in GIF](bars.gif) · [Monitor with click](monitor.wav) · [DI](DI.wav) · [Processed](Processed.wav)

The combined editor demo starts via MIDI CC79. The driver supplies the chosen folder without opening the native picker. At 48 kHz the monitor spans ten seconds. Each exported WAV contains 384,000 frames. **The click reaches the PA** through the plugin output. Both exports exclude it.

A second run used the actual Windows folder picker. It checked the returned path before sending MIDI, then verified the first recorded sample, every DI frame and all 16 click windows against the processed track. The click test subtracts the exported track from the monitor after the count-in.

An [out-of-range tempo](invalid-tempo.png) keeps capture stopped and shows the valid range in the open panel. Correct it before pressing Start again. Check the [saved take confirmation](auto-saved.png) before leaving the editor.

## Hands-free controls

With the main chain focused and panels closed, **Ctrl+Shift+R** starts and **Ctrl+Shift+S** saves. Substitute **Command** on Apple keyboards. Hosts may reserve these keys.

Under **Plugin Settings → MIDI Mapping → Recorder**, assign separate notes or momentary CCs to **Start Recording** and **Keep Take**. Keep the editor open with Recorder enabled. The panel can stay closed. Send 127 on press and 0 on release. Keeping a partial take freezes it in memory without a dialog.

Pressing Keep Take during the count-in leaves the countdown running. Once audio arrives, Keep Take stops recording and holds it in memory. Open the yellow Save icon and save before closing the editor. You cannot start the next take until you save or discard the held one. For repeated takes without using your hands, choose a folder and let Bars finish each pass.

| Keep during count-in | Keep after a host interruption |
| --- | --- |
| ![No audio yet, the countdown continues](early-keep.png) | ![Check timing before saving the held take](kept.png) |

In the combined build, MIDI Start and Keep Take also work with the Live tuner open. **Tuner mute silences the count-in and the processed signal.** DI continues to record. Close the tuner before starting if you want to hear the click and capture the full rig.

![Starting a timed take with the Live tuner muted](tuner-count-in.png)

The [combined Windows editor at 9e0073d](https://github.com/Majkey25/tone3000-plugin/tree/9e0073dfd38fee116288f2038f4327453a55fd09) shows the start and mute status below the tuning arrow. Here it detected a synthetic A at 110 Hz. The separate Recorder PR has no Live screen.

The [test sequence](pedals.txt) sent CC79 and CC78, including a press and a release for each. The editor driver called `releaseResources()` and `prepareToPlay()` at the same sample rate. The held take retained its timing warning and a second Start left the take untouched. These CC numbers are examples you can change in MIDI Mapping.

```mermaid
flowchart TD
    A{Recording} -->|Keep Take after audio arrives| K[Held in memory]
    A -->|Last bar| D{Auto-save enabled?}
    D -->|No| K
    D -->|Yes| W[Write new take]
    A -->|Save take| P[Choose destination]
    K -->|Save or retry| P
    P -->|Cancel| K
    P -->|Confirm| W
    W -->|Failure| K
    W -->|Success| S[Ready to arm again]
```

If a write fails, check free space and choose **Retry save**. Closing loses unsaved audio and the destination. Discard requires confirmation.

## Timing and recovery

Choose 1–64 bars, 20–300 quarter-note BPM, 1–12 beats over 4 or 8, and zero to two count-in bars. Tempo stays independent of the DAW. Channel-count changes restart timed capture. Sample-rate changes discard unfinished audio. Same-rate restarts can splice audio. For Bars, check `interrupted` in `Take.json` even when `complete` is true. History can span the same restart without a flag. Pauses without host deactivation can go undetected.

## Maintainer checks

`RetrospectiveRecorder` rounds absolute beat boundaries to avoid cumulative drift. A worker exports 32-bit float DI before gain and gate, processed audio retaining rig latency, timing metadata and `At save.t3kpreset` with the frozen tone. See `FractionalTempoKeepsBothTracksOnTheDownbeatAndClickOutOfTheFiles` and `RecorderCcRequiresAFreshPressAfterLearnAndTracksChannelsSeparately`.
