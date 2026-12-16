#!/usr/bin/env python3
"""Print local TONE3000 source revisions and JUCE patch markers as JSON."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


OID = r"(?:[a-f0-9]{40}|[a-f0-9]{64})"
VERSION = r"[0-9]+\.[0-9]+\.[0-9]+(?:-(?:alpha|beta|rc)(?:\.[0-9]+)?)?"


def read(path):
    try:
        return path.read_bytes()
    except OSError:
        return None


def git(directory, *args):
    # Never fall back to a surrounding repo for an uninitialized submodule
    # or a source archive. Avoid index refresh writes and lazy fetching.
    if not (directory / ".git").exists():
        return None
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env.update(GIT_NO_LAZY_FETCH="1", GIT_ALLOW_PROTOCOL="", GIT_TERMINAL_PROMPT="0")
    try:
        output = subprocess.check_output(
            ["git", "--no-optional-locks", "--git-dir=.git", "--work-tree=.",
             "-c", "core.fsmonitor=false", "-c", "core.longpaths=true", *args],
            cwd=directory, env=env, stderr=subprocess.DEVNULL, timeout=15)
    except (OSError, subprocess.SubprocessError):
        return None
    return output.decode("utf-8", errors="replace").strip()


def commit(directory, ref):
    value = git(directory, "rev-parse", "--verify", ref + "^{commit}")
    return value if re.fullmatch(OID, value or "") else None


def checkout(directory):
    try:
        populated = any(item.name != ".git" for item in directory.iterdir())
    except FileNotFoundError:
        populated = False
    except OSError:
        populated = None
    head = commit(directory, "HEAD")
    # Each dependency gets its own status. Check parent gitlinks without
    # descending into the same submodule trees repeatedly.
    changes = git(directory, "status", "--porcelain", "-uno", "--ignore-submodules=dirty") if head else None
    return {"populated": populated, "head": head,
            "tracked_changes": bool(changes) if changes is not None else None}


def dependency(directory, pin):
    info = checkout(directory)
    expected = pin
    if pin and not re.fullmatch(OID, pin):
        expected = commit(directory, "refs/tags/" + pin)
    info["pin"] = pin
    info["matches_pin"] = (info["head"] == expected) if expected and info["head"] else None
    return info


def submodule(parent, path):
    entry = git(parent, "ls-tree", "HEAD", "--", path)
    link = re.match(rf"160000 commit ({OID})\t", entry or "")
    return dependency(parent / path, link[1] if link else None)


def cpm_pins(root):
    # Read just the literal tags in the project's package declarations.
    # Never emit arbitrary CMake values, repository URLs or directory names.
    pins = dict.fromkeys(("JUCE", "GOOGLETEST", "freetype", "clap-juce-extensions"))
    for path in (root / "CMakeLists.txt", root / "plugin/CMakeLists.txt"):
        source = (read(path) or b"").decode("utf-8", errors="replace")
        for package in re.findall(r"^\s*CPMAddPackage\(([^)]*)\)", source, re.MULTILINE):
            name = re.search(r"^\s*NAME\s+(\S+)", package, re.MULTILINE)
            tag = re.search(r"^\s*GIT_TAG\s+(\S+)", package, re.MULTILINE)
            if name and name[1] in pins and tag and re.fullmatch(
                    rf"v?{VERSION}|VER-[0-9]+-[0-9]+-[0-9]+|{OID}", tag[1]):
                pins[name[1]] = tag[1]
    return pins


def juce_markers(modules):
    markers = {
        "juce_audio_devices/native/juce_Audio_ios.cpp": ["T3K_IOS_EXPLICIT_RATE_SYNC"],
        "juce_core/native/juce_Files_linux.cpp": ["T3K_OPEN_WITHOUT_HOST_LIBS"],
        "juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h": [
            "T3K_NO_MUTE_BANNER", "T3K_DARK_MUTE_BANNER", "T3K_AUDIO_SAFE_RESTORE"],
        "juce_audio_plugin_client/juce_audio_plugin_client_Standalone.cpp": ["T3K_SETTINGS_IN_APP_FOLDER"],
        "juce_audio_devices/audio_io/juce_AudioDeviceManager.cpp": [
            "T3K_AUDIO_DEFAULT_SETUP", "T3K_CALLBACK_ENFORCER_NULL_SAFE"],
        "juce_gui_basics/native/juce_NSViewComponentPeer_mac.mm": ["T3K_ZOOM_TOGGLE"],
        "juce_gui_basics/native/accessibility/juce_Accessibility_windows.cpp": ["T3K_UIA_ANNOUNCE"],
        "juce_core/native/juce_Network_curl.cpp": ["Ardour's bundled NSS curl"],
    }
    found = {}
    for path, names in markers.items():
        source = read(modules / path)
        for name in names:
            found[name] = name.encode() in source if source is not None else None
    return found


def report(root):
    libs = root / "libs"
    project = checkout(root)
    version = (read(root / "VERSION") or b"").strip().decode("utf-8", errors="replace")
    project["version"] = version if re.fullmatch(VERSION, version) else None
    bootstrap = read(root / "cmake/cpm.cmake") or b""
    match = re.search(rb"(?m)^set\(CPM_DOWNLOAD_VERSION ([0-9]+\.[0-9]+\.[0-9]+)\)", bootstrap)
    cpm_version = match[1].decode() if match else None
    cpm = read(libs / "cpm" / f"CPM_{cpm_version}.cmake") if match else None

    modules = {name: submodule(root, "plugin/" + name)
               for name in ("AudioDSPTools", "NeuralAmpModelerCore", "nam-a2-engine")}
    modules["Eigen"] = submodule(root / "plugin/NeuralAmpModelerCore", "Dependencies/eigen")
    for name in ("clap", "clap-helpers"):
        modules[name] = submodule(libs / "clap-juce-extensions", "clap-libs/" + name)
    packages = {name: dependency(libs / name.lower(), tag) for name, tag in cpm_pins(root).items()}
    return {
        "project": project,
        "submodules": modules,
        "cpm_bootstrap": {"version": cpm_version,
                          "sha256": hashlib.sha256(cpm).hexdigest() if cpm is not None else None},
        "cpm_packages": packages,
        "juce_patch_markers": juce_markers(libs / "juce/modules"),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", nargs="?", type=Path, default=Path(__file__).resolve().parents[1],
                        help="source checkout (defaults to the project containing this script)")
    args = parser.parse_args()
    if not (args.root / "CMakeLists.txt").is_file():
        parser.error("expected a TONE3000 source directory")
    print(json.dumps(report(args.root), indent=2, sort_keys=True))
