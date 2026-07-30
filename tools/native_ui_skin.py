#!/usr/bin/env python3
"""Shared native interface skin: one 8-colour palette and the 8x8 cell author.

This module is the single source of truth for the colours the native window
chrome is drawn from.  The Python side authors assets/graphics/atlases/
interface.png out of SKIN_PALETTE; the runtime skin table in src/render.c
carries the same eight values so an atlas cell and a drawn rectangle cannot
drift apart.

Every cell is authored deterministically from the palette rather than sampled
from a reference bitmap, so the frame corners are exact 90 degree rotations of
one another, the edge cells repeat without seams, and the whole atlas spends at
most eight distinct RGB values.  The output is still procedurally generated
pixel work: per content/rules.json it is a "scaffold", not authored art, and it
becomes a candidate only after a human redraws it on the native grid.
"""

from __future__ import annotations

from PIL import Image


CELL_WIDTH = 8
CELL_HEIGHT = 8
COLUMNS = 8
ROWS = 4

# The eight skin colours, darkest first.  "outline" is pure black so that the
# transparent pixels (0, 0, 0, 0) do not add a ninth RGB triple to the atlas.
SKIN_PALETTE = (
    ("outline", (0x00, 0x00, 0x00)),
    ("shadow", (0x10, 0x18, 0x30)),
    ("structure", (0x24, 0x33, 0x5C)),
    ("body_low", (0x1C, 0x3D, 0x7A)),
    ("body_mid", (0x24, 0x55, 0x9B)),
    ("body_high", (0x3F, 0x74, 0xC4)),
    ("edge", (0x8F, 0xB4, 0xDC)),
    ("highlight", (0xD7, 0xE9, 0xF0)),
)
SKIN_COLORS = dict(SKIN_PALETTE)
TRANSPARENT = (0, 0, 0, 0)

# Glyph ink letters used by the cell tables below.
INK = {
    "K": "outline",
    "S": "shadow",
    "T": "structure",
    "l": "body_low",
    "m": "body_mid",
    "h": "body_high",
    "e": "edge",
    "H": "highlight",
}
GLYPH_KEYS = {
    ".": TRANSPARENT,
    **{
        letter: SKIN_COLORS[role] + (255,)
        for letter, role in INK.items()
    },
}

# Value order of the window ring, outermost first: one dark ring, two pale
# gray-blue border rows, one pale inner edge, then the body.
FRAME_PROFILE = "KeeH"
FRAME_BODY = "m"

ROW_LABELS = (
    "frame-corners-and-edges",
    "body-bands-divider-tabs",
    "cursors-select-scroll",
    "prompts-and-marks",
)
COLUMN_LABELS = tuple(f"slot-{column + 1:02d}" for column in range(COLUMNS))


def _glyph(*rows: str) -> tuple[str, ...]:
    return rows


GLYPHS = {
    "body-band-top": _glyph(*(("hhhhhhhh",) * CELL_HEIGHT)),
    "body-band-mid": _glyph(*(("mmmmmmmm",) * CELL_HEIGHT)),
    "body-band-bottom": _glyph(*(("llllllll",) * CELL_HEIGHT)),
    "divider-cap-left": _glyph(
        "mmmmmmmm",
        "mmmmmmmm",
        "mmmmmmmm",
        "mmTTTTTT",
        "mmeeeeee",
        "mmmmmmmm",
        "mmmmmmmm",
        "mmmmmmmm",
    ),
    "divider-fill": _glyph(
        "mmmmmmmm",
        "mmmmmmmm",
        "mmmmmmmm",
        "TTTTTTTT",
        "eeeeeeee",
        "mmmmmmmm",
        "mmmmmmmm",
        "mmmmmmmm",
    ),
    "tab-cap-left": _glyph(
        "..KKKKKK",
        ".KHHHHHH",
        "Kehhhhhh",
        "Kehhhhhh",
        "Kehhhhhh",
        "Kehhhhhh",
        "Kehhhhhh",
        "Kemmmmmm",
    ),
    "cursor-right": _glyph(
        "KK......",
        "KHKK....",
        "KHHHKK..",
        "KHHHHHK.",
        "KHHHKK..",
        "KHKK....",
        "KK......",
        "........",
    ),
    "select-row-fill": _glyph(
        "eeeeeeee",
        "hhhhhhhh",
        "hhhhhhhh",
        "hhhhhhhh",
        "hhhhhhhh",
        "hhhhhhhh",
        "hhhhhhhh",
        "llllllll",
    ),
    "select-cap-left": _glyph(
        ".eeeeeee",
        "ehhhhhhh",
        "ehhhhhhh",
        "ehhhhhhh",
        "ehhhhhhh",
        "ehhhhhhh",
        "ehhhhhhh",
        ".lllllll",
    ),
    "disabled-checker": _glyph(
        "TTllTTll",
        "TTllTTll",
        "llTTllTT",
        "llTTllTT",
        "TTllTTll",
        "TTllTTll",
        "llTTllTT",
        "llTTllTT",
    ),
    "scroll-track": _glyph(*(("..KSSK..",) * CELL_HEIGHT)),
    "scroll-thumb": _glyph(
        "..KKKK..",
        "..KHHK..",
        "..KeeK..",
        "..KeeK..",
        "..KeeK..",
        "..KeeK..",
        "..KeeK..",
        "..KKKK..",
    ),
    "prompt-advance": _glyph(
        "........",
        "........",
        "KKKKKKKK",
        "KHHHHHHK",
        ".KHHHHK.",
        "..KHHK..",
        "...KK...",
        "........",
    ),
    "prompt-more": _glyph(
        "KKKKKKKK",
        ".KHHHHK.",
        "..KHHK..",
        "...KK...",
        "KKKKKKKK",
        ".KHHHHK.",
        "..KHHK..",
        "...KK...",
    ),
    "mark-check": _glyph(
        "........",
        ".......H",
        "......HH",
        "H....HH.",
        "HH..HH..",
        ".HHHH...",
        "..HH....",
        "........",
    ),
    "mark-cross": _glyph(
        "........",
        "HH....HH",
        ".HH..HH.",
        "..HHHH..",
        "..HHHH..",
        ".HH..HH.",
        "HH....HH",
        "........",
    ),
    "mark-bullet": _glyph(
        "........",
        "........",
        "..eeee..",
        ".eHHHHe.",
        ".eHHHHe.",
        "..eeee..",
        "........",
        "........",
    ),
    "mark-lock": _glyph(
        "........",
        "..eee...",
        ".e...e..",
        "KKKKKKK.",
        "KHHHHHK.",
        "KHHKHHK.",
        "KHHHHHK.",
        "KKKKKKK.",
    ),
    "gauge-cap-left": _glyph(
        "........",
        "........",
        "..KKKKKK",
        ".KHSSSSS",
        ".KHSSSSS",
        "..KKKKKK",
        "........",
        "........",
    ),
}


def build_cell(glyph: tuple[str, ...]) -> Image.Image:
    """Rasterize one 8x8 skin cell from its glyph rows."""
    if len(glyph) != CELL_HEIGHT:
        raise ValueError("skin glyph must declare eight rows")
    cell = Image.new("RGBA", (CELL_WIDTH, CELL_HEIGHT), TRANSPARENT)
    pixels = cell.load()
    for y, row in enumerate(glyph):
        if len(row) != CELL_WIDTH:
            raise ValueError(f"skin glyph row {y} is not eight pixels wide")
        for x, letter in enumerate(row):
            if letter not in GLYPH_KEYS:
                raise ValueError(f"skin glyph uses unknown ink {letter!r}")
            pixels[x, y] = GLYPH_KEYS[letter]
    return cell


def frame_corner_glyph() -> tuple[str, ...]:
    """Top-left frame corner: the ring profile mitred along the diagonal."""
    depth = len(FRAME_PROFILE)
    return tuple(
        "".join(
            FRAME_PROFILE[min(x, y)] if min(x, y) < depth else FRAME_BODY
            for x in range(CELL_WIDTH)
        )
        for y in range(CELL_HEIGHT)
    )


def frame_edge_glyph() -> tuple[str, ...]:
    """Top frame edge: constant per row, so it repeats horizontally."""
    depth = len(FRAME_PROFILE)
    return tuple(
        (FRAME_PROFILE[y] if y < depth else FRAME_BODY) * CELL_WIDTH
        for y in range(CELL_HEIGHT)
    )


def _rotate(cell: Image.Image, transpose: int) -> Image.Image:
    return cell.transpose(transpose)


def _mirror(cell: Image.Image) -> Image.Image:
    return cell.transpose(Image.Transpose.FLIP_LEFT_RIGHT)


def interface_cells() -> tuple[tuple[str, Image.Image], ...]:
    """Author the thirty-two interface cells in row-major order.

    Row 0 is the nine-slice ring; every one of its eight cells is a rotation
    of a single corner or a single edge, which is what makes the frame tile.
    Row 1 carries the body bands, the divider run and the tab caps.  Row 2
    carries the cursors, the selected-row bar and the scrollbar.  Row 3
    carries the message prompts and the compact status marks.
    """
    corner = build_cell(frame_corner_glyph())
    edge = build_cell(frame_edge_glyph())
    divider_cap_left = build_cell(GLYPHS["divider-cap-left"])
    tab_cap_left = build_cell(GLYPHS["tab-cap-left"])
    cursor_right = build_cell(GLYPHS["cursor-right"])
    select_cap_left = build_cell(GLYPHS["select-cap-left"])
    gauge_cap_left = build_cell(GLYPHS["gauge-cap-left"])
    return (
        ("frame-corner-top-left", corner),
        ("frame-edge-top", edge),
        (
            "frame-corner-top-right",
            _rotate(corner, Image.Transpose.ROTATE_270),
        ),
        ("frame-edge-left", _rotate(edge, Image.Transpose.ROTATE_90)),
        ("frame-edge-right", _rotate(edge, Image.Transpose.ROTATE_270)),
        (
            "frame-corner-bottom-left",
            _rotate(corner, Image.Transpose.ROTATE_90),
        ),
        ("frame-edge-bottom", _rotate(edge, Image.Transpose.ROTATE_180)),
        (
            "frame-corner-bottom-right",
            _rotate(corner, Image.Transpose.ROTATE_180),
        ),
        ("body-band-top", build_cell(GLYPHS["body-band-top"])),
        ("body-band-mid", build_cell(GLYPHS["body-band-mid"])),
        ("body-band-bottom", build_cell(GLYPHS["body-band-bottom"])),
        ("divider-cap-left", divider_cap_left),
        ("divider-fill", build_cell(GLYPHS["divider-fill"])),
        ("divider-cap-right", _mirror(divider_cap_left)),
        ("tab-cap-left", tab_cap_left),
        ("tab-cap-right", _mirror(tab_cap_left)),
        ("cursor-right", cursor_right),
        ("cursor-down", _rotate(cursor_right, Image.Transpose.ROTATE_270)),
        ("select-row-fill", build_cell(GLYPHS["select-row-fill"])),
        ("select-cap-left", select_cap_left),
        ("select-cap-right", _mirror(select_cap_left)),
        ("disabled-checker", build_cell(GLYPHS["disabled-checker"])),
        ("scroll-track", build_cell(GLYPHS["scroll-track"])),
        ("scroll-thumb", build_cell(GLYPHS["scroll-thumb"])),
        ("prompt-advance", build_cell(GLYPHS["prompt-advance"])),
        ("prompt-more", build_cell(GLYPHS["prompt-more"])),
        ("mark-check", build_cell(GLYPHS["mark-check"])),
        ("mark-cross", build_cell(GLYPHS["mark-cross"])),
        ("mark-bullet", build_cell(GLYPHS["mark-bullet"])),
        ("mark-lock", build_cell(GLYPHS["mark-lock"])),
        ("gauge-cap-left", gauge_cap_left),
        ("gauge-cap-right", _mirror(gauge_cap_left)),
    )


CELL_LABELS = tuple(label for label, _cell in interface_cells())
