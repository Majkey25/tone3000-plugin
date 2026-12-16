"""Run one isolated DspTests process per FX setting, writing a fresh CSV."""
import os
from pathlib import Path
import subprocess
import sys

names = ("dry", "delay", "echo", "reverb", "chorus", "flanger", "phaser",
         "tremolo", "rotary", "octaver", "harmonizer", "whammy", "envelope")
binary = Path(sys.argv[1]).resolve(strict=True)
with Path(sys.argv[2]).open("x", encoding="utf-8", newline="\n") as out:
    print("effect,factor,initial_bytes,settled_bytes,end_bytes,callbacks,"
          "p50_us,p99_us,max_us,over_budget,peak,latency_samples", file=out)
    for factor in (1, 2, 4, 8):
        for name in names:
            result = subprocess.run(
                [str(binary), "--gtest_also_run_disabled_tests",
                 "--gtest_filter=TimeEffectsDemo.DISABLED_Profile"],
                env=dict(os.environ, FX_NAME=name, FX_FACTOR=str(factor)),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90,
                text=True, errors="replace")
            if result.returncode:
                raise RuntimeError(result.stdout[-1600:])
            row, = (line for line in result.stdout.splitlines()
                    if line.startswith(f"PROFILE,{name},{factor},"))
            print(row.removeprefix("PROFILE,"), file=out, flush=True)
