#!/usr/bin/env python3
"""Authored event suspension and committed-state recovery coverage."""

from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "64ea9b2e"


class EventBoundaryTests(unittest.TestCase):
    def matrix(self) -> str:
        with tempfile.TemporaryDirectory() as directory:
            result = subprocess.run(
                [str(BINARY), "--event-boundary-test", directory],
                cwd=ROOT,
                capture_output=True,
                text=True,
            )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_boundary_matrix_is_deterministic(self) -> None:
        first = self.matrix()
        second = self.matrix()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS event-boundary game=kilix-fantasy authored=9 "
            "storage=3 recovery=last-commit "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_requires_exactly_one_directory(self) -> None:
        for arguments in (
            ["--event-boundary-test"],
            ["--event-boundary-test", "/tmp", "extra"],
        ):
            with self.subTest(arguments=arguments):
                result = subprocess.run(
                    [str(BINARY), *arguments],
                    cwd=ROOT,
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(result.returncode, 2)
                self.assertIn(
                    "--event-boundary-test DIR", result.stderr
                )

    def test_mode_rejects_relative_directory(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--event-boundary-test", "relative"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, "")
        self.assertIn(
            "needs an absolute test directory", result.stderr
        )


if __name__ == "__main__":
    unittest.main()
