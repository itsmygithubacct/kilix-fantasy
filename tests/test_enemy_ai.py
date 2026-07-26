#!/usr/bin/env python3
"""Enemy readiness, reactive-script, and full-catalog soak coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "abaa5620"


class EnemyAiTests(unittest.TestCase):
    def soak(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--enemy-ai-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_full_catalog_soak_is_deterministic(self) -> None:
        first = self.soak()
        second = self.soak()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS enemy-ai game=kilix-fantasy patterns=5 weighted=3 "
            "features=9 catalog=100 soak=stable "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--enemy-ai-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--enemy-ai-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
