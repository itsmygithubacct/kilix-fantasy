#!/usr/bin/env python3
"""Build a deterministic, self-describing Kilix Fantasy release archive."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shlex
import subprocess
import tempfile
import zipfile

from validate_release_clean import (
    ReleaseCleanError,
    load_policy,
    validate_source,
)

EPOCH = (1980, 1, 1, 0, 0, 0)


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def add_bytes(archive: zipfile.ZipFile, name: str, data: bytes,
              executable: bool = False) -> None:
    info = zipfile.ZipInfo(name, EPOCH)
    info.compress_type = zipfile.ZIP_DEFLATED
    info.create_system = 3
    info.external_attr = ((0o755 if executable else 0o644) & 0xFFFF) << 16
    archive.writestr(info, data)


def canonical_release_binary(path: Path, strip_tool: str) -> bytes:
    command = shlex.split(strip_tool)
    if not command:
        raise SystemExit("release strip tool must not be empty")
    with tempfile.TemporaryDirectory(prefix="kilix-release-binary-") as directory:
        output = Path(directory) / "kilix-fantasy"
        try:
            completed = subprocess.run(
                [
                    *command,
                    "--strip-all",
                    "--remove-section=.note.gnu.build-id",
                    "-o",
                    str(output),
                    str(path),
                ],
                check=False,
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
        except OSError as exc:
            raise SystemExit(f"release strip tool failed: {exc}") from exc
        if completed.returncode != 0:
            detail = completed.stderr.strip() or "unknown strip failure"
            raise SystemExit(f"release strip tool failed: {detail}")
        if not output.is_file():
            raise SystemExit("release strip tool did not produce a binary")
        data = output.read_bytes()
    if not data:
        raise SystemExit("release strip tool produced an empty binary")
    return data


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--campaign", required=True, type=Path)
    parser.add_argument("--profiles", required=True, type=Path)
    parser.add_argument("--rules", required=True, type=Path)
    parser.add_argument("--scale", required=True, type=Path)
    parser.add_argument("--release-policy", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument(
        "--strip-tool",
        default=os.environ.get("STRIP", "strip"),
        help="tool used to remove non-runtime ELF metadata",
    )
    args = parser.parse_args()
    try:
        policy = load_policy(args.release_policy)
        validate_source(Path("."), policy)
    except ReleaseCleanError as exc:
        raise SystemExit(f"release policy validation failed: {exc}") from exc
    graphics_sources = policy["source"]["declared_media"]["graphics_sources"]
    files = {
        "kilix-fantasy": canonical_release_binary(
            args.binary, args.strip_tool
        ),
        "content/campaign.json": args.campaign.read_bytes(),
        "content/profiles.json": args.profiles.read_bytes(),
        "content/rules.json": args.rules.read_bytes(),
        "content/scale.json": args.scale.read_bytes(),
        "content/release-clean.json": args.release_policy.read_bytes(),
        "controls.cfg": Path("controls.cfg").read_bytes(),
        "README.md": Path("README.md").read_bytes(),
        "LICENSE": Path("LICENSE").read_bytes(),
        "packaging/kilix-content.json": Path("packaging/kilix-content.json").read_bytes(),
        "assets/audio/source-provenance.json": Path("assets/audio/source-provenance.json").read_bytes(),
        "assets/graphics/README.md": Path("assets/graphics/README.md").read_bytes(),
        "assets/graphics/manifest.json": Path("assets/graphics/manifest.json").read_bytes(),
        graphics_sources: Path(graphics_sources).read_bytes(),
    }
    for mapping in policy["package"]["license_mappings"]:
        files[mapping["package"]] = Path(mapping["source"]).read_bytes()
    for audio_path in sorted(Path("assets/audio/core/fantasy").rglob("*")):
        if audio_path.is_file():
            files[audio_path.as_posix()] = audio_path.read_bytes()
    for locale_path in sorted(Path("content/locales").rglob("*")):
        if locale_path.is_file():
            files[locale_path.as_posix()] = locale_path.read_bytes()
    for graphics_root in (
        Path("assets/graphics/atlases"),
        Path("assets/graphics/bitmaps"),
        Path("assets/graphics/cinematics"),
    ):
        for graphics_path in sorted(graphics_root.rglob("*")):
            if graphics_path.is_file():
                files[graphics_path.as_posix()] = graphics_path.read_bytes()
    manifest = {
        "schema_version": 1,
        "game": "kilix-fantasy",
        "version": "0.9.0",
        "platform": f"linux-{platform.machine().lower()}",
        "files": {name: digest(data) for name, data in sorted(files.items())},
    }
    manifest_bytes = (json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode()
    files["release-manifest.json"] = manifest_bytes
    checksums = "".join(
        f"{digest(data)}  {name}\n" for name, data in sorted(files.items())
    ).encode()
    files["SHA256SUMS"] = checksums
    args.output.mkdir(parents=True, exist_ok=True)
    destination = args.output / (
        f"kilix-fantasy-0.9.0-linux-{platform.machine().lower()}.zip"
    )
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            dir=args.output,
            prefix=f".{destination.name}.",
            suffix=".tmp",
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
        with zipfile.ZipFile(temporary_path, "w") as archive:
            for name, data in sorted(files.items()):
                add_bytes(archive, name, data, executable=name == "kilix-fantasy")
        with temporary_path.open("rb+") as stream:
            os.fsync(stream.fileno())
        os.replace(temporary_path, destination)
        temporary_path = None
        directory = os.open(args.output, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
    print(f"PACKAGED {destination} sha256={digest(destination.read_bytes())}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
