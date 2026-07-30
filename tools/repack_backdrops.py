#!/usr/bin/env python3
"""Build original native 256x152 region and boss battle backdrops."""

from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path

from PIL import Image, ImageDraw

from native_backdrop_catalog import (
    BACKDROP_COUNT,
    backdrop_catalog,
    png_path,
    ppm_path,
)
from native_enemy_catalog import ROOT


SOURCE = ROOT / "assets/graphics/source/backdrops.png"
SOURCE_SIZE = (1254, 1254)
SOURCE_SHA256 = (
    "c99502b3b8f7dd3885ce8122477fec1dfe2f40b2e940ebd8c0e64022b1f4996e"
)
SOURCE_CELL = 627
TARGET_SIZE = (256, 152)
PALETTE_COLORS = 128

THEME_PALETTES = (
    ((33, 50, 65), (50, 87, 91), (69, 118, 91), (128, 156, 95), (211, 196, 132)),
    ((27, 31, 56), (44, 58, 90), (55, 91, 119), (91, 145, 152), (184, 219, 190)),
    ((41, 29, 61), (66, 43, 82), (98, 64, 103), (153, 101, 117), (225, 174, 139)),
    ((48, 34, 31), (82, 48, 40), (126, 65, 42), (191, 104, 55), (239, 188, 102)),
    ((26, 42, 61), (37, 70, 102), (52, 104, 130), (92, 159, 157), (198, 222, 173)),
    ((35, 36, 40), (60, 60, 63), (91, 84, 72), (151, 127, 87), (222, 198, 127)),
    ((24, 43, 37), (37, 75, 57), (61, 115, 75), (112, 167, 101), (205, 218, 145)),
    ((37, 31, 68), (61, 48, 102), (94, 74, 137), (149, 116, 176), (224, 187, 209)),
)


def concept_palettes() -> tuple[tuple[tuple[int, int, int], ...], ...]:
    encoded = SOURCE.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != SOURCE_SHA256:
        raise ValueError(f"{SOURCE} does not match its approved checksum")
    with Image.open(io.BytesIO(encoded)) as loaded:
        if loaded.size != SOURCE_SIZE:
            raise ValueError(
                f"{SOURCE} is {loaded.width}x{loaded.height}; "
                f"expected {SOURCE_SIZE[0]}x{SOURCE_SIZE[1]}"
            )
        source = loaded.convert("RGB")
    palettes = []
    for row in range(2):
        for column in range(2):
            crop = source.crop(
                (
                    column * SOURCE_CELL,
                    row * SOURCE_CELL,
                    (column + 1) * SOURCE_CELL,
                    (row + 1) * SOURCE_CELL,
                )
            )
            quantized = crop.quantize(
                colors=12,
                method=Image.Quantize.FASTOCTREE,
                dither=Image.Dither.NONE,
            ).convert("RGB")
            colors = quantized.getcolors(maxcolors=13)
            if not colors:
                raise ValueError("concept backdrop palette is absent")
            ordered = sorted(
                (color for _count, color in colors),
                key=lambda color: sum(color),
            )
            picks = (
                ordered[0],
                ordered[len(ordered) // 4],
                ordered[len(ordered) // 2],
                ordered[-2],
                ordered[-1],
            )
            palettes.append(picks)
    return tuple(palettes)


def mix(
    first: tuple[int, int, int],
    second: tuple[int, int, int],
    numerator: int,
    denominator: int,
) -> tuple[int, int, int]:
    return tuple(
        (a * (denominator - numerator) + b * numerator) // denominator
        for a, b in zip(first, second)
    )


def palette_for(
    kind: str,
    index: int,
    concept: tuple[tuple[tuple[int, int, int], ...], ...],
    record: dict,
) -> tuple[tuple[int, int, int], ...]:
    if kind == "core":
        base = concept[index]
        accent = THEME_PALETTES[index][3:]
        return (*base[:3], *accent)
    if kind == "region":
        region = record["region"]
        identifier = region["id"]
        world_offset = (
            2 if "manyroad" in identifier
            else 1 if "overprint" in identifier
            else 0
        )
        base = THEME_PALETTES[
            (region["zone"] * 3 + world_offset + index) %
            len(THEME_PALETTES)
        ]
        concept_base = concept[
            (region["backdrop"] + world_offset) % len(concept)
        ]
        return tuple(
            mix(base[position % len(base)], concept_base[position % 5], 1, 4)
            for position in range(5)
        )
    encounter = record["encounter"]
    base = THEME_PALETTES[
        (encounter["zone"] + index * 3) % len(THEME_PALETTES)
    ]
    concept_base = concept[index % len(concept)]
    return tuple(
        mix(base[position], concept_base[(position + 1) % 5], 1, 5)
        for position in range(5)
    )


def dither_band(
    draw: ImageDraw.ImageDraw,
    y0: int,
    y1: int,
    color: tuple[int, int, int],
    seed: int,
) -> None:
    for y in range(y0, y1, 4):
        for x in range((seed + y) % 5, TARGET_SIZE[0], 7):
            if ((x * 13 + y * 7 + seed * 17) & 7) < 2:
                draw.point((x, y), fill=color)


def draw_horizon(
    draw: ImageDraw.ImageDraw,
    palette: tuple[tuple[int, int, int], ...],
    seed: int,
    horizon: int,
) -> None:
    dark, shadow, mid, light, accent = palette
    last_x = TARGET_SIZE[0] - 1
    last_y = TARGET_SIZE[1] - 1
    draw.rectangle((0, 0, last_x, last_y), fill=dark)
    draw.rectangle((0, 18, last_x, horizon - 1), fill=shadow)
    draw.rectangle((0, 39, last_x, horizon - 1),
                   fill=mix(shadow, mid, 1, 3))
    for x in range(-24, TARGET_SIZE[0] + 24, 28):
        peak = horizon - 18 - (x * 7 + seed * 11) % 39
        width = 22 + (x * 5 + seed * 3) % 25
        draw.polygon(
            (
                (x - width, horizon),
                (x, peak),
                (x + width, horizon),
            ),
            fill=mid,
        )
        draw.line(
            (x, peak + 2, x + width - 4, horizon - 2),
            fill=light,
            width=2,
        )
    draw.rectangle((0, horizon, last_x, last_y),
                   fill=mix(dark, mid, 1, 3))
    for y in range(horizon, TARGET_SIZE[1], 8):
        draw.line(
            (0, y, last_x, y),
            fill=mix(shadow, light, (y - horizon) % 5 + 1, 8),
        )
    dither_band(draw, horizon + 2, TARGET_SIZE[1], accent, seed)


def draw_region_motif(
    draw: ImageDraw.ImageDraw,
    palette: tuple[tuple[int, int, int], ...],
    record: dict,
) -> None:
    index = record["source_index"]
    region = record["region"]
    identifier = region["id"]
    dark, shadow, mid, light, accent = palette
    water = region["terrain"] == "water"
    fire = region["terrain"] == "fire"
    archive = "archive" in identifier or "registry" in identifier
    root = "root" in identifier or "mosswake" in identifier
    sky = (
        region["terrain"] in {"wind", "lightning"}
        or "orrery" in identifier
        or "blackwake" in identifier
    )
    if water:
        for y in range(94, TARGET_SIZE[1] - 4, 6):
            offset = (index * 3 + y) % 13
            for x in range(offset, TARGET_SIZE[0], 26):
                draw.line((x, y, x + 13, y), fill=light, width=2)
        for x in range(12 + index % 9, TARGET_SIZE[0], 31):
            draw.line((x, 132, x - 3, 105), fill=accent, width=2)
            draw.line((x + 1, 121, x + 7, 114), fill=accent, width=2)
    elif fire:
        for x in range(8 + index % 11, TARGET_SIZE[0], 27):
            height = 8 + (x * 3 + index) % 17
            draw.polygon(
                (
                    (x, 141),
                    (x + 5, 141 - height),
                    (x + 10, 141),
                ),
                fill=accent,
            )
            draw.rectangle((x + 3, 138, x + 7, 146), fill=mid)
    elif archive:
        for x in range(-8 + index % 7, TARGET_SIZE[0] + 8, 32):
            height = 31 + (x + index * 7) % 24
            draw.rectangle((x, 106 - height, x + 16, 106), fill=shadow)
            draw.rectangle((x + 3, 110 - height, x + 5, 102), fill=light)
            draw.line((x + 2, 82, x + 14, 82), fill=accent, width=2)
    elif root:
        for x in range(4 + index % 13, TARGET_SIZE[0], 35):
            crown = 61 + (x * 5 + index * 9) % 27
            draw.line((x, 132, x + 5, crown), fill=shadow, width=5)
            draw.line((x + 5, crown + 5, x - 8, crown - 8), fill=mid, width=3)
            draw.line((x + 4, crown + 9, x + 17, crown - 4), fill=light, width=2)
    elif sky:
        for x in range(14 + index % 17, TARGET_SIZE[0], 43):
            top = 54 + (x + index * 11) % 26
            draw.line((x, 132, x, top), fill=light, width=2)
            draw.polygon(
                (
                    (x, top - 7),
                    (x + 6, top),
                    (x, top + 7),
                    (x - 6, top),
                ),
                fill=accent,
            )
    else:
        for x in range(9 + index % 15, TARGET_SIZE[0], 33):
            top = 75 + (x * 7 + index * 5) % 23
            draw.rectangle((x, top, x + 5, 133), fill=shadow)
            draw.polygon(
                (
                    (x - 8, top + 7),
                    (x + 2, top - 13),
                    (x + 13, top + 7),
                ),
                fill=mid,
            )
            draw.point((x + 2, top - 8), fill=accent)
    marker_x = 18 + (index * 37) % (TARGET_SIZE[0] - 40)
    marker_y = 86 + (index * 19) % 27
    draw.rectangle((marker_x, marker_y, marker_x + 3, marker_y + 20), fill=accent)
    draw.rectangle((marker_x - 4, marker_y, marker_x + 7, marker_y + 3), fill=light)


def draw_boss_motif(
    draw: ImageDraw.ImageDraw,
    palette: tuple[tuple[int, int, int], ...],
    record: dict,
) -> None:
    ordinal = record["source_index"]
    dark, shadow, mid, light, accent = palette
    center = TARGET_SIZE[0] // 2 + (ordinal % 3 - 1) * 10
    style = ordinal % 6
    if style == 0:
        for side in (-1, 1):
            x = center + side * (50 + ordinal % 11)
            draw.rectangle((x - 8, 47, x + 8, 133), fill=shadow)
            draw.polygon(((x - 14, 52), (x, 27), (x + 14, 52)), fill=accent)
    elif style == 1:
        for radius in (21, 35, 49):
            draw.ellipse(
                (center - radius, 82 - radius // 2,
                 center + radius, 82 + radius // 2),
                outline=(mid, light, accent)[radius // 14 - 1],
                width=3,
            )
    elif style == 2:
        for arm in range(7):
            angle_x = center - 78 + arm * 26
            top = 42 + (arm * 17 + ordinal * 5) % 34
            draw.line((center, 97, angle_x, top), fill=mid, width=5)
            draw.rectangle((angle_x - 4, top - 4, angle_x + 4, top + 4), fill=accent)
    elif style == 3:
        for panel in range(5):
            x = center - 65 + panel * 29
            top = 46 + (panel & 1) * 15
            draw.polygon(
                ((x, 130), (x + 8, top),
                 (x + 23, top + 9), (x + 25, 130)),
                fill=(shadow, mid)[panel & 1],
            )
            draw.line((x + 7, top + 8, x + 21, 125),
                      fill=light, width=2)
    elif style == 4:
        for x in range(center - 78, center + 79, 18):
            height = 21 + (x * 7 + ordinal * 13) % 49
            draw.polygon(
                ((x - 6, 132), (x, 132 - height), (x + 7, 132)),
                fill=(mid, accent)[(x // 18) & 1],
            )
    else:
        draw.polygon(
            (
                (center - 80, 131),
                (center - 51, 46),
                (center, 26),
                (center + 53, 49),
                (center + 81, 131),
            ),
            fill=shadow,
        )
        for stripe in range(5):
            x = center - 53 + stripe * 26
            draw.line((x, 120, x + 13, 48 + stripe % 2 * 11),
                      fill=light, width=4)
    core_y = 82
    core = 13 + ordinal % 11
    draw.polygon(
        (
            (center, core_y - core),
            (center + core, core_y),
            (center, core_y + core),
            (center - core, core_y),
        ),
        fill=accent,
    )
    draw.polygon(
        (
            (center, core_y - core + 4),
            (center + core - 4, core_y),
            (center, core_y + core - 4),
            (center - core + 4, core_y),
        ),
        fill=dark,
    )
    for mark in range(3 + ordinal % 5):
        x = 17 + (ordinal * 43 + mark * 57) % (TARGET_SIZE[0] - 34)
        y = 106 + (ordinal * 11 + mark * 7) % 24
        draw.rectangle((x, y, x + 4 + mark % 3, y + 2), fill=light)


def build_image(
    record: dict,
    concept: tuple[tuple[tuple[int, int, int], ...], ...],
) -> Image.Image:
    kind = record["kind"]
    index = record["source_index"]
    palette = palette_for(kind, index, concept, record)
    image = Image.new("RGB", TARGET_SIZE, palette[0])
    draw = ImageDraw.Draw(image)
    horizon = 90 + (index * 7) % 21
    draw_horizon(draw, palette, index + len(record["id"]), horizon)
    if kind == "region":
        draw_region_motif(draw, palette, record)
    elif kind == "boss":
        draw_boss_motif(draw, palette, record)
    else:
        core_record = {
            "source_index": index,
            "region": {
                "id": (
                    "region.verdant-crowned",
                    "region.rootglass-crowned",
                    "region.archive-overprint",
                    "region.crater-crowned",
                )[index],
                "zone": (0, 2, 3, 4)[index],
                "terrain": ("earth", "ice", "wind", "fire")[index],
                "backdrop": index,
            },
        }
        draw_region_motif(draw, palette, core_record)
    colors = image.getcolors(maxcolors=PALETTE_COLORS + 1)
    if colors is None or len(colors) > PALETTE_COLORS:
        image = image.quantize(
            colors=PALETTE_COLORS,
            method=Image.Quantize.FASTOCTREE,
            dither=Image.Dither.NONE,
        ).convert("RGB")
        colors = image.getcolors(maxcolors=PALETTE_COLORS + 1)
    if colors is None or len(colors) > PALETTE_COLORS:
        raise ValueError(
            f"{record['id']} exceeds its {PALETTE_COLORS}-color budget"
        )
    return image


def png_bytes(image: Image.Image) -> bytes:
    output = io.BytesIO()
    image.save(output, format="PNG", compress_level=9, optimize=False)
    return output.getvalue()


def ppm_bytes(image: Image.Image) -> bytes:
    return (
        f"P6\n{image.width} {image.height}\n255\n".encode("ascii")
        + image.tobytes()
    )


def build_outputs() -> list[tuple[dict, bytes, bytes, int]]:
    concept = concept_palettes()
    outputs = []
    pixels = []
    for record in backdrop_catalog():
        image = build_image(record, concept)
        colors = image.getcolors(maxcolors=PALETTE_COLORS + 1)
        assert colors is not None
        outputs.append((record, png_bytes(image), ppm_bytes(image), len(colors)))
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
