#!/usr/bin/env python3
"""Run the CLAP restart probe under an independent wall-clock timeout."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path, help="compiled clap_restart executable")
    parser.add_argument("plugin", type=Path, help="built TONE3000.clap")
    parser.add_argument("--timeout", type=int, default=60, help="total time limit in seconds")
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error("--timeout must be positive")
    if not args.probe.is_file() or not args.plugin.exists() or args.plugin.suffix != ".clap":
        parser.error("expected a compiled probe and a .clap plugin")

    cmd = [args.probe.resolve(), args.plugin.resolve()]
    with tempfile.TemporaryDirectory(prefix="t3k-clap-") as root:
        env = dict(os.environ, HOME=root, XDG_CONFIG_HOME=os.path.join(root, ".config"))
        try:
            result = subprocess.run(cmd, env=env, cwd=root, timeout=args.timeout,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        except subprocess.TimeoutExpired as e:
            print((e.stdout or b"").decode(errors="replace"))
            print(f"FAIL CLAP restart timed out after {args.timeout}s")
            return 1
    print(result.stdout.decode(errors="replace"), end="")
    if result.returncode:
        print(f"FAIL CLAP restart probe exited with {result.returncode}")
        return 1
    if b"PASS clap_restart" not in result.stdout.splitlines():
        print("FAIL CLAP restart probe exited without a completion marker")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
