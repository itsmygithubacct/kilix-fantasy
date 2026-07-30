#!/usr/bin/env python3
"""Build the native field-vehicle atlas from its retained source sheet."""

from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets/graphics/source/vehicles-generated.png"
OUTPUT = ROOT / "assets/graphics/atlases/vehicles.png"

SOURCE_SIZE = (1774, 887)
SOURCE_SHA256 = (
    "98ad4856edfedeec6019776c5c53f6a32305928fb5fb138bc96b8f6defb54c7e"
)
SOURCE_COLUMNS = 4
SOURCE_ROWS = 2
CELL_WIDTH = 48
CELL_HEIGHT = 40
CONTENT_WIDTH = 44
CONTENT_HEIGHT = 34
BOTTOM_MARGIN = 3
PALETTE_COLORS = 23


def is_checker_background(pixel: tuple[int, int, int, int]) -> bool:
    red, green, blue, _alpha = pixel
    return min(red, green, blue) >= 232 and max(red, green, blue) - min(
        red, green, blue
    ) <= 10


def clear_checker_background(image: Image.Image) -> Image.Image:
    cleaned = image.convert("RGBA")
    pixels = cleaned.load()
    for y in range(cleaned.height):
        for x in range(cleaned.width):
            pixel = pixels[x, y]
            if is_checker_background(pixel):
                pixels[x, y] = (0, 0, 0, 0)
            else:
                pixels[x, y] = (*pixel[:3], 255)
    return cleaned


def source_cell(
    source: Image.Image, column: int, row: int
) -> Image.Image:
    left = round(column * source.width / SOURCE_COLUMNS)
    right = round((column + 1) * source.width / SOURCE_COLUMNS)
    top = round(row * source.height / SOURCE_ROWS)
    bottom = round((row + 1) * source.height / SOURCE_ROWS)
    cell = source.crop((left, top, right, bottom))
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError(f"vehicle source cell ({column}, {row}) is empty")
    return cell.crop(bounds)


def native_sprite(source: Image.Image) -> Image.Image:
    sprite = source.copy()
    sprite.thumbnail(
        (CONTENT_WIDTH, CONTENT_HEIGHT), Image.Resampling.LANCZOS
    )
    alpha = sprite.getchannel("A").point(
        lambda value: 255 if value >= 96 else 0
    )
    rgb = Image.new("RGB", sprite.size, (0, 0, 0))
    rgb.paste(sprite.convert("RGB"), mask=alpha)
    quantized = rgb.quantize(
        colors=PALETTE_COLORS,
        method=Image.Quantize.FASTOCTREE,
        dither=Image.Dither.NONE,
    ).convert("RGBA")
    quantized.putalpha(alpha)
    return quantized


def build_atlas() -> tuple[Image.Image, list[str]]:
    source_bytes = SOURCE.read_bytes()
    if hashlib.sha256(source_bytes).hexdigest() != SOURCE_SHA256:
        raise ValueError(f"{SOURCE} does not match its approved checksum")
    with Image.open(io.BytesIO(source_bytes)) as loaded:
        if loaded.size != SOURCE_SIZE:
            raise ValueError(
                f"{SOURCE} is {loaded.width}x{loaded.height}; "
                f"expected {SOURCE_SIZE[0]}x{SOURCE_SIZE[1]}"
            )
        source = clear_checker_background(loaded)
    atlas = Image.new(
        "RGBA",
        (CELL_WIDTH * SOURCE_COLUMNS, CELL_HEIGHT * SOURCE_ROWS),
        (0, 0, 0, 0),
    )
    report: list[str] = []
    for row in range(SOURCE_ROWS):
        for column in range(SOURCE_COLUMNS):
            extracted = source_cell(source, column, row)
            sprite = native_sprite(extracted)
            x = column * CELL_WIDTH + (CELL_WIDTH - sprite.width) // 2
            y = (
                row * CELL_HEIGHT
                + CELL_HEIGHT
                - BOTTOM_MARGIN
                - sprite.height
            )
            atlas.alpha_composite(sprite, (x, y))
            colors = sprite.getcolors(maxcolors=256)
            if colors is None:
                raise ValueError(
                    f"vehicle cell ({column}, {row}) exceeds palette limit"
                )
            opaque_colors = sum(1 for _count, color in colors if color[3])
            if opaque_colors > PALETTE_COLORS:
                raise ValueError(
                    f"vehicle cell ({column}, {row}) uses "
                    f"{opaque_colors} opaque colors"
                )
            report.append(
                f"cell={column},{row} content={sprite.width}x{sprite.height} "
                f"colors={opaque_colors} anchor={CELL_WIDTH // 2},"
                f"{CELL_HEIGHT - BOTTOM_MARGIN}"
            )
    return atlas, report


def png_bytes(image: Image.Image) -> bytes:
    output = io.BytesIO()
    image.save(output, format="PNG", compress_level=9, optimize=False)
    return output.getvalue()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace the runtime atlas; otherwise verify it",
    )
    arguments = parser.parse_args()
    atlas, report = build_atlas()
    expected = png_bytes(atlas)
    if arguments.write:
        OUTPUT.write_bytes(expected)
        for line in report:
            print(line)
        print(
            f"WROTE {OUTPUT.relative_to(ROOT)} "
            f"{atlas.width}x{atlas.height}"
        )
        return 0
    if not OUTPUT.is_file() or OUTPUT.read_bytes() != expected:
        print(
            "vehicle atlas is stale; run "
            "python3 tools/repack_vehicle_atlas.py --write"
        )
        return 1
    print(
        f"PASS vehicle-atlas cells={SOURCE_COLUMNS * SOURCE_ROWS} "
        f"size={atlas.width}x{atlas.height}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
