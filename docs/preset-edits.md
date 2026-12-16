# Preset edits

Turn on **Advanced Tools** in Plugin Settings. Load a factory or user preset,
then adjust its sound. An asterisk appears before the name and **Revert**
appears beside it. Both disappear when the settings match again. The default
editor keeps the full name area and does no edit polling.

- **Save** with the same user preset name updates that preset. A different
  name creates or updates the user preset with that name and makes it active.
- **Revert** reloads the active preset from disk. **Undo** brings back the
  chain and faceplate settings together. **Redo** reapplies the saved rig.
  Active DAW automation can move those controls again.
- **New** clears the active preset. Renaming a preset leaves its edits intact.

The comparison uses the sound from the last successful save or load. It
covers the preset parameters, stereo mode, Spread placement, branch and merge
routing, ordered tones and models in all four lanes, block controls and EQ.
Solo, temporary auditions, insert padding, artwork, loading progress, calibration
and machine preferences stay outside the comparison.

When opening a DAW session, the first edit check reads its named preset once.
The session may contain unsaved changes. If the file is unavailable, the
session still opens and the action stays hidden. The editor does not watch
other instances' writes. Revert reads the current file, so an external update
is picked up then. A missing or unreadable file leaves the live sound intact.

## Implementation and checks

The processor keeps settings only. It samples them on chain changes and at
5 Hz on the editor's visible UI clock to catch uninterrupted automation.
No comparison serializes the live rig or retains embedded model bytes.
An in-flight switch hides the action. The existing switch path stages engines
and records the undo entry at the actual switch. Saving over a preset, saving
under a new name or deleting it prevents an older pending revert from applying.
Undo uses the existing settings-only history, so a removed model may need to
load again from its source.

The processor tests run with `DspTests --gtest_filter=PresetEditTest.*`.
The **Preset edits** case in `UiTestbed --selftest` checks the default and
opt-in layouts, accessible name, button action, automation and live opt-out.
