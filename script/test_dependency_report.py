"""Offline tests for the support report. No checkout or network required."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).with_name("dependency-report.py")
spec = importlib.util.spec_from_file_location("dependency_report", SCRIPT)
inventory = importlib.util.module_from_spec(spec)
spec.loader.exec_module(inventory)


class DependencyReportTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def test_source_archive_and_uninitialized_submodule(self):
        (self.root / "plugin/AudioDSPTools").mkdir(parents=True)
        self.write("libs/juce/modules/juce_audio_devices/audio_io/juce_AudioDeviceManager.cpp",
                   "// T3K_AUDIO_DEFAULT_SETUP")
        with patch.object(subprocess, "check_output") as command:
            data = inventory.report(self.root)
            command.assert_not_called()
        self.assertFalse(data["submodules"]["AudioDSPTools"]["populated"])
        juce = data["cpm_packages"]["JUCE"]
        self.assertTrue(juce["populated"])
        self.assertIsNone(juce["head"])
        self.assertIsNone(juce["tracked_changes"])
        markers = data["juce_patch_markers"]
        self.assertTrue(markers["T3K_AUDIO_DEFAULT_SETUP"])
        self.assertFalse(markers["T3K_CALLBACK_ENFORCER_NULL_SAFE"])
        self.assertIsNone(markers["T3K_UIA_ANNOUNCE"])

    def test_tag_matches_even_when_patched(self):
        revision = "a" * 40
        with patch.object(inventory, "git", side_effect=[revision, " M private.cpp", revision]):
            info = inventory.dependency(self.root, "9.0.7")
        self.assertTrue(info["matches_pin"])
        self.assertTrue(info["tracked_changes"])
        self.assertNotIn("private.cpp", json.dumps(info))

    def test_missing_tag_and_failed_status_are_unknown(self):
        with patch.object(inventory, "git", side_effect=["a" * 40, None, None]):
            info = inventory.dependency(self.root, "9.0.7")
        self.assertIsNone(info["matches_pin"])
        self.assertIsNone(info["tracked_changes"])

    def test_clean_submodule_can_be_at_the_wrong_revision(self):
        pin = "b" * 40
        entry = f"160000 commit {pin}\tplugin/AudioDSPTools"
        with patch.object(inventory, "git", side_effect=[entry, "a" * 40, ""]):
            info = inventory.submodule(self.root, "plugin/AudioDSPTools")
        self.assertEqual(info["pin"], pin)
        self.assertFalse(info["matches_pin"])
        self.assertFalse(info["tracked_changes"])

    def test_cli_is_deterministic_and_does_not_repeat_arbitrary_input(self):
        self.write("VERSION", "private-data")
        self.write("CMakeLists.txt", """CPMAddPackage(
    NAME JUCE
    GIT_TAG 9.0.7
    GITHUB_REPOSITORY private-data/example
)
CPMAddPackage(
    NAME freetype
    GIT_TAG https://private-data.example/
)
""")
        pin = "c" * 40
        self.write("plugin/CMakeLists.txt", f"CPMAddPackage(\n NAME clap-juce-extensions\n GIT_TAG {pin}\n)")
        command = [sys.executable, "-B", SCRIPT, self.root]
        output = subprocess.check_output(command, text=True)
        self.assertEqual(output, subprocess.check_output(command, text=True))
        self.assertNotIn("private-data", output)
        self.assertNotIn("/", output)
        self.assertNotIn("\\", output)
        data = json.loads(output)
        self.assertIsNone(data["project"]["version"])
        packages = data["cpm_packages"]
        self.assertIsNone(packages["freetype"]["pin"])
        self.assertEqual(packages["JUCE"]["pin"], "9.0.7")
        self.assertEqual(packages["clap-juce-extensions"]["pin"], pin)


if __name__ == "__main__":
    unittest.main()
