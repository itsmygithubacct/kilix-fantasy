#!/usr/bin/env python3
"""Fresh-install, crash-recovery, logging, and soak coverage."""

from __future__ import annotations

import json
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
SOAK_RUNNER = ROOT / "tools" / "run_soak.py"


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
