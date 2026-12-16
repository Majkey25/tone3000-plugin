# Preset scenes

[All features](README.md) | [Integration guide](../INTEGRATION.md) | [PR #391](https://github.com/tone-3000/tone3000-plugin/pull/391)

Keep one amp and cabinet loaded through a song. Use **B** for a dry verse and **C** for a louder chorus with reverb. Store every chorus in C to use the same pedal across presets.

![Four named scenes in the Twin cab preset with C Chorus selected](scenes.png)

[Video](scenes.mp4) | [GIF](scenes.gif) | [Verse in Live](verse.png) | [Audio before](../scenes/before.wav) | [Audio after](../scenes/after.wav)

## Build a song

1. Enable **Plugin Settings → Show Scenes**. Add every block you will need, including the reverb. Switch unused blocks off.
2. Open **Scenes** in the top bar. Select empty slot B, type **Verse** and choose **Store**. Names can contain up to 32 characters. Enable the reverb, adjust the level and store **Chorus** in C.
3. Select a name to recall it. The yellow letter marks the last scene stored or recalled. Use the row’s save icon and **Replace** to update it. **Clear** empties the slot and leaves the sound playing. Undo restores edits made before recall.
4. Choose **Save Preset** to keep the scenes in the preset file. A populated bank stays accessible even with Show Scenes off.

## Recall during a song

| Action | Control |
| --- | --- |
| Recall A through D | Ctrl+1 through Ctrl+4. Use Command on Mac. |
| Assign a footswitch | In **Plugin Settings → MIDI Mapping**, learn a Note On or momentary CC (127 then 0) for **Scene A** through **Scene D**. |
| Change songs and select a scene | In standalone or a host that passes raw Program Change, send the program followed by the mapped scene CC. |

Focus the chain and close text fields, menus and panels first. Empty slots leave shortcuts to the host. Check DAW key bindings and automation write mode before performing. A DAW can record changed faceplate controls.

The last scene press in one MIDI dispatch wins. With [Live](live.md) integrated, its performance screen accepts the same shortcuts and adds scene buttons. Send a scene with a setlist step or position to recall it on the destination rig.

VST3 handles host programs separately from MIDI notes and CCs. For a numbered DAW program, wait for the preset to load before pressing the scene switch. With Live and Scenes together, you can instead learn **Next Preset** and send that command with a scene on the same footswitch.

```mermaid
flowchart TD
    A[MIDI scene press] --> B{Preset loading or edit fade pending?}
    B -->|Yes| C[Keep latest scene request]
    C -->|Preset ready| D{Slot and blocks valid?}
    C -->|New preset chosen| E[Cancel old request]
    B -->|No| D
    D -->|Yes| F[Save undo point and apply scene]
    D -->|No| G[Leave rig unchanged]
```

## What survives a switch

Scenes store preset controls, block order, power, gains, mix, EQ, normalization, IR image and routing. They share models and files. Replacing an amp affects every scene. After adding or removing blocks, update incompatible scenes. Finish any audition or loading before retrying.

A bypassed reverb IR can ring out. An IR image reset, dormant lane restart or voice rebuild can require a brief fade and cut the tail. Check `SceneTest.BypassingReverbLeavesTheOutgoingTailAudible` and `SceneTest.ProgramAndSceneOnOnePedalRecallTheDestinationAndCancelStaleRequests`.

Older presets open with empty slots. Projects containing scenes require host state schema 2. Keep copies of portable presets because older versions can discard scenes on resave.
