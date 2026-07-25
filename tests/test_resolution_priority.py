#!/usr/bin/env python3
"""Atomic battle-resolution priority and terminal-outcome coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "abe96612"


class ResolutionPriorityTests(unittest.TestCase):
    def matrix(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--resolution-priority-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_resolution_matrix_is_deterministic(self) -> None:
        first = self.matrix()
        second = self.matrix()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS resolution-priority game=kilix-fantasy vectors=6 "
            "redirect=intercept-cover-reflect "
            "reactions=counter-final terminal=defeat-first "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--resolution-priority-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--resolution-priority-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
