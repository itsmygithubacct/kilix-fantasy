#!/usr/bin/env python3
"""Build a deterministic, self-describing Kilix Fantasy release archive."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import tempfile
import zipfile

EPOCH = (1980, 1, 1, 0, 0, 0)
LICENSE_FILES = (
    ("third_party/kilix-game-kit/LICENSE", "licenses/kilix-game-kit.txt"),
    ("third_party/kilix-top-down-engine/LICENSE", "licenses/kilix-top-down-engine.txt"),
    ("third_party/kilix-world/LICENSE", "licenses/kilix-world.txt"),
    ("third_party/kilix-assets/LICENSE", "licenses/kilix-assets.txt"),
    ("third_party/kilix-ui/LICENSE", "licenses/kilix-ui.txt"),
    ("third_party/kilix-story/LICENSE", "licenses/kilix-story.txt"),
    ("third_party/kilix-game-kit/third_party/kilix-state/LICENSE",
     "licenses/kilix-state.txt"),
    ("third_party/kilix-game-kit/third_party/pcm-mixer/LICENSE",
     "licenses/pcm-mixer.txt"),
    ("third_party/kilix-game-kit/third_party/soft-raster/LICENSE",
     "licenses/soft-raster.txt"),
    ("third_party/kilix-game-kit/third_party/kitty-terminal-session/LICENSE",
     "licenses/kitty-terminal-session.txt"),
    ("third_party/kilix-game-kit/third_party/kitty-terminal-session/"
     "third_party/kitty-framebuffer/LICENSE", "licenses/kitty-framebuffer.txt"),
    ("third_party/kilix-game-kit/third_party/kitty-terminal-session/"
     "third_party/kitty-input/LICENSE", "licenses/kitty-input.txt"),
    ("third_party/kilix-game-kit/third_party/kitty-terminal-session/"
     "third_party/kitty-input/third_party/kitty_keyboard/LICENSE",
     "licenses/kitty-keyboard.txt"),
)


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def add_bytes(archive: zipfile.ZipFile, name: str, data: bytes,
              executable: bool = False) -> None:
    info = zipfile.ZipInfo(name, EPOCH)
    info.compress_type = zipfile.ZIP_DEFLATED
    info.create_system = 3
    info.external_attr = ((0o755 if executable else 0o644) & 0xFFFF) << 16
    archive.writestr(info, data)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--campaign", required=True, type=Path)
    parser.add_argument("--profiles", required=True, type=Path)
    parser.add_argument("--rules", required=True, type=Path)
    parser.add_argument("--scale", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    files = {
        "kilix-fantasy": args.binary.read_bytes(),
        "content/campaign.json": args.campaign.read_bytes(),
        "content/profiles.json": args.profiles.read_bytes(),
        "content/rules.json": args.rules.read_bytes(),
        "content/scale.json": args.scale.read_bytes(),
        "controls.cfg": Path("controls.cfg").read_bytes(),
        "README.md": Path("README.md").read_bytes(),
        "LICENSE": Path("LICENSE").read_bytes(),
        "packaging/kilix-content.json": Path("packaging/kilix-content.json").read_bytes(),
        "assets/audio/source-provenance.json": Path("assets/audio/source-provenance.json").read_bytes(),
        "assets/graphics/README.md": Path("assets/graphics/README.md").read_bytes(),
        "assets/graphics/manifest.json": Path("assets/graphics/manifest.json").read_bytes(),
    }
    for source, destination in LICENSE_FILES:
        files[destination] = Path(source).read_bytes()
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
        "version": "0.8.0",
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
        f"kilix-fantasy-0.8.0-linux-{platform.machine().lower()}.zip"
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
