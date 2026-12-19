"""Replace only the selected A2 translation units in a Ninja/MSVC NAM archive."""
import argparse
import collections
import json
from pathlib import Path
import subprocess

from relink_msvc import compile_flags


def members(lib):
    result = subprocess.run(["lib.exe", "/nologo", "/list", str(lib)],
                            capture_output=True, text=True, check=True)
    return [Path(name) for name in result.stdout.splitlines() if name.strip()]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, required=True, help="Ninja compile_commands.json")
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--engine", type=Path, help="nam-a2-engine tree for the two C kernels")
    parser.add_argument("--adapter", type=Path, help="nam-a2-engine tree for the C++ adapter")
    parser.add_argument("--reuse", action="store_true",
                        help="read --engine and --adapter as directories of matching compiled objects")
    args = parser.parse_args()
    roots = {"nam_a2lite.c": args.engine, "nam_a2full.c": args.engine,
             "a2_engine_dsp.cpp": args.adapter}
    if not any(roots.values()) or args.out.resolve() == args.baseline.resolve():
        parser.error("select an engine or adapter and a distinct output archive")
    db = json.loads(args.db.read_text(encoding="utf-8"))
    before = members(args.baseline)
    remove, add = [], []
    args.out.parent.mkdir(parents=True, exist_ok=True)
    for name, root in roots.items():
        if not root:
            continue
        member, = (m for m in before if m.name == name + ".obj")
        if args.reuse:
            obj = (root / member.name).resolve(strict=True)
        else:
            row, = (r for r in db if Path(r["file"]).name == name
                    and "NAM.dir" in Path(r["output"]).parts)
            old_file = Path(row["file"])
            old_root = next(p for p in old_file.parents if p.name == "nam-a2-engine")
            src = (root / old_file.relative_to(old_root)).resolve(strict=True)
            obj = args.out.parent / f"{args.out.stem}-objects" / member.name
            obj.parent.mkdir(parents=True, exist_ok=True)
            compiler, flags = compile_flags(row)
            flags = [f.replace(str(old_root), str(root.resolve())) for f in flags]
            subprocess.run([compiler, *flags, f"/Fo{obj.resolve()}", "/c", str(src)],
                           cwd=row["directory"], check=True)
        remove.append(f"/REMOVE:{member}")
        add.append(str(obj))
    subprocess.run(["lib.exe", "/nologo", f"/OUT:{args.out}", *remove, str(args.baseline), *add],
                   check=True)
    after = members(args.out)
    if (collections.Counter(p.name for p in before) != collections.Counter(p.name for p in after)
            or not all(Path(obj) in after for obj in add)):
        raise RuntimeError("archive member verification failed")
    print(f"Verified {len(after)} members in {args.out}, including {len(add)} replacements")


if __name__ == "__main__":
    main()
