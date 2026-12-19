"""Relink the headless processor from Ninja/MSVC DspTests artifacts, without rebuilding JUCE."""
import argparse
import ctypes
import json
from pathlib import Path
import subprocess


def split_command(command):
    argc = ctypes.c_int()
    split = ctypes.windll.shell32.CommandLineToArgvW
    split.restype = ctypes.POINTER(ctypes.c_wchar_p)
    args = split(command, ctypes.byref(argc))
    try:
        return args[:argc.value]
    finally:
        ctypes.windll.kernel32.LocalFree(args)


def compile_flags(entry):
    compiler, *flags = split_command(entry["command"])
    # CMake puts the object, PDB and eventual precompiled-header arguments
    # after /Fo. Discard these so a snapshot never writes into the build.
    return compiler, flags[:next(i for i, flag in enumerate(flags) if flag.startswith("/Fo"))]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, required=True, help="Ninja compile_commands.json")
    parser.add_argument("--objects", type=Path, required=True, help="DspTests.dir or snapshot")
    parser.add_argument("--source", type=Path, required=True, help="matching plugin source tree")
    parser.add_argument("--nam", type=Path, required=True, help="complete NAM.lib for this variant")
    parser.add_argument("--gtest", type=Path, required=True)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--driver", type=Path, help="reuse a previously built matching driver .obj")
    args = parser.parse_args()
    db = json.loads(args.db.read_text(encoding="utf-8"))
    src = args.source.resolve()
    exe = args.exe.resolve()
    exe.parent.mkdir(parents=True, exist_ok=True)

    # Keep the exact DspTests object list. Exclude the GTest test bodies and
    # AppData.cpp. The benchmark supplies main() and an isolated app-data root.
    objs = []
    for entry in db:
        parts = Path(entry["output"]).parts
        if "DspTests.dir" not in parts or parts[-1] == "AppData.cpp.obj":
            continue
        rel = Path(*parts[parts.index("DspTests.dir") + 1:])
        if rel.parts[0] == "__":
            objs.append((args.objects / rel).resolve(strict=True))
    if not any(path.name == "Processor.cpp.obj" for path in objs):
        parser.error("DspTests plugin objects not found")
    nam, gtest = args.nam.resolve(strict=True), args.gtest.resolve(strict=True)
    driver = args.driver or exe.with_suffix(".obj")
    if args.driver is None:
        entry = next(row for row in db if Path(row["file"]).name == "processor_tests.cpp")
        compiler, flags = compile_flags(entry)
        flags = [flag for flag in flags if not flag.startswith("-DT3K_TEST_FILES_DIR=")]
        simd = next(Path(row["file"]).parents[1] for row in db
                    if Path(row["file"]).name == "nam_a2lite.c")
        extra = [f"-I{src / 'plugin/include'}", f"-I{src / 'test/src'}",
                 f"-I{simd}",
                 f'-DT3K_TEST_FILES_DIR="{(src / "test/files").as_posix()}"']
        cpp = Path(__file__).with_name("processor_bench.cpp").resolve()
        subprocess.run([compiler, *extra, *flags, f"/Fo{driver}", "/c", str(cpp)],
                       cwd=entry["directory"], check=True)
    subprocess.run(["link.exe", "/nologo", "/INCREMENTAL:NO", "/SUBSYSTEM:CONSOLE",
                    f"/OUT:{exe}", str(driver.resolve(strict=True)), *map(str, objs),
                    f"/WHOLEARCHIVE:{nam}", str(nam), str(gtest),
                    "kernel32.lib", "user32.lib", "gdi32.lib", "winspool.lib", "shell32.lib",
                    "ole32.lib", "oleaut32.lib", "uuid.lib", "comdlg32.lib", "advapi32.lib"],
                   check=True)
    print(f"Linked {exe.name} using {len(objs)} DspTests objects and {nam.name}")


if __name__ == "__main__":
    main()
