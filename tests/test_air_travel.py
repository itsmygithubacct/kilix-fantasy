#!/usr/bin/env python3
"""Deterministic Starling Kite destination and landing coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "72d7dfaa"


class AirTravelTests(unittest.TestCase):
    def replay(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--air-travel-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_air_travel_replay_is_deterministic(self) -> None:
        first = self.replay()
        second = self.replay()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS air-travel game=kilix-fantasy destinations=4 optional=1 "
            "landing=safe persistence=v11 free-flight=retained "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--air-travel-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--air-travel-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
