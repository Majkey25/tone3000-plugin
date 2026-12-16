# CLAP export restart test

[Issue #251](https://github.com/tone-3000/tone3000-plugin/issues/251) reports
an export stall in Bitwig Studio. This probe hosts the built CLAP binary
directly. It exercises the plugin side of a possible export sequence. It
doesn't run Bitwig, encode FLAC, load a model or simulate a real-time deadline.

## Run

Use a disposable test profile. The runner sets a temporary working directory,
`HOME` and `XDG_CONFIG_HOME`. Native macOS and Windows user folders can still
point to the logged-in user's settings and logs.

From the repository root, build the plugin with CLAP enabled. These commands
assume a Release build in `release-build`. Adapt the artifact path if needed.
The host only needs the headers fetched by the plugin's CMake configure.

Windows, in a Visual Studio developer PowerShell session

```powershell
cmake --build release-build --config Release --target TONE3000_CLAP
cl /nologo /std:c++20 /EHsc /O2 /I libs/clap-juce-extensions/clap-libs/clap/include test/e2e/clap_restart.cpp /Forelease-build/clap_restart.obj /Ferelease-build/clap_restart.exe user32.lib
python test/e2e/clap_restart.py release-build/clap_restart.exe release-build/plugin/TONE3000_artefacts/Release/CLAP/TONE3000.clap
```

Linux or macOS

```sh
cmake --build release-build --config Release --target TONE3000_CLAP
if [ "$(uname)" = Darwin ]; then
    c++ -std=c++20 -O2 -Ilibs/clap-juce-extensions/clap-libs/clap/include test/e2e/clap_restart.cpp -framework CoreFoundation -o release-build/clap_restart
else
    c++ -std=c++20 -O2 -Ilibs/clap-juce-extensions/clap-libs/clap/include test/e2e/clap_restart.cpp -pthread -ldl -o release-build/clap_restart
fi
python3 test/e2e/clap_restart.py release-build/clap_restart release-build/plugin/TONE3000_artefacts/Release/CLAP/TONE3000.clap
```

## Coverage

The host keeps one stereo instance at 48 kHz. It measures the default chain
at unity, saves a state at −6 dB, changes the level back to unity and reloads
the saved state. Eight round trips switch from real-time mode (512 frames)
to offline mode (alternating 512 and 2048 frames) and back. Each activation
includes two start/process/stop passes on an audio thread. The main thread
services CLAP callbacks, changes render mode and deactivates the instance.

The probe checks for successful calls, finite samples on both channels,
non-silent output, the restored parameter and the measured gain within
0.1 dB. It logs plugin restart requests for diagnosis. The host initiates
each transition itself. CLAP has no separate “ready to restart” callback.

The runner requires exit code zero and a final `PASS clap_restart` marker.
It kills a stuck probe after 60 seconds by default. Set `--timeout SECONDS`
for slower machines. The last printed phase helps locate a stall. To verify
the original report, repeat the 24-bit FLAC export in Bitwig itself and
check that playback resumes after export.
