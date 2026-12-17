# Editor refresh and keyboard focus

[Full run before](main.mp4) · [Full run after](updated.mp4) · [Windows checks](https://github.com/Majkey25/tone3000-plugin/actions/runs/49800232213/job/153430172530)

**For players** · Open a tone with a long description. Tab to **More**, press Enter, then press Enter again. Focus now follows the button as it moves down the text and changes to **Less**. Refreshing a chain with the same cover art also keeps the existing painted image.

**For reviewers** · The change to the test runner is separate from the editor changes. Consecutive scenarios can share a native window. Each still gets its own editor, backend and test fixture. Some scenarios deliberately dismiss the window, change focus or switch the entire screen.

![An excerpt of the Windows UI tests](editor.gif)

## What Windows reported

| Windows event | Upstream | Updated |
| --- | ---: | ---: |
| Window shown | 76 | 10 |
| Window hidden | 75 | 10 |
| Window location or size changed | 186 | 10 |
| Distinct window handles observed | 74 | 2 |

These counts come from a WinEvent hook filtered to the test process and top-level windows at least 180 × 120 pixels. A notification can reflect a layout update at the same location. Counts vary with scheduling. They measure window activity in the test runner. They cannot tell us the frame rate of a plugin in a DAW.

## What the videos show

The videos cover the complete Windows Release test suites on [upstream](https://github.com/tone-3000/tone3000-plugin/commit/39e00606870ef0532c8020a029fde9e1d922106f) and [the patch](https://github.com/Majkey25/tone3000-plugin/commit/ff92a900168d412817fc1bc307958bed8a094b82). The recording build samples the visible JUCE document window at its screen position on a neutral canvas. Grey intervals mean no document window was available to draw. No other applications or desktop pixels are included.

The recorder targets 16 frames per second. It runs on the message thread, so slow tests can hold a frame. Video timestamps follow the run's elapsed time. The movies show the scenario changes but can miss a flash between samples. Recording code stays outside the patch. The two suites ran separately and include different numbers of tests, so their durations are not a benchmark.

## Checks

| Check | Result |
| --- | --- |
| Activate More and Less by keyboard | The old panel loses focus. The new panel passes 7 assertions. |
| Refresh an unchanged tile | The old tile paints twice. The new tile paints once. Changing the image still invalidates it. |
| Uninstrumented Windows Release | 295 editor groups passed locally and in CI. CI also passed 376 processor tests. |
| Capture comparison | 113 of 126 initial PNGs were byte-identical. The other captures include spinners and asynchronously loaded content. |
| Full recordings | Upstream passed 293 groups. The final patch passed 295. |

The testbed reported a nonzero mismatch rounded to two decimal places for four scenarios. On a second capture of those four, the two larger differences in the browser error screen and signed-out tone information disappeared. The loading and MIDI Learn captures include moving indicators.

Two earlier recording runs failed. One missed several simulated mouse gestures. The other still showed a knob readout at the end of the release test. The complete rerun shown here passed using the same recording binary and unchanged assertions. The exact cause of those intermittent failures is unresolved.

## Reproduce

Build **UiTestbed** with `T3K_BUILD_UI_TESTBED=ON` on both revisions. Use the same display scale. Run `UiTestbed --selftest` on each revision, then capture both sets to separate directories. To narrow down the regression, set `T3K_UI_TEST_FILTER` to `Tone Info keyboard` or `ToneImage`.

```sh
# In the upstream build
UiTestbed --capture /tmp/tone-before
# In the updated build
UiTestbed --capture /tmp/tone-after --ref /tmp/tone-before
```

[Editor change](https://github.com/Majkey25/tone3000-plugin/commit/a724394) · [Window reuse in the test runner](https://github.com/Majkey25/tone3000-plugin/commit/5828526) · [Visible tile test](https://github.com/Majkey25/tone3000-plugin/commit/ff92a90)

## Running a single editor test

On Windows Release at `ff92a90`, running **Knob readout** alone could stop the test process before it printed a result. The fixture called `expect` before `beginTest`. JUCE then had no current result for the assertion. During a full run the previous case could receive the fixture's checks instead.

The [test-only follow-up](https://github.com/Majkey25/tone3000-plugin/commit/916f79c917a96cad1345e08a87939a75ba2494ca) moves the first existing test name above the setup checks. It leaves the controls, assertions and number of test groups unchanged. The videos and event counts above are from the preceding revision.

| Standalone filter | Groups passed after the move |
| --- | ---: |
| Pointer leaves focus alone | 4 |
| Settings keyboard | 4 |
| Touch scroll | 2 |
| Preset reorder | 3 |
| Chain cross-lane drag | 3 |
| Block size toggle | 3 |
| Knob readout | 2 |
| Accessibility settings | 6 |

Each filter ran in a separate process. All eight stopped before reporting any test result on the earlier revision. **Knob readout** exited with `0xC0000005`. To check a single case in a POSIX shell, run `T3K_UI_TEST_FILTER="Knob readout" UiTestbed --selftest`. Remove the filter for the full suite.

The full Windows Release run then passed all 295 groups on the same binary.

On [macOS 15 with Apple Silicon](https://github.com/Majkey25/tone3000-plugin/actions/runs/50080831678/job/154400812175), `916f79c` also passed the eight filtered runs covering 27 groups. The full suite passed 2,602 assertions in 295 groups.
