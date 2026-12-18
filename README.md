# TONE3000 contributions

**[Choose one PR](INDEPENDENT.md)** for a list of independent changes, their exact revisions and what each provides on its own. The desktop PRs all target `main`.

**[Try all the changes together](REVIEW-BUILDS.md)** with a desktop branch or the full branch including Android. [Watch Bass Foundry inside TONE3000](https://github.com/tone-3000/tone3000-plugin/pull/409) to see a Windows VST3 editor inside its block.

For individual combinations, see the [earlier merge table](COMBINING.md), [routing and update checks](ROUTING-AND-UPDATES.md) and [offline backup combinations](PORTABLE-BACKUPS.md#combining-revisions).

**Android tablets** · The [follow-up for local models and preset backups](android-documents/README.md) targets the existing [tablet port](https://github.com/tone-3000/tone3000-plugin/pull/403) on `feat-android`.

**With sound** · [Delay before and after an amp, 30 s](time-effects/compare.mp4) · [All twelve effects, 72 s](time-effects/library.mp4) · [Count in and record four bars, 16 s](integration/bars.mp4)

Each of the [18 PRs](INDEPENDENT.md) has a video and a still image in its description. Some walkthroughs are silent. Use the linked WAV files for direct audio comparisons. [Compare the two editor runs](editor-refresh/README.md) to see how window reuse affects the test suite.

## Focused fixes

| PR | What to check | Evidence |
| --- | --- | --- |
| [#399 Balance](https://github.com/tone-3000/tone3000-plugin/pull/399) | Scroll through 0 dB in either direction. A drag still snaps to centre. | [Video](balance/wheel.mp4) · [Wheel values](balance/README.md) · [Tests](https://github.com/Majkey25/tone3000-plugin/blob/8d5de5afc5b13b5c58d43a83349f154cf0abb52d/plugin/ui/testbed/SelfTests.cpp#L1498) |
| [#398 Profiler](https://github.com/tone-3000/tone3000-plugin/pull/398) | The offline Python report separates callbacks by frame count and exact deadline, even when two deadlines round to the same value. | [Compare reports](profiler/README.md) · [Test cases](https://github.com/Majkey25/tone3000-plugin/blob/a0a2abead7d19483ee99c2319e2c04633c888dbf/script/test_profile_report.py) |
| [#396 Host compatibility](https://github.com/tone-3000/tone3000-plugin/pull/396) | At 96 kHz the reported delay matches the measured 45 samples. Restoring a project cancels pending MIDI Learn. CLAP rejects a damaged session without replacing the rig. | [Reproduction steps](integration/host.md) · [Measurements](integration/latency.csv) · [70 VST3 restart checks](integration/reactivation/README.md) |
| [#401 Editor refresh](https://github.com/tone-3000/tone3000-plugin/pull/401) | Keep keyboard focus, reuse unchanged artwork and reduce window churn during tests. | [Full runs and counts](editor-refresh/README.md) · [GIF](editor-refresh/editor.gif) |

## Player workflows

Each row links to one feature. The older editor demos for Input profiles, Loudness Match, Recorder, Scenes and Live use a combined test build. Extra controls visible in those recordings belong to their own PRs.

| PR | What to try | Demo |
| --- | --- | --- |
| [#407 Offline backups](https://github.com/tone-3000/tone3000-plugin/pull/407) | [Back up presets, including any saved scenes or setlists](PORTABLE-BACKUPS.md) to a second computer. | [Transfer checks](PORTABLE-BACKUPS.md#what-ran) · [Scenes and Live merge recipes](PORTABLE-BACKUPS.md#reproduce-a-tested-pair) |
| [#405 Update controls](https://github.com/tone-3000/tone3000-plugin/pull/405) | [Dismiss future prompts](updates/README.md) or opt in to Windows downloads and setup on quit. | [Video](updates/workflow.mp4) · [Checks](updates/checks.txt) |
| [#389 Input profiles](https://github.com/tone-3000/tone3000-plugin/pull/389) | [Estimate trim by playing](integration/profiles.md) or calibrate against a known reference. | [Video](integration/profiles.mp4) |
| [#400 Gate](https://github.com/tone-3000/tone3000-plugin/pull/400) | [Learn the idle noise](optional-tools/README.md#smart-noise-gate). Only **Apply** changes the threshold. | [Video](optional-tools/gate.mp4) · [Before](optional-tools/before.wav) · [After](optional-tools/after.wav) |
| [#393 Frequency Split](https://github.com/tone-3000/tone3000-plugin/pull/393) | [Use the white dot](branch-tools/README.md) to split the bass or play just the upper chain. | [Video and screenshots](https://github.com/tone-3000/tone3000-plugin/pull/393#issue-7035000969) · [Low](split/low.wav) · [High](split/high.wav) · [Sum](split/joined.wav) |
| [#402 Effects](https://github.com/tone-3000/tone3000-plugin/pull/402) | [Place twelve optional effects](time-effects/README.md) before or after an amp, on a branch or after the merge. | [Listen and switch](time-effects/listen.html) · [Video](time-effects/library.mp4) · [CPU and memory](time-effects/README.md#oversampling-cost) · [Bass rig and CC11](time-effects/README.md#bass-rig-with-four-effects) · [Before](time-effects/before.wav) · [After](time-effects/after.wav) |
| [#409 Plug-ins](https://github.com/tone-3000/tone3000-plugin/pull/409) | [Open an installed effect](https://github.com/Majkey25/tone3000-plugin/blob/b08830e84f0bf80321b36ce2fb1abe6a4cafc9d3/plugin/docs/hosted-plugins.md) in the standalone app on Windows, macOS or Linux. | [Bass Foundry with sound, docked and detached](https://github.com/tone-3000/tone3000-plugin/pull/409) |
| [#411 Loop Player](https://github.com/tone-3000/tone3000-plugin/pull/411) | Loop the same phrase while you change the rig. Save one processed pass as a WAV. | [Input and output controls](https://github.com/tone-3000/tone3000-plugin/pull/411) |
| [#412 Search by Audio](https://github.com/tone-3000/tone3000-plugin/pull/412) | [Focus on guitar or bass](https://github.com/Majkey25/tone3000-plugin/blob/e1d432fa529624f9122ddb0b013f2a4ba75bc967/plugin/docs/search-rig.md) and compare up to three suggested rigs. | [Advanced search with a test catalog](https://github.com/tone-3000/tone3000-plugin/pull/412) |
| [#394 Loudness Match](https://github.com/tone-3000/tone3000-plugin/pull/394) | [Compare two cabinets](integration/match.md) at similar loudness using a fixed trim. | [Video](integration/match.mp4) · [Before](match/before.wav) · [After](match/after.wav) |
| [#390 Recorder](https://github.com/tone-3000/tone3000-plugin/pull/390) | [Save the last riff](integration/record.md) or use four clicks to get ready for a timed take. | [History](integration/record.mp4) · [Bars](integration/bars.mp4) · [DI](integration/DI.wav) · [Processed](integration/Processed.wav) |
| [#391 Scenes](https://github.com/tone-3000/tone3000-plugin/pull/391) | [Recall four sounds](integration/scenes.md) within one preset by keyboard or MIDI. | [Video](integration/scenes.mp4) · [Verse](scenes/before.wav) · [Chorus](scenes/after.wav) |
| [#392 Live](https://github.com/tone-3000/tone3000-plugin/pull/392) | [Check a setlist offline](integration/live.md) and preload the next preset. | [Video](integration/live.mp4) · [Switches](live/switches.wav) |

[![Live shows Twin cab playing, Chorus selected and Low end ready offline](integration/live.png)](integration/live.mp4)

*The combined editor shows Live and Scenes together. Live can step through presets on its own. Adding the four scene buttons requires [integration work](INTEGRATION.md#combining-selected-changes).*

## Reading the results

The [editor gallery](integration/README.md) identifies the combined build behind each demo. The [Gate walkthrough](optional-tools/README.md#verification-notes) uses its own branch. Audio examples use synthetic inputs. Each PR lists its checks and remaining gaps. The [updated merge table](INDEPENDENT.md#combining-two-changes) covers all 153 pairs. The [earlier table](COMBINING.md) lists the original 66 pairs and the exact revision of each PR. [Three tested patches](COMBINING.md#reproduce-the-three-host-integrations) show how to combine the host fixes with Recorder, Scenes or Effects. [One six-PR combination](COMBINING.md#six-changes-without-manual-resolution) built without conflict resolution. See the [merge guide](INTEGRATION.md) for the original seven PRs, including conflicts and preset compatibility.
