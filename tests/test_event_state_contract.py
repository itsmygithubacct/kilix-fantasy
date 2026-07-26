#!/usr/bin/env python3
"""Authored event condition, operation, and state round-trip coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "a52be7a6"


class EventStateContractTests(unittest.TestCase):
    def matrix(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--event-state-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_event_state_matrix_is_deterministic(self) -> None:
        first = self.matrix()
        second = self.matrix()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS event-state game=kilix-fantasy conditions=8 "
            "inspections=6 operations=31 roundtrip=v12 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--event-state-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--event-state-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
