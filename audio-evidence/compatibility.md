# Reviewing the desktop changes together

The [combined source](https://github.com/Majkey25/tone3000-plugin/tree/93c501a396926d8de1e48a52c24cf31e00c9c167) is a compatibility example on the fork. Each of the nine plug-in proposals below starts on `39e0060` and can be reviewed and built on its own. The example uses the project's original NAM Core and A2 revisions. It does not include the earlier set of 18 proposals.

## Independent builds

| Proposal | Source | Build and test jobs |
| --- | --- | --- |
| [#419 · speed up oversampling on x86](https://github.com/tone-3000/tone3000-plugin/pull/419) | [`f229195`](https://github.com/Majkey25/tone3000-plugin/commit/f22919560d008af5c5891ed541362c10002fdae0) | [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50477552598/job/155752234546) · [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50477552598/job/155752234775) · [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50477552598/job/155752234989) |
| [#427 · load cabinet IRs directly from memory](https://github.com/tone-3000/tone3000-plugin/pull/427) | [`18f06c0`](https://github.com/Majkey25/tone3000-plugin/commit/18f06c0eb0b0bd2f9cc9bcb240f2001206eaedb8) | [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50482000590/job/155765899029) · [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50482000590/job/155765899268) · [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50482000590/job/155765899419) · [Windows UI repeat](https://github.com/Majkey25/tone3000-plugin/actions/runs/50485463672/job/155776425317) |
| [#421 · blend amp captures with Dynamic Amp](https://github.com/tone-3000/tone3000-plugin/pull/421) | [`3f477b5`](https://github.com/Majkey25/tone3000-plugin/commit/3f477b5b1ef2bf26d05a12e102c748872ef9bfeb) | [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479424024/job/155758025270) · [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479424024/job/155758025284) · [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479424024/job/155758025415) |
| [#423 · mix two cabinet IRs in one block](https://github.com/tone-3000/tone3000-plugin/pull/423) | [`1ad74ad`](https://github.com/Majkey25/tone3000-plugin/commit/1ad74adc1c3b549c01994a46aaeb1101b00a41c2) | [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479565547/job/155758457198) · [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479565547/job/155758457430) · [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479565547/job/155758457480) |
| [#420 · link block input and output gain](https://github.com/tone-3000/tone3000-plugin/pull/420) | [`3d523cf`](https://github.com/Majkey25/tone3000-plugin/commit/3d523cfbcb8b56842ea44cbf716c7499165422c9) | [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50477552598/job/155752234784) · [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50477552598/job/155752234821) · [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50477552598/job/155752234833) |
| [#424 · match block EQ to a recording](https://github.com/tone-3000/tone3000-plugin/pull/424) | [`77846c3`](https://github.com/Majkey25/tone3000-plugin/commit/77846c3dbaed1289b71bf63c7e77db19fb0edf7a) | [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50478669446/job/155755742485) · [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50478669446/job/155755742490) · [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50478669446/job/155755742583) |
| [#425 · add MIDI Learn and block automation](https://github.com/tone-3000/tone3000-plugin/pull/425) | [`ae6684f`](https://github.com/Majkey25/tone3000-plugin/commit/ae6684f73674f40b4bcdfacb6c1a4cc5e61c01f6) | [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479424024/job/155758025259) · [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479424024/job/155758025309) · [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50479424024/job/155758025327) |
| [#426 · add backing tracks and practice loops](https://github.com/tone-3000/tone3000-plugin/pull/426) | [`cd765a6`](https://github.com/Majkey25/tone3000-plugin/commit/cd765a6725b8ad2e98afe5009552cf57578a2a2e) | [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50480884076/job/155762480097) · [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50480884076/job/155762480289) · [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50480884076/job/155762480300) · [Windows UI](https://github.com/Majkey25/tone3000-plugin/actions/runs/50485979021/job/155778007073) · [Linux and macOS UI](https://github.com/Majkey25/tone3000-plugin/actions/runs/50486970506) |
| [#422 · share rigs from the preset menu](https://github.com/tone-3000/tone3000-plugin/pull/422) | [`d6e6d6d`](https://github.com/Majkey25/tone3000-plugin/commit/d6e6d6d8893f1ab4ef50be1e0a4e5e4ba2e37711) | [Linux](https://github.com/Majkey25/tone3000-plugin/actions/runs/50478669446/job/155755742363) · [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50478669446/job/155755742388) · [macOS](https://github.com/Majkey25/tone3000-plugin/actions/runs/50478669446/job/155755742591) |

These are jobs on the contributor's fork. Each checks out a specific source commit, verifies its identity and builds with the repository's submodules. The desktop jobs run DSP and native UI tests, compile the standalone app and VST3, and also compile CLAP on Windows. The UI suite uses the native editor with fixture data. The tests do not cover a commercial DAW, a physical interface, mobile devices or listening quality.

### Follow-up tests

- **Practice Mode.** The app builds and DSP checks above used `47f4adf`. A macOS UI check read the key too early. The only change in `cd765a6` is in the test. It waits for enabled controls and checks the result of each click. The full UI suite and three additional Practice Mode runs passed on all three platforms. In the [first follow-up](https://github.com/Majkey25/tone3000-plugin/actions/runs/50485979021) Linux and macOS passed the full suite, then the script looked for a Windows executable. The [corrected runner](https://github.com/Majkey25/tone3000-plugin/actions/runs/50486970506) uses CTest to find each platform’s native executable.
- **IR loading.** The original Windows DSP, temp-directory and format checks passed. The UI process crashed during a tuner accessibility check. The UI testbed does not compile the changed processor loader. The separate [Windows comparison](https://github.com/Majkey25/tone3000-plugin/actions/runs/50485463672) runs the full UI suite and focused tuner, toggle and keyboard checks on main, the IR change and the combined source before the test-only Practice update. All three comparison jobs passed. The original crash remains unexplained.

## What to resolve when combining branches

A pairwise `git merge-tree --write-tree` check found 17 clean plug-in pairs out of 36. The [results](merge-checks.json) name the conflicting files for each of the other 19 pairs. The two A2 changes merged cleanly in the same check. A clean textual merge alone cannot verify behavior.

For reviewers who want a smaller starting point, the two engine optimizations need no plug-in changes. Dynamic Amp uses the original engine API and does not require either optimization.

The [commit history](https://github.com/Majkey25/tone3000-plugin/commits/93c501a396926d8de1e48a52c24cf31e00c9c167/) preserves each proposal and the resolutions together. The merge order was oversampling, IR loading, Dynamic Amp, Dual Cab, Gain Link, Match EQ, MIDI, Practice Mode and rig sharing.

- **Block controls.** An IR block offers Dual Cab and a compatible amp offers Dynamic Amp. The panels share space with EQ and info. An explicit automated Out value takes precedence over Gain Link when In and Out change together.
- **Expression.** A CC mapped to a Dynamic Amp knob preserves all 128 steps across a 1% range, including reversed ranges. A duplicate value does not invalidate Match EQ.
- **Sharing.** Export includes a pending Mix edit even when the host is stopped. Recipe version 1 cannot describe a second cabinet, a capture bank or a linked gain pair. Export directs those users to preset backup instead of quietly dropping settings.
- **Recall.** The catalog loader passes the intended destination voice count separately from the A2 requirement. Preset and history restore account for both amp banks and secondary cabinets.

## Windows integration run

At `93c501a`, [438 DSP tests in 61 suites and 3,200 UI assertions in 327 sections](combined-windows.txt) passed. The disabled manual IR timing benchmark is excluded. The standalone, CLAP and VST3 targets linked at `393f60c`. The diff from there to the final run is confined to Practice Mode tests. I checked the 109 changed files in the local build against the combined commit, allowing for Windows line endings.

Earlier local runs at `393f60c` showed intermittent hover failures on different tile power buttons. Two of three isolated runs passed and one failed. A separate local run stalled during keyboard movement and was stopped. The final full run passed all 25 toggle assertions. These failures have no confirmed cause.

To reproduce, use the normal Release build with `T3K_BUILD_UI_TESTBED=ON`, build `DspTests` and `UiTestbed`, and run both executables with `--selftest` on the UI executable only. Use a desktop session where the test window can take focus. The local MSVC build used a precompiled JUCE audio-processors header for build speed. The hosted jobs use the repository defaults.

[Playback, model construction and cabinet switch measurements](README.md) cover the separate performance experiments. They do not measure the cost of enabling several new features simultaneously.

## Engine changes

The following changes have their own PRs and [Linux and macOS checks](https://github.com/Majkey25/tone3000-plugin/actions/runs/50478065828). The parent project can adopt them by updating the corresponding dependency after review.

| Change | Scope of the check |
| --- | --- |
| [NAM Core #368](https://github.com/sdatkinson/NeuralAmpModelerCore/pull/368) | The full Core suite ran on Linux and macOS. On Windows, 67 selected checks and comparisons of five load paths ran. The largest improvements apply to [building several instances from the same parsed model](loader.csv). |
| [A2 #10](https://github.com/tone-3000/nam-a2-engine/pull/10) | The optimized code runs on Windows x64 with MSVC, AVX2 and FMA. The Linux and macOS tests cover portability. The Windows comparison includes full and Lite models. |
| [A2 #9](https://github.com/tone-3000/nam-a2-engine/pull/9) | The SIMD adapter needs 6,347 identical input frames in constant blocks before it can reuse an output. Noise at the input may prevent this. The test corpus includes returning to playing from settled silence and from DC. |

## Interpreting the playback measurements

For the three playback changes together, the median time per active callback fell in all 12 tested configurations. The reduction ranged from 3.0% to 31.8%. The 99th percentile increased in two cases. At 128 frames it rose by 16.9% for Lite at 1× and 4.9% for Full at 2×. See the [complete table](summary.csv). There was one missed deadline across all measured runs, in the A2 kernels-only build at 2×, Full, 64 frames. The [individual timings](results.csv) include scheduling time.

I checked the [output hashes](comparisons.csv) for each group of 15 renders (five builds and three repetitions). All 180 renders matched the corresponding baseline, covering 111,836,160 samples. This establishes exact output for this test set. Other processors, host loads and model combinations can behave differently.
