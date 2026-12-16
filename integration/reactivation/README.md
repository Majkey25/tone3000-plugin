# Replaying the same phrase after VST3 reactivation

[Host compatibility](../host.md) · [Raw results](results.csv) · [Host source](restart-host.cpp) · [Input samples](phrase.f32)

A DAW can deactivate and reactivate an insert without changing the sample rate or maximum block size. A resampler that carries its old read position into the next activation can produce a slightly different waveform on each pass.

The Windows x64 test loads the [Release build of #396 at deb6ad2](https://github.com/Majkey25/tone3000-plugin/commit/deb6ad232d4485e15d92672fbbcc973d66f3d840) through the VST3 SDK. It creates the component and controller once, connects them and keeps the same instance for all 140 renders. The default empty rig isolates the host boundary. It opens no device or editor.

**All 70 pairs matched sample for sample.** All outputs were finite and had a peak above 0.0001. Reported latency stayed constant within each pair.

| Rate | Reported samples | Pairs | Largest absolute difference |
| ---: | ---: | ---: | ---: |
| 22,050 Hz | 22 | 10 | 0 |
| 32,000 Hz | 26 | 10 | 0 |
| 44,100 Hz | 29 | 10 | 0 |
| 48,000 Hz | 0 | 10 | 0 |
| 88,200 Hz | 42 | 10 | 0 |
| 96,000 Hz | 45 | 10 | 0 |
| 192,000 Hz | 75 | 10 | 0 |

## What a row means

Each row compares a pair of activations at the same rate and channel count. Both passes feed 8,192 silent frames followed by the same 49,157 synthetic samples. Stereo sends the phrase to both channels. The host compares every output sample for the phrase on every channel, including the first sample after silence. It then stops processing and deactivates the component.

A buffer value of 16, 64, 127 or 512 means a fixed callback size, shortened at the silence boundary and the end. A zero in this CSV denotes the repeating pattern 1, 17, 127, 3, 257, 64, 512 under a declared maximum of 512. The separate processor tests also exercise a missing size hint. The input file contains little-endian 32-bit floats at unity gain. The host uses the same sample sequence at every rate, so its physical duration varies.

The latency column comes from the plugin. The [pulse measurements](../latency.csv) check actual signal timing separately. This test measures repeatability and cannot establish live CPU headroom, acoustic latency or the behaviour of a particular DAW.

## Reproduce on Windows

1. Build the x64 Release VST3 with the project's pinned JUCE checkout. Use a disposable user profile with default preferences. The recorded build redirected JUCE's user folders to a temporary directory. The host itself does not change those paths.
2. Save the host source and input samples together. Open an x64 Visual Studio developer PowerShell there. Set the checkout and plugin paths to your local build.
3. Compile against JUCE's bundled VST3 interfaces and pass the absolute path to the inner module. Use a trusted build you compiled locally.

~~~powershell
$repo = 'C:\src\tone3000-plugin'
$sdk = Join-Path $repo 'libs\juce\modules\juce_audio_processors_headless\format_types\VST3_SDK'
$release = Join-Path $repo 'build\plugin\TONE3000_artefacts\Release'
$module = Join-Path $release 'VST3\TONE3000.vst3\Contents\x86_64-win\TONE3000.vst3'
cl.exe /nologo /EHsc /std:c++20 /O2 "/I$sdk" restart-host.cpp /Fe:restart-host.exe /link ole32.lib
if ($LASTEXITCODE) { throw 'Host build failed' }
& .\restart-host.exe $module | Set-Content -Encoding ascii replay.csv
if ($LASTEXITCODE) { throw 'Host check failed' }
Import-Csv replay.csv | Group-Object max_delta
~~~

A successful run ends with **Clean shutdown PASS** on stderr and 70 rows with zero maximum difference. Compare pairs within the same build. Different compilers or CPU instructions can change the absolute peaks.
