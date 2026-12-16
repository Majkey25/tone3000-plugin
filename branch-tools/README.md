# Keep the low end clean

[Watch the 16-second walkthrough](workflow.mp4) · [See the controls at full size](06-slope.png) · [PR #393](https://github.com/tone-3000/tone3000-plugin/pull/393) · [All contributions](../README.md)

A bass can keep its weight while a fuzz pedal shapes the attack. Use the same input for both. The upper chain carries lows and the lower chain carries highs. Both meet before the shared cabinet.

[![Start in Settings, open the branch plus, switch the crossover on and change its slope](workflow.gif)](workflow.mp4)

## Try it

1. Turn on [Advanced Routing](01-setting.png) in Plugin Settings. Switch to Stereo and use the existing routing menu to create a branch. [The small +](02-fork.png) sits between the two rails at the fork. The large + inside a tile still adds a tone there.
2. Choose **Frequency split** from [the branch menu](03-menu.png). Opening the [preview](04-preview.png) leaves both chains full range. Switch on [Split power](05-enabled.png) to send lows up and highs down.
3. Start at **250 Hz** and **24 dB/oct**. Solo each chain to hear where your attack sits. [Try 48 dB/oct](06-slope.png) for less overlap. The curve shows the crossover before processing.
4. Close the panel with the + or Escape. [LO sits above the top rail and HI below the bottom rail](07-bands.png). Reopen the + to [add a tone to either band](08-add.png), swap chains or remove the branch. Adding uses the first empty slot or appends before the merge.
5. Turn off Split power for full-range parallel paths. Turning off Advanced Routing hides the extra controls for ordinary branches. A saved split keeps its + so you can always turn it off.

```mermaid
flowchart LR
  A[Input] --> B[Branch crossover]
  B -->|LO| C[Clean amp]
  B -->|HI| D[Fuzz] --> E[High-gain amp]
  C --> F[Merge]
  E --> F
  F --> G[Shared cabinet]
```

[Full range](../split/full.wav) · [Low solo](../split/low.wav) · [High solo](../split/high.wav) · [Recombined](../split/joined.wav)

These earlier processor renders isolate the bands. The walkthrough is silent and uses a separate example rig. Neutral bands sum flat in magnitude with all-pass phase. Different amps, cabinet delays or a polarity flip can change the sum. Check the mix in mono after adding blocks.

## Evidence

Eight native JUCE testbed snapshots from the Windows Release build at [5b5aac0](https://github.com/Majkey25/tone3000-plugin/tree/5b5aac0d357320c5cbba013016735122a624ae14) form the GIF and video. The driver clicked real controls with the testbed's fixture data and checked the split state and final slope. The last source change moved a test start ahead of its assertions. It did not change the editor. The captures do not demonstrate a hardware pedal or a DAW session.

The separate processor run passed 402 tests in 52 suites. The editor passed 2,752 assertions in 303 groups, including the MIDI tuner dismissal and the handoff back to the branch dot. Earlier desktop runs had intermittent pointer failures in Toggle clicks and Knob readout. Both also passed alone. VST3 passed pluginval at strictness 10. CLAP recorded 33 passes, 10 skips and one invalid-state warning. The [pair checks](../ROUTING-AND-UPDATES.md) explain what can be combined automatically.
