# Updating TONE3000 without leaving a session

[16-second video](workflow.mp4) · [Player and release guide](https://github.com/Majkey25/tone3000-plugin/blob/513bbd902cf22d2d288b78f9a0159d420bbb707f/plugin/docs/updates.md) · [Check results](checks.txt) · [All contributions](../README.md)

**For a quiet session**, choose **Don't show again**. New versions still appear in **Plugin Settings**. **Show Update Notices** brings the pop-ups back. To stop scheduled checks too, turn off **Check for Updates**. **Check now** still works.

[![Download an update, hide future notices, find the installer in Settings and review both opt-ins](workflow.gif)](workflow.mp4)

## Follow the controls

| Step | What to look for |
| --- | --- |
| [1. Update available](01-offer.png) | Close or Escape gives you a day. Choose 7 or 30 days for a longer break. A reminder also postpones automatic downloads and setup. |
| [2. Download](02-download.png) | Cancel stops the transfer. Continue playing closes the notice and lets the transfer finish. |
| [3. Verified](03-ready.png) | **Install and quit** appears only after verification. Save your work and close your DAW first. |
| [4. Back to the rig](04-playing.png) | In this walkthrough I used **Don't show again**. The notice closes and the verified package stays available for this session. |
| [5. Quiet updates](05-quiet.png) | Checks are on. Notices and automatic downloads are off. The installer remains accessible. |
| [6. Restore notices](06-notices.png) | Enable notifications for future checks without opening another pop-up over Settings. |
| [7. Automatic download](07-download.png) | This reveals a separate **Install on Quit** switch, initially off. |
| [8. Automatic setup](08-opt-in.png) | When enabled, a verified automatic download can run setup at normal standalone exit. The manual download in this walkthrough still requires a click. Windows can ask for approval. |

## What ran

The Windows x64 Release UI testbed rendered the actual update notice and settings from [513bbd9](https://github.com/Majkey25/tone3000-plugin/blob/513bbd902cf22d2d288b78f9a0159d420bbb707f/plugin/ui/views/modals/UpdateNotice.cpp). An isolated scenario supplied an empty rig, in-memory preferences, local version 0.0.13 and a recorded response from the TONE3000 version service. The [production downloader](https://github.com/Majkey25/tone3000-plugin/blob/513bbd902cf22d2d288b78f9a0159d420bbb707f/plugin/ui/services/UpdateInstaller.cpp) fetched and verified the [official 0.0.14 release](https://github.com/tone-3000/tone3000-plugin/releases/tag/v0.0.14). The eight 2× captures are held for two seconds each. Download time is compressed.

The walkthrough stopped before launching setup. The exit check confirmed that a manual download stayed manual after enabling automatic installation. The separate UI self-tests use local responses and a test launcher. To reproduce the network check without starting setup, run `UiTestbed --verify-update 0.0.14` on Windows x64. See the [disposable Windows checklist](https://github.com/Majkey25/tone3000-plugin/blob/513bbd902cf22d2d288b78f9a0159d420bbb707f/plugin/docs/updates.md#reproduce-the-checks) for installation, elevation, files in use and reopening.

Only Windows x64 standalone can start setup. Hosted plug-ins and other platforms keep their browser link. Builds without the existing update service show only the version.

## What happens at shutdown

Two later checks used separate disposable Windows runners.

- A [direct launcher test](https://github.com/Majkey25/tone3000-plugin/actions/runs/50070013275/job/154362785374) upgraded a signed 0.0.12 installation to 0.0.14 and kept the preset and component choices.
- A [standalone shutdown test](https://github.com/Majkey25/tone3000-plugin/actions/runs/50079685493/job/154396714257) ran an instrumented build of `513bbd9` in the installed location. The fixture identified itself as 0.0.12, supplied the version response and enabled both opt-ins. The app downloaded the release and ran its own verification. Quitting during a delayed read cancelled the transfer and left the executable unchanged. Quitting after verification installed 0.0.14. The released app opened and reached GUI input idle. The user preset had the same SHA-256 and the previously omitted VST3 and CLAP components stayed absent.

Reopening checks startup only. Still test interactive elevation refusal, files held by another host, hardware playback and manual installation before release.
