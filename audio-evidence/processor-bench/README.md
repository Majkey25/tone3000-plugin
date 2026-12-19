# TONE3000 processor benchmark

This console host times the headless TONE3000 processor with one mono input and one mono output. It restores an A2 amplifier and a fully wet cabinet through the same cached state helpers as the DSP suite. It uses the repository's `test/files/a2-amp-test.nam`, `test/files/cab-ir-test.wav` and the 96,000 mono float32 samples in `plugin/nam-a2-engine/test/golden_input.raw`. The scripts include no model or audio assets.

## Build

Start with TONE3000 `39e0060` and its initialized submodules, including nam-a2-engine `69e58b7`. Use the project's normal desktop build dependencies, C++20 and Python 3.10 or later. Keep the same compiler, build type, flags and assets across revisions. From each checkout, configure the optional target with the absolute path to this directory.

```sh
cmake -S . -B build-bench -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PROJECT_TONE3000_INCLUDE=/path/to/processor-bench/benchmark.cmake
cmake --build build-bench --target ProcessorBench --config Release
```

The CMake hook reuses the processor sources, JUCE modules, GoogleTest helpers and whole-archive NAM link recipe of `DspTests`. The host supplies its own application data directory instead of linking `AppData.cpp`. The runner creates a fresh working directory per render and redirects temporary files and logging there.

## Run

Pass the executable for each revision. The first is the baseline. Select an available logical processor on Windows or Linux, within the current processor group on Windows. Use `--core -1` for explicitly unpinned runs, including macOS. Leave other intensive work idle during timing runs.

```sh
python processor-bench/run.py --core 2 --out results \
  --input plugin/nam-a2-engine/test/golden_input.raw \
  --variants base=/path/to/base/ProcessorBench candidate=/path/to/candidate/ProcessorBench
```

With Ninja, look in `build-bench/ProcessorBench_artefacts/Release` for `ProcessorBench` or `ProcessorBench.exe`. Use a new results directory every time. The runner checks the input digest, launches one process at a time, and rotates variant order across cases and repetitions.

The default suite uses 48 kHz, 64 and 128 samples per callback, 1×, 2× and 4× oversampling, A2 Lite and Full, and three repetitions. Each steady window contains 2,048 callbacks. Add `--rates 48000 44100` to exercise the sample-rate boundary. The 44.1 kHz case feeds the same sample sequence at the host rate. For a smoke test, add `--frames 64 --tiers lite --factors 1 --blocks 100 --repeat 1`.

## Measurement and validation

The host disables multi-core processing and the noise gate, sets the A2 size explicitly, and waits for both blocks and the edit fade. It verifies the A2 factory registration, engine voice count, loaded blocks, wet mixes, selected size and effective chain rate. Only the callback thread is pinned. Each timed interval surrounds a single `processBlock` call. Input filling, copying output, validation and file I/O happen outside those intervals.

Each render plays one continuous sequence with no processor reset between phases. Durations round up to whole host blocks.

1. Warm up on the input for one second, then measure active playback, looping the fixture.
2. Feed exact digital zeros for 2.25 seconds, then measure settled silence.
3. Resume playback for 250 ms, apply +0.125 DC for one second, then resume playback for another 250 ms.

Every sample must be finite. Active and resumed playback must reach a peak of 0.001 and an AC RMS of 0.0001, with no 50 ms stretch of flat callbacks. Settled silence must stay at or below 0.0001 peak. The runner compares every output byte with the first baseline render for that case, including warmup, decay, transitions and later baseline repetitions. A mismatch or failed signal check returns a nonzero exit code.

- `manifest.json` records the suite settings, machine, callback affinity and binary and input digests.
- `comparisons.csv` records the kernel, sample count, audio digest, bit comparison and first differing sample, indexed from zero.
- `results.csv` records nearest-rank p50 and p99 wall times in microseconds, maximum time, callbacks over the host budget, peak and AC RMS for every phase and repetition.
- `summary.csv` reports the median of each run's p50 and p99 for active and silent windows. Negative changes indicate shorter callback times relative to the baseline. Check the per-run spread before attributing changes to code.
- Per-render directories contain mono little-endian `output.f32`, `callbacks.csv`, the reported SIMD kernel and the local log.

These results describe an offline, single-threaded chain. They do not measure DAW scheduling, audio device latency, multi-core scaling or startup time.

## Faster relinking on Windows

For an existing MSVC/Ninja Release build, enable `CMAKE_EXPORT_COMPILE_COMMANDS` and build `DspTests`. Use an x64 Visual Studio developer shell with the same compiler environment. Keep the original include paths and build directory available. The following commands assume the scripts are in the current directory and the baseline checkout is its parent.

```bat
set BUILD=..\build
set DB=%BUILD%\compile_commands.json
set NAM=%BUILD%\plugin\NAM.lib
set OBJ=%BUILD%\test\CMakeFiles\DspTests.dir
set GTEST=%BUILD%\lib\gtest.lib
python relink_msvc.py --db %DB% --source .. --objects %OBJ% --nam %NAM% --gtest %GTEST% --exe base.exe
python variants_msvc.py --db %DB% --baseline %NAM% --engine ..\a2-source --out a2.lib
python variants_msvc.py --db %DB% --baseline %NAM% --adapter ..\adapter-source --out steady.lib
python variants_msvc.py --db %DB% --baseline %NAM% --reuse --engine a2-objects --adapter steady-objects --out combined.lib
python relink_msvc.py --db %DB% --source .. --objects %OBJ% --nam a2.lib --gtest %GTEST% --driver base.obj --exe a2.exe
python relink_msvc.py --db %DB% --source .. --objects %OBJ% --nam steady.lib --gtest %GTEST% --driver base.obj --exe steady.exe
```

Here `a2-source` and `adapter-source` are separate nam-a2-engine source trees. The archive helper replaces the two SIMD C objects or the adapter C++ object and verifies the member list. Reuse a driver object only for the same processor headers and ABI. For a processor change, rebuild `DspTests` in a matching checkout and pass its source, compiler database and object directory. Link the baseline NAM archive for the independent processor comparison, then relink the same driver and processor objects with `combined.lib` for the combined comparison.
