# Experimental hybrid reverb tail

The benchmark uses the plugin's `IrTail.h`, including its worker, ring
buffers and fallback. The standalone CMake target changes only the
convolver type into a template argument in a generated header. It does
not change any installed plugin or the production build.

The reference uses the same JUCE non-uniform 8192-sample head setting as
`ProcessorModelLoader.cpp`. The candidate keeps the first 2048 taps of
the **tail** on JUCE at zero latency. The rest starts 2048 samples later
by construction. Blood computes those taps with overlap-save convolution,
one radix-2 pass and five radix-4 passes. It distributes old partitions
over 16 calls. A mono impulse shares its spectrum between independent left
and right histories. Both backends keep the worker's original 1024-sample
offset. The main IR head is outside this comparison.

## Reproduce

Use a native Linux x86-64 or arm64 machine, Blood 0.0.23 on PATH, CMake,
Ninja and a JUCE 9.0.7 checkout. From the repository root, run

```sh
(cd experimental/blood/reverb && blood pkg fetch)
export CC=clang-18 CXX=clang++-18 BLOOD_CC=clang-18
cmake -G Ninja -S experimental/blood/reverb -B build-reverb \
  -DJUCE_SOURCE_DIR=/path/to/JUCE -DCMAKE_BUILD_TYPE=Release \
  "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -march=native -DNDEBUG"
cmake --build build-reverb --parallel 3
ctest --test-dir build-reverb -V
```

Record CPU and compiler versions. Repeat the last step three times. Report
the median per configuration and flag any slower runs. The C++ target
disables floating-point contraction to keep rounding consistent. Blood
uses `--release --opt 3`.

Each run measures 20 pairs in alternating order. Each side resets and
warms up, times 256 blocks together, then times 256 blocks individually.
The CSV fields after `RESULT` are case, Hz, frames, median batch time per
block (reference, candidate), individual p50 and p99 (same order), median,
p10 and p90 of paired reference/candidate ratios, and two output checksums.
Times are in nanoseconds. A ratio above 1 favors the candidate.

## Scope

- The test runs deterministic dense synthetic tails of 1, 2, 4 and 8 seconds
  at 48 kHz. It checks mono, stereo and stereo through one mono kernel.
  A unit impulse must recover every tap at the same offset, including
  the first, the join and the last partial partition. The error limits
  are 2e-6 for impulse recovery and 2e-5 against JUCE for the wet output.
- Correctness uses threaded and synchronous modes, resets and changing
  blocks from 1 to 512 frames. Timing uses synchronous 128-frame calls
  including copies, accumulation and fallback, so the calling thread pays
  for both convolvers. Some calls only touch the rings. Use batch times
  and p99 together. The test does not measure live scheduling or host CPU.
- Each late spectrum or history holds 4096 floats per 2048-tap partition.
  There is one spectrum per IR channel and two histories. This excludes
  the JUCE prefix, the plan, scratch, rings and library overhead.
  This experiment makes no claim of reduced memory or proven host safety.
  The harness fails immediately on a runtime error.

## Blood verification

The exports declare a zero heap-allocation budget in Blood.
The package grants no host capabilities. The C boundary permits only
the named exports. Inside the boundary typed failures carry input errors.
The wrapper maps failures to zero for C++. The version-matched `verify`
library is pinned in `package.lock` as a test-only dependency.

```sh
cd experimental/blood/reverb
blood pkg fetch
blood check
blood lint
BLOOD_NO_VERDICT_CACHE=1 blood test --release --guard
git diff --exit-code -- package.blood package.lock
```

A generated property checks 256 partition counts and cursors. A separate
test recovers the first and last impulse taps across a two-partition
history wrap. These checks do not prove host ABI safety, runtime
allocation behavior or real-time scheduling guarantees.
