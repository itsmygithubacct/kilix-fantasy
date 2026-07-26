#!/usr/bin/env python3
"""Major world transformation traversal, retention, and migration coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "715ce42e"


class WorldTransformTests(unittest.TestCase):
    def matrix(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--world-transform-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_world_transform_matrix_is_deterministic(self) -> None:
        first = self.matrix()
        second = self.matrix()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS world-transform game=kilix-fantasy states=3 "
            "variants=291 domains=6 retention=8 migrations=v9-v12 "
            f"music=8 hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--world-transform-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--world-transform-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
