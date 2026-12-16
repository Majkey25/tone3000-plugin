# Tuner reference pitch

The tuner names notes against a reference A4. That reference is 440 Hz
(concert pitch) and stays 440 Hz unless someone moves it. It can be set to
any whole hertz from 415 to 466: 415 is baroque pitch, 432 and 442 to 444
are the common alternatives, and 466 is a semitone above concert pitch.

Moving the reference is an advanced tool. A machine that never turns
Advanced Tools on has the same tuner as before: nothing new on screen, no
new keys, no change to what a screen reader says.

Implementation:

- Math and limits: `plugin/ui/core/Pitch.h` (`kReferenceMinHz`,
  `kReferenceMaxHz`, `kReferenceDefaultHz`, `parseReferenceHz`,
  `fromFrequency`)
- The reading: `plugin/ui/services/TunerFeed.h` (`setReferenceHz`)
- The screen, the stored value, keys and speech: `plugin/ui/views/TunerView.h`
- Tests: `plugin/ui/testbed/TunerReferenceTests.cpp`

## What the reference changes

Only how a detected frequency is named. The detector, the audio path and
the Hz figure under the note are untouched; with the pitch held, moving the
reference moves the cents and, far enough, the note:

```
midi  = 69 + 12 * log2(hz / reference)
note  = round(midi)
cents = (midi - note) * 100
```

| Pitch played | Reference | Reading           |
|--------------|-----------|-------------------|
| 440.0 Hz     | 440       | A, in tune        |
| 440.0 Hz     | 432       | A, 32 cents sharp |
| 432.0 Hz     | 432       | A, in tune        |
| 440.0 Hz     | 415       | A♯, in tune       |

The in-tune window (5 cents) and the bar scale (50 cents a side) do not
depend on the reference.

A change applies at once, also to a note that is held on screen: its cents
jump to the new reading instead of gliding there, because the pitch itself
did not move.

## On the tuner screen

What shows depends on two things: whether Advanced Tools is on for this
machine, and whether the reference is away from 440.

| Advanced Tools | Reference | Top left of the tuner                       |
|----------------|-----------|---------------------------------------------|
| off            | 440       | nothing (the stock tuner)                   |
| off            | moved     | `A4 = 432 Hz` in yellow, Reset              |
| on             | 440       | Lower, `A4 = 440 Hz` in grey, Raise         |
| on             | moved     | Lower, `A4 = 432 Hz` in yellow, Raise, Reset |

So a reference that was moved is never hidden. Turning Advanced Tools off
afterwards, or opening the plugin on a machine where someone else moved it,
still shows the value and the way back; Reset returns the tuner to 440 and,
with Advanced Tools off, the row disappears again.

Lower and Raise step one hertz and dim at the ends of the range. The row
sits opposite the mute and close buttons and uses the same boxes.

## Keyboard

With the tuner reading focused (it takes focus when the tuner opens from
the keyboard):

| Key                 | Does                         | When                |
|---------------------|------------------------------|---------------------|
| Up / Down           | reference up / down 1 Hz     | Advanced Tools on   |
| Delete or Backspace | reference back to 440 Hz     | reference moved     |
| Enter or R          | repeat the reading           | always (as before)  |
| Escape              | close the tuner              | always (as before)  |

Outside their "when" the keys are not taken: with Advanced Tools off the
arrows still fall through to the host. Arrows held with a modifier are
never taken. The three buttons are in the Tab order while they show, and
Enter presses the focused one.

## Screen readers

- The buttons are named "Lower tuning reference", "Raise tuning reference"
  and "Reset tuning reference to 440 hertz".
- Each change is announced: "Tuning reference 441 hertz". A step against
  the end of the range announces the value with "lowest" or "highest".
- The reading names the reference only while it is moved: "A 4, 432.0
  hertz, in tune, tuning reference 432 hertz", and "No signal. Play one
  note. Tuning reference 432 hertz." At 440 the reading is word for word
  what it was.
- The reading's spoken help lists the arrow keys and Delete only while
  they apply.
- A button that disappears or dims while focused (Reset after a reset,
  Lower at 415) hands the keyboard back to the reading.

## Storage

The reference is a per-machine UI preference, stored next to the tuner
mute, not in presets or the host session: it describes the room and the
band, not the tone.

- Key: `t3k.tunerReferenceHz` (`TunerView::kReferencePref`).
- Value: the whole hertz as plain digits, for example `432`.
- 440 is stored as no key at all. Resetting removes the key, so a machine
  that went back to concert pitch is indistinguishable from one that never
  left it.
- Whether Lower and Raise are offered is `UiPrefs::kAdvancedTools`, read
  as off when absent.

Every editor on the machine shares the value. An open tuner follows a
change made in another editor or host process the next time that process's
preferences are pulled in, and follows the Advanced Tools toggle at once.

### Malformed values

Anything that is not plain digits naming 415 to 466 reads as 440: an empty
value, a fraction (`432.5`), a sign, a unit (`432Hz`), other text, or a
number outside the range. Out-of-range numbers are not pulled to the
nearest limit, since a damaged value says nothing about what was meant.

A value read as 440 shows the stock tuner. It is left in the file as it
was found and replaced the next time the reference is moved.
