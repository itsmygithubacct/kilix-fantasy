#!/usr/bin/env python3
"""Fixed-step render cadence and hard-pause invariance coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "2b0fdaea"


class CadenceTests(unittest.TestCase):
    def cadence(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--cadence-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_cadence_matrix_is_deterministic(self) -> None:
        first = self.cadence()
        second = self.cadence()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS cadence game=kilix-fantasy rates=4 pauses=5 "
            "messages=5 presentation=3 actions=8 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--cadence-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--cadence-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
