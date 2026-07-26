#!/usr/bin/env python3
"""Determinism, schema, coverage, and privacy tests for local telemetry."""

import json
from pathlib import Path
import subprocess
import tempfile
import unittest
import zlib


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = 0x2CBE5CBF


class TelemetryTests(unittest.TestCase):
    def generate(self, path: Path) -> bytes:
        result = subprocess.run(
            [str(BINARY), "--telemetry-test", str(path)],
            cwd=ROOT,
            check=True,
            capture_output=True,
            text=True,
        )
        self.assertIn(
            "PASS telemetry game=kilix-fantasy schema=1",
            result.stdout,
        )
        return path.read_bytes()

    def test_report_is_reproducible_private_and_complete(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            first = self.generate(root / "first.json")
            second = self.generate(root / "second.json")

        self.assertEqual(first, second)
        self.assertEqual(zlib.crc32(first), EXPECTED_CRC)
        self.assertTrue(first.endswith(b"\n"))
        self.assertEqual(first.count(b"\n"), 1)
        report = json.loads(first)
        self.assertEqual(
            list(report),
            [
                "schema_version",
                "game",
                "scope",
                "privacy",
                "catalog_dimensions",
                "time",
                "atb",
                "commands",
                "builds",
                "learning",
                "economy",
                "progression",
                "outcomes",
            ],
        )
        self.assertEqual(report["schema_version"], 1)
        self.assertEqual(report["game"], "kilix-fantasy")
        self.assertEqual(report["scope"], "explicit-local-session")
        self.assertEqual(
            report["privacy"],
            {
                "network": False,
                "timestamps": False,
                "free_text": False,
                "catalog_indices_only": True,
            },
        )
        self.assertEqual(
            report["catalog_dimensions"],
            {"commands": 8, "roster": 15, "gear": 168, "summons": 18},
        )
        self.assertEqual(len(report["commands"]), 8)
        self.assertEqual(len(report["builds"]["roster_encounters"]), 15)
        self.assertEqual(len(report["builds"]["gear_encounters"]), 168)
        self.assertEqual(len(report["builds"]["summon_encounters"]), 18)
        self.assertGreaterEqual(sum(report["commands"]), 4)
        self.assertGreater(sum(report["builds"]["roster_encounters"]), 0)
        self.assertGreater(sum(report["builds"]["gear_encounters"]), 0)
        self.assertGreater(sum(report["builds"]["summon_encounters"]), 0)
        self.assertGreaterEqual(
            report["time"]["ticks"], report["time"]["battle_ticks"]
        )
        self.assertGreater(report["time"]["battle_ticks"], 0)
        for value in report["atb"].values():
            self.assertGreater(value, 0)
        for value in report["learning"].values():
            self.assertGreater(value, 0)
        for value in report["economy"].values():
            self.assertGreater(value, 0)
        for key in (
            "events_completed",
            "story_flags_gained",
            "story_flags_set",
            "cinematics_completed",
            "world_changes",
            "maximum_quest_stage",
            "current_quest_stage",
            "current_world",
        ):
            self.assertGreater(report["progression"][key], 0)
        for value in report["outcomes"].values():
            self.assertGreater(value, 0)

        strings: list[str] = []

        def collect_strings(value: object) -> None:
            if isinstance(value, str):
                strings.append(value)
            elif isinstance(value, dict):
                for child in value.values():
                    collect_strings(child)
            elif isinstance(value, list):
                for child in value:
                    collect_strings(child)

        collect_strings(report)
        self.assertEqual(
            strings,
            ["kilix-fantasy", "explicit-local-session"],
        )
        lower = first.lower()
        for forbidden in (
            b"/home/",
            b"@",
            b"hostname",
            b"username",
            b"email",
            b"message",
            b"\"path\"",
            b"filename",
        ):
            self.assertNotIn(forbidden, lower)

    def test_report_mode_requires_an_explicit_output_path(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--telemetry-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--telemetry-test FILE", result.stderr)


if __name__ == "__main__":
    unittest.main()
