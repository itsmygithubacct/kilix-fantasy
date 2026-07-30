#!/usr/bin/env python3
"""Integrated runtime coverage for clue-discovered optional world content."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "83d39c5e"


class OptionalWorldTests(unittest.TestCase):
    def audit(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--optional-world-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_optional_world_audit_is_deterministic(self) -> None:
        first = self.audit()
        second = self.audit()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS optional-world game=kilix-fantasy clues=8 "
            "recruitments=2 dungeons=1 bosses=2 secrets=10 civic=7 "
            "consequences=1 stories=12 critical=skippable "
            f"persistence=v12 hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--optional-world-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--optional-world-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
