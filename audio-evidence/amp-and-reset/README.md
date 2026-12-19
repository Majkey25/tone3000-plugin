# Two independent audio checks

## [A2 #12](https://github.com/tone-3000/nam-a2-engine/pull/12) · Embedded startup

The [emulator run](https://github.com/Majkey25/tone3000-plugin/actions/runs/50492115428/job/155796793612) compares `69e58b7` with `7335f49`. Its [workflow](https://github.com/Majkey25/tone3000-plugin/blob/bb443b115df3bda5cba90b1f7ba96c7feffba7d4/.github/workflows/m7.yml) records the compiler, test inputs, emulator and instruction counter. With zero input frames the counter includes model validation, CRC, loading, reset and initialization. At 8,192 frames it separately compares the rendered audio bytes. All three kernel configurations matched with 16-frame, 48-frame and variable blocks. Each ELF used 360 more bytes of code and the same amount of static data. Physical M7 timing and power use remain open.

[Windows measurements](reset-windows.csv) isolate reset and initialization in a different experiment. I used an MSVC x64 Release build with precise floating point. Each entry gives the average microseconds per reset and the number of calls in that trial. Across eight files per tier, median reset time fell from 6,216.912 to 9.676 μs for Lite and from 41,500 to 15.988 μs for Full. Slow resets produced very few observations in the 100 ms timer window, particularly on Full. The last two columns report an extra Lite b16 run on the new code only. Neither experiment measures continuous audio processing.

To repeat the host check, put the original and updated A2 trees in adjacent directories named `base` and `a2`. From a VS x64 developer PowerShell, compile the same new [prewarm driver](https://github.com/Majkey25/nam-a2-engine/blob/7335f49979141ce13909dd859b389d2ad04be1e8/bench/cortex-m7/prewarm.c) against each tree. The driver starts with nonzero history. It compares 8,192 frames after a reset against a literal silent pre-roll and fails on non-finite or unequal samples.

```powershell
$files = Get-ChildItem 'a2/test/captures/*.namb','a2/weights/*.namb' | Sort-Object FullName
foreach ($root in @('base','a2')) {
    $lite = "$root/engines/cortex-m7/a2lite"
    $full = "$root/engines/cortex-m7/a2full"
    cl.exe /nologo /std:c11 /O2 /fp:precise /D_CRT_SECURE_NO_WARNINGS /Drestrict=__restrict `
        "/I$root/example" "/I$root/namb" "/I$lite" "/I$full" a2/bench/cortex-m7/prewarm.c `
        "$root/example/a2_engine.c" "$root/namb/namb_reader.c" "$lite/nam_a2lite.c" "$full/nam_a2full.c" "/Fe$root.exe"
    if ($LASTEXITCODE) { throw 'Build failed' }
    & ".\$root.exe" $files.FullName
    if ($LASTEXITCODE) { throw 'Audio comparison failed' }
}
```

I also tested whether this patch applies alongside the steady-input and SIMD changes. In a clone of the A2 fork, both merge orders produced tree `e00f4a201335ed40bb7708f919e7b4c5221420c2`. This is a source merge check. The measurements above use the isolated change.

```sh
one=$(git merge-tree --write-tree 7335f49 a9efc78)
two=$(git merge-tree --write-tree 7335f49 eb86337)
git merge-tree --write-tree --merge-base=69e58b7 "$one" eb86337
git merge-tree --write-tree --merge-base=69e58b7 "$two" a9efc78
```

## [TONE3000 #421](https://github.com/tone-3000/tone3000-plugin/pull/421) · Dynamic Amp

[Windows local](drive-windows.csv) · [Ubuntu 24.04](drive-linux.csv) · [macOS 15](drive-macos.csv) · [Source and assertions](https://github.com/Majkey25/tone3000-plugin/blob/8c589899f1f8786e87f3a5e6c04c31a976c35f87/test/src/dynamic_amp_tests.cpp) · [Desktop logs](https://github.com/Majkey25/tone3000-plugin/actions/runs/50495697960)

These builds use the plug-in's existing A2 dependency. Run `DspTests --gtest_filter=DynamicAmpTest.RecoversHiddenInputDriveOnBothTiersAndPreservesEndpoints` on `8c58989`. The two endpoints scale a single real A2 fixture's input weights by 0.5 and 2. At normalized position p, a separate render with a factor of 2^(2p − 1) supplies the target. Each row uses 12,000 mono samples of identical seeded noise. Values are the RMS of the error divided by the RMS of the target.

The inputs model an exact drive relationship. At the endpoints there is no error. At the midpoint the reference is the original model. Near either end the drive adjustment deliberately tapers off and the error increases. Both tiers improved over blending alone at every measured interior position. This test cannot establish how well an arbitrary pair of real amplifier recordings matches, or reconstruct unrecorded tone controls.

### Timing check on macOS 15 arm64

One [macOS run](https://github.com/Majkey25/tone3000-plugin/actions/runs/50495697960/job/155807863433#step:7:789) failed the existing single-capture NAM timing test. The fastest of three measurements was 6.53 ms with a host limit of 64 frames and 15.78 ms with a limit of 4,096. Both process a second of audio in 64-frame callbacks. Their ratio exceeded the 2× test limit. All other processor tests and the native UI suite passed.

On a [fresh runner](https://github.com/Majkey25/tone3000-plugin/actions/runs/50497247212/job/155812529312), the unmodified PR passed all 397 processor tests. I then added the same timing print to both revisions and alternated their execution order on that runner. [All 16 pairs of timings](mac-block-size.csv) appear in execution order. Each comparison kept the original assertion.

| Revision | Timing passes | Median of ratios | Audio passes |
| --- | ---: | ---: | ---: |
| Main `39e0060` | 7/8 | 0.955 | 8/8 |
| PR `8c58989` | 8/8 | 0.984 | 8/8 |

The comparison job is red because the fifth main run reached 2.068×. The threshold can also fail on main. These noisy measurements cannot establish a CPU speedup or rule out a small slowdown. The [driver](https://github.com/Majkey25/tone3000-plugin/blob/ef43f0f8064f91ba43995461f069263f3c3f9678/.github/workflows/nam-size.yml) verifies that the test source and NAM engine header match before instrumentation.

### Testing with the preceding desktop integration

I merged the new Dynamic Amp head into the [prior nine-PR example](https://github.com/Majkey25/tone3000-plugin/tree/93c501a396926d8de1e48a52c24cf31e00c9c167) in a temporary checkout. The merge produced tree `fa385b0010a886ebe648b84f73721cad7e1e77a3` without manual edits. This checks the update against the earlier conflict resolutions. It does not imply that every original pair of PRs merges cleanly. The [earlier integration notes](../compatibility.md) describe their overlaps.

Windows Release passed all 441 regular processor tests and 327 UI groups. I separately enabled the timing benchmark, which is disabled by default. It passed. After three warmups it recorded 31 cached switches per file in this combined build.

| Fixture | Median | 90th percentile |
| --- | ---: | ---: |
| Cabinet 1 | 4.213 ms | 10.534 ms |
| Cabinet 2 | 3.690 ms | 7.041 ms |
| Mono reverb | 25.017 ms | 27.628 ms |
| Stereo reverb | 51.527 ms | 54.487 ms |

These timings are a separate observation on the integration build. See [#427](https://github.com/tone-3000/tone3000-plugin/pull/427) for the controlled before and after comparison.

Here is a way to reproduce the source tree from a clone of the fork with both branches fetched. Use a clean checkout in a Visual Studio x64 developer PowerShell with Ninja available.

```powershell
$env:CL = "/utf-8 /bigobj /Zc:__cplusplus"
$env:T3K_UPDATE_NOTICE = "0"
$env:T3K_API_DOMAIN = "http://127.0.0.1:1"
git switch --detach 93c501a396926d8de1e48a52c24cf31e00c9c167
git merge --no-ff --no-commit 8c589899f1f8786e87f3a5e6c04c31a976c35f87
git write-tree
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_AAX=OFF -DT3K_BUILD_UI_TESTBED=ON
cmake --build build --parallel 3 --target DspTests UiTestbed
build/test/DspTests_artefacts/Release/DspTests.exe
ctest --test-dir build/plugin/ui/testbed --verbose --no-tests=error --timeout 400
build/test/DspTests_artefacts/Release/DspTests.exe --gtest_also_run_disabled_tests --gtest_filter=SwapFadeTest.DISABLED_CachedIrLoadTime
```
