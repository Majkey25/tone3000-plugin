"""Run headless TONE3000 processor comparisons serially. The first variant is the reference."""
import argparse
import csv
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import sys


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read_metrics(folder, rate, frames, count):
    """Report each stage separately. Only active and silence are steady-state timings."""
    def blocks(ms):
        return math.ceil(ms * rate / (1000 * frames))

    expected = {"warmup": blocks(1000), "active": count, "decay": blocks(2250),
                "silence": count, "resume": blocks(250), "dc": blocks(1000),
                "dc_resume": blocks(250)}
    with (folder / "callbacks.csv").open(newline="", encoding="utf-8") as file:
        groups = [(name, list(items)) for name, items in itertools.groupby(
            csv.DictReader(file), key=lambda row: row["phase"])]
    if [(name, len(rows)) for name, rows in groups] != list(expected.items()):
        raise ValueError(f"{folder}: incomplete callback sequence")
    if (folder / "output.f32").stat().st_size != sum(expected.values()) * frames * 4:
        raise ValueError(f"{folder}: incomplete audio dump")

    for name, rows in groups:
        ns = sorted(int(r["ns"]) for r in rows)
        budget = 1e9 * frames / rate
        longest = quiet = 0
        peak = 0.0
        for row in rows:
            low, high = float(row["min"]), float(row["max"])
            peak = max(peak, abs(low), abs(high))
            quiet = quiet + 1 if high - low <= 1e-6 else 0
            longest = max(longest, quiet)
        samples = len(rows) * frames
        mean = math.fsum(float(r["sum"]) for r in rows) / samples
        power = math.fsum(float(r["squares"]) for r in rows) / samples
        ac_rms = math.sqrt(max(0.0, power - mean * mean))
        if name in ("active", "resume", "dc_resume"):
            if ac_rms < 1e-4 or peak < 1e-3 or longest * frames >= rate * 0.05:
                raise ValueError(f"{folder}: missing signal or sustained flat output in {name}")
        if name == "silence" and peak > 1e-4:
            raise ValueError(f"{folder}: silence has not settled, peak {peak}")
        yield dict(phase=name, callbacks=len(rows), p50_us=ns[math.ceil(0.5 * len(ns)) - 1] / 1000,
                   p99_us=ns[math.ceil(0.99 * len(ns)) - 1] / 1000, max_us=ns[-1] / 1000,
                   over_budget=sum(t > budget for t in ns), peak=peak, ac_rms=ac_rms,
                   longest_flat_blocks=longest)


def compare(reference, actual):
    """Compare every byte, including signed zeros and callbacks outside the measured windows."""
    if len(actual) != len(reference):
        raise ValueError("audio length mismatch")
    if actual == reference:
        return 0, ""
    diff = (i for i, (a, b) in enumerate(zip(memoryview(reference).cast("I"),
                                            memoryview(actual).cast("I"))) if a != b)
    first = next(diff)
    return 1 + sum(1 for _ in diff), first


def save_csv(path, rows):
    with path.open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def summarize(rows, reference):
    """Median across per-run percentiles. Keep repeat-level rows in results.csv."""
    fields = ("rate", "frames", "factor", "tier", "phase", "variant")
    groups = {}
    for row in rows:
        if row["phase"] in ("active", "silence"):
            groups.setdefault(tuple(row[key] for key in fields), []).append(row)
    for key, group in groups.items():
        result = dict(zip(fields, key))
        baseline = groups[(*key[:-1], reference)]
        result["repeats"] = len(group)
        result["all_bit_exact"] = all(row["bit_exact"] for row in group)
        for field in ("p50_us", "p99_us"):
            measured = statistics.median(row[field] for row in group)
            original = statistics.median(row[field] for row in baseline)
            result[field] = measured
            result[field + "_change_pct"] = round(100 * (measured / original - 1), 3)
        yield result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variants", nargs="+", required=True, metavar="NAME=EXE")
    parser.add_argument("--input", type=Path, required=True, help="nam-a2-engine/test/golden_input.raw")
    parser.add_argument("--out", type=Path, required=True, help="a new results directory")
    parser.add_argument("--core", type=int, required=True, help="logical processor or -1 to opt out")
    parser.add_argument("--rates", nargs="+", type=int, choices=[48000, 44100])
    parser.add_argument("--frames", nargs="+", type=int, choices=[64, 128])
    parser.add_argument("--factors", nargs="+", type=int, choices=[1, 2, 4])
    parser.add_argument("--tiers", nargs="+", choices=["lite", "full"])
    parser.add_argument("--blocks", type=int, help="callbacks in each steady-state window")
    parser.add_argument("--repeat", type=int)
    defaults = json.loads(Path(__file__).with_name("suite.json").read_text(encoding="utf-8"))
    parser.set_defaults(**defaults)
    args = parser.parse_args()
    binaries = {}
    for spec in args.variants:
        name, sep, path = spec.partition("=")
        if not sep or not re.fullmatch(r"[a-z0-9_-]+", name) or name in binaries:
            parser.error(f"provide a distinct lowercase name for each variant: {spec}")
        binaries[name] = Path(path).resolve(strict=True)
    if args.repeat < 1 or not 1 <= args.blocks <= 100000:
        parser.error("invalid repeat or callback count")
    source = args.input.resolve(strict=True)
    if digest(source) != "7eebc136950ec7028abcfc488df3362da263322b1c83afcd7e4fc35a023f144a":
        parser.error("input differs from the nam-a2-engine 69e58b7 golden_input.raw")
    args.out.mkdir(parents=True, exist_ok=False)
    manifest = {key: getattr(args, key) for key in [*defaults, "core"]}
    manifest.update(input_sha256=digest(source), platform=platform.platform(),
                    cpu=platform.processor(), reference=next(iter(binaries)),
                    exe_sha256={name: digest(path) for name, path in binaries.items()})
    (args.out / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    metrics, comparisons = [], []
    names = list(binaries)
    cases = itertools.product(args.rates, args.frames, args.factors, args.tiers)
    for number, (rate, frames, factor, tier) in enumerate(cases):
        case = f"{rate}-{frames}-{factor}x-{tier}"
        reference = None
        for rep in range(args.repeat):
            shift = (number + rep) % len(names)
            order = names[shift:] + names[:shift]
            paths = {}
            for name in order:
                folder = (args.out / case / f"{rep + 1}-{name}").resolve()
                folder.mkdir(parents=True)
                paths[name] = folder
                env = dict(os.environ, TMP=str(folder), TMPDIR=str(folder), TEMP=str(folder))
                command = [str(binaries[name]), str(source), str(rate), str(frames), str(factor),
                           tier, str(args.blocks), str(args.core)]
                run = subprocess.run(command, cwd=folder, env=env, text=True, stdout=subprocess.PIPE,
                                     check=True)
                kernel, = [line[7:] for line in run.stdout.splitlines() if line.startswith("kernel=")]
                (folder / "kernel.txt").write_text(kernel, encoding="utf-8")
            if reference is None:
                reference = (paths[names[0]] / "output.f32").read_bytes()
            for name in names:
                folder = paths[name]
                actual = (folder / "output.f32").read_bytes()
                diff, first = compare(reference, actual)
                row = dict(rate=rate, frames=frames, factor=factor, tier=tier, repeat=rep + 1,
                           variant=name, kernel=(folder / "kernel.txt").read_text(encoding="utf-8"),
                           bit_exact=diff == 0)
                comparisons.append(dict(**row, samples=len(actual) // 4, differing_samples=diff,
                                        first_difference=first, sha256=hashlib.sha256(actual).hexdigest()))
                metrics.extend(dict(**row, **stats) for stats in read_metrics(folder, rate, frames, args.blocks))
                if diff:
                    print(f"{folder}: {diff} differing samples, first at {first}", file=sys.stderr)
            save_csv(args.out / "comparisons.csv", comparisons)
            save_csv(args.out / "results.csv", metrics)
            print(f"{case} {rep+1}/{args.repeat} {' '.join(order)}", flush=True)
    save_csv(args.out / "summary.csv", list(summarize(metrics, names[0])))
    failed = sum(not row["bit_exact"] for row in comparisons)
    print(f"{len(comparisons)} renders, {failed} mismatches against the first {names[0]} per case")
    return int(bool(failed))


if __name__ == "__main__":
    sys.exit(main())
