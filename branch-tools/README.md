# Keep the low end clean

[Watch the 20-second demo and see the screenshots in PR #393](https://github.com/tone-3000/tone3000-plugin/pull/393#issue-7035000969) · [All contributions](../README.md)

A clean low end can give a bass its weight while fuzz brings out the attack. Feed the same bass into two paths. Send lows through a clean amp on the upper path and highs through fuzz on the lower path. Both paths can share a cabinet.

## Set up the two paths

1. Enable **Advanced Routing** in **Plugin Settings → Display**. This option starts off. On an ordinary full-range branch with the option off, clicking the fork dot removes the branch.
2. Select **Stereo** in the header. Click the white dot between two blocks and choose **Branch here**. If the rig already has a fork, go straight to its white dot.
3. Click the white dot where the paths divide. Choose **Frequency split**. Both paths still receive the full signal while you preview the curve.
4. Switch on power in the panel. **LO** appears above the upper rail and **HI** below the lower rail. Start at **250 Hz** and **24 dB/oct**. Solo each path and listen for the attack. Try **48 dB/oct** for less overlap. The curve shows the signal before the effects.
5. Close the panel with **Escape** or the dot. Open the dot again and choose **Add to high band** to put fuzz in the lower path. Use **Add to low band** for a clean amp. Each choice uses the first empty slot on that side. The large plus in a tile still adds a tone to that specific slot.
6. Save the preset. The menu stays available on a recalled split even if you hide Advanced Routing.

## Change the routing without losing the sound

| What you want | What to do |
| --- | --- |
| Hear the upper chain across the whole frequency range | Choose **Use one chain**. Mono plays the shared input, upper path and shared output. The lower path stays in the rig. |
| Bring back the lower path and crossover | Select **Stereo** in the header. |
| Trade the sounds between bands | Choose **Swap chains**. The upper path still gets the lows. |
| Send the full signal through both paths | Turn off power in **Frequency split**. |
| Return the shared input blocks to their original chain | Choose **Remove branch**. The rig stays in Stereo and the crossover switches off. |

Tab to the dot and press **Enter** to open its menu. Use the arrow keys to select an action and **Enter** to run it. **Escape** returns focus to the dot.

## Listen to the bands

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

These earlier processor renders isolate the bands. With neutral paths the recombined signal has flat magnitude and all-pass phase. Different amps, cabinet delays or a polarity flip can change the sum. Listen to both paths together after adding blocks.

## What was tested

The [before and after comparison, video, GIF and full-size screenshots](https://github.com/tone-3000/tone3000-plugin/pull/393#issue-7035000969) appear directly in the pull request. The comparison uses the same rig and scale on [5b5aac0](https://github.com/Majkey25/tone3000-plugin/commit/5b5aac0d357320c5cbba013016735122a624ae14) and [12e5e53](https://github.com/Majkey25/tone3000-plugin/commit/12e5e5323608c54ac4d1e574d37393374a7dc2c2). The silent video and GIF show ten native JUCE snapshots from the latter Windows Release build. The driver operated the controls with a fixture rig and checked power, slope and the return from Mono. The testbed uses a mock backend.

The final run passed 2,812 UI assertions in 306 groups, including 228 split checks. A regression test reproduced a held press removing a branch after the dot changed roles. The fixed build cancelled the press. The tests also cover queued keyboard activation, MIDI tuner dismissal and the original branch and merge dots. An earlier run failed two pointer assertions in Toggle clicks. All 25 assertions in that group passed in the full final run.

The [separate processor and host results](https://github.com/tone-3000/tone3000-plugin/pull/393) apply to the earlier revision. This UI pass did not exercise a physical pedal, a DAW or iPad hardware. The [merge checks](../ROUTING-AND-UPDATES.md) list conflicts with other contributions.
