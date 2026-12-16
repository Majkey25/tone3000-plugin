# Performance and support summary

In **Plugin Settings**, turn on **Advanced Tools** and scroll to
**Diagnostics**. Choose **Measure for 10 seconds** and play a typical
passage. Use the same passage when comparing settings. The panel only
observes the existing audio meter. It records no audio and changes no
settings.

## Reading the result

- **Load** measures how much of a block's playback time this instance
  spends processing it. For example, 128 samples at 48 kHz allow about
  2.67 ms per block. The displayed buffer is nominal. Hosts may send
  variable block sizes, and the block duration excludes other sources of
  monitoring latency.
- **Last**, **mean** and **sampled peak** describe readings of JUCE's
  smoothed callback meter. It caps the displayed load at 100%. The editor
  samples at up to about 30 Hz, so short spikes can be missed. Each bar
  shows the largest reading in 200 ms. A gap means no fresh reading.
- **Minimum headroom** is 100% minus the sampled peak. Other plugins,
  host processing and scheduling can use that time too.
- **Blocks over budget** counts increases in JUCE's overrun counter
  during the measurement. It can catch individual slow blocks even when
  the sampled peak is low. A slow block alone cannot confirm an audible
  dropout.

If you hear dropouts, try a larger buffer in **System Settings** in the
standalone app or in your host's audio settings. A larger buffer gives
each block more time and increases monitoring latency. Measure again to
check the tradeoff.

The panel ignores repeated callback timestamps. If the host suspends
processing for the entire run, load is unavailable. Use real-time playback
for measurements. A change of sample rate or buffer size, a counter reset
or a long pause in UI updates interrupts the run. Start a fresh measurement
after the change.

## Sharing

Review **Support summary preview** before pressing **Copy Summary**.
The clipboard gets exactly the preview, including the app version, OS
family, plugin format, nominal audio settings and available load results.
Unrecognised formats are shown as unknown. The panel omits account and
device identifiers, project and preset names, paths, timestamps and logs.
Nothing is uploaded. **Copy Logs** is a separate action.

## Verification

Run the [UI testbed](../ui/README.md) with `--selftest` and
`T3K_UI_TEST_FILTER=Performance` to check the sampling logic, invalid and
stale readings, changing settings, the default visibility and the exact
clipboard payload against a mock backend.
