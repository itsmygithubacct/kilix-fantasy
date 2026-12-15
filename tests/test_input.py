#!/usr/bin/env python3
"""Semantic keyboard/controller action-walk and remapping coverage."""

from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
CONTROLS = ROOT / "controls.cfg"
EXPECTED_ACTION_CRC = "8603fdf6"
# CAST-1: the prompt walk renders the formation and battle screens,
# so the authored Kilix Land party rows move this hash.
# BOUNDARY-1: the field pair now renders a compact target-anchored tag.
# Painted battle placement and field camera bounds change the scene pixels;
# the semantic action walk retains its independent checksum above.
# These prompt fixtures deliberately render without loaded graphics; missing
# actor assets now leave no procedurally drawn substitute in the scene.
# Only the two Help frames change with the menu and withdrawal hints.
EXPECTED_PROMPT_CRC = "ad1d599c"


class InputTests(unittest.TestCase):
    def run_input_test(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--input-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_device_matrix_and_action_walk_are_deterministic(self) -> None:
        first = self.run_input_test()
        second = self.run_input_test()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS input game=kilix-fantasy actions=41 devices=2 "
            "walks=2 prompts=12 hotplug=1 "
            f"hash={EXPECTED_ACTION_CRC} prompt={EXPECTED_PROMPT_CRC}\n",
        )

    def test_packaged_default_controls_validate(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--controls-check", str(CONTROLS)],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(
            result.stdout,
            "PASS controls game=kilix-fantasy schema=1 bindings=63\n",
        )
        self.assertEqual(result.stderr, "")

    def test_menu_and_withdrawal_are_separate(self) -> None:
        bindings = CONTROLS.read_text(encoding="utf-8").splitlines()
        self.assertIn("keyboard.cancel=ESCAPE", bindings)
        self.assertIn("keyboard.withdraw=BACKSPACE", bindings)
        self.assertIn("keyboard.quit=Q", bindings)

    def test_custom_remap_validates(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "custom-controls.cfg"
            path.write_text(
                "version=1\n"
                "repeat-delay-ms=500\n"
                "repeat-interval-ms=100\n"
                "dead-zone=9000\n"
                "keyboard.confirm=K\n"
                "controller.confirm=B11\n",
                encoding="utf-8",
            )
            result = subprocess.run(
                [str(BINARY), "--controls-check", str(path)],
                cwd=ROOT,
                capture_output=True,
                text=True,
            )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("PASS controls game=kilix-fantasy schema=1", result.stdout)

    def test_invalid_or_incomplete_remap_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            malformed = root / "malformed.cfg"
            malformed.write_text(
                "version=1\nkeyboard.confirm=NOT-A-KEY\n",
                encoding="utf-8",
            )
            missing = root / "missing.cfg"
            missing.write_text(
                "version=1\nkeyboard.confirm=none\n",
                encoding="utf-8",
            )
            for path in (malformed, missing):
                with self.subTest(path=path.name):
                    result = subprocess.run(
                        [str(BINARY), "--controls-check", str(path)],
                        cwd=ROOT,
                        capture_output=True,
                        text=True,
                    )
                    self.assertEqual(result.returncode, 1)
                    self.assertEqual(result.stdout, "")
                    self.assertIn("FAIL controls:", result.stderr)

    def test_input_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--input-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--input-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
