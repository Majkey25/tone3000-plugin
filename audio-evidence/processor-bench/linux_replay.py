"""Run one emulated or native desktop suite. Print compact rows for the CI log."""
import csv
import hashlib
import math
import os
import pathlib
import statistics
import subprocess
import sys
from run import digest, read_metrics, compare

root = pathlib.Path.cwd()
target = sys.argv[1]
emulated = target == "qemu"
prefix = ["qemu-x86_64", "-cpu", "Nehalem"] if emulated else []
fixture = root / "plugin/nam-a2-engine/test/golden_input.raw"
assert digest(fixture) == "7eebc136950ec7028abcfc488df3362da263322b1c83afcd7e4fc35a023f144a"
table = root / "reports" / target
table.mkdir(parents=True)
exe = ".exe" if os.name == "nt" else ""
count = 256 if emulated else 1024
trials = 9 if emulated else 31
labels = ["main", "pr12", "fallback", "pr9"]
binaries = {name: root / "built" / (name + exe) for name in labels}
for name, path in binaries.items():
    print("BINARY", target, name, digest(path), flush=True)
assert digest(binaries["main"]) == digest(binaries["pr12"])
assert len({digest(path) for path in binaries.values()}) == 3
out = []
for factor in ([1] if emulated else [1, 4]):
    for tier in ("lite", "full"):
        baseline = {}
        for repeat in range(1 if emulated else 2):
            for name in (labels if not repeat else reversed(labels)):
                folder = table / f"{tier}-{factor}-{name}-{repeat}"
                folder.mkdir()
                cmd = prefix + [str(binaries[name]), str(fixture), "48000", "64", str(factor),
                                tier, str(count), "-1"]
                if factor == 1:
                    cmd.append(str(trials))
                print("START", target, tier, factor, name, repeat, flush=True)
                result = subprocess.run(cmd, cwd=folder, text=True, stdout=subprocess.PIPE,
                                        timeout=360, check=True)
                kernel = next(line for line in result.stdout.splitlines() if line.startswith("kernel="))
                row = dict(target=target, tier=tier, os_factor=factor, variant=name, repeat=repeat,
                           kernel=kernel[7:])
                if emulated:
                    assert row["kernel"] == "sse2", kernel
                if factor == 1:
                    with (folder / "model.csv").open() as f:
                        samples = list(csv.DictReader(f))
                    assert len(samples) == trials
                    for key in samples[0]:
                        row[key] = round(statistics.median(float(x[key]) for x in samples), 4)
                for x in read_metrics(folder, 48000, 64, count):
                    if x["phase"] in ("active", "silence"):
                        row[x["phase"]] = x["p50_us"]
                        row[x["phase"] + "_p99"] = x["p99_us"]
                for key in (["model", "output"] if factor == 1 else ["output"]):
                    data = (folder / (key + ".f32")).read_bytes()
                    if key == "model":
                        assert len(data) == 2 * trials * 64 * 4
                        for pos in range(0, len(data), 512):
                            assert data[pos:pos+256] == data[pos+256:pos+512], "reset changed the model output"
                    if key not in baseline:
                        assert name == "main"
                        baseline[key] = data
                    ref = baseline[key]
                    mismatch, first = compare(ref, data)
                    row[key + "_diff"] = mismatch
                    row[key + "_sha256"] = hashlib.sha256(data).hexdigest()
                    row[key + "_frames"] = len(data) // 4
                    a, b = memoryview(data).cast("f"), memoryview(ref).cast("f")
                    assert all(map(math.isfinite, a))
                    peak = max(abs(x-y) for x, y in zip(a, b)) if mismatch else 0
                    row[key + "_max_abs"] = peak
                    if mismatch:
                        print("DIFF", key, name, mismatch, first, peak, flush=True)
                    if name != "fallback":
                        assert mismatch == 0, (name, key, first)
                    else:
                        assert peak < 0.00005, peak
                out.append(row)
                print("ROW", *[row.get(k, "-") for k in out[0]], flush=True)

with (table / "summary.csv").open("w", newline="") as f:
    writer = csv.DictWriter(f, fieldnames=out[0])
    writer.writeheader()
    writer.writerows(out)
for line in (table / "summary.csv").read_text().splitlines():
    print("DATA " + line)
with open(os.environ.get("GITHUB_STEP_SUMMARY", os.devnull), "a", encoding="utf-8") as summary:
    print("### " + target + " at 48 kHz, 64 frames, mono", file=summary)
    print("Main and PR 12 run the same binary. The fallback removes an existing desktop "
          "optimization. PR 9 tests a separate constant-input optimization.\n", file=summary)
    if emulated:
        print("QEMU checks desktop behavior on the SSE2 path. All fresh and reset blocks match. "
              "Do not interpret the raw emulator timings as hardware performance.\n", file=summary)
        fields = ["tier", "variant", "kernel", "model_diff", "output_diff"]
    else:
        print("Microseconds per stage or callback. Warm mono model starts include an in-memory "
              "parse through the first 64 frames at 1×. Initial Lite preparation also warms Full. "
              "Reset includes buffer setup on the selected tier. Playback includes the cabinet.\n",
              file=summary)
        fields = ["tier","os_factor","variant","repeat","prepare","reset","ready","active","silence",
                  "model_diff","output_diff"]
    print("|" + "|".join(fields) + "|", file=summary)
    print("|" + "---|" * len(fields), file=summary)
    for r in out:
        print("|" + "|".join(str(r.get(k, "-")) for k in fields) + "|", file=summary)
