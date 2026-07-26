#!/usr/bin/env python3
"""Authored encounter-template, optional-boss, and atlas-mapping coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "025c263b"


class EncounterKitTests(unittest.TestCase):
    def audit(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--encounter-kit-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_five_role_optional_boss_audit_is_deterministic(self) -> None:
        first = self.audit()
        second = self.audit()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS encounter-kit game=kilix-fantasy templates=1 roles=5 "
            "formations=5 boss=resumable optional=independent "
            "enemy-mappings=100 persistence=v12 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--encounter-kit-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--encounter-kit-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
