# Scroll through the centre of Balance

[PR #399](https://github.com/tone-3000/tone3000-plugin/pull/399) · [Issue #397](https://github.com/tone-3000/tone3000-plugin/issues/397) · [Video](wheel.mp4) · [Full editor](editor.png) · [Measured values](values.csv)

![The same wheel gesture replayed in both versions](wheel.gif)

## What changes for a player

On a stereo rig, use the wheel to fine-tune the level between the two chains. You can scroll away from **0 dB** in either direction and still stop exactly at the centre. Dragging with the pointer keeps the centre detent.

## How to read the demo

Both editors start at zero. One full notch moves forward. Twelve small steps of one sixth of a notch follow in the opposite direction. On the original version the parameter never leaves zero, so the label stays **Bal**. The patch reaches +0.24 dB, returns to zero on the sixth small step and finishes at −0.24 dB. The native readout rounds to one decimal place. The yellow caption shows the measured parameter to two decimals.

The comparison uses Windows Release UiTestbed captures at [39e0060](https://github.com/tone-3000/tone3000-plugin/commit/39e00606870ef0532c8020a029fde9e1d922106f) and [8d5de5a](https://github.com/Majkey25/tone3000-plugin/commit/8d5de5afc5b13b5c58d43a83349f154cf0abb52d). A capture driver sent the wheel events to the real knob in the **main-stereo** fixture and read **outputBalance** after each event. Each captured state is held for half a second in the video to make small changes visible. No physical trackpad was involved.

To repeat the numerical checks, run the **Knob wheel** group with `T3K_UI_TEST_FILTER="Knob wheel"` and `UiTestbed --selftest`. The [regression cases](https://github.com/Majkey25/tone3000-plugin/blob/8d5de5afc5b13b5c58d43a83349f154cf0abb52d/plugin/ui/testbed/SelfTests.cpp#L1498) also cover a move from off centre and a wheel gesture after a drag.
