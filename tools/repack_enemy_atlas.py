#!/usr/bin/env python3
"""Repack the original enemy sheet into stable, non-overlapping cells."""

from __future__ import annotations

import argparse
import io
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets/graphics/source/enemies-transparent-source.png"
OUTPUT = ROOT / "assets/graphics/atlases/enemies.png"

SOURCE_COLUMNS = 3
SOURCE_CELL_WIDTH = 341
SOURCE_SIZE = (1023, 1539)
ROW_CENTERS = (110, 290, 465, 635, 815, 985, 1140, 1295, 1450)
CELL_WIDTH = 384
CELL_HEIGHT = 192
BOTTOM_MARGIN = 7
ALPHA_THRESHOLD = 0


def connected_rows(image: Image.Image, column: int) -> list[list[int]]:
    """Assign each complete alpha component to its nearest semantic row."""
    width = SOURCE_CELL_WIDTH
    height = image.height
    x_offset = column * width
    alpha = image.getchannel("A").crop(
        (x_offset, 0, x_offset + width, height)
    ).tobytes()
    visited = bytearray(width * height)
    rows: list[list[int]] = [[] for _ in ROW_CENTERS]

    for seed, value in enumerate(alpha):
        if value <= ALPHA_THRESHOLD or visited[seed]:
            continue
        stack = [seed]
        visited[seed] = 1
        component: list[int] = []
        y_total = 0
        while stack:
            index = stack.pop()
            component.append(index)
            y, x = divmod(index, width)
            y_total += y
            left = x - 1 if x > 0 else x
            right = x + 1 if x + 1 < width else x
            top = y - 1 if y > 0 else y
            bottom = y + 1 if y + 1 < height else y
            for neighbor_y in range(top, bottom + 1):
                base = neighbor_y * width
                for neighbor_x in range(left, right + 1):
                    neighbor = base + neighbor_x
                    if (
                        neighbor != index
                        and not visited[neighbor]
                        and alpha[neighbor] > ALPHA_THRESHOLD
                    ):
                        visited[neighbor] = 1
                        stack.append(neighbor)
        center_y = y_total / len(component)
        row = min(
            range(len(ROW_CENTERS)),
            key=lambda candidate: abs(ROW_CENTERS[candidate] - center_y),
        )
        rows[row].extend(component)
    return rows


def build_atlas() -> tuple[Image.Image, list[str]]:
    with Image.open(SOURCE) as loaded:
        source = loaded.convert("RGBA")
    if source.size != SOURCE_SIZE:
        raise ValueError(
            f"{SOURCE} is {source.width}x{source.height}; "
            f"expected {SOURCE_SIZE[0]}x{SOURCE_SIZE[1]}"
        )

    atlas = Image.new(
        "RGBA",
        (CELL_WIDTH * SOURCE_COLUMNS, CELL_HEIGHT * len(ROW_CENTERS)),
        (0, 0, 0, 0),
    )
    source_bytes = source.tobytes()
    source_stride = source.width * 4
    atlas_pixels = atlas.load()
    report: list[str] = []

    for column in range(SOURCE_COLUMNS):
        for row, indices in enumerate(connected_rows(source, column)):
            if not indices:
                raise ValueError(f"enemy cell ({column}, {row}) is empty")
            points = [
                (index % SOURCE_CELL_WIDTH, index // SOURCE_CELL_WIDTH)
                for index in indices
            ]
            left = min(point[0] for point in points)
            right = max(point[0] for point in points)
            top = min(point[1] for point in points)
            bottom = max(point[1] for point in points)
            sprite_width = right - left + 1
            sprite_height = bottom - top + 1
            if sprite_width > CELL_WIDTH or (
                sprite_height + BOTTOM_MARGIN > CELL_HEIGHT
            ):
                raise ValueError(
                    f"enemy cell ({column}, {row}) content "
                    f"{sprite_width}x{sprite_height} does not fit "
                    f"{CELL_WIDTH}x{CELL_HEIGHT}"
                )
            destination_left = (
                column * CELL_WIDTH + (CELL_WIDTH - sprite_width) // 2
            )
            destination_top = (
                row * CELL_HEIGHT
                + CELL_HEIGHT
                - BOTTOM_MARGIN
                - sprite_height
            )
            for x, y in points:
                source_offset = (
                    y * source_stride
                    + (column * SOURCE_CELL_WIDTH + x) * 4
                )
                atlas_pixels[
                    destination_left + x - left,
                    destination_top + y - top,
                ] = tuple(source_bytes[source_offset : source_offset + 4])
            report.append(
                f"cell={column},{row} source={left},{top}-"
                f"{right},{bottom} content={sprite_width}x{sprite_height}"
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
            "enemy atlas is stale; run "
            "python3 tools/repack_enemy_atlas.py --write"
        )
        return 1
    print(
        f"PASS enemy-atlas cells={SOURCE_COLUMNS * len(ROW_CENTERS)} "
        f"size={atlas.width}x{atlas.height}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
