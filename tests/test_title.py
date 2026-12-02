#!/usr/bin/env python3
"""Title front end, attract demo, difficulty and version coverage."""

from pathlib import Path
import re
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
TITLE_FRAMES = [
    "title-01-intro-reveal",
    "title-02-intro-prompt",
    "title-03-menu-new",
    "title-04-menu-continue",
    "title-05-difficulty",
    "title-06-difficulty-veteran",
    "title-07-settings",
    "title-08-controls",
    "title-09-menu-large",
    "title-10-menu-contrast",
    "title-11-attract-village",
    "title-12-attract-field",
    "title-13-attract-battle",
    "title-14-attract-battle-late",
    "title-15-attract-story",
]


def run(*arguments: str) -> subprocess.CompletedProcess:
    return subprocess.run(
        [str(BINARY), *arguments],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )


class TitleTests(unittest.TestCase):
    def test_title_audit_is_deterministic(self) -> None:
        first = run("--title-test")
        second = run("--title-test")
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        self.assertEqual(first.stdout, second.stdout)
        self.assertRegex(
            first.stdout,
            r"^PASS title game=kilix-fantasy items=6 difficulties=3 "
            r"attract=36s demo=field-battle-cinematic pointer=hit-test "
            r"hash=[0-9a-f]{8}\n$",
        )

    def test_difficulty_audit_is_deterministic(self) -> None:
        first = run("--difficulty-test")
        second = run("--difficulty-test")
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        self.assertEqual(first.stdout, second.stdout)
        self.assertRegex(
            first.stdout,
            r"^PASS difficulty game=kilix-fantasy levels=3 "
            r"standard=identity persistence=v12 hash=[0-9a-f]{8}\n$",
        )

    def test_title_capture_writes_every_frame(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            result = run("--title-capture", directory)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("frames=15 size=960x540", result.stdout)
            for name in TITLE_FRAMES:
                frame = Path(directory) / f"{name}.ppm"
                self.assertTrue(frame.is_file(), name)
                header = frame.read_bytes()[:15]
                self.assertTrue(header.startswith(b"P6\n960 540\n255\n"),
                                name)

    def test_version_matches_release(self) -> None:
        result = run("--version")
        self.assertEqual(result.returncode, 0, result.stderr)
        makefile = (ROOT / "Makefile").read_text(encoding="utf-8")
        release = re.search(r"^RELEASE_VERSION := (\S+)$", makefile,
                            re.MULTILINE)
        self.assertIsNotNone(release)
        self.assertIn(release.group(1), result.stdout)

    def test_usage_lists_front_end_flags(self) -> None:
        result = run("--no-such-flag")
        self.assertNotEqual(result.returncode, 0)
        for flag in ("--skip-title", "--title-test", "--title-capture",
                     "--difficulty-test"):
            self.assertIn(flag, result.stderr)

    def test_modes_reject_extra_arguments(self) -> None:
        for mode in ("--title-test", "--difficulty-test"):
            result = run(mode, "extra")
            self.assertEqual(result.returncode, 2, mode)


if __name__ == "__main__":
    unittest.main()
