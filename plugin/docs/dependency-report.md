# Comparing build dependencies

After CMake configuration, run this from the source root to compare a local
checkout with a working one or to attach source revisions to a bug report.

```sh
python3 -B script/dependency-report.py > dependency-report.json
```

Pass another source root as the optional argument to inspect that checkout.
Use Python 3.8+ and Git. The script runs on demand, works offline and prints
JSON to stdout. It omits paths, remotes, branch names, file names from Git
status and environment values. Review the revisions before sharing.

## Reading the report

- `pin` comes from a literal CPM tag or commit in the current CMake files,
  or the gitlink in the parent checkout's HEAD. The report covers the three
  plugin submodules, Eigen from NeuralAmpModelerCore, the four direct CPM
  packages and the CLAP SDK and helpers from clap-juce-extensions.
- `head` is the actual local commit. `matches_pin` compares it with the
  declared commit or the commit behind the local tag. A missing tag, Git
  error or unavailable revision leaves the comparison `null` (unknown).
- `tracked_changes` includes staged and unstaged edits and moved gitlinks.
  Untracked files are excluded. Check edits inside each dependency in its
  own entry. A failed or unavailable status check gives `null`.
- `populated` means the directory has an entry besides `.git`. FreeType is
  conditional on Linux GUI builds. The CLAP dependencies can be absent when
  that format is disabled. A source archive can have files but no Git data.
- CMake edits JUCE at configure time. A matching HEAD and tracked changes
  can therefore coexist. Each patch marker is `true` if its text is present,
  `false` if absent, or `null` if the file could not be read. The NSS curl
  patch applies on Linux only. Markers cannot verify complete patch contents
  or rule out other edits.
- `cpm_bootstrap` records the requested CPM.cmake version and the SHA-256
  of the local download when available.

The report describes source files in the project's standard locations.
It cannot establish which files went into a binary or account for external
SDKs, system packages or custom source overrides.

Run the offline tests with `python3 -B script/test_dependency_report.py`.
