# Loudness Match

A louder cabinet can sound better on the first pass. Compare the same riff at a similar listening level so you can judge pick attack, distortion and sustain. Match changes a fixed output trim after the amp and cabinet, preserving the drive into the model.

![The native editor shows a reference of −27.8 LUFS, Set REF and the A and B comparison slots above Match](match.png)

Combined editor · [Video](match.mp4) · [GIF](match.gif) · [Independent change #394](https://github.com/tone-3000/tone3000-plugin/pull/394)

## Compare two cabinets

1. Turn monitoring down. Enable **Plugin Settings → Show Loudness Match**. Match starts hidden and off at 0 dB. An active trim always brings the controls into view.
2. Choose your first cabinet. Right-click Match, hold the knob on a touchscreen or press **Shift+F10** with a Match control focused. **Tab** visits **Set REF**, **A** and **B**.
3. Press **Set REF** and play for about 3.3 seconds, including your strongest attacks. With no reference yet, **Auto Match** (=) also sets one. Wait for the reading, then select **B**. The first switch copies A. Press **Escape** to close the panel.
4. Change only the cabinet in B. Press **Auto Match** and repeat the phrase at the same intensity. Wait for the result, then switch between A and B. Fine-tune the knob by ear or bypass the trim with power.

Hear the [independent build’s synthetic example](../match/) in order. Keep your volume fixed for the [reference](../match/reference.wav), [before](../match/before.wav) and [after](../match/after.wav) clips.

## What the meter decides

```mermaid
flowchart TD
    P[Play through the rig] --> M[Measure output loudness and peaks]
    M -->|Set REF or first reference| R[Store the heard level]
    M -->|Next phrase| D[Subtract untrimmed loudness from reference]
    R -->|Stored target| D
    D --> C[Check sample headroom and trim range]
    C --> G[Apply one fixed output trim]
```

The [meter](https://github.com/Majkey25/tone3000-plugin/blob/828cffd579446b7d46d09de662cc080c5ed6fc61/plugin/docs/loudness-match.md) counts 30 overlapping, K-weighted windows of playing. Silence times out after 20 seconds of audio. **Limited** means the target was out of reach. Match reserves 1 dB above the highest measured sample where the ±24 dB trim allows it. Later attacks and inter-sample peaks can still clip. Lower **Output** and measure again.

## Control and recall

Map **Match Power** and **Match Trim** in **Plugin Settings → MIDI Mapping** or use host automation. Presets save both. Projects also store the reference. Measuring a reference sets the default for new instances. Save both rigs before reloading a project, which clears the temporary A/B slots.

The combined DSP run passed `LoudnessMatchTest.PeaksCountEvenWhileTheInstrumentRests` and `LoudnessMatchProcessorTest.AMatchStopsWhereTheOutputWouldClip`.

[All features](README.md) · [Integration guide](../INTEGRATION.md)
