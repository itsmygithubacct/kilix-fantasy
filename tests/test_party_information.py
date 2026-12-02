#!/usr/bin/env python3
"""Deterministic party-information presentation and catalog coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "8acb25ed"


class PartyInformationTests(unittest.TestCase):
    def replay(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--party-information-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_party_information_audit_is_deterministic(self) -> None:
        first = self.replay()
        second = self.replay()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS party-information game=kilix-fantasy pages=6 lines=8 "
            "gear=168 spells=32 summons=18 commands=29 sorts=4 filters=3 "
            "pseudo=complete-wrap persistence=v12 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--party-information-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--party-information-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
