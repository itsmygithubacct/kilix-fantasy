#!/usr/bin/env python3
"""Build deterministic cinematic derivatives from an approved source index."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import tempfile
from typing import Any

from PIL import Image


SOURCE_SIZE = (1672, 941)
CROP_BOX = (4, 2, 1668, 938)
HD_SIZE = (640, 360)
RUNTIME_SIZE = (320, 180)
SHA256_LENGTH = 64


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"cinematic asset build failed: {message}")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    try:
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
    except OSError as exc:
        fail(f"cannot hash {path}: {exc}")
    return digest.hexdigest()


def sha256_bytes(contents: bytes) -> str:
    return hashlib.sha256(contents).hexdigest()


def safe_relative_path(value: object, context: str) -> PurePosixPath:
    if not isinstance(value, str):
        fail(f"{context} must be a relative path")
    path = PurePosixPath(value)
    if (
        not value
        or path.is_absolute()
        or path.as_posix() != value
        or "." in path.parts
        or ".." in path.parts
        or any(not part for part in path.parts)
    ):
        fail(f"{context} is unsafe")
    return path


def load_index(path: Path) -> list[dict[str, Any]]:
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
        fail(f"cannot read source index: {exc}")
    if not isinstance(document, dict) or document.get("schema_version") != 1:
        fail("source index schema must be 1")
    canvas = document.get("canvas")
    if not isinstance(canvas, dict) or (
        canvas.get("width"),
        canvas.get("height"),
    ) != SOURCE_SIZE:
        fail("source index canvas must be 1672x941")
    scenes = document.get("scenes")
    if (
        not isinstance(scenes, list)
        or not scenes
        or any(not isinstance(scene, dict) for scene in scenes)
    ):
        fail("source index scenes must be a non-empty object list")
    identifiers: set[str] = set()
    orders: set[int] = set()
    filenames: set[str] = set()
    for scene in scenes:
        identifier = scene.get("id")
        order = scene.get("order")
        source = safe_relative_path(scene.get("image"), f"{identifier}.image")
        expected_hash = scene.get("sha256")
        if (
            not isinstance(identifier, str)
            or not identifier.startswith("cin.")
            or identifier in identifiers
        ):
            fail("scene IDs must be unique cin.* strings")
        if (
            type(order) is not int
            or order < 1
            or order > len(scenes)
            or order in orders
        ):
            fail(f"{identifier}.order is invalid or duplicated")
        if source.suffix.lower() != ".png" or source.name in filenames:
            fail(f"{identifier}.image must have a unique PNG filename")
        if (
            not isinstance(expected_hash, str)
            or len(expected_hash) != SHA256_LENGTH
            or any(character not in "0123456789abcdef" for character in expected_hash)
        ):
            fail(f"{identifier}.sha256 is invalid")
        if (scene.get("width"), scene.get("height")) != SOURCE_SIZE:
            fail(f"{identifier} source dimensions must be 1672x941")
        identifiers.add(identifier)
        orders.add(order)
        filenames.add(source.name)
    return sorted(scenes, key=lambda scene: scene["order"])


def atomic_write_bytes(path: Path, contents: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            dir=path.parent,
            prefix=f".{path.name}.",
            suffix=".tmp",
            delete=False,
        ) as stream:
            temporary_path = Path(stream.name)
            stream.write(contents)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary_path, path)
        temporary_path = None
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)


def png_bytes(image: Image.Image) -> bytes:
    with tempfile.TemporaryFile() as stream:
        image.save(stream, format="PNG", optimize=False, compress_level=9)
        stream.seek(0)
        return stream.read()


def ppm_bytes(image: Image.Image) -> bytes:
    rgb = image.convert("RGB")
    width, height = rgb.size
    return f"P6\n{width} {height}\n255\n".encode("ascii") + rgb.tobytes()


def build_scene(
    scene: dict[str, Any], source_root: Path, output_root: Path, *, write: bool
) -> dict[str, Any]:
    source_relative = safe_relative_path(scene["image"], f"{scene['id']}.image")
    source = source_root.joinpath(*source_relative.parts)
    if not source.is_file():
        fail(f"source is missing for {scene['id']}: {source_relative}")
    actual_source_hash = sha256(source)
    if actual_source_hash != scene["sha256"]:
        fail(f"source checksum mismatch for {scene['id']}")
    try:
        with Image.open(source) as opened:
            opened.load()
            if opened.size != SOURCE_SIZE:
                fail(f"source dimensions changed for {scene['id']}")
            master = opened.convert("RGB")
    except (OSError, ValueError) as exc:
        fail(f"cannot decode {scene['id']}: {exc}")
    cropped = master.crop(CROP_BOX)
    if cropped.size != (1664, 936):
        fail(f"internal crop error for {scene['id']}")
    hd = cropped.resize(HD_SIZE, Image.Resampling.LANCZOS)
    runtime = cropped.resize(RUNTIME_SIZE, Image.Resampling.LANCZOS)
    filename = source_relative.name
    hd_relative = PurePosixPath("assets/graphics/cinematics/hd") / filename
    runtime_png_relative = (
        PurePosixPath("assets/graphics/cinematics/runtime") / filename
    )
    runtime_ppm_relative = runtime_png_relative.with_suffix(".ppm")
    hd_path = output_root / "hd" / filename
    runtime_png_path = output_root / "runtime" / filename
    runtime_ppm_path = runtime_png_path.with_suffix(".ppm")
    hd_contents = png_bytes(hd)
    runtime_png_contents = png_bytes(runtime)
    runtime_ppm_contents = ppm_bytes(runtime)
    if write:
        atomic_write_bytes(hd_path, hd_contents)
        atomic_write_bytes(runtime_png_path, runtime_png_contents)
        atomic_write_bytes(runtime_ppm_path, runtime_ppm_contents)
    else:
        for path, contents in (
            (hd_path, hd_contents),
            (runtime_png_path, runtime_png_contents),
            (runtime_ppm_path, runtime_ppm_contents),
        ):
            try:
                if path.read_bytes() != contents:
                    fail(f"derivative is absent or stale: {path}")
            except OSError as exc:
                fail(f"cannot verify derivative {path}: {exc}")
    return {
        "id": scene["id"],
        "order": scene["order"],
        "source_filename": filename,
        "source_sha256": actual_source_hash,
        "hd": {
            "png": hd_relative.as_posix(),
            "width": HD_SIZE[0],
            "height": HD_SIZE[1],
            "sha256_png": sha256_bytes(hd_contents),
        },
        "runtime": {
            "png": runtime_png_relative.as_posix(),
            "ppm": runtime_ppm_relative.as_posix(),
            "width": RUNTIME_SIZE[0],
            "height": RUNTIME_SIZE[1],
            "sha256_png": sha256_bytes(runtime_png_contents),
            "sha256_ppm": sha256_bytes(runtime_ppm_contents),
        },
    }


def ledger_bytes(records: list[dict[str, Any]]) -> bytes:
    document = {
        "schema_version": 1,
        "game": "kilix-fantasy",
        "provenance": {
            "original_project_material_only": True,
            "source_masters_packaged": False,
        },
        "transform": {
            "source_width": SOURCE_SIZE[0],
            "source_height": SOURCE_SIZE[1],
            "crop": {"left": 4, "top": 2, "right": 4, "bottom": 3},
            "cropped_width": 1664,
            "cropped_height": 936,
            "resampler": "Lanczos",
            "color_mode": "RGB",
        },
        "scenes": records,
    }
    return (json.dumps(document, indent=2, sort_keys=True) + "\n").encode("utf-8")


def verify_outputs(output_root: Path, expected: bytes) -> None:
    ledger_path = output_root / "derivatives.json"
    if not ledger_path.is_file() or ledger_path.read_bytes() != expected:
        fail("derivative ledger is absent or stale")
    document = json.loads(expected)
    for scene in document["scenes"]:
        for variant in ("hd", "runtime"):
            record = scene[variant]
            png = Path(record["png"])
            png_path = output_root.parents[2] / png
            if not png_path.is_file() or sha256(png_path) != record["sha256_png"]:
                fail(f"PNG output is absent or stale for {scene['id']} ({variant})")
        ppm = Path(scene["runtime"]["ppm"])
        ppm_path = output_root.parents[2] / ppm
        if (
            not ppm_path.is_file()
            or sha256(ppm_path) != scene["runtime"]["sha256_ppm"]
        ):
            fail(f"PPM output is absent or stale for {scene['id']}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source-index", required=True, type=Path)
    parser.add_argument("--source-root", required=True, type=Path)
    parser.add_argument(
        "--output-root",
        default=Path("assets/graphics/cinematics"),
        type=Path,
    )
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    scenes = load_index(args.source_index)
    records = [
        build_scene(
            scene, args.source_root, args.output_root, write=not args.check
        )
        for scene in scenes
    ]
    contents = ledger_bytes(records)
    if args.check:
        verify_outputs(args.output_root, contents)
        print(f"PASS cinematic derivatives scenes={len(records)}")
        return 0
    atomic_write_bytes(args.output_root / "derivatives.json", contents)
    print(
        f"BUILT cinematic derivatives scenes={len(records)} "
        f"hd={HD_SIZE[0]}x{HD_SIZE[1]} "
        f"runtime={RUNTIME_SIZE[0]}x{RUNTIME_SIZE[1]}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
