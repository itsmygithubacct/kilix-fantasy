#!/usr/bin/env python3
"""Fresh-install, crash-recovery, logging, and soak coverage."""

from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
SOAK_RUNNER = ROOT / "tools" / "run_soak.py"

SPEC = importlib.util.spec_from_file_location("run_soak", SOAK_RUNNER)
assert SPEC is not None and SPEC.loader is not None
SOAK = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SOAK)


class SoakPolicyTests(unittest.TestCase):
    def test_clock_and_simulation_have_separate_limits(self) -> None:
        rules = json.loads((ROOT / "content/rules.json").read_text(encoding="utf-8"))
        soak = rules["production"]["soak"]
        self.assertEqual(SOAK.QUALIFICATION_SECONDS, 12 * 60 * 60)
        self.assertEqual(
            soak["wall_qualification_seconds"], SOAK.QUALIFICATION_SECONDS
        )
        self.assertEqual(soak["qualification_logical_hours"], 24)
        self.assertEqual(SOAK.EXPECTED["qualification"]["hours"], 24)

    def test_only_a_sustained_qualification_run_counts(self) -> None:
        for mode, requested, elapsed, cycles, expected in (
            ("qualification", 43200, 43199.999, 1, False),
            ("qualification", 43200, 43200, 1, True),
            ("qualification", 48000, 48009.5, 10, True),
            ("qualification", 86400, 48009.5, 10, True),
            ("qualification", 43199, 43201, 2, False),
            ("qualification", None, 43201, 2, False),
            ("qualification", 43200, 43201, 0, False),
            ("smoke", 43200, 43201, 2, False),
        ):
            with self.subTest(
                mode=mode, requested=requested, elapsed=elapsed, cycles=cycles
            ):
                self.assertIs(
                    SOAK.qualifies(mode, requested, elapsed, cycles), expected
                )


class ProductionRuntimeTests(unittest.TestCase):
    def test_fresh_install_and_crash_audit_passes(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            completed = subprocess.run(
                [str(BINARY), "--production-test", directory],
                cwd=ROOT,
                check=True,
                text=True,
                stdout=subprocess.PIPE,
            )
        self.assertEqual(
            completed.stdout.strip(),
            "PASS production game=kilix-fantasy paths=xdg-home-private "
            "logs=bounded-16384 crash=sigkill-recovery "
            "platform=64-bit-le package=read-only-ready hash=b54abe1e",
        )

    def test_soak_smoke_and_runner_report_pass(self) -> None:
        completed = subprocess.run(
            [str(BINARY), "--soak-test"],
            cwd=ROOT,
            check=True,
            text=True,
            stdout=subprocess.PIPE,
        )
        self.assertIn(
            "kind=smoke logical-hours=1 ticks=216000", completed.stdout
        )
        self.assertIn("campaigns=1", completed.stdout)
        self.assertIn("hash=f1ddf7f5", completed.stdout)
        with tempfile.TemporaryDirectory() as directory:
            report_path = Path(directory) / "soak.json"
            runner = subprocess.run(
                [
                    "python3",
                    str(SOAK_RUNNER),
                    "--binary",
                    str(BINARY),
                    "--cycles",
                    "1",
                    "--report",
                    str(report_path),
                ],
                cwd=ROOT,
                check=True,
                text=True,
                stdout=subprocess.PIPE,
            )
            report = json.loads(report_path.read_text(encoding="utf-8"))
        self.assertIn("qualified=no", runner.stdout)
        self.assertEqual(report["status"], "passed")
        self.assertEqual(report["mode"], "smoke")
        self.assertEqual(report["cycles"], 1)
        self.assertFalse(report["qualified"])
        self.assertEqual(report["totals"]["logical_hours"], 1)
        self.assertEqual(report["totals"]["campaigns"], 1)

    def test_modes_reject_invalid_arguments(self) -> None:
        for arguments in (
            ("--production-test",),
            ("--production-test", "relative"),
            ("--soak-test", "extra"),
            ("--soak-qualification-test", "extra"),
        ):
            completed = subprocess.run(
                [str(BINARY), *arguments],
                cwd=ROOT,
                check=False,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
            self.assertNotEqual(completed.returncode, 0)


if __name__ == "__main__":
    unittest.main()
