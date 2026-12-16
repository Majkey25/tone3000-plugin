# Standalone output

Open **Settings → Plugin Settings** and turn on **Advanced Tools** to see
**Emergency Bypass** and **Global Output EQ**. Both start off. Hiding
Advanced Tools leaves an active control visible until you switch it off.
The controls belong to this standalone instance. They add no host parameters
or preset fields.

## Emergency Bypass

Press **F9** in the standalone app to hear the clean input. The **Rig
bypassed** button replaces the logo in the main header until you return,
even with the Info Bar hidden. Click it, focus it with Tab and press Enter,
or press **Shift+F9** to restore the rig. You can also use the switch in
Plugin Settings. Holding F9 keeps the bypass engaged. Shortcuts apply
while the app has focus, outside text entry, popovers and modal dialogs.
Bypass stays on across preset changes and starts off after relaunch.

The clean feed uses the selected input before gain, gate, pitch, amp,
cabinet, stereo processing and both EQs. It has a 5 Hz DC blocker and a
fixed trim of about −6 dB. Turning the main output down still attenuates
it. Positive output gain never boosts the clean feed. The dry level can
still exceed a quiet or gated preset, and returning to a loud rig restores
its gain. Start at a low monitoring level and check both paths before playing.
Use **Hear Yourself** to mute input. Bypass leaves monitoring, tuner mute
and auto-alignment mute under their existing controls.

The processor crossfades for 10 ms and keeps both paths running. The clean
delay follows the measured sample-rate conversion delay and the powered
pitch shifter's reported mean delay. The actual delay of shifted audio
varies with the notes played. A pitch window change crossfades delay taps
while bypassed. Switching off Hear Yourself invalidates the delay history.
An unavailable clean buffer during bypass yields silence. The software
switch requires a running app and a working audio callback.

## Global Output EQ

Set **Bass**, **Mid** and **Treble** from −6 to +6 dB in 1 dB steps.
The bands overlap around 200 Hz and 3 kHz. The EQ follows the preset's
tone stack and only affects the processed path. Changes glide over 20 ms.
**Reset EQ to flat** returns all bands to 0 dB. Turning off the EQ keeps
your values for the next time you enable it.

The EQ switch and band values are saved in local UI preferences under
`t3k.standaloneOutputEq`. A malformed preference loads as flat and off.
Bypass is never saved there. At flat settings the EQ leaves samples
unchanged. With correction or bypass active, sample peaks are capped at
full scale accounting for the main gain ramp. Leave headroom for boosts
to avoid clipping.

## Checks

Run `DspTests --gtest_filter=OutputMonitorTest.*` for the signal path,
including mono fold, latency, mute, DC, gain and buffer failure cases.
`UiTestbed --selftest` includes the standalone settings and keyboard checks.
For a device check, use a low output level, switch both ways with a sustained
note, repeat while muted, and reopen the app to check the stored EQ and
the initial bypass state.
