#!/usr/bin/env python3
"""Build 38 original native 16x16 field-environment kits."""

from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path

from PIL import Image

from native_landscape import master

from native_enemy_catalog import ROOT
from native_environment_catalog import (
    ANIMATED_START,
    CELL_HEIGHT,
    CELL_WIDTH,
    COLOR_FAMILY_LABELS,
    DECORATION_START,
    ENTRANCE_START,
    KIT_COUNT,
    KIT_LABELS,
    OVERHEAD_START,
    STRUCTURE_START,
    TILES_PER_KIT,
    WEATHER_START,
    color_family_for_kit,
    family_variation_for_kit,
)


SOURCE = ROOT / "assets/graphics/source/environment.png"
OUTPUT = ROOT / "assets/graphics/atlases/environment.png"
SOURCE_SIZE = (1774, 887)
SOURCE_SHA256 = (
    "6e364e1be9130cd02dbf94f6a76eb7e94d9d66d1c3573585205f63d43984dd9a"
)
PALETTE_COLORS = 8

# One authored six-step ramp per colour family from spec 6.3, ordered
# dark, shadow, base, mid, light, pale. Hue moves with value inside a
# ramp so a screen is never one hue separated only by saturation
# (spec 6.2); the families themselves carry the location identity that
# spec 8.5 requires.
BASE_PALETTES = {
    "moss-green": (
        (24, 34, 26), (38, 58, 38), (57, 88, 52),
        (95, 128, 66), (150, 176, 96), (214, 216, 158),
    ),
    "fen-green": (
        (18, 32, 30), (32, 56, 48), (48, 84, 66),
        (76, 120, 88), (128, 170, 124), (196, 216, 178),
    ),
    "overprint-teal": (
        (28, 26, 44), (42, 52, 66), (56, 80, 82),
        (86, 116, 112), (140, 164, 158), (214, 216, 222),
    ),
    "manyroad-sky": (
        (28, 40, 52), (46, 72, 86), (70, 108, 110),
        (108, 148, 124), (164, 194, 150), (226, 232, 196),
    ),
    "warm-stone": (
        (38, 32, 30), (70, 58, 48), (104, 86, 70),
        (150, 128, 102), (196, 178, 146), (232, 222, 196),
    ),
    "timber-hearth": (
        (34, 22, 18), (66, 40, 28), (102, 66, 42),
        (146, 100, 62), (196, 150, 96), (236, 208, 150),
    ),
    "civic-slate": (
        (26, 30, 40), (46, 54, 70), (70, 80, 100),
        (104, 116, 138), (154, 164, 182), (212, 218, 230),
    ),
    "vault-steel": (
        (24, 26, 28), (44, 48, 52), (68, 74, 78),
        (104, 112, 116), (150, 158, 162), (206, 212, 216),
    ),
    "rootglass-cyan": (
        (16, 32, 38), (22, 54, 62), (30, 80, 88),
        (46, 118, 120), (98, 180, 168), (176, 232, 214),
    ),
    "archive-violet": (
        (30, 24, 44), (52, 40, 72), (78, 60, 100),
        (114, 90, 132), (168, 142, 166), (226, 208, 206),
    ),
    "orrery-indigo": (
        (24, 22, 46), (40, 40, 80), (58, 62, 116),
        (92, 100, 154), (146, 156, 198), (210, 216, 240),
    ),
    "crater-ember": (
        (36, 18, 20), (72, 30, 28), (112, 46, 36),
        (162, 78, 44), (214, 128, 64), (246, 196, 132),
    ),
    "hall-oxblood": (
        (32, 18, 22), (62, 32, 38), (96, 52, 54),
        (138, 84, 76), (186, 134, 110), (230, 196, 164),
    ),
    "blackwake-ink": (
        (16, 16, 22), (26, 30, 42), (42, 48, 64),
        (64, 74, 94), (102, 118, 142), (168, 186, 206),
    ),
    "survey-brass": (
        (28, 32, 38), (50, 58, 64), (84, 86, 76),
        (132, 120, 80), (186, 164, 102), (232, 214, 158),
    ),
    "orchard-amber": (
        (36, 30, 18), (70, 58, 28), (112, 92, 40),
        (162, 128, 56), (208, 172, 92), (240, 220, 160),
    ),
    "reed-marsh": (
        (28, 32, 24), (52, 58, 38), (86, 84, 50),
        (128, 118, 72), (170, 164, 108), (216, 212, 164),
    ),
    "cave-umber": (
        (24, 22, 22), (46, 42, 38), (72, 64, 58),
        (104, 94, 84), (146, 134, 120), (196, 186, 172),
    ),
    "sanctuary-ivory": (
        (34, 32, 44), (60, 58, 72), (96, 94, 104),
        (144, 140, 140), (200, 192, 176), (240, 234, 212),
    ),
    "lantern-gold": (
        (20, 18, 24), (42, 38, 34), (72, 62, 40),
        (122, 98, 48), (190, 152, 70), (240, 212, 132),
    ),
    "deep-water": (
        (16, 24, 44), (20, 42, 76), (28, 64, 112),
        (48, 98, 152), (96, 150, 196), (168, 208, 232),
    ),
    "sky-pale": (
        (44, 56, 78), (72, 90, 120), (108, 132, 164),
        (148, 176, 202), (196, 216, 232), (238, 246, 252),
    ),
}

# Spec 6.3 gives every context a structure column that is a different
# material from its base, so walls, doors, and roofs never come out of
# the ground ramp. Six authored material ramps cover the whole world.
STRUCTURE_MATERIALS = {
    "warm-gray-stone": (
        (34, 30, 26), (64, 58, 50), (98, 90, 78),
        (140, 130, 112), (186, 176, 154), (228, 220, 200),
    ),
    "brown-timber": (
        (32, 20, 14), (62, 40, 26), (96, 66, 42),
        (138, 100, 64), (184, 144, 98), (226, 196, 148),
    ),
    "cold-slate": (
        (24, 26, 32), (44, 48, 58), (70, 76, 88),
        (104, 112, 126), (150, 158, 172), (206, 212, 222),
    ),
    "root-stone": (
        (20, 24, 26), (38, 44, 44), (62, 70, 68),
        (96, 104, 98), (140, 148, 138), (198, 204, 192),
    ),
    "worn-brass": (
        (30, 24, 16), (60, 48, 26), (96, 76, 38),
        (140, 112, 54), (188, 156, 82), (228, 204, 140),
    ),
    "ink-stone": (
        (14, 14, 18), (30, 30, 38), (52, 54, 64),
        (80, 84, 96), (120, 126, 140), (180, 188, 200),
    ),
}

FAMILY_STRUCTURES = {
    "moss-green": "warm-gray-stone",
    "fen-green": "brown-timber",
    "overprint-teal": "ink-stone",
    "manyroad-sky": "warm-gray-stone",
    "warm-stone": "cold-slate",
    "timber-hearth": "warm-gray-stone",
    "civic-slate": "warm-gray-stone",
    "vault-steel": "worn-brass",
    "rootglass-cyan": "root-stone",
    "archive-violet": "warm-gray-stone",
    "orrery-indigo": "worn-brass",
    "crater-ember": "ink-stone",
    "hall-oxblood": "warm-gray-stone",
    "blackwake-ink": "cold-slate",
    "survey-brass": "cold-slate",
    "orchard-amber": "brown-timber",
    "reed-marsh": "brown-timber",
    "cave-umber": "cold-slate",
    "sanctuary-ivory": "brown-timber",
    "lantern-gold": "warm-gray-stone",
    "deep-water": "brown-timber",
    "sky-pale": "worn-brass",
}

# Kits that legitimately share a family (an archive and its registry, a
# skiff and its barge) separate by a small hue turn, never by brightness
# alone. Index 0 leaves the authored ramp untouched.
FAMILY_VARIATIONS = (
    (0, 0, 0),
    (7, -3, -6),
    (-6, 3, 9),
    (3, 8, -5),
)

if set(BASE_PALETTES) != set(COLOR_FAMILY_LABELS):
    raise ValueError("base palettes do not cover every colour family")
if set(FAMILY_STRUCTURES) != set(COLOR_FAMILY_LABELS):
    raise ValueError("structure materials do not cover every colour family")
if set(FAMILY_STRUCTURES.values()) - set(STRUCTURE_MATERIALS):
    raise ValueError("a colour family names an unknown structure material")


def verify_source() -> None:
    encoded = SOURCE.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != SOURCE_SHA256:
        raise ValueError(f"{SOURCE} does not match its approved checksum")
    with Image.open(io.BytesIO(encoded)) as loaded:
        if loaded.size != SOURCE_SIZE:
            raise ValueError(
                f"{SOURCE} is {loaded.width}x{loaded.height}; "
                f"expected {SOURCE_SIZE[0]}x{SOURCE_SIZE[1]}"
            )


def tint(ramp: tuple, kit: int) -> tuple:
    variation = FAMILY_VARIATIONS[
        family_variation_for_kit(kit) % len(FAMILY_VARIATIONS)
    ]
    result = []
    for color in ramp:
        result.append(
            tuple(
                max(
                    0,
                    min(
                        255,
                        channel + variation[channel_index],
                    ),
                )
                for channel_index, channel in enumerate(color)
            )
        )
    return tuple(result)


def palette(kit: int) -> tuple:
    """Ground, water, foliage, and prop ramp for a kit."""
    return tint(BASE_PALETTES[color_family_for_kit(kit)], kit)


def structure_palette(kit: int) -> tuple:
    """Wall, door frame, and roof ramp; not the ground material."""
    material = FAMILY_STRUCTURES[color_family_for_kit(kit)]
    return tint(STRUCTURE_MATERIALS[material], kit)


def door_palette(kit: int) -> tuple:
    """Door-leaf ramp, set against the wall it sits in."""
    material = FAMILY_STRUCTURES[color_family_for_kit(kit)]
    leaf = "warm-gray-stone" if material == "brown-timber" else "brown-timber"
    return tint(STRUCTURE_MATERIALS[leaf], kit)


def cell_palette(kit: int, column: int) -> tuple:
    architecture = (
        STRUCTURE_START <= column < ANIMATED_START or
        ENTRANCE_START <= column < DECORATION_START or
        OVERHEAD_START <= column < WEATHER_START
    )
    return (
        structure_palette(kit) if architecture else palette(kit)
    )


def build_cell(kit: int, column: int) -> Image.Image:
    codes = "".join(master(KIT_LABELS[kit], column))
    used = set(codes)
    if len(codes) != CELL_WIDTH * CELL_HEIGHT or len(used) > PALETTE_COLORS:
        raise ValueError(f"bad dimensions or palette for tile {kit}/{column}")
    if ("." in used) != (column >= DECORATION_START) or used == {"."}:
        raise ValueError(f"bad coverage for tile {kit}/{column}")
    colors = cell_palette(kit, column)
    if ANIMATED_START <= column < ANIMATED_START + 4:
        # Water stays blue even under the salt, fire and parchment palettes.
        colors = tint(BASE_PALETTES["deep-water"], kit)
    inks = {
        ".": (0, 0, 0, 0), "g": (210, 139, 56, 255), "y": (255, 226, 140, 255),
        **{str(i): (*rgb, 255) for i, rgb in enumerate(colors)},
        **{key: (*rgb, 255) for key, rgb in zip("abcdef", door_palette(kit))},
    }
    image = Image.new("RGBA", (CELL_WIDTH, CELL_HEIGHT))
    image.putdata([inks[code] for code in codes])
    return image


def build_atlas() -> Image.Image:
    verify_source()
    bases = {palette(kit)[2] for kit in range(KIT_COUNT)}
    if len(bases) != KIT_COUNT:
        raise ValueError("two environment kits share one ground base color")
    atlas = Image.new(
        "RGBA",
        (TILES_PER_KIT * CELL_WIDTH, KIT_COUNT * CELL_HEIGHT),
        (0, 0, 0, 0),
    )
    kit_pixels = []
    for kit in range(KIT_COUNT):
        strip = Image.new(
            "RGBA",
            (TILES_PER_KIT * CELL_WIDTH, CELL_HEIGHT),
            (0, 0, 0, 0),
        )
        tiles = set()
        for column in range(TILES_PER_KIT):
            cell = build_cell(kit, column)
            packed = cell.tobytes()
            if packed in tiles:
                raise ValueError(f"duplicate tile {kit}/{column}")
            tiles.add(packed)
            strip.alpha_composite(
                cell,
                (column * CELL_WIDTH, 0),
            )
        atlas.alpha_composite(strip, (0, kit * CELL_HEIGHT))
        kit_pixels.append(strip.tobytes())
    if len(set(kit_pixels)) != KIT_COUNT:
        duplicates = sorted(
            KIT_LABELS[kit]
            for kit in range(KIT_COUNT)
            if kit_pixels.index(kit_pixels[kit]) != kit
        )
        raise ValueError(
            "environment kits are not visually distinct: "
            + ", ".join(duplicates)
        )
    return atlas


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
    atlas = build_atlas()
    expected = png_bytes(atlas)
    if arguments.write:
        OUTPUT.write_bytes(expected)
        print(
            f"WROTE {OUTPUT.relative_to(ROOT)} "
            f"{atlas.width}x{atlas.height} kits={KIT_COUNT} "
            f"tiles={KIT_COUNT * TILES_PER_KIT}"
        )
        return 0
    if not OUTPUT.is_file() or OUTPUT.read_bytes() != expected:
        print(
            "environment atlas is stale; run "
            "python3 tools/repack_environment_atlas.py --write"
        )
        return 1
    print(
        f"PASS environment-atlas kits={KIT_COUNT} "
        f"tiles={KIT_COUNT * TILES_PER_KIT} "
        f"size={atlas.width}x{atlas.height} "
        f"colors-per-cell<={PALETTE_COLORS}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
