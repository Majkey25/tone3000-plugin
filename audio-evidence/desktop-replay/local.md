# Isolating A2 preparation on a Ryzen 5 3600

This check uses the [desktop kernels at 69e58b7](https://github.com/tone-3000/nam-a2-engine/tree/69e58b70d9c1bbc76befe88be1ecf23bf3603db3/engines/simd) that TONE3000 already links. It compares two ways of preparing the same engine for silence. It cannot measure a change from A2 PR 12, which leaves this code unchanged.

| Windows x64, MSVC | Tier | Explicit 6,347 silent samples | Existing direct prewarm | Peak absolute difference |
|---|---|---:|---:|---:|
| [AVX2 + FMA](local.csv) | Lite | 550.10 µs | 2.50 µs | 1.18 × 10⁻⁶ or less |
| AVX2 + FMA | Full | 2,003.65 µs | 12.00 µs | 8.65 × 10⁻⁷ or less |
| [SSE2 only](sse2.csv) | Lite | 895.65 µs | 2.85 µs | 0 |
| SSE2 only | Full | 6,073.95 µs | 22.05 µs | 0 |

Each entry is the median of eight model medians per tier. The set contains 14 captures and both bundled weight files. The [driver](host-prewarm.cpp) compares two instances per file. Three warm-up pairs precede 21 measured pairs in alternating order. Each pass starts with history from the previous signal. One path feeds silence in blocks of 64 plus the final partial block. The other computes the settled state directly. The timer excludes file parsing, weight loading, state allocation and rendering the verification signal. Wall time includes any scheduling delays.

After each preparation the driver plays 8,192 samples from the A2 test fixture with a 0.25 impulse replacing sample zero. The CSV includes the last pair's count of differing float representations and the worst numerical difference across all pairs. The AVX2 + FMA path has small rounding differences against explicit silence. The SSE2 comparison returned zero numerical difference. These observations concern the two methods on the **same desktop revision**.

A second run on the same Windows machine confirmed the kernel dispatch for both Lite and Full. The driver reported `avx2+fma / avx2+fma` for the default build and `sse2 / sse2` for the restricted build. All 32 peak errors and final difference counts matched the original CSVs. The tables use the original timings.

## Reproduce on Windows

From a Visual Studio x64 developer prompt with the engine checkout in `a2` and the driver alongside that folder, build with the following commands. Add `/DNAM_A2_SIMD_X86_LEVEL=0` to the compiler invocation for the SSE2 run.

```bat
set S=a2\engines\simd
cl.exe /nologo /O2 /fp:precise /EHsc /std:c++20 /utf-8 /I%S%\a2lite /I%S%\a2full /Ia2\namb host-prewarm.cpp %S%\a2lite\nam_a2lite.c %S%\a2full\nam_a2full.c a2\namb\namb_reader.c /Fe:local.exe
```

From PowerShell in the same folder, supply the bundled models in order.

```powershell
$files = Get-ChildItem 'a2\test\captures\*.namb','a2\weights\*.namb' | ForEach-Object { (Resolve-Path -Relative $_.FullName).Substring(2) }
.\local.exe a2\test\golden_input.raw $files
```
