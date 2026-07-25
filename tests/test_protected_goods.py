#!/usr/bin/env python3
"""Lifecycle coverage for protected key goods and covenant records."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "618a774e"


class ProtectedGoodsTests(unittest.TestCase):
    def lifecycle(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--protected-goods-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_lifecycle_is_separate_persistent_and_protected(self) -> None:
        first = self.lifecycle()
        second = self.lifecycle()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS protected-goods game=kilix-fantasy keys=3 "
            "covenants=10 capacity=separate disposal=blocked "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--protected-goods-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--protected-goods-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
