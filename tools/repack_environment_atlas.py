#!/usr/bin/env python3
"""Build 38 original native 16x16 field-environment kits."""

from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path

from PIL import Image, ImageDraw

from native_enemy_catalog import ROOT
from native_environment_catalog import (
    ANIMATED_START,
    CELL_HEIGHT,
    CELL_WIDTH,
    COLOR_FAMILY_LABELS,
    DECORATION_START,
    ENTRANCE_START,
    GROUND_START,
    INTERACTION_START,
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
    "91b082477a2933086d111c12a4e2d489fcae7d5089295bf5bb7002915491bc6e"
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

# Ramp index per mask character, dark through pale. Digits address the
# secondary material a mask may carry, symbols address the primary one.
MASK_KEYS = {"#": 0, ",": 1, "-": 2, ":": 3, "*": 4, "+": 5}
SECOND_MASK_KEYS = {"0": 0, "1": 1, "2": 2, "3": 3, "4": 4, "5": 5}

# Ground variant 0 is the quiet mass the field repeats; 1-3 are the
# decorative variants the runtime clusters. Masks keep the variation
# art-directed instead of uniform noise (spec 8.3).
GROUND_MASKS = (
    (
        "................",
        "................",
        "..............,.",
        ".............,,.",
        "................",
        "................",
        "................",
        "................",
        "...,,...........",
        "..,,,...........",
        "...,............",
        "................",
        "................",
        "..........,,....",
        "................",
        "................",
    ),
    (
        "................",
        "....*...........",
        "...*.*.....*....",
        "...:.:....*.*...",
        "..::::....:.:...",
        "................",
        "..........,,....",
        ".....*...,,,,...",
        "....*.*...,,....",
        "....:.:.........",
        ".....:..........",
        "...........*....",
        "..,,......*.*...",
        ".,,,,.....:.:...",
        "..,,.......:....",
        "................",
    ),
    (
        "................",
        "...,,...........",
        "..,::,..........",
        "..,:*,.....,,...",
        "...,,.....,::,..",
        "..........,:*,..",
        "...........,,...",
        "................",
        "......,,,.......",
        ".....,:::,......",
        ".....,:**,......",
        "......,,,.......",
        "................",
        "...........,,...",
        "..........,::,..",
        "...........,,...",
    ),
    (
        "................",
        "................",
        "......,,,,......",
        ".....,,,,,,.....",
        "....,,,,,,,,....",
        "....,,,::,,,....",
        "...,,,::::,,,...",
        "...,,,:::,,,....",
        "....,,,,,,,,....",
        ".....,,,,,,,....",
        "......,,,,......",
        "................",
        "................",
        "................",
        "................",
        "................",
    ),
)

# Four entrance families: plank door, stone stair, iron gate, paved
# route threshold. Silhouette is stable inside a family so the four
# runtime frames animate light instead of swapping the doorway.
ENTRANCE_MASKS = (
    (
        "-,------------,-",
        "----------------",
        "--************--",
        "--#,,,,,,,,,,#--",
        "--#1111111111#--",
        "--#4331331332#--",
        "--#4331331332#--",
        "--#4331331332#--",
        "--#4331331332#--",
        "--#4331331332#--",
        "--#4331331332#--",
        "--#4331331332#--",
        "--#4331331332#--",
        "--#1111111111#--",
        "-**************-",
        "-,,,,,,,,,,,,,,-",
    ),
    (
        "----------------",
        "----------------",
        "--############--",
        "--#,,,,,,,,,,#--",
        "--#,,,,,,,,,,#--",
        "--#,,,,,,,,,,#--",
        "--#::::::::::#--",
        "--#,,,,,,,,,,#--",
        "--#::::::::::#--",
        "--#,,,,,,,,,,#--",
        "--#**********#--",
        "--#,,,,,,,,,,#--",
        "-#************#-",
        "-#,,,,,,,,,,,,#-",
        "#**************#",
        "#,,,,,,,,,,,,,,#",
    ),
    (
        "----------------",
        "-##############-",
        "-**************-",
        "-#:##:##:##:##:-",
        "-#:##:##:##:##:-",
        "-#:##:##:##:##:-",
        "-**************-",
        "-#:##:##:##:##:-",
        "-#:##:##:##:##:-",
        "-#:##:##:##:##:-",
        "-#:##:##:##:##:-",
        "-**************-",
        "-#:##:##:##:##:-",
        "-#:##:##:##:##:-",
        "-##############-",
        "-,,,,,,,,,,,,,,-",
    ),
    (
        "---#,::::::,#---",
        "---#,::::::,#---",
        "---#,,,,,,,,#---",
        "---#,::::::,#---",
        "---#,::::::,#---",
        "---#*::::::*#---",
        "---#,,,,,,,,#---",
        "---#,::::::,#---",
        "---#,::::::,#---",
        "---#,::::::,#---",
        "---#,,,,,,,,#---",
        "---#,::::::,#---",
        "---#*::::::*#---",
        "---#,::::::,#---",
        "---#,,,,,,,,#---",
        "---#,::::::,#---",
    ),
)

_MASK_ALPHABET = set(MASK_KEYS) | set(SECOND_MASK_KEYS) | {"."}

for _mask in GROUND_MASKS + ENTRANCE_MASKS:
    if len(_mask) != CELL_HEIGHT or any(
        len(_row) != CELL_WIDTH or set(_row) - _MASK_ALPHABET
        for _row in _mask
    ):
        raise ValueError("a tile mask is not a legal 16x16 ramp mask")


def source_color_bias() -> tuple[int, int, int]:
    encoded = SOURCE.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != SOURCE_SHA256:
        raise ValueError(f"{SOURCE} does not match its approved checksum")
    with Image.open(io.BytesIO(encoded)) as loaded:
        if loaded.size != SOURCE_SIZE:
            raise ValueError(
                f"{SOURCE} is {loaded.width}x{loaded.height}; "
                f"expected {SOURCE_SIZE[0]}x{SOURCE_SIZE[1]}"
            )
        sample = loaded.convert("RGB").resize((1, 1), Image.Resampling.BOX)
    return sample.getpixel((0, 0))


def tint(ramp: tuple, kit: int, bias: tuple[int, int, int]) -> tuple:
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
                        channel + variation[channel_index] +
                        (bias[channel_index] - 128) // 16,
                    ),
                )
                for channel_index, channel in enumerate(color)
            )
        )
    return tuple(result)


def palette(kit: int, bias: tuple[int, int, int]) -> tuple:
    """Ground, water, foliage, and prop ramp for a kit."""
    return tint(BASE_PALETTES[color_family_for_kit(kit)], kit, bias)


def structure_palette(kit: int, bias: tuple[int, int, int]) -> tuple:
    """Wall, door frame, and roof ramp; not the ground material."""
    material = FAMILY_STRUCTURES[color_family_for_kit(kit)]
    return tint(STRUCTURE_MATERIALS[material], kit, bias)


def door_palette(kit: int, bias: tuple[int, int, int]) -> tuple:
    """Door-leaf ramp, set against the wall it sits in."""
    material = FAMILY_STRUCTURES[color_family_for_kit(kit)]
    leaf = "warm-gray-stone" if material == "brown-timber" else "brown-timber"
    return tint(STRUCTURE_MATERIALS[leaf], kit, bias)


def cell_palette(kit: int, column: int, bias: tuple[int, int, int]) -> tuple:
    architecture = (
        STRUCTURE_START <= column < ANIMATED_START or
        ENTRANCE_START <= column < DECORATION_START or
        OVERHEAD_START <= column < WEATHER_START
    )
    return (
        structure_palette(kit, bias) if architecture else palette(kit, bias)
    )


def draw_mask(
    draw: ImageDraw.ImageDraw,
    mask: tuple,
    colors: tuple,
    second: tuple = (),
) -> None:
    """Stamp an authored 16x16 ramp-index mask; '.' keeps what is there."""
    for y, row in enumerate(mask):
        for x, key in enumerate(row):
            if key == ".":
                continue
            if key in SECOND_MASK_KEYS:
                draw.point((x, y), fill=second[SECOND_MASK_KEYS[key]])
            else:
                draw.point((x, y), fill=colors[MASK_KEYS[key]])


def draw_ground_edge(
    draw: ImageDraw.ImageDraw, side: int, colors: tuple
) -> None:
    """Transition band into the neighbouring darker material."""
    dark, shadow = colors[0], colors[1]
    if side == 0:
        draw.rectangle((0, 0, 15, 2), fill=shadow)
        draw.line((0, 0, 15, 0), fill=dark)
    elif side == 1:
        draw.rectangle((13, 0, 15, 15), fill=shadow)
        draw.line((15, 0, 15, 15), fill=dark)
    elif side == 2:
        draw.rectangle((0, 13, 15, 15), fill=shadow)
        draw.line((0, 15, 15, 15), fill=dark)
    else:
        draw.rectangle((0, 0, 2, 15), fill=shadow)
        draw.line((0, 0, 0, 15), fill=dark)


def draw_ground(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple
) -> None:
    draw.rectangle((0, 0, 15, 15), fill=colors[2])
    if variant < 4:
        draw_mask(draw, GROUND_MASKS[variant], colors)
        return
    if variant < 8:
        draw_mask(draw, GROUND_MASKS[0], colors)
        draw_ground_edge(draw, variant - 4, colors)
        return
    if variant < 12:
        draw_mask(draw, GROUND_MASKS[0], colors)
        draw_ground_edge(draw, variant - 8, colors)
        draw_ground_edge(draw, (variant - 7) % 4, colors)
        return
    draw_mask(draw, GROUND_MASKS[variant - 11 if variant < 15 else 3], colors)
    draw_ground_edge(draw, 2 if variant < 15 else 0, colors)


def draw_structure(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple
) -> None:
    dark, shadow, base, mid, light, pale = colors
    north = (variant & 1) != 0
    east = (variant & 2) != 0
    south = (variant & 4) != 0
    west = (variant & 8) != 0
    draw.rectangle((0, 0, 15, 15), fill=shadow)
    draw.rectangle((1, 1, 14, 14), fill=base)
    draw.line((1, 6, 14, 6), fill=shadow)
    draw.line((1, 12, 14, 12), fill=shadow)
    draw.line((7, 1, 7, 5), fill=shadow)
    draw.line((4, 7, 4, 11), fill=shadow)
    draw.line((10, 13, 10, 14), fill=shadow)
    if not north:
        draw.line((0, 0, 15, 0), fill=pale)
        draw.line((1, 1, 14, 1), fill=light)
    if not east:
        draw.line((15, 0, 15, 15), fill=dark)
        draw.line((14, 1, 14, 14), fill=shadow)
    if not south:
        draw.line((0, 15, 15, 15), fill=dark)
        draw.line((1, 14, 14, 14), fill=shadow)
    if not west:
        draw.line((0, 0, 0, 15), fill=light)
        draw.line((1, 1, 1, 14), fill=mid)


def draw_animated(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple
) -> None:
    dark, shadow, base, mid, light, pale = colors
    family = variant // 4
    frame = variant & 3
    draw.rectangle((0, 0, 15, 15), fill=(shadow, dark, base, shadow)[family])
    if family == 0:
        for y in (3, 8, 13):
            offset = (frame * 2 + y) % 7
            draw.line((offset - 5, y, offset + 4, y), fill=light)
            draw.line((offset + 7, y, min(15, offset + 13), y), fill=mid)
    elif family == 1:
        for x in (2, 7, 12):
            height = 4 + (x + frame * 3) % 8
            draw.polygon(
                (
                    (x - 2, 15),
                    (x, 15 - height),
                    (x + 2, 15),
                ),
                fill=(mid, light, pale)[(x + frame) % 3],
            )
    elif family == 2:
        for x in range(-4 + frame * 2, 20, 7):
            draw.line((x, 15, x + 6, 2), fill=mid, width=2)
            draw.point((x + 5, 3), fill=pale)
    else:
        draw.ellipse((2 + frame, 3, 12 + frame, 13), fill=base)
        draw.ellipse((5 + frame, 5, 10 + frame, 10), fill=light)
        draw.point((7 + frame, 7), fill=pale)


def draw_entrance(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple, leaf: tuple
) -> None:
    dark, shadow, base, mid, light, pale = colors
    family = variant // 4
    frame = variant & 3
    draw.rectangle((0, 0, 15, 15), fill=shadow)
    draw_mask(draw, ENTRANCE_MASKS[family], colors, leaf)
    if family == 0:
        # Silhouette holds across the four runtime frames; only the
        # handle catches the light, so a door never becomes a stair.
        draw.point((10, 8), fill=leaf[4] if frame & 1 else leaf[3])
        draw.point((10, 9), fill=leaf[3] if frame < 2 else leaf[4])
    elif family == 1:
        draw.point((4 + frame * 3, 6 + frame * 2), fill=pale)
    elif family == 2:
        draw.point((2 + frame * 4, 4 + frame), fill=pale)
    else:
        draw.point((7 + (frame & 1), 1 + frame * 4), fill=pale)


def draw_decoration(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple
) -> None:
    dark, shadow, base, mid, light, pale = colors
    family = variant % 5
    if family == 0:
        draw.line((8, 15, 8, 6), fill=shadow, width=2)
        draw.polygon(((2, 8), (8, 1), (14, 8)), fill=base)
        draw.polygon(((4, 6), (8, 2), (8, 8)), fill=light)
    elif family == 1:
        draw.polygon(((3, 14), (8, 1), (13, 14)), fill=mid)
        draw.polygon(((6, 11), (8, 4), (10, 11)), fill=light)
        draw.point((8, 3), fill=pale)
    elif family == 2:
        draw.rectangle((3, 6, 12, 14), fill=shadow)
        draw.rectangle((4, 7, 11, 11), fill=base)
        draw.line((4, 7, 11, 7), fill=light)
        draw.rectangle((7, 4, 8, 8), fill=mid)
    elif family == 3:
        draw.ellipse((2, 2, 13, 13), fill=shadow)
        draw.ellipse((4, 4, 11, 11), fill=base)
        for spoke in ((8, 2, 8, 13), (2, 8, 13, 8)):
            draw.line(spoke, fill=light)
    else:
        for y in range(4, 15, 4):
            draw.line((2, y, 13, y), fill=mid)
        draw.rectangle((3, 2, 12, 14), outline=shadow)
        draw.point((5 + variant % 6, 6), fill=pale)
    draw.point((1 + variant % 13, 14), fill=dark)


def draw_interaction(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple
) -> None:
    dark, shadow, base, mid, light, pale = colors
    family = variant % 8
    if family == 0:
        draw.rectangle((2, 7, 13, 14), fill=dark)
        draw.rectangle((3, 8, 12, 13), fill=base)
        draw.pieslice((2, 2, 13, 10), 180, 360, fill=mid)
        draw.rectangle((7, 8, 8, 11), fill=pale)
    elif family == 1:
        draw.line((8, 14, 8, 5), fill=shadow, width=3)
        draw.line((8, 6, 12, 2), fill=light, width=2)
        draw.rectangle((4, 13, 12, 15), fill=dark)
    elif family == 2:
        draw.polygon(((2, 14), (8, 1), (14, 14)), fill=mid)
        draw.polygon(((5, 12), (8, 5), (11, 12)), fill=light)
    elif family == 3:
        draw.ellipse((2, 2, 13, 13), fill=shadow)
        draw.ellipse((4, 4, 11, 11), fill=base)
        draw.line((8, 4, 8, 11), fill=light)
        draw.line((4, 8, 11, 8), fill=light)
    elif family == 4:
        draw.rectangle((3, 4, 12, 14), fill=shadow)
        draw.rectangle((5, 6, 10, 12), fill=dark)
        draw.point((9, 9), fill=pale)
    elif family == 5:
        draw.polygon(((8, 1), (14, 8), (8, 15), (2, 8)), fill=mid)
        draw.polygon(((8, 4), (11, 8), (8, 12), (5, 8)), fill=light)
    elif family == 6:
        draw.rectangle((2, 3, 13, 13), fill=shadow)
        for y in range(5, 12, 3):
            draw.line((4, y, 11, y), fill=light)
        draw.point((12, 4), fill=pale)
    else:
        draw.line((3, 13, 13, 3), fill=mid, width=3)
        draw.line((4, 4, 12, 12), fill=light, width=2)
        draw.rectangle((2, 12, 6, 15), fill=shadow)


def draw_overhead(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple
) -> None:
    dark, shadow, base, mid, light, pale = colors
    family = variant & 3
    if family == 0:
        draw.rectangle((0, 0, 15, 4 + variant % 4), fill=shadow)
        for x in range(1 + variant % 3, 16, 5):
            draw.line((x, 0, x + 4, 7), fill=mid, width=2)
    elif family == 1:
        draw.polygon(((0, 0), (15, 0), (11, 8), (4, 8)), fill=base)
        draw.line((1, 1, 14, 1), fill=light)
        draw.point((7, 5), fill=pale)
    elif family == 2:
        for x in range(-4 + variant % 5, 20, 6):
            draw.polygon(((x, 0), (x + 7, 0), (x + 3, 8)), fill=mid)
    else:
        draw.line((0, 2, 15, 10), fill=shadow, width=4)
        draw.line((0, 0, 15, 8), fill=light, width=2)


def draw_weather(
    draw: ImageDraw.ImageDraw, variant: int, colors: tuple
) -> None:
    dark, shadow, base, mid, light, pale = colors
    family = variant // 4
    frame = variant & 3
    for index in range(4 + family):
        x = (index * 7 + frame * 3 + variant) % 18 - 1
        y = (index * 5 + frame * 4 + family * 3) % 18 - 1
        if family == 0:
            draw.line((x, y, x - 2, y + 5), fill=light)
        elif family == 1:
            draw.point((x, y), fill=pale)
            draw.point((x + 1, y + 1), fill=mid)
        elif family == 2:
            draw.line((x, y, x + 3, y + 1), fill=mid, width=2)
        else:
            draw.point((x, y), fill=(light, pale)[index & 1])


def build_cell(kit: int, column: int, bias: tuple[int, int, int]) -> Image.Image:
    colors = cell_palette(kit, column, bias)
    transparent = column >= DECORATION_START
    image = Image.new(
        "RGBA",
        (CELL_WIDTH, CELL_HEIGHT),
        (0, 0, 0, 0) if transparent else (*colors[0], 255),
    )
    draw = ImageDraw.Draw(image)
    rgba_colors = tuple((*color, 255) for color in colors)
    if column < STRUCTURE_START:
        draw_ground(draw, column - GROUND_START, rgba_colors)
    elif column < ANIMATED_START:
        draw_structure(draw, column - STRUCTURE_START, rgba_colors)
    elif column < ENTRANCE_START:
        draw_animated(draw, column - ANIMATED_START, rgba_colors)
    elif column < DECORATION_START:
        draw_entrance(
            draw,
            column - ENTRANCE_START,
            rgba_colors,
            tuple((*color, 255) for color in door_palette(kit, bias)),
        )
    elif column < INTERACTION_START:
        draw_decoration(draw, column - DECORATION_START, rgba_colors)
    elif column < OVERHEAD_START:
        draw_interaction(draw, column - INTERACTION_START, rgba_colors)
    elif column < WEATHER_START:
        draw_overhead(draw, column - OVERHEAD_START, rgba_colors)
    else:
        draw_weather(draw, column - WEATHER_START, rgba_colors)
    colors_used = set(image.getdata())
    if not any(color[3] == 255 for color in colors_used):
        draw.point((kit % 16, column % 16), fill=rgba_colors[4])
        colors_used = set(image.getdata())
    if len(colors_used) > PALETTE_COLORS:
        raise ValueError(
            f"environment kit {kit} cell {column} uses "
            f"{len(colors_used)} colors"
        )
    if {color[3] for color in colors_used} - {0, 255}:
        raise ValueError(
            f"environment kit {kit} cell {column} has soft alpha"
        )
    return image


def build_atlas() -> Image.Image:
    bias = source_color_bias()
    bases = {palette(kit, bias)[2] for kit in range(KIT_COUNT)}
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
        for column in range(TILES_PER_KIT):
            strip.alpha_composite(
                build_cell(kit, column, bias),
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
