# Experimental Blood tuner

The opt-in period search runs on the message thread when the tuner needs
a fresh reading. The original C++ detector remains the default. The audio
thread still writes samples to the same ring. The change leaves the display,
thresholds, decimation, interpolation, cache lifetime and state unchanged.

## Try it on native Linux x86-64 or arm64

Use the usual plugin build instructions and add
`-DT3K_EXPERIMENTAL_BLOOD_TUNER=ON` at configure time. Install Blood
0.0.23 on PATH first. Before the first build, run
`(cd experimental/blood/tuner && blood pkg fetch)` from the repository root
to resolve the pinned test package. The runtime has a private prefix. The
plugin and DspTests link the generated static archive. Omit the option
with a fresh build directory to build without the compiler or runtime.

The archive is built with `BLOOD_CPU=generic`. This avoids requiring AVX2
on every x86-64 machine that loads the experimental plugin. The build host
still needs a CPU that can run the Blood compiler.

## Run the standalone comparison

Use a JUCE 9.0.7 checkout. From the repository root, run

```sh
(cd experimental/blood/tuner && blood pkg fetch)
export CC=clang-18 CXX=clang++-18 BLOOD_CC=clang-18
cmake -G Ninja -S experimental/blood/tuner -B build-tuner \
  -DJUCE_SOURCE_DIR=/path/to/JUCE -DCMAKE_BUILD_TYPE=Release \
  "-DCMAKE_CXX_FLAGS_RELEASE=-O3 -march=native -DNDEBUG"
cmake --build build-tuner --target TunerBloodBench
build-tuner/TunerBloodBench
```

The test builds the detector twice and forces an uncached analysis per
simulated 30 Hz UI tick. It compares frequency, confidence and level on
tones, a sweep, harmonics, noise, DC, a quiet tone and silence at six
rates. A separate fault injection clears the scratch array and returns
zero to exercise C++ recovery. During normal measurement a zero return
aborts the comparison.

Blood computes differences for 32 adjacent lags at once and stops at
the first qualifying minimum. It preserves the double-precision sum order
for each lag. It needs about 17 kB of local numeric scratch plus runtime
and compiler stack usage. One extra lag supports interpolation.

Each run measures 20 pairs in alternating order. Each side resets and
warms up, times 256 blocks together, then times 256 blocks individually.
The CSV fields after `RESULT` are case, Hz, frames, median batch time per
block (reference, candidate), individual p50 and p99 (same order), median,
p10 and p90 of paired reference/candidate ratios, and two output checksums.
Times are in nanoseconds. A ratio above 1 favors the candidate.

A block here is a fresh detector reading, including the ring write and
JUCE result object. Warm-up, display drawing and idle ticks are excluded.
Measure on the same machine and repeat the executable at least three times.
Do not infer a change to the audio buffer deadline or the overall plugin CPU
percentage from the detector speedup.

## Blood verification

The exported kernels declare a zero heap-allocation budget in Blood.
The package grants no host capabilities. The C boundary permits only
the named exports. Inside the boundary typed failures carry input errors.
The wrapper maps failures to zero for C++. The version-matched `verify`
library is pinned in `package.lock` as a test-only dependency.

```sh
cd experimental/blood/tuner
blood pkg fetch
blood check
blood lint
BLOOD_NO_VERDICT_CACHE=1 blood test --release --guard
git diff --exit-code -- package.blood package.lock
```

The tests check invalid ranges, an all-zero window and 64 generated
periodic signals, including a minimum at the last allowed lag. These checks do not prove host ABI safety, runtime
allocation behavior or real-time scheduling guarantees.
