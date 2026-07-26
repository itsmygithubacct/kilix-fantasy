#!/usr/bin/env python3
"""Atomic save-domain and state-machine boundary coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "df7e689a"
EXPECTED_SAVE_SYSTEM_CRC = "3eeace86"


class SaveBoundaryTests(unittest.TestCase):
    def matrix(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--save-boundary-test"],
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
            "PASS save-boundary game=kilix-fantasy boundaries=12 "
            "phases=7 domains=26 event-resume=7 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--save-boundary-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--save-boundary-test", result.stderr)

    def save_system_matrix(self, directory: str) -> str:
        result = subprocess.run(
            [str(BINARY), "--save-system-test", directory],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_save_system_matrix_is_deterministic(self) -> None:
        with self.subTest(run="first"):
            first = self.save_system_matrix(
                str((ROOT / "build/save-system-python-test").resolve())
            )
        with self.subTest(run="second"):
            second = self.save_system_matrix(
                str((ROOT / "build/save-system-python-test").resolve())
            )
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS save-system game=kilix-fantasy manual=3 entries=5 "
            "autosave=rotate recovery=fallback legacy=migrated "
            f"capacity=preserved hash={EXPECTED_SAVE_SYSTEM_CRC}\n",
        )

    def test_save_system_mode_validates_arguments(self) -> None:
        for arguments in (
            ["--save-system-test"],
            ["--save-system-test", "/tmp", "extra"],
            ["--save-system-test", "relative"],
        ):
            with self.subTest(arguments=arguments):
                result = subprocess.run(
                    [str(BINARY), *arguments],
                    cwd=ROOT,
                    capture_output=True,
                    text=True,
                )
                self.assertNotEqual(result.returncode, 0)
                if len(arguments) != 2:
                    self.assertIn("--save-system-test DIR", result.stderr)


if __name__ == "__main__":
    unittest.main()
