# Review one change at a time

Choose a single row below. Each desktop PR starts from [main at 39e0060](https://github.com/tone-3000/tone3000-plugin/commit/39e00606870ef0532c8020a029fde9e1d922106f). You can review or take any one of them first. No row requires another PR in this table.

| PR | What you get by itself | Base | Head | Commits |
| --- | --- | --- | --- | ---: |
| [#389 Input profiles](https://github.com/tone-3000/tone3000-plugin/pull/389) | Measure and recall input trim for an instrument. Calibration uses a known reference or an interface specification. | `main` | [`2f2e4ea`](https://github.com/Majkey25/tone3000-plugin/commit/2f2e4ea1d024894c00a992a214bf5122b478439a) | 7 |
| [#390 Recorder](https://github.com/tone-3000/tone3000-plugin/pull/390) | Keep recent audio or record a counted take. Both the DI and processed recording use the existing rig. | `main` | [`89c37b5`](https://github.com/Majkey25/tone3000-plugin/commit/89c37b5ad4808f4df2f7bb93a0f27f3f99461037) | 18 |
| [#391 Scenes](https://github.com/tone-3000/tone3000-plugin/pull/391) | Store and recall up to four variations inside one preset, with the regular editor or MIDI. | `main` | [`e1969f7`](https://github.com/Majkey25/tone3000-plugin/commit/e1969f7b430df35d5884917c1c192e7fae85172c) | 9 |
| [#392 Live setlists](https://github.com/tone-3000/tone3000-plugin/pull/392) | Order saved presets for a show, check their offline status and step through them. | `main` | [`932e300`](https://github.com/Majkey25/tone3000-plugin/commit/932e300c6eaad32f684f92034e7e2847b595cfb9) | 11 |
| [#393 Frequency split](https://github.com/tone-3000/tone3000-plugin/pull/393) | Route lows and highs to the two existing chains from the white branch dot. | `main` | [`12e5e53`](https://github.com/Majkey25/tone3000-plugin/commit/12e5e5323608c54ac4d1e574d37393374a7dc2c2) | 15 |
| [#394 Loudness Match](https://github.com/tone-3000/tone3000-plugin/pull/394) | Compare a reference and another sound at a matched level. | `main` | [`828cffd`](https://github.com/Majkey25/tone3000-plugin/commit/828cffd579446b7d46d09de662cc080c5ed6fc61) | 7 |
| [#396 Host compatibility](https://github.com/tone-3000/tone3000-plugin/pull/396) | Correct reported resampling latency and handle host state, reactivation and pending MIDI safely. | `main` | [`deb6ad2`](https://github.com/Majkey25/tone3000-plugin/commit/deb6ad232d4485e15d92672fbbcc973d66f3d840) | 10 |
| [#398 Profiler report](https://github.com/tone-3000/tone3000-plugin/pull/398) | Group recorded callback timings by buffer size and time budget in the reporting tool. | `main` | [`a0a2abe`](https://github.com/Majkey25/tone3000-plugin/commit/a0a2abead7d19483ee99c2319e2c04633c888dbf) | 1 |
| [#399 Balance wheel](https://github.com/tone-3000/tone3000-plugin/pull/399) | Move the Balance control through the centre with a mouse wheel or trackpad. | `main` | [`8d5de5a`](https://github.com/Majkey25/tone3000-plugin/commit/8d5de5afc5b13b5c58d43a83349f154cf0abb52d) | 2 |
| [#400 Gate measurement](https://github.com/tone-3000/tone3000-plugin/pull/400) | Measure idle noise and review a suggested gate threshold before applying it. | `main` | [`21d2f6a`](https://github.com/Majkey25/tone3000-plugin/commit/21d2f6ac8cf071c654fc9005f1d35d46104ba5de) | 2 |
| [#401 Editor refresh](https://github.com/tone-3000/tone3000-plugin/pull/401) | Keep keyboard focus on expanding descriptions and reuse unchanged artwork during refresh. | `main` | [`916f79c`](https://github.com/Majkey25/tone3000-plugin/commit/916f79c917a96cad1345e08a87939a75ba2494ca) | 4 |
| [#402 Effects](https://github.com/tone-3000/tone3000-plugin/pull/402) | Insert any of twelve built-in effects. Edit basic or advanced controls and move the block across the amp. | `main` | [`ba3da25`](https://github.com/Majkey25/tone3000-plugin/commit/ba3da25b3a3f78b373639f0f0692b8a41faf0367) | 18 |
| [#405 Updates](https://github.com/tone-3000/tone3000-plugin/pull/405) | Control update notices. Windows standalone players can opt into verified downloads and installation on quit. | `main` | [`513bbd9`](https://github.com/Majkey25/tone3000-plugin/commit/513bbd902cf22d2d288b78f9a0159d420bbb707f) | 3 |
| [#406 Android Files](https://github.com/tone-3000/tone3000-plugin/pull/406) | Read local models and IRs and transfer preset archives using Android document providers. | `feat-android` | [`1f8b580`](https://github.com/Majkey25/tone3000-plugin/commit/1f8b5808b8f4fa7ac8c7e5cae7a73d1b296ed35a) | 2 |
| [#407 Offline preset backups](https://github.com/tone-3000/tone3000-plugin/pull/407) | Verify and restore preset ZIPs through the existing controls. Preserve scenes and show order when present. | `main` | [`74e01de`](https://github.com/Majkey25/tone3000-plugin/commit/74e01de0cebd71d2d9b2695e42e10f4347f8a34c) | 11 |
| [#409 Plug-ins](https://github.com/tone-3000/tone3000-plugin/pull/409) | Insert trusted VST3 audio effects installed on Windows and open their own editors from the standalone app. | `main` | [`1291259`](https://github.com/Majkey25/tone3000-plugin/commit/1291259ca475d3078e8c944311b05206b492c844) | 3 |

**Trying the complete set?** [Fetch the resolved review branches](REVIEW-BUILDS.md). These also preserve the original commits listed above.

## Effects or Plug-ins

- **[Effects, #402](https://github.com/tone-3000/tone3000-plugin/pull/402)** runs entirely with built-in processors. Enable **Show Effects**, choose **+ → Effects → Delay** and move it before or after a NAM amp. You can try it offline on a machine without third-party plug-ins. [Player guide](https://github.com/Majkey25/tone3000-plugin/blob/ba3da25b3a3f78b373639f0f0692b8a41faf0367/plugin/docs/chain-effects.md) · [Audio comparisons](time-effects/README.md)
- **[Plug-ins, #409](https://github.com/tone-3000/tone3000-plugin/pull/409)** opens installed VST3 audio effects in Windows standalone. Enable **Show Plug-ins**, choose **+ → Plug-ins**, select a trusted effect and reopen its window with **Open editor**. It runs in the app process. The twelve built-in effects are absent. [Player guide](https://github.com/Majkey25/tone3000-plugin/blob/1291259ca475d3078e8c944311b05206b492c844/plugin/docs/hosted-plugins.md) · [Editor demonstration](https://github.com/tone-3000/tone3000-plugin/pull/409)

Git reports 34 conflicting files if you merge the two PR heads directly. The [combined branches](REVIEW-BUILDS.md) resolve those conflicts and include the other desktop contributions. For a smaller combination, keep the separate visibility settings, block types, state readers and tests. Check dry signal alignment after an edit and the input to a mono amp with each source independently.

## Reading the demonstrations

- **Live, Scenes and Recorder** each work in the regular application on their own. The [combined editor walkthrough](integration/README.md) shows optional combinations. Live by itself switches ordinary presets. Only Scenes adds the four scene buttons. Only Recorder adds the recording controls.
- **Offline backups** extends the existing Import Presets and Export Presets actions. Ordinary preset ZIPs work on their own. A backup can carry a setlist or saved scenes without providing their editors. [Transfer behaviour and limitations](PORTABLE-BACKUPS.md)
- **Android Files** contains two commits over [feat-android at 5d1f22a](https://github.com/tone-3000/tone3000-plugin/commit/5d1f22a40370a1cdd76a3975af1fe0fd937abb99). The tablet application belongs to [the upstream Android port](https://github.com/tone-3000/tone3000-plugin/pull/403). Targeting that branch keeps the port out of this diff. The document picker uses the preset export already in that port.

## What was checked

On 17 December 2026, each binary diff was applied to a fresh Git index populated from its own base. All 16 resulting tree IDs matched their published heads. The 123 commits above have distinct IDs and stable patch IDs. No PR contains another listed head or a merge commit. No two patches add the same file path. The code in #402 has no VST3 insert picker or hosting implementation. The code in #409 has no built-in Effects library.

These checks cover source isolation. For runtime coverage, see the checks and gaps on each PR. Integration tests and older [pairwise merge results](COMBINING.md) concern optional combinations at their listed revisions.

### Reproduce a single comparison

Run these commands in a clean clone of the upstream repository. To inspect another PR, substitute its number, base commit and head commit from this page. The merge base should equal the base commit. The two tree IDs should match. The commands leave the working branch unchanged.

```sh
git fetch origin main refs/pull/402/head
git merge-base 39e00606870ef0532c8020a029fde9e1d922106f ba3da25b3a3f78b373639f0f0692b8a41faf0367
git merge-tree --write-tree 39e00606870ef0532c8020a029fde9e1d922106f ba3da25b3a3f78b373639f0f0692b8a41faf0367
git rev-parse 'ba3da25b3a3f78b373639f0f0692b8a41faf0367^{tree}'
git log --oneline 39e0060..ba3da25
```

[Back to demos and measurements](README.md)
