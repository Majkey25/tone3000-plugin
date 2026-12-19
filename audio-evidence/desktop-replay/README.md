# A2 startup and playback in the TONE3000 desktop processor

**[A2 PR 12](https://github.com/tone-3000/nam-a2-engine/pull/12) leaves the desktop audio engine unchanged.** TONE3000 [builds the SIMD engine](https://github.com/tone-3000/tone3000-plugin/blob/39e00606870ef0532c8020a029fde9e1d922106f/plugin/CMakeLists.txt#L111-L146) and [registers it with NAM Core](https://github.com/tone-3000/tone3000-plugin/blob/39e00606870ef0532c8020a029fde9e1d922106f/plugin/src/NamA2Engine.cpp). Its [adapter](https://github.com/tone-3000/nam-a2-engine/blob/69e58b70d9c1bbc76befe88be1ecf23bf3603db3/adapters/nam-core/a2_engine_dsp.cpp#L80-L101) already computes the settled state for silence directly. PR 12 applies the same idea to a separate [firmware target](https://github.com/tone-3000/nam-a2-engine/blob/69e58b70d9c1bbc76befe88be1ecf23bf3603db3/bench/cortex-m7/daisy_seed/bench_main.cpp#L1-L14).

For the Full test amp on Linux, parsing the in-memory file and creating the model took about 3.69 ms of the 3.73 ms to the first block. The entire preparation step took about 12 µs. That puts a practical upper bound on what further optimizing that step alone could save for this case.

## What ran

- [Linux and QEMU](https://github.com/Majkey25/tone3000-plugin/actions/runs/50506667694/job/155841664497) and [Windows](https://github.com/Majkey25/tone3000-plugin/actions/runs/50506667694/job/155841664240) compiled the [headless processor harness](https://github.com/Majkey25/tone3000-plugin/blob/853c0eeea7e534f90f9d043d61fb4b3abf3556b8/audio-evidence/processor-bench/processor_bench.cpp) with TONE3000 `39e0060` and its pinned dependencies. Changing the engine from `69e58b7` to `7335f49` left the desktop sources unchanged. Ninja found no work to do. Each platform ran the same executable byte for byte before and after the switch. See the [Linux hashes](linux-binaries.txt) and [Windows hashes](windows-binaries.txt).
- QEMU 8.2.2 emulated a Nehalem x86-64 CPU in Linux user mode. All eight runs selected SSE2. Each build rendered 260,864 mono samples on Lite and 260,864 on Full at 1× and 48 kHz with the amplifier and cabinet. The same binaries ran natively on Linux. Use [the emulated results](qemu.csv) to check behavior. Elapsed time in software emulation does not predict physical device performance.
- Native runs selected AVX2 + FMA. [Linux CSV](linux.csv) and [Windows CSV](windows.csv) include every run, timings in microseconds, kernel, audio hashes, sample counts and peak errors. Each range below spans two run medians on a shared runner, with the variant order reversed on the second run. Scheduling and CPU frequency can affect the measurements.
- The [first Windows build](https://github.com/Majkey25/tone3000-plugin/actions/runs/50505631233/job/155838414948) linked the version resource from two JUCE executables. The [harness fix](https://github.com/Majkey25/tone3000-plugin/commit/853c0eeea7e534f90f9d043d61fb4b3abf3556b8) drops the extra resource and adds reset, kernel and binary checks. Both jobs passed on the revised harness. All data here comes from that revision.

## Where startup time goes

The timer starts from a warm in-memory copy of the bundled 309,152-byte `a2-amp-test.nam` and ends after the first 64 model output samples. Each run uses two warmups and 31 measured trials. The driver parses JSON, constructs a fresh DSP and a mono [NamEngine](https://github.com/tone-3000/tone3000-plugin/blob/39e00606870ef0532c8020a029fde9e1d922106f/plugin/src/NamEngine.cpp#L47-L77), selects the size, prepares it and processes a block. This follows the [loader steps](https://github.com/tone-3000/tone3000-plugin/blob/39e00606870ef0532c8020a029fde9e1d922106f/plugin/src/ProcessorModelLoader.cpp#L1034-L1096) at 1×. It excludes disk, downloads, the UI, worker scheduling, the rest of the signal chain and audio device latency.

All times are in **microseconds**. The first six timing columns use the original desktop build. Ready is the independently measured total, so the medians of the parts need not sum to it. Reset is a separate call to `NamEngine::prepare` after audio has passed, including buffer setup and prewarm of the active tier.

| Host | Tier | Parse | Construct | Prepare | First block | Ready | Reset | Ready, forced fallback |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Linux | Lite | 2609–2622 | 1074–1080 | 15.56–17.16 | 4.40–4.61 | 3716–3726 | 2.03–2.12 | 6061–6070 |
| Linux | Full | 2612–2626 | 1069–1082 | 11.88–11.93 | 17.98–18.22 | 3725–3735 | 7.53–7.55 | 5639–5646 |
| Windows | Lite | 5673–5707 | 4480–4759 | 35.90–40.70 | 11.00–11.60 | 10268–10582 | 6.50 | 16936–17295 |
| Windows | Full | 5667–5668 | 4562–4624 | 26.30–28.40 | 51.00–51.70 | 10297–10444 | 19.00–19.80 | 16082–16437 |

The file contains both tiers. [NAM Core starts on Full](https://github.com/sdatkinson/NeuralAmpModelerCore/blob/a17870c3b0dfc0a3a49dc053d6f34d6bd2e7a018/NAM/container.cpp#L47-L126). First preparation for Lite warms Full, then switches to Lite and warms it too. Subsequent resets use only the selected tier.

The forced fallback is a **control experiment**. Removing the adapter's fast prewarm selection in a temporary build makes NAM Core feed silence through the same desktop kernels. [NamEngine reserves one extra frame](https://github.com/tone-3000/tone3000-plugin/blob/39e00606870ef0532c8020a029fde9e1d922106f/plugin/src/NamEngine.cpp#L53-L67). The [Core fallback](https://github.com/sdatkinson/NeuralAmpModelerCore/blob/a17870c3b0dfc0a3a49dc053d6f34d6bd2e7a018/NAM/dsp.cpp#L82-L108) rounds 6,347 up to 98 calls of 65 frames, or 6,370 samples per tier. This isolates what the desktop implementation already saves. A [separate Windows test of 16 model files](local.md) measures only the underlying kernels.

## Playing through an amp and cabinet

The test restores a cached A2 amp and a fully wet cabinet into the TONE3000 processor. It disables the gate and parallel workers, then feeds the bundled DI, a decay period, exact digital silence, more DI, a constant input and a final return to playing. Each native time below is for a 64-frame callback in a window of 1,024 callbacks, in **microseconds**. The processor runs offline. Timing includes the cabinet. Copying the test input and collecting the output happen outside that interval.

[PR 9](https://github.com/tone-3000/nam-a2-engine/pull/9) is a separate change. After 6,347 identical input samples in constant blocks it can reuse the settled model output. A noisy physical input may never qualify.

| Host | Tier | Oversampling | Active, main | Active, PR 9 | Silent, main | Silent, PR 9 |
|---|---|---:|---:|---:|---:|---:|
| Linux | Lite | 1× | 11.3 | 11.2 | 11.1 | 7.9 |
| Linux | Lite | 4× | 28.9–29.1 | 29.0–29.1 | 28.8–29.0 | 16.5 |
| Linux | Full | 1× | 24.4–24.8 | 24.6–25.0 | 24.6–24.9 | 7.9 |
| Linux | Full | 4× | 93.0–93.1 | 92.8–93.8 | 92.8–92.9 | 16.5 |
| Windows | Lite | 1× | 21.5–21.6 | 21.3–21.8 | 21.5–35.3 | 12.3–12.7 |
| Windows | Lite | 4× | 65.2–94.6 | 63.9–64.8 | 63.4–63.5 | 26.6–26.7 |
| Windows | Full | 1× | 66.9–77.9 | 64.5–86.3 | 64.4–65.4 | 12.3–22.1 |
| Windows | Full | 4× | 241.7–247.1 | 254.0–254.4 | 243.8–295.6 | 26.7–26.8 |

PR 9 reduced the median cost of steady digital silence in every case. The runs show no consistent advantage while playing. Windows Full at 4× measured 254.0–254.4 µs for active playback with PR 9 and 241.7–247.1 µs on main. Replaying the **identical** main binary under the PR 12 label measured 242.9–293.3 µs. These shared-runner timings cannot resolve a small active-playback cost.

## Output checks and reproduction

Within each host and configuration, every PR 12 and PR 9 render matched main byte for byte, including the first notes after silence and DC. Each native render covered 359,168 mono samples. The test checked both 1× and 4×. Every measured fresh model block also matched the same input after a reset at 1×. The forced fallback also matched under SSE2. Native fallback showed small numerical differences. Peak absolute errors rounded to seven significant figures were 3.512949e-6 at the model and 2.812594e-7 at the processor. The fallback test limit is 5 × 10⁻⁵. This test does not check the GUI, a DAW or physical embedded hardware.

[Build commands and pins](https://github.com/Majkey25/tone3000-plugin/blob/853c0eeea7e534f90f9d043d61fb4b3abf3556b8/.github/workflows/replay.yml) · [Replay and verification script](https://github.com/Majkey25/tone3000-plugin/blob/853c0eeea7e534f90f9d043d61fb4b3abf3556b8/audio-evidence/processor-bench/linux_replay.py) · [Audio fixture, phases and gates](../processor-bench/README.md)
