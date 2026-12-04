import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

class MakeCommandTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="buddy make ")
        self.directory = Path(self.temporary.name)
        self.calls = self.directory / "calls.jsonl"
        self.pio = self.directory / "fake pio"
        self.pio.write_text('''#!/usr/bin/env python3
import json, os, sys
with open(os.environ["BUDDY_MAKE_CALLS"], "a") as f:
    f.write(json.dumps(sys.argv[1:]) + "\\n")
if os.environ.get("BUDDY_MAKE_FAIL") and "run" in sys.argv:
    raise SystemExit(7)
''')
        self.pio.chmod(0o755)

    def tearDown(self):
        self.temporary.cleanup()

    def run_make(self, target, fail=False, **values):
        env = os.environ.copy()
        for key in ["PORT", "BOARD", "FEATHER_PORT", "LITE_PORT", "MAKEFLAGS", "MFLAGS"]:
            env.pop(key, None)
        env["BUDDY_MAKE_CALLS"] = str(self.calls)
        if fail:
            env["BUDDY_MAKE_FAIL"] = "1"
        args = ["make", "--no-print-directory", target, "PIO=" + str(self.pio)]
        args += [key + "=" + value for key, value in values.items()]
        result = subprocess.run(args, cwd=ROOT, env=env, capture_output=True, text=True)
        calls = [json.loads(line) for line in self.calls.read_text().splitlines()] if self.calls.exists() else []
        return result.returncode, calls

    def test_missing_or_duplicate_pair_ports_prevent_both_uploads(self):
        code, calls = self.run_make("upload-all", FEATHER_PORT="same", LITE_PORT="same")
        self.assertNotEqual(code, 0)
        self.assertEqual(calls, [])
        code, calls = self.run_make("upload-all", FEATHER_PORT="one")
        self.assertNotEqual(code, 0)
        self.assertEqual(calls, [])

    def test_press_view_is_laptop_only_and_preserves_spaced_port(self):
        code, calls = self.run_make("press-view", UV=str(self.pio), PORT="feather port", DURATION="3")
        self.assertEqual(code, 0)
        self.assertEqual(calls, [["run", "python", "tools/press_view.py", "--port", "feather port",
                                 "--duration", "3"]])

    def test_pair_upload_preserves_board_identity_and_spaced_arguments(self):
        code, calls = self.run_make("upload-all", FEATHER_PORT="feather port", LITE_PORT="lite port")
        self.assertEqual(code, 0)
        self.assertEqual(calls, [
            ["run", "-e", "glove_feather1", "-t", "upload", "--upload-port", "feather port"],
            ["run", "-e", "glove_lite", "-t", "upload", "--upload-port", "lite port"]])

    def test_demo_upload_uses_separate_images_on_both_boards(self):
        code, calls = self.run_make("upload-demo", FEATHER_PORT="feather port", LITE_PORT="lite port")
        self.assertEqual(code, 0)
        self.assertEqual(calls, [
            ["run", "-e", "glove_feather1_demo", "-t", "upload", "--upload-port", "feather port"],
            ["run", "-e", "glove_lite_demo", "-t", "upload", "--upload-port", "lite port"]])

    def test_demo_missing_or_duplicate_ports_prevent_uploads(self):
        for values in ({}, {"FEATHER_PORT": "same", "LITE_PORT": "same"}):
            code, calls = self.run_make("upload-demo", **values)
            self.assertNotEqual(code, 0)
            self.assertEqual(calls, [])

    def test_demo_first_failure_stops_second_upload(self):
        code, calls = self.run_make("upload-demo", fail=True, FEATHER_PORT="f", LITE_PORT="l")
        self.assertNotEqual(code, 0)
        self.assertEqual(len(calls), 1)

    def test_sos_pair_needs_no_ports_and_does_not_invoke_uploader(self):
        code, calls = self.run_make("test-sos", UV=str(self.pio), DURATION="4")
        self.assertEqual(code, 0)
        self.assertEqual(calls, [["run", "python", "tools/sos_pair.py", "--duration", "4"]])

    def test_first_upload_failure_stops_second_board(self):
        code, calls = self.run_make("upload-all", fail=True, FEATHER_PORT="f", LITE_PORT="l")
        self.assertNotEqual(code, 0)
        self.assertEqual(len(calls), 1)

    def test_isolated_test_requires_explicit_valid_board(self):
        code, calls = self.run_make("test-sensor", PORT="p", BOARD="unknown")
        self.assertNotEqual(code, 0)
        self.assertEqual(calls, [])

    def test_sensor_test_uses_sensor_profile_and_then_console(self):
        code, calls = self.run_make("test-sensor", PORT="p", BOARD="lite")
        self.assertEqual(code, 0)
        self.assertEqual(calls[0][2], "glove_lite_sensor")
        self.assertEqual(calls[1], ["device", "monitor", "--port", "p", "--baud", "115200", "--filter", "send_on_enter"])

    def test_buzzer_and_radio_tests_select_isolated_profiles(self):
        code, calls = self.run_make("test-buzzer", PORT="p", BOARD="feather1")
        self.assertEqual(code, 0)
        self.assertEqual(calls[0][2], "glove_feather1_buzzer")
        self.calls.unlink()
        code, calls = self.run_make("test-radio", PORT="p", BOARD="lite")
        self.assertEqual(code, 0)
        self.assertEqual(calls[0][2], "lora_test_lite")

    def test_original_hr_comparison_uses_isolated_profile(self):
        code, calls = self.run_make("test-original-heart-rate", PORT="p", BOARD="feather1")
        self.assertEqual(code, 0)
        self.assertEqual(calls[0][2], "glove_feather1_sensor_original_hr")
        self.assertEqual(calls[1], ["device", "monitor", "--port", "p", "--baud", "115200", "--filter", "send_on_enter"])

    def test_full_interactive_test_uploads_both_and_monitors_feather(self):
        code, calls = self.run_make("test-all", FEATHER_PORT="f", LITE_PORT="l")
        self.assertEqual(code, 0)
        self.assertEqual([calls[0][2], calls[1][2]], ["glove_feather1", "glove_lite"])
        self.assertEqual(calls[2][3], "f")
