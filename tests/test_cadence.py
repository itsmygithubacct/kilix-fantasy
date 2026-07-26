#!/usr/bin/env python3
"""Fixed-step cadence, battle-speed, and hard-pause invariance coverage."""

from pathlib import Path
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
EXPECTED_CRC = "028eca4a"
EXPECTED_BATTLE_SPEED_CRC = "a6c67a69"


class CadenceTests(unittest.TestCase):
    def cadence(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--cadence-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def battle_speed(self) -> str:
        result = subprocess.run(
            [str(BINARY), "--battle-speed-test"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        return result.stdout

    def test_cadence_matrix_is_deterministic(self) -> None:
        first = self.cadence()
        second = self.cadence()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS cadence game=kilix-fantasy rates=4 pauses=5 "
            "messages=5 presentation=3 actions=8 "
            f"hash={EXPECTED_CRC}\n",
        )

    def test_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--cadence-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--cadence-test", result.stderr)

    def test_battle_speed_matrix_is_deterministic(self) -> None:
        first = self.battle_speed()
        second = self.battle_speed()
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            "PASS battle-speed game=kilix-fantasy profiles=5 "
            "pressure=ordered access=slow-pause actions=legal "
            f"rewards=stable hash={EXPECTED_BATTLE_SPEED_CRC}\n",
        )

    def test_battle_speed_mode_rejects_extra_arguments(self) -> None:
        result = subprocess.run(
            [str(BINARY), "--battle-speed-test", "extra"],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--battle-speed-test", result.stderr)


if __name__ == "__main__":
    unittest.main()
