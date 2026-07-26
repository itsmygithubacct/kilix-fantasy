#!/usr/bin/env python3
"""Smoke-test the portable archive from its extracted runtime layout."""

from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

from verify_package import verify


def set_install_permissions(root: Path, read_only: bool) -> None:
    paths = sorted(
        root.rglob("*"),
        key=lambda path: len(path.parts),
        reverse=not read_only,
    )
    for path in paths:
        if path.is_dir():
            path.chmod(0o555 if read_only else 0o755)
        elif path == root / "kilix-fantasy":
            path.chmod(0o555 if read_only else 0o755)
        else:
            path.chmod(0o444 if read_only else 0o644)
    root.chmod(0o555 if read_only else 0o755)


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_package_runtime.py ARCHIVE")
    archive_path = Path(sys.argv[1])
    verify(archive_path)
    with tempfile.TemporaryDirectory() as directory:
        temporary_root = Path(directory)
        root = temporary_root / "install"
        user_data = temporary_root / "user-data"
        root.mkdir()
        user_data.mkdir()
        with zipfile.ZipFile(archive_path) as archive:
            archive.extractall(root)
        binary = root / "kilix-fantasy"
        binary.chmod(0o755)
        (root / "event-boundary-test").mkdir()
        (root / "save-system-test").mkdir()
        for arguments in (
            ("--version",),
            ("--selftest",),
            ("--campaign-test",),
            ("--campaign-route-test",),
            ("--field-guide-test",),
            ("--special-sequence-test",),
            ("--battle-reward-test",),
            ("--battle-explanation-test",),
            ("--protected-goods-test",),
            ("--row-rules-test",),
            ("--equipment-eligibility-test",),
            ("--action-lifecycle-test",),
            ("--resolution-priority-test",),
            ("--enemy-ai-test",),
            ("--cadence-test",),
            ("--battle-speed-test",),
            ("--battle-settings-test",),
            ("--settings-test",),
            ("--save-boundary-test",),
            (
                "--save-system-test",
                str(root / "save-system-test"),
            ),
            (
                "--event-boundary-test",
                str(root / "event-boundary-test"),
            ),
            ("--magic-contract-test",),
            ("--event-state-test",),
            ("--world-transform-test",),
            ("--interior-test",),
            ("--dungeon-kit-test",),
            ("--town-service-test",),
            ("--encounter-kit-test",),
            ("--boss-catalog-test",),
            ("--character-story-test",),
            ("--optional-world-test",),
            ("--air-travel-test",),
            ("--localization-test",),
            ("--performance-test",),
            ("--party-information-test",),
            ("--loadout-safety-test",),
            ("--input-test",),
            ("--controls-check", str(root / "controls.cfg")),
            ("--telemetry-test", str(root / "runtime-telemetry.json")),
            ("--audio-test",),
            ("--audio-state-test",),
            ("--graphics-test",),
            ("--render-test", str(root / "runtime-render.ppm")),
            (
                "--localization-render-test",
                str(root / "runtime-localization.ppm"),
            ),
            (
                "--cinematic-render-test",
                str(root / "runtime-cinematic.ppm"),
            ),
        ):
            subprocess.run(
                [str(binary), *arguments],
                cwd=root,
                check=True,
                stdout=subprocess.DEVNULL,
            )
        set_install_permissions(root, True)
        try:
            for arguments in (
                ("--production-test", str(user_data)),
                ("--soak-test",),
            ):
                subprocess.run(
                    [str(binary), *arguments],
                    cwd=root,
                    check=True,
                    stdout=subprocess.DEVNULL,
                )
        finally:
            set_install_permissions(root, False)
    print(
        "PASS package runtime version=1 simulation=38 controls=1 telemetry=1 "
        "audio=2 graphics=1 render=4"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
