#!/usr/bin/env python3
"""Transactional loadout management and inventory conservation coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "111793df"


class LoadoutSafetyTests(unittest.TestCase):
    def audit(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--loadout-safety-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_transactions_and_conservation_are_deterministic(self) -> None:
        first = self.audit()
        second = self.audit()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS loadout-safety game=kilix-fantasy operations=6 "
            "focuses=12 strategies=3 cases=384 inventory=conserved "
            "rosters=active-reserve-scenario persistence=v12 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--loadout-safety-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--loadout-safety-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
