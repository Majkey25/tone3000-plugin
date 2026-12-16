# Host latency and project recovery

[All features](README.md) | [Integration guide](../INTEGRATION.md) | [PR #396](https://github.com/tone-3000/tone3000-plugin/pull/396) | [Issue #395](https://github.com/tone-3000/tone3000-plugin/issues/395)

Two paths through a DAW should line up when the host compensates for latency. The original 96 kHz build reported 44 samples while a band-limited pulse arrived after 45. A second issue let a CLAP host report a successful restore when the plugin had rejected the saved data. Neither fix adds a setting.

![Measured and reported delay at five rates](latency.svg)

[Measured host offsets](latency.csv) | [Windows CLAP checks](host-probe.txt) | [Linux build and host smoke test](https://github.com/Majkey25/tone3000-plugin/actions/runs/49666441436/job/152978662516)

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

The public JUCE setter still returns void. A private, configure-time copy of the pinned CLAP adapter forwards the processor's result. CMake fails explicitly if the expected upstream call changes. Retire this patch when the adapter supports the same failure path. The validator script handles file and bundle layouts and passes an absolute LV2 search path. LV2 metadata failures are tracked separately in the [test notes](README.md#limits).
