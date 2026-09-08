#!/usr/bin/env python3
"""Maximum-load render, resource, and supported-rate performance coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
# Painted scene residency is measured after the workload so cold loads and
# the peak of the two streaming slots are included in the memory budget.
EXPECTED_CRC = "563ba663"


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
            "low=480x270 graphics=106598400/134217728 budgets=pass "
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
