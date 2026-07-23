#!/usr/bin/env python3
"""Validate generated graphics provenance, atlas grids, and runtime bitmaps."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import struct


PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def fail(message: str) -> None:
    raise SystemExit(f"graphics validation failed: {message}")


def resolve_file(root: Path, relative: str) -> Path:
    logical = PurePosixPath(relative)
    if logical.is_absolute() or ".." in logical.parts:
        fail(f"unsafe path: {relative}")
    path = root.joinpath(*logical.parts)
    if not path.is_file():
        fail(f"missing file: {relative}")
    return path


def checksum(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def png_info(path: Path) -> tuple[int, int, int]:
    header = path.read_bytes()[:29]
    if len(header) != 29 or header[:8] != PNG_SIGNATURE or header[12:16] != b"IHDR":
        fail(f"invalid PNG header: {path}")
    width, height, _depth, color_type, _compression, _filter, _interlace = struct.unpack(
        ">IIBBBBB", header[16:29]
    )
    return width, height, color_type


def ppm_info(path: Path) -> tuple[int, int]:
    data = path.read_bytes()
    if not data.startswith(b"P6"):
        fail(f"not a binary P6 PPM: {path}")
    tokens: list[bytes] = []
    cursor = 2
    while len(tokens) < 3:
        while cursor < len(data) and data[cursor] in b" \t\r\n":
            cursor += 1
        if cursor < len(data) and data[cursor] == ord("#"):
            while cursor < len(data) and data[cursor] not in b"\r\n":
                cursor += 1
            continue
        start = cursor
        while cursor < len(data) and data[cursor] not in b" \t\r\n":
            cursor += 1
        if start == cursor:
            fail(f"truncated PPM header: {path}")
        tokens.append(data[start:cursor])
    width, height, maximum = (int(token) for token in tokens)
    if maximum != 255:
        fail(f"unsupported PPM maximum {maximum}: {path}")
    if cursor >= len(data) or data[cursor] not in b" \t\r\n":
        fail(f"missing PPM pixel delimiter: {path}")
    if data[cursor:cursor + 2] == b"\r\n":
        cursor += 2
    else:
        cursor += 1
    if len(data) - cursor != width * height * 3:
        fail(f"PPM pixel payload mismatch: {path}")
    return width, height


def validate_hash(path: Path, expected: str) -> None:
    if len(expected) != 64 or any(char not in "0123456789abcdef" for char in expected):
        fail(f"invalid SHA-256 declaration: {path}")
    actual = checksum(path)
    if actual != expected:
        fail(f"checksum mismatch: {path}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("manifest", type=Path)
    args = parser.parse_args()

    manifest_path = args.manifest.resolve()
    try:
        document = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"cannot read manifest: {exc}")
    root = manifest_path.parents[2]

    if document.get("schema_version") != 1:
        fail("unsupported manifest schema")
    provenance = document.get("provenance", {})
    if provenance.get("clean_room") is not True:
        fail("clean-room provenance must be explicit")
    if provenance.get("copyrighted_game_assets_used_as_references") is not False:
        fail("reference-asset provenance must be explicit")

    declared_atlases: set[str] = set()
    for atlas in document.get("atlases", []):
        path = resolve_file(root, atlas["path"])
        resolve_file(root, atlas["source"])
        validate_hash(path, atlas["sha256"])
        width, height, color_type = png_info(path)
        grid = atlas["grid"]
        expected = (grid["width"], grid["height"])
        if (width, height) != expected:
            fail(f"atlas dimensions {width}x{height}, expected {expected}: {path}")
        columns, rows = grid["columns"], grid["rows"]
        if width % columns or height % rows:
            fail(f"atlas is not evenly divisible by its grid: {path}")
        if grid["cell_width"] != width // columns or grid["cell_height"] != height // rows:
            fail(f"declared cell size does not match grid: {path}")
        if len(atlas["row_labels"]) != rows or len(atlas["column_labels"]) != columns:
            fail(f"semantic grid label count mismatch: {path}")
        if atlas["alpha_required"] and color_type not in (4, 6):
            fail(f"atlas is missing an alpha channel: {path}")
        declared_atlases.add(atlas["path"])

    actual_atlases = {
        path.relative_to(root).as_posix()
        for path in (root / "assets/graphics/atlases").glob("*.png")
    }
    if declared_atlases != actual_atlases:
        fail("manifest atlas file set does not match assets/graphics/atlases")

    for bitmap in document.get("bitmaps", []):
        png = resolve_file(root, bitmap["png"])
        ppm = resolve_file(root, bitmap["ppm"])
        validate_hash(png, bitmap["sha256_png"])
        validate_hash(ppm, bitmap["sha256_ppm"])
        png_width, png_height, _ = png_info(png)
        ppm_width, ppm_height = ppm_info(ppm)
        expected = (bitmap["width"], bitmap["height"])
        if (png_width, png_height) != expected or (ppm_width, ppm_height) != expected:
            fail(f"bitmap dimensions do not match: {bitmap['id']}")

    print(
        f"PASS graphics game={document['game']} atlases={len(document['atlases'])} "
        f"bitmaps={len(document['bitmaps'])} clean-room=yes"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
