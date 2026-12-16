# Combining Branch Tools and Windows updates

[Contributions](README.md) · [Branch Tools](branch-tools/README.md) · [Update controls](updates/README.md)

Each PR targets the upstream main branch on its own. This supplement covers the 23 pairs involving the new [#393](https://github.com/tone-3000/tone3000-plugin/pull/393) at `5b5aac0` or [#405](https://github.com/tone-3000/tone3000-plugin/pull/405) at `513bbd9`. The two merge cleanly with each other. [Earlier checks](COMBINING.md) retain their original revisions.

The cells count conflicting paths from `git merge-tree --write-tree --name-only --no-messages`. Zero means Git reconciled the files. Each resulting combination still needs a build and tests. When integrating several settings, keep their defaults and keyboard order, then check saved preferences in a second editor.

| Other change | Tested revision | With #393 | With #405 |
| --- | --- | ---: | ---: |
| [#389](https://github.com/tone-3000/tone3000-plugin/pull/389) | [2f2e4ea](https://github.com/Majkey25/tone3000-plugin/commit/2f2e4ea1d024894c00a992a214bf5122b478439a) | 1 | 2 |
| [#390](https://github.com/tone-3000/tone3000-plugin/pull/390) | [89c37b5](https://github.com/Majkey25/tone3000-plugin/commit/89c37b5ad4808f4df2f7bb93a0f27f3f99461037) | 6 | 1 |
| [#391](https://github.com/tone-3000/tone3000-plugin/pull/391) | [e1969f7](https://github.com/Majkey25/tone3000-plugin/commit/e1969f7b430df35d5884917c1c192e7fae85172c) | 7 | 0 |
| [#392](https://github.com/tone-3000/tone3000-plugin/pull/392) | [932e300](https://github.com/Majkey25/tone3000-plugin/commit/932e300c6eaad32f684f92034e7e2847b595cfb9) | 2 | 2 |
| [#394](https://github.com/tone-3000/tone3000-plugin/pull/394) | [828cffd](https://github.com/Majkey25/tone3000-plugin/commit/828cffd579446b7d46d09de662cc080c5ed6fc61) | 10 | 1 |
| [#396](https://github.com/tone-3000/tone3000-plugin/pull/396) | [deb6ad2](https://github.com/Majkey25/tone3000-plugin/commit/deb6ad232d4485e15d92672fbbcc973d66f3d840) | 0 | 0 |
| [#398](https://github.com/tone-3000/tone3000-plugin/pull/398) | [a0a2abe](https://github.com/Majkey25/tone3000-plugin/commit/a0a2abead7d19483ee99c2319e2c04633c888dbf) | 0 | 0 |
| [#399](https://github.com/tone-3000/tone3000-plugin/pull/399) | [8d5de5a](https://github.com/Majkey25/tone3000-plugin/commit/8d5de5afc5b13b5c58d43a83349f154cf0abb52d) | 0 | 0 |
| [#400](https://github.com/tone-3000/tone3000-plugin/pull/400) | [21d2f6a](https://github.com/Majkey25/tone3000-plugin/commit/21d2f6ac8cf071c654fc9005f1d35d46104ba5de) | 2 | 0 |
| [#401](https://github.com/tone-3000/tone3000-plugin/pull/401) | [916f79c](https://github.com/Majkey25/tone3000-plugin/commit/916f79c917a96cad1345e08a87939a75ba2494ca) | 1 | 1 |
| [#402](https://github.com/tone-3000/tone3000-plugin/pull/402) | [c1fadb5](https://github.com/Majkey25/tone3000-plugin/commit/c1fadb55f2c7fc1df5666999e1a9f112963ae511) | 6 | 0 |

## Paths to reconcile

- #393 + #389 touches `plugin/ui/widgets/Popover.h`
- #405 + #389 touches `plugin/ui/services/UiPrefs.cpp`, `plugin/ui/services/UiPrefs.h`
- #393 + #390 touches `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/testbed/SelfTests.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/CMakeLists.txt`
- #405 + #390 touches `plugin/ui/testbed/SelfTests.cpp`
- #393 + #391 touches `plugin/src/Processor.cpp`, `plugin/src/ProcessorChain.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/processor_tests.cpp`
- #393 + #392 touches `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- #405 + #392 touches `plugin/ui/services/UiPrefs.cpp`, `plugin/ui/services/UiPrefs.h`
- #393 + #394 touches `plugin/include/Processor.h`, `plugin/src/Processor.cpp`, `plugin/src/ProcessorPresets.cpp`, `plugin/src/ProcessorState.cpp`, `plugin/ui/core/MidiCatalog.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/testbed/MockBackend.cpp`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/src/processor_tests.cpp`
- #405 + #394 touches `plugin/ui/services/Services.h`
- #393 + #400 touches `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`
- #393 + #401 touches `plugin/ui/testbed/SelfTests.cpp`
- #405 + #401 touches `plugin/ui/testbed/SelfTests.cpp`
- #393 + #402 touches `plugin/src/Processor.cpp`, `plugin/ui/services/ChainStore.cpp`, `plugin/ui/services/UiPrefs.h`, `plugin/ui/views/settings/PluginSettingsPage.cpp`, `plugin/ui/views/settings/PluginSettingsPage.h`, `test/CMakeLists.txt`
