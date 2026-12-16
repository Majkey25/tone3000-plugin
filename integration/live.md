# Live mode

[All features](README.md) | [Integration guide](../INTEGRATION.md) | [PR #392](https://github.com/tone-3000/tone3000-plugin/pull/392)

Put songs in show order without rearranging your library. **Twin cab** is playing and **Low end** is ready. The scene buttons require the combined build with [Scenes](scenes.md).

![Live performance view with the current sound, next cue, meters and three large controls](live.png)

[Video](live.mp4) | [GIF](live.gif) | [Setlist editor](setlists.png) | [Minimum height](live-minimum.png) | [Preset switches](../live/switches.wav)

## Rehearse the set

1. Open **Account → Live mode → Edit setlists**. If hidden, enable **Show Live Mode** in Plugin Settings. Live fills the desktop app’s screen or your DAW’s plugin editor.
2. Create a list, select a saved preset and choose **Add preset**. Reuse presets as needed. Selecting a list keeps the current rig playing.
3. Set up pedal routing before **Check offline**. The check builds each rig from its preset and embedded models. Restore missing files or reload missing models and save again. Recheck after changing the list, pedal routing, files or devices.
4. Choose **Done** to hide editing controls. **Clear clips** resets the input and output clip indicators. CPU shows processing time as a share of the audio buffer period.

## Pedals and keys

Keep Live open. In **Settings → MIDI Mapping**, check the receive channel. For stepping and tuning, learn a Note On or momentary CC (127 on press, 0 on release). Disable repeat. Two high CCs count as two presses.

| Action | Key or control | MIDI |
| --- | --- | --- |
| Previous | Left or Page Up | Previous Preset |
| Next | Right or Page Down | Next Preset |
| Tune | T with a Live control focused, Escape to return | Tuner |
| Jump to a song | **Edit setlists** → position → **Play** | Raw Program Change (PC) in setlist mode |
| Exit Live | Escape from the performance screen | No mapping |

Navigation wraps. Holding a key moves once. Press Tab before T after opening Live by mouse. Performance shortcuts pause during editing and require host key forwarding.

**VST3 uses library programs.** When the DAW maps a Program Change to the VST3 program parameter, JUCE selects a library preset. The Program Change selector stays disabled. You can still pick a position manually or learn Next and Previous on notes or CCs. The saved position preference is preserved when you return to standalone.

![The minimum-size VST3 editor with library routing locked](vst3-setlists.png)

The Windows harness opened the production editor with JUCE's VST3 wrapper type and a named setlist. It verified that the selector shows library routing, cannot open and stays out of the tab order. This exercises the editor's format check. The separate [editor regression test](https://github.com/Majkey25/tone3000-plugin/blob/932e300c6eaad32f684f92034e7e2847b595cfb9/plugin/ui/testbed/SelfTests.cpp#L3616) verifies that reopening a list in VST3 preserves its saved position mapping.

A separate [Windows VST3 test](programs.txt) loaded the combined plugin at `7542baa`, connected the controller to the audio component and attached its editor to a native window. It selected programs 1, 0, 1 and 0 through the host program parameter. Each time, the preset name in the processor state matched the library label. Selecting empty programs 2 and 127 kept the active preset name. The small SDK host used a two-preset library. It did not activate audio processing, open Live or send a simultaneous scene CC. DAWs may order those events differently.

<details>
<summary>Reproduce the two program tests</summary>

1. In a disposable profile, save a named list with **PC uses setlist** in standalone. Open that list in the VST3 build. Check the locked selector and verify that Tab skips it. Reopen in standalone and check that the original routing returns.
2. In an isolated two-preset library, load the VST3 component and edit controller, connect their `IConnectionPoint` interfaces both ways and attach `ViewType::kEditor` to an HWND. Locate the controller parameter with `kIsProgramChange`.
3. For each of 1, 0, 1, 0, divide the index by `stepCount`. Read the label with `getParamStringByValue` and call `setParamNormalized`. Pump messages and compare `activePresetName` from `IComponent::getState` with the label within ten seconds. Confirm entries 2 and 127 are labelled `(empty)` and that neither changes the saved name. Remove the editor and disconnect and terminate both objects.

</details>

In standalone and hosts that deliver raw MIDI Program Change, **PC uses library** is the default. Under **Edit setlists**, choose **PC uses setlist** on a named list to map programs 0–127 to positions 1–128. Reordering changes these assignments. In this mode the last program overrides simultaneous steps. Unused numbers leave the rig alone. Opposite step presses in one MIDI dispatch cancel. **All presets** and DAW programs retain library numbering.

## Check one footswitch before soundcheck

This example uses standalone or a host that passes raw Program Change. In VST3, map Next and Previous to separate notes or momentary CCs. Press Next once to select **Low end**, then Previous to return to **Twin cab**.

The [editor](setlists.png) shows **Twin cab** first and **Low end** second. Some pedals show 1–128 on their display. The numbers below are MIDI values on the wire. Use a single MIDI channel.

1. Select **PC uses setlist** and choose **Done**. Send PC 1. Confirm [Low end](program-1.png). An unassigned PC 127 should leave it playing.
2. With the optional Scenes change, save Twin cab with B selected. Send PC 0. Confirm [Verse](program-verse.png).
3. Return to Low end. In MIDI Mapping, assign **Scene C** to CC80. Send PC 0 followed by CC80 with value 127, then release with 0. Confirm [Chorus](program-0.png). This is a learned assignment. The plugin reserves no controller number for it.

The demonstration uses the combined build. The separate Live PR supports positions on its own. [Quad Cortex MIDI controls](https://neuraldsp.com/manual/quad-cortex) also distinguish presets from scenes. The TONE3000 assignments above are specific to this setup.

## Cue handling

Preparing one rig ahead limits memory use. Switching still uses a short fade.

```mermaid
flowchart TD
    A[Select a position] --> B{Cue ready?}
    B -->|Yes| C[Switch rigs]
    B -->|No| D[Prepare while current rig plays]
    C -->|Stale cue| D
    D -->|Ready| C
    C -->|Switched| E[Prepare next position]
    D -->|Failed| F[Keep current rig]
    F -->|Play to retry| A
    F -->|Next| G[Move past unavailable position]
```

Local preferences hold up to 64 named lists of 128 positions each, their PC modes and the last selection. Regression checks include `GaplessPresetTest.LivePreflightIsSilentCancellableAndConsumedOnce` and `MidiMapperTest.ProgramChangeDeliversProgramNumber`.
