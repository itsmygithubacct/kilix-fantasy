#!/usr/bin/env python3
"""Minor-interior traversal, role, and continuation coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "74d6176b"


class InteriorTests(unittest.TestCase):
    def audit(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--interior-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_full_interior_catalog_is_deterministic(self) -> None:
        first = self.audit()
        second = self.audit()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS interior game=kilix-fantasy maps=80 variants=240 "
            "routes=160 roles=30/11/6/33 persistence=v12 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--interior-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--interior-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
