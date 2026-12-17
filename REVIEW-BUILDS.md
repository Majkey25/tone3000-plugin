# Try the contributions together

To review one feature, [choose its original pull request](INDEPENDENT.md). To try everything together, fetch a branch below. Both branches keep the original PR commits in their history. Each original PR keeps its own target branch.

| Choose a build | What it contains | Reviewed commit |
| --- | --- | --- |
| [Desktop](https://github.com/Majkey25/tone3000-plugin/tree/review/desktop-2026-12-17) | All 15 desktop contributions, including Effects and Plug-ins | [`0dda3fa`](https://github.com/Majkey25/tone3000-plugin/commit/0dda3faf91bea34844ca2e8826640794434b8bdb) |
| [Desktop and Android](https://github.com/Majkey25/tone3000-plugin/tree/review/all-2026-12-17) | The desktop build plus the upstream [Android port](https://github.com/tone-3000/tone3000-plugin/pull/403) and [Files support](https://github.com/tone-3000/tone3000-plugin/pull/406) | [`4548692`](https://github.com/Majkey25/tone3000-plugin/commit/45486920645298ada143f8704410a9070c1597e9) |

## Try the combined code locally

Run these commands in a clean clone to try the full build on a new local branch. Your `main` branch stays untouched. Compare the printed commit ID with the one in the last command. An empty diff and exit code 0 mean the files match.

```sh
git fetch --no-tags https://github.com/Majkey25/tone3000-plugin.git refs/heads/review/all-2026-12-17
git switch -c review-all 39e00606870ef0532c8020a029fde9e1d922106f
git merge --ff-only FETCH_HEAD
git rev-parse HEAD
git diff --exit-code 45486920645298ada143f8704410a9070c1597e9 HEAD
```

For desktop only, use `review/desktop-2026-12-17`, a new local branch name and commit `0dda3faf91bea34844ca2e8826640794434b8bdb` for the comparison.

The fast-forward works from [the tested main](https://github.com/Majkey25/tone3000-plugin/commit/39e00606870ef0532c8020a029fde9e1d922106f) and each included [PR head](INDEPENDENT.md). The full branch also fast-forwards from [the Android base](https://github.com/tone-3000/tone3000-plugin/commit/5d1f22a40370a1cdd76a3975af1fe0fd937abb99) and the desktop branch.

### If some changes have already landed

From the branch you plan to update, fetch the selected review branch and run `git merge-tree --write-tree HEAD FETCH_HEAD`. This checks the merge without touching the working tree. Git returns 0 for a clean merge. Review the resulting tree and run the tests before landing it.

I also simulated a single merge commit for each PR on its original base. The 15 desktop cases and 16 full cases all merged to the expected trees. Multiple prior merges, new upstream work, rebases and squash merges can change that result. Merging all the raw PRs one by one can still produce conflicts.

## What to try

1. **Play through Bass Foundry.** In Windows standalone, enable **Show Plug-ins** and select **+ → Plug-ins**. Choose an installed VST3 you trust, then select **Open editor** on its block. [Watch the demo with sound on #409](https://github.com/tone-3000/tone3000-plugin/pull/409). The demo uses [Bass Foundry](https://github.com/Majkey25/Bass-Foundry) on the independent Plug-ins build.
2. **Move a delay across the amp.** Enable **Show Effects** separately. Choose **+ → Effects → Delay** and move it before or after a NAM amp. Try Undo with the vendor editor still open. The editor and the plug-in’s dry signal alignment should survive a built-in effect edit.
3. **Compare two sounds.** A/B keeps separate snapshots of the vendor settings. A recorded take captures the current settings when available. If a plug-in refuses to supply its state, the audio is still kept and `pluginStateIncomplete` marks the take.
4. **Prepare a set.** Scenes store built-in effect controls and leave the vendor editor settings live. Live can prepare a built-in effect preset. It flags VST3 inserts and unknown effects so the player can check them outside Live before the show.
5. **Move a rig.** Use the existing **Export Presets** and **Import Presets** actions. [See how archives handle missing sounds and setlists](PORTABLE-BACKUPS.md). On Android, save a recorded take as a ZIP through Files. Folder auto-save is unavailable there.

## Verification

I fetched both review branches into an empty repository and repeated the fast-forwards above. The resulting trees matched the tested revisions, including the upgrade from desktop to the full build. I checked the history again in that clone. No feature branch contained another listed PR head.

| Windows Release | Processor tests | Editor test groups | USB core tests |
| --- | ---: | ---: | ---: |
| Desktop `0dda3fa` | 607 passed | 445 passed | Not part of this branch |
| Desktop and Android `4548692` | 610 passed | 445 passed | 102 passed |

Both Windows builds include standalone, VST3 and CLAP. The editor suite passed 5,189 assertions on each build using a mock backend.

I ran a separate Windows harness against each build’s Release processor and native editor with installed VST3s. Both runs passed all 169 checks. They opened Bass Foundry, moved TDR Molotok across a NAM amp, undid a Delay edit with the vendor window open, recalled separate A/B settings and reopened the take preset. A plug-in without local approval stayed offline until reconnected.

The full branch produced an unsigned Android ARM64 release APK with SDK 36. I checked archive integrity, nine factory presets, the native and Java document bridge, and 16 KB ZIP and ELF alignment. I used the local Gradle 9.8.2, NDK 28.2 and CMake 3.22.1 toolchain. The [earlier emulator run](android-documents/README.md) covered the independent Files PR. I have not run the combined app on a tablet or tested its new take export with an Android document provider.

I ran the Windows checks with isolated settings and USB fixtures. I did not test these combined revisions in a commercial DAW, on Apple platforms or with physical audio or USB hardware.

### Run the checks

Follow the [build instructions](https://github.com/Majkey25/tone3000-plugin/blob/45486920645298ada143f8704410a9070c1597e9/README.md#quick-start) with `-DT3K_BUILD_UI_TESTBED=ON`. Build `DspTests`, `UiTestbed` and, on the full branch, `UsbTests`. Run the test executables from the repository root, passing `--selftest` to UiTestbed. The editor tests need a desktop session. See the [editor test guide](https://github.com/Majkey25/tone3000-plugin/blob/45486920645298ada143f8704410a9070c1597e9/plugin/ui/README.md#the-testbed) and [Android build guide](https://github.com/Majkey25/tone3000-plugin/blob/45486920645298ada143f8704410a9070c1597e9/docs/android.md#build).

This filter selects eight tests on the full Windows build. It covers scene recall with Effects, Live preflight, a delayed file selection, restoring setlists and the difference between Undo and portable plug-in state.

```powershell
& ./build/test/DspTests_artefacts/Release/DspTests.exe --gtest_filter="GaplessPresetTest.Live*:LocalLoadTest.MonoScene*:PresetBackupTest.RestoresEachArchive*:HostedPluginTest.HistorySharesSettings*"
```

[All demonstrations](README.md) · [Individual revisions](INDEPENDENT.md) · [Earlier pairwise merge notes](COMBINING.md)
