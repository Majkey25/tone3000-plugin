# Flanger and digital delay

These effects work in the standalone app and the plugin. They run on the sound of the finished rig. The repeats include the cabinet and the flanger. Playing through the amp harder affects the original notes, without driving each repeat through the amp again.

## Try it

1. In **Plugin Settings**, turn on **Show time effects**. This only reveals **FX** next to Output.
2. Open **FX**, switch on **Delay** and play two short notes. At the defaults, listen for a first repeat 375 ms later. **Mix** sets how much you hear. **Feedback** sets how many echoes follow.
3. Switch Delay off and turn on **Flanger**. Hold a chord. Increase **Depth** for a wider sweep. Turn **Feedback** through zero to hear the opposite comb pattern.
4. Turn both on to hear the moving sound repeat. Save a preset to recall both sections together.

Both sections start off. A yellow **FX** means one or both are on. Even with the shortcut hidden in settings, a preset, MIDI assignment or host automation can switch an effect on. The button then reappears so you can switch it off.

| Sound | Delay time | Feedback | Mix |
| --- | ---: | ---: | ---: |
| One short slap behind a bass note | 95 ms | 0% | 15% |
| Dotted eighths at 120 BPM | 375 ms | 35% | 25% |
| Slow repeats behind a lead | 600 ms | 45% | 30% |

Time is in milliseconds. Use `60000 / BPM` for quarter notes or `45000 / BPM` for dotted eighths. The delay does not follow tempo changes. Leave headroom for overlapping notes, especially with high feedback. At 100% Mix you hear only the affected signal.

## Controls

| Section | Control | Range | Default |
| --- | --- | --- | --- |
| Flanger | Rate | 0.05 to 5 Hz | 0.25 Hz |
| | Depth | 0 to 100% | 50% |
| | Feedback | −90 to +90% | +25% |
| | Mix | 0 to 100% | 35% |
| Delay | Time | 10 to 2,000 ms | 375 ms |
| | Feedback | 0 to 90% | 35% |
| | Mix | 0 to 100% | 25% |

Use **MIDI Learn** to assign either power switch to a pedal or a knob to a continuous controller. With a keyboard, focus **FX**, press Enter, then switch on the section you want to edit. Delete resets a focused knob. Escape returns to **FX**.

## Signal path

```mermaid
flowchart LR
    Rig["Rig and stereo image"] --> DC["DC blocker"]
    DC --> F["Flanger"]
    F --> D["Digital delay"]
    D --> Fade["Chain edit fade"]
    Fade --> EQ["Tone stack"]
    EQ --> Level["Output level"]
```

- Both effects run at the host sample rate. Channels have independent audio histories and a common modulation phase. The flanger moves around 3 ms, sweeping up to 2.5 ms each way with four-point interpolation.
- Delay time changes crossfade between two fixed taps over 25 ms. A change during a fade waits for it to finish. The next fade goes to the most recent target. Turning off an effect retires its history when the 25 ms fade finishes. Turning it back on during that fade keeps the current history. Set its Mix to zero instead if you want to keep feeding it.
- Histories are allocated during audio preparation, about 752 KiB per instance at 48 kHz. Dry latency is unchanged. The reported tail includes the first repeat and a decay allowance to −80 dB. At 2,000 ms and 90% feedback, the delay alone adds 178 seconds. A host that uses this allowance can export a long tail.
- Presets and host state store the nine parameters. They do not store audio in the lines. Rig replacement, transport reset, a bypass callback, muted tuning and probe capture discard history. A host that simply stops sending callbacks without notifying the plugin can resume with the earlier history intact.
- Tests live in [the DSP suite](../../test/src/time_effects_tests.cpp), [the processor suite](../../test/src/time_effects_processor_tests.cpp) and the **Time effects** editor self-tests. The **chrome-time-effects** scenario shows the controls in context.
