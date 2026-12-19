# TONE3000 and NAM performance checks

These results separate model construction, cabinet switching and playback. All timing data comes from one Ryzen 5 3600 running Windows 11 with MSVC Release x64. I paused local builds while timing. The PC was running a normal desktop session. Results on other hardware will differ.

## Playing through an amp and a cabinet

[Reproduce the headless processor test](processor-bench/README.md) · [All medians and p99](summary.csv) · [Individual passes including worst callbacks](results.csv) · [Output hashes](comparisons.csv) · [Build identities](provenance.json) · [Run parameters](manifest.json)

The host processes a mono DI through a real A2 amp and a fully wet cabinet at 48 kHz. Each of 12 configurations runs three times with five different binaries in rotating order. All 180 renders matched the first baseline of their configuration byte for byte across 111,836,160 samples including warmup, ringing tails, silence, DC and both returns to playing. The test checks the entire mono output. It does not evaluate sound quality by ear.

Times below are microseconds per callback at 64 frames and 4× oversampling. Each figure is the median of three per-run medians from 2,048 callbacks each.

| Workload | Baseline | Filters only | A2 kernels only | Constant input only | All three |
| --- | ---: | ---: | ---: | ---: | ---: |
| Lite, playing | 50.0 | 42.0 | 42.4 | 50.0 | 34.5 |
| Full, playing | 110.4 | 102.3 | 105.8 | 111.8 | 98.3 |
| Lite, settled silence | 49.9 | 42.0 | 42.4 | 25.7 | 17.8 |
| Full, settled silence | 110.5 | 102.4 | 105.9 | 25.7 | 17.8 |

A single callback in the kernel-only Full run at 2× and 64 frames exceeded its 1,333 µs budget, reaching 1,589 µs. No other measured active or settled window exceeded the deadline. The harness includes OS scheduling time. It cannot identify the cause of the outlier or guarantee glitch-free playback. See the slower and faster p99 results in the full tables.

The base is TONE3000 `39e0060` with A2 `69e58b7`. The binaries isolate filters `f229195`, kernels `e6d7bc6` and the adapter `a9efc78`. The subsequent kernel branch commit `eb86337` changes the paired benchmark only. The Windows run used the documented MSVC relink method with DspTests objects. No loader changes enter the playback comparison.

## Setup costs

- [Model loader data](loader.csv) includes construction, JSON parsing and the combined wall time. Compare NeuralAmpModelerCore `98e6836` and `e54e0ae` by building the same optional `bench_load` target with each revision. The source change includes the driver. Supply 120 iterations and the instance count from the CSV. Each process warms up three times. File reads, destruction, host preparation and subsequent audio processing are excluded. Rows marked simd use the TONE3000 A2 adapter. The other rows use Core's stock implementations. Thirty-two engines model the high-cost case of sixteen independent phases and two voices.
- [Audio parity driver](audio.cpp) takes a new output file followed by paths to models. Build it like the loader benchmark. Run with the same model order, flags and toolchain on each side and compare the files. It also checks the five load routes against one another. Across 33 paths including 21 factory preset entries, 364,544 samples per route matched within each engine. Different engines are compared to their own baselines.
- The [old](numbers/ir-switch-before.txt) and [new](numbers/ir-switch-after.txt) cabinet numbers time the full cached switch using the same disabled test in the IR change. Run `DspTests --gtest_also_run_disabled_tests --gtest_filter=SwapFadeTest.DISABLED_CachedIrLoadTime`. The [file and normalization stage](numbers/ir-stage.txt) excludes convolution setup. Use the complete switch figures when estimating a player's wait.
- [Component timings](numbers/) include the paired A2 driver, constant-input batches and oversampler runs in both orders. Single-stage results do not multiply into a whole-application speedup.

Only source, test results and checksums are included. The repository fixtures remain in their original projects.
