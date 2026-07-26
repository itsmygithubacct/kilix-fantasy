#!/usr/bin/env python3
"""Equipment compatibility, weapon-style, and preview coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "995dac31"


class EquipmentEligibilityTests(unittest.TestCase):
    def matrix(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--equipment-eligibility-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_matrix_and_preview_are_deterministic(self) -> None:
        first = self.matrix()
        second = self.matrix()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS equipment-eligibility game=kilix-fantasy "
            "members=15 gear=168 styles=5 preview=exact "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--equipment-eligibility-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--equipment-eligibility-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
