# MIDI expression pedals

Turn on **Advanced Tools** in **Plugin Settings**, then open **MIDI Mapping**.
Choose a control and move the pedal, or type the CC number and press Return.
Repeat with the same CC to move several controls together. Each destination
can have one assignment. Relearning a CC keeps that destination's settings.

## Set up a crossfade

For two parallel paths in stereo mode, assign CC 11 to **Block 1 Mix** on
both Chain L and Chain R. Set **Min** to 20% and **Max** to 80% on each.
Turn on **Reverse** for Chain R. At CC 0 the left mix is 20% and the right
mix is 80%. At CC 127 those values swap. Mix controls the dry and processed
blend within each block.

- **Min** and **Max** are percentages of the control's travel. Use values
  from 0 to 100 with Min below Max. Return or leaving the field saves the
  edit. Escape restores the previous value.
- **Reverse** swaps the heel and toe values.
- **Pickup** waits for the pedal to reach or cross the current setting.
  If the current setting lies outside the chosen range, move to the nearer
  end of the range. Each control picks up independently. A preset change
  or a manual change to the setting releases the pedal until it catches
  up again. Leave Pickup off for immediate control.

Switches, preset steps and note assignments keep their existing behavior.
A note assigned to a continuous control toggles it between its endpoints.
Turning off Advanced Tools keeps assignments active. Rows with custom ranges,
Reverse or Pickup retain their controls so those settings can still be edited.

## Block positions and saved state

Block **Input**, **Mix**, **Output** and **Power** count tone blocks from
the start of the selected signal path, skipping empty inserts. Shared blocks
before a split or after a merge count on both paths. A shared block has a
single value, so choose one side when assigning it. Positions follow the
current rig after a swap, reorder or preset change. Missing positions and
right-side controls in mono stay inactive until available again.

Assignments and CC options are stored with plugin state. Existing sessions
without options use full travel, normal direction and immediate control.
Block edits are combined on the message thread at about 60 Hz. A continuous
pedal sweep across multiple blocks shares one chain undo step.
