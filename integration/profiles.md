# Input profiles

[All features](README.md) · [Integration guide](../INTEGRATION.md) · [PR #389](https://github.com/tone-3000/tone3000-plugin/pull/389)

Switching from a passive guitar to an active bass can change how hard you drive an amp. Save a setup for each instrument and jack. Use a playing estimate for headroom or an electrical reference to match a NAM capture's input level.

## Set up the bass

Open **Plugin Settings → Input profiles** and check the displayed source. In a DAW, send the unprocessed input at unity gain. The plugin sees only the host signal. Check the interface's clip light too, since analog overload can occur below digital full scale.

1. Select **Estimate from playing**. Press **Measure for 3 seconds** and play your loudest passage.
2. In the example, the peak reaches −16.8 dBFS. Adding **4.8 dB** brings it to −12 dBFS before the gate. Only **Input** changes. Any existing NAM calibration still applies downstream.
3. Turn monitoring down. Enter `Jazz Bass / DI 1 / gain minimum` and choose **Save and apply**, or leave the name blank and choose **Apply**.

![Native editor showing the left input, a −16.8 dBFS peak and a suggested +4.8 dB trim](profiles.png)

[Combined editor video](profiles.mp4) · [Measurement GIF](profiles.gif)

For peaks below −36 dBFS, check the cable and channel before raising gain. Above −3 dBFS, reduce physical gain and repeat. **Cancel measurement** abandons the reading.

## Calibrate from a reference

* **Known interface level** takes the maximum input at 0 dBFS for your actual gain, pad and impedance. Enter the rating in dBu and press **Preview calibration** or Enter.
* **Measure a 1 kHz tone** requires mono, Left or Right. Turn speakers and headphones down. Leave **Hear Yourself** on in Standalone. Feed a steady sine, enter its known RMS level at the jack and measure for three seconds. A −6 dBu tone reading −18 dBFS peak implies +12 dBu at full scale. Stop the tone before applying.

```mermaid
flowchart TD
    M{Method} -->|Playing| P{Usable peak?}
    M -->|Single input tone| T{Stable and unclipped?}
    M -->|Interface rating| F[Preview full scale in dBu]
    P -->|Yes| E[Preview Input trim]
    T -->|Yes| F
    P -->|No| R[Check source and repeat]
    T -->|No| R
    E -->|Apply| I[Set Input only]
    F -->|Apply| C[Set Input to 0 dB and enable Calibration]
```

Applying either reference sets **Input** to 0 dB and enables **Calibration**. New instances inherit the calibration setting and reference even with a blank name. Each NAM's gain correction in dB equals the interface reference minus its `input_level_dbu`. Models missing that field skip this correction.

Recall requires matching routing. Restore the physical gain yourself. Up to 32 named profiles live in local UI preferences. **Delete profile → Confirm deletion** leaves the sound unchanged. Profile selection has no dedicated MIDI command or global shortcut.

## Maintainer checks

`InputProbe` checks both selected channels before summing, so opposite peaks cannot hide clipping. It tests tone stability in 50 ms windows and tags requests to reject cancelled results. In `processor_tests.cpp`, inspect `InputProbeChecksSelectedChannelsBeforeFoldAndDiscardsOldTakes` and `InputProfilesApplyCalibrationOnlyWhenInputMetadataIsPresent`.
