#!/usr/bin/env python3
"""Build native 256x152 backdrops from approved generated sources."""

from __future__ import annotations

import argparse
import hashlib
import io

from PIL import Image

from native_backdrop_catalog import (
    BACKDROP_COUNT,
    backdrop_catalog,
    generated_backdrop_catalog,
    generated_source_path,
    png_path,
    ppm_path,
)
from native_enemy_catalog import ROOT


TARGET_SIZE = (256, 152)
PALETTE_COLORS = 128


def checked_generated_image(asset: dict) -> tuple[Image.Image, bytes]:
    """Load the exact native candidate selected during visual review."""
    record_id = asset["record_id"]
    high_record = asset["high_resolution"]
    high_path = generated_source_path(asset, "high_resolution")
    high_encoded = high_path.read_bytes()
    if hashlib.sha256(high_encoded).hexdigest() != high_record["sha256"]:
        raise ValueError(
            f"{record_id} high-resolution source checksum differs"
        )
    with Image.open(io.BytesIO(high_encoded)) as high_image:
        if high_image.size != (
            high_record["width"],
            high_record["height"],
        ):
            raise ValueError(
                f"{record_id} high-resolution source size differs"
            )

    native_record = asset["native_candidate"]
    native_path = generated_source_path(asset, "native_candidate")
    native_encoded = native_path.read_bytes()
    if hashlib.sha256(native_encoded).hexdigest() != native_record["sha256"]:
        raise ValueError(f"{record_id} native candidate checksum differs")
    with Image.open(io.BytesIO(native_encoded)) as loaded:
        if loaded.size != TARGET_SIZE:
            raise ValueError(f"{record_id} native candidate size differs")
        image = loaded.convert("RGB")
    colors = image.getcolors(maxcolors=PALETTE_COLORS + 1)
    if (
        colors is None
        or len(colors) != native_record["palette_colors"]
        or len(colors) > PALETTE_COLORS
    ):
        raise ValueError(f"{record_id} native candidate palette differs")
    return image, native_encoded


def ppm_bytes(image: Image.Image) -> bytes:
    return (
        f"P6\n{image.width} {image.height}\n255\n".encode("ascii")
        + image.tobytes()
    )


def build_outputs() -> list[tuple[dict, bytes, bytes, int]]:
    generated = {
        asset["record_id"]: asset
        for asset in generated_backdrop_catalog()
    }
    records = backdrop_catalog()
    if set(generated) != {record["id"] for record in records}:
        raise ValueError("generated-backdrop coverage differs")

    outputs = []
    pixels = []
    for record in records:
        image, png = checked_generated_image(generated[record["id"]])
        colors = image.getcolors(maxcolors=PALETTE_COLORS + 1)
        assert colors is not None
        outputs.append((record, png, ppm_bytes(image), len(colors)))
        pixels.append(image.tobytes())
    if len(set(pixels)) != BACKDROP_COUNT:
        raise ValueError("native battle backdrops are not visually distinct")
    return outputs


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace native PNG and PPM backdrops; otherwise verify them",
    )
    arguments = parser.parse_args()
    outputs = build_outputs()
    if arguments.write:
        for record, png, ppm, _colors in outputs:
            png_path(record).write_bytes(png)
            ppm_path(record).write_bytes(ppm)
        print(
            f"WROTE native battle backdrops={len(outputs)} "
            f"size={TARGET_SIZE[0]}x{TARGET_SIZE[1]}"
        )
        return 0

    stale = [
        path.relative_to(ROOT)
        for record, png, ppm, _colors in outputs
        for path, expected in (
            (png_path(record), png),
            (ppm_path(record), ppm),
        )
        if not path.is_file() or path.read_bytes() != expected
    ]
    if stale:
        print(
            "battle backdrops are stale; run "
            "python3 tools/repack_backdrops.py --write"
        )
        for path in stale:
            print(f"STALE {path}")
        return 1
    print(
        f"PASS battle-backdrops scenes={len(outputs)} "
        f"size={TARGET_SIZE[0]}x{TARGET_SIZE[1]} "
        f"colors-per-scene<={PALETTE_COLORS}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
