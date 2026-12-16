# Frequency Split

Fuzz can bury the bottom of a bass line. Keep the low notes clean and send the attack to a driven amp. Frequency Split uses the two chains you already have in Branch & Merge.

![The native editor shows LO and HI at the fork, with the crossover set to 240 Hz and 24 dB/oct](split.png)

Combined editor · [Video](split.mp4) · [GIF](split.gif) · [Independent change #393](https://github.com/tone-3000/tone3000-plugin/pull/393)

## Dial in a bass sound

1. Switch to stereo mode. Click the connector dot after your last shared block and choose **Branch here**. Both chains start full range.
2. Open the crossover button at the fork and switch on power. Start at the default **250 Hz** and **24 dB/oct**. Put the clean amp on **LO** (Left) and fuzz on **HI** (Right).
3. Solo each band with its **S** button. Raise **Frequency** to keep more of the sound clean. Try 12 dB/oct for a broader overlap or 48 for tighter separation. The graph previews the filters before the amps.
4. Release solo and adjust **Bal**. The bands sum on both channels, so the pans are inactive. If the combined sound thins out, check timing with **Align** and polarity with **Ø**. Auto-align sends the same full-range probe to both chains.

Compare the [independent build’s synthetic audio](../split/) at one playback level. Listen to [full range](../split/full.wav), [lows](../split/low.wav), [highs](../split/high.wav) and the [sum](../split/joined.wav).

## Control and recall

**Tab** moves through power, frequency and slopes. Use arrow keys on Frequency, **Enter** to type a value and **Escape** to close the panel. In **Plugin Settings → MIDI Mapping**, assign **Split Frequency** (40 Hz to 8 kHz) and **Split Slope**. Both support host automation. Power changes routing in one undo step.

Presets and projects keep the routing and both values. Removing the branch clears the split. Mono mode sends the full signal through Left.

## How the bands rejoin

```mermaid
flowchart LR
    H[Shared head] --> X[Linkwitz-Riley crossover]
    X -->|LO| L[Left chain]
    X -->|HI| R[Right chain]
    L --> S[Band sum]
    R --> S
    S -->|Merged| T[Shared tail]
    T --> O[Output]
    S -->|No merge| O
```

With empty chains and a fixed cutoff, the sum is flat in magnitude but rotates phase. Check for cancellation when mixing with an external dry track. The [crossover](https://github.com/Majkey25/tone3000-plugin/blob/7f7353bb1321aa3785f26f7e292faf8df033b198/plugin/include/SplitCrossover.h) smooths frequency changes over 50 ms and crossfades slopes over 30 ms. Enabling the split briefly fades the signal and clears parallel IR histories to prevent doubled reflections. Put reverb after the merge to keep its tail through the switch.

The combined DSP run passed `SplitCrossoverTest.BandsSumFlatAtEverySlopeAndRate` (0.01 dB tolerance at the sampled frequencies) and `ChainSplitTest.BandSumNeverDoublesAFullRangeReflection`.

[All features](README.md) · [Integration guide](../INTEGRATION.md)
