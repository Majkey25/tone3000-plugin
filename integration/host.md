# Host latency and project recovery

[All features](README.md) | [Merge with Recorder, Scenes or T3K FX](../COMBINING.md#reproduce-the-three-host-integrations) | [Integration guide](../INTEGRATION.md) | [PR #396](https://github.com/tone-3000/tone3000-plugin/pull/396) | [Issue #395](https://github.com/tone-3000/tone3000-plugin/issues/395)

Two paths through a DAW should line up when the host compensates for latency. The original 96 kHz build reported 44 samples while a band-limited pulse arrived after 45. A second issue let a CLAP host report a successful restore when the plugin had rejected the saved data. Neither fix adds a setting.

![Measured and reported delay at five rates](latency.svg)

[Measured host offsets](latency.csv) | [Windows CLAP checks](host-probe.txt) | [Linux build and host smoke test](https://github.com/Majkey25/tone3000-plugin/actions/runs/49666441436/job/152978662516)

## Reactivating an insert

On the latest [Windows revision](https://github.com/Majkey25/tone3000-plugin/commit/deb6ad232d4485e15d92672fbbcc973d66f3d840), restarting the same VST3 instance at unchanged settings produced identical samples for all **70 pairs**. The SDK host exercised mono and stereo from 22.05 to 192 kHz, with fixed and changing callback sizes. Recreating the boundary resampler in prepare clears its fractional phase and primes both stages. A missing size hint now uses 512 frames of scratch space. Larger buffers still run in slices.

[Reproduce the VST3 check](reactivation/README.md) · [Results by rate and block size](reactivation/results.csv)

## Timing

A single-sample impulse can fall between downsampling phases. The boundary now uses its actual prefill plus the two Lanczos reader delays, rounded once in host samples. The startup scratch space accommodates high rates with very short blocks. The zero at 48 kHz is the native processing path. These figures exclude audio hardware latency and additional effects such as pitch shifting.

Reproduce with `ProcessorTest.BoundaryLatencyMatchesPulseAcrossDecimationPhases`. Compare broad pulses at multiple offsets at 16, 127 and 512 samples per callback. The chart uses the independent CLAP host sweep at 64 frames. Both channels matched at every block size in the CSV, including variable blocks marked 0.

## Invalid state

```mermaid
flowchart TD
    A[CLAP input stream] --> B{Complete framed state?}
    B -->|No| R[Return false and keep the rig]
    B -->|Yes| C{Root and schema supported?}
    C -->|No| R
    C -->|Yes| D{Chain snapshot present?}
    D -->|No| R
    D -->|Yes| E[Apply through the processor]
    E --> F[Notify the host and report success]
```

With a rig and an undo step in place, load a state truncated by one byte. Check for a false return and unchanged state. Then restore the original state in small reads and with legal trailing padding. The native harness covers eight rejection cases. The regression test also checks undo history.

### MIDI Learn and program selection

Map Gate to CC46, save the project, then start learning another controller. Restore the project while Learn is waiting, or just after sending CC24 but before the message thread commits it. CC46 must remain assigned and the first CC in the restored session must work normally. A rejected project load must leave the pending Learn intact.

A successful restore also retires pending host and MIDI program selections, preset steps, power switches and stereo toggles from the old rig. The new tests exercise both sides of that boundary. In the previous build the saved CC46 became CC24 or CC25 depending on the order of delivery.

### Test coverage

These checks use [deb6ad2](https://github.com/Majkey25/tone3000-plugin/commit/deb6ad232d4485e15d92672fbbcc973d66f3d840).

| Environment | What to verify |
| --- | --- |
| Windows x64 Release | 383 GoogleTests in 50 suites, three shuffled runs of 29 targeted tests, EQ gestures, VST3 pluginval at strictness 10 and 34 CLAP checks passed. CLAP skipped 10 checks and emitted no warnings. |
| [Ubuntu 24.04](https://github.com/Majkey25/tone3000-plugin/actions/runs/49867537641/job/153668663653) | All 383 GoogleTests and three shuffled runs of 29 targeted tests passed. CLAP passed 35 checks with nine skips and no warnings. |
| [macOS 26 Intel](https://github.com/Majkey25/tone3000-plugin/actions/runs/49867537641/job/153668662793) | The linked job shows the build, repeated session and reactivation tests, full processor suite and CLAP validation for this revision. |

[The three two-PR builds](../COMBINING.md#reproduce-the-three-host-integrations) isolate interactions with Recorder, Scenes and T3K FX. The [six-PR build](../COMBINING.md#six-changes-without-manual-resolution) adds Live, Crossover, the profiler and two editor changes to #396. These are separate Windows builds.

The earlier Linux host run covers Ardour and LV2. The pulse measurements and eight-case CLAP harness also describe earlier builds. The new fork jobs target processor behaviour and CLAP. They do not rerun LV2 or Ardour.

The public JUCE setter still returns void. A private, configure-time copy of the pinned CLAP adapter forwards the processor's result. CMake fails explicitly if the expected upstream call changes. Retire this patch when the adapter supports the same failure path. The validator script handles file and bundle layouts and passes an absolute LV2 search path. LV2 metadata failures are tracked separately in the [test notes](README.md#limits).
