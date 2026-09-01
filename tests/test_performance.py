#!/usr/bin/env python3
"""Maximum-load render, resource, and supported-rate performance coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
# CAST-1: the party battle sheet moved from 24x24 to the spec 9.4
# 24x32 cell, which adds 288x128x4 = 147456 bytes of decoded atlas
# (34231296 -> 34378752) and repaints every party actor.
# BACKDROP-1 moved the world plates; BOUNDARY-1 then moved the field scene's
# depth and target-tag composition. Runtime bytes remain exactly unchanged.
EXPECTED_CRC = "15df350c"


class PerformanceRuntimeTests(unittest.TestCase):
    def test_maximum_load_audit_passes(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--performance-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertEqual(
            result.stdout,
            "PASS performance game=kilix-fantasy actors=7 effects=64 "
            "rates=15/30/60/120 ticks=60 frames=225 scenes=14 "
            "low=480x270 graphics=90292224/134217728 budgets=pass "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--performance-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--performance-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
