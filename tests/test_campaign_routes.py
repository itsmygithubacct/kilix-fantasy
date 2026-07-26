#!/usr/bin/env python3
"""Five-profile authored campaign replay and continuation coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "fe006792"


class CampaignRouteTests(unittest.TestCase):
    def audit(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--campaign-route-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_five_campaign_routes_are_deterministic(self) -> None:
        first = self.audit()
        second = self.audit()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS campaign-route game=kilix-fantasy profiles=5 worlds=3 "
            "endings=3 saves=25 convergence=durable-v12 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--campaign-route-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--campaign-route-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
