#!/usr/bin/env python3
"""Build native interface, icon/effect, and portrait runtime atlases.

The interface and item cells are drawn at their final resolution. Keep
the historical concept plates under checksum, even though they supply no
runtime pixels. The retired portrait sheet is reproduced for the archive.
"""

from __future__ import annotations

import argparse
import hashlib
import io
from dataclasses import dataclass
from pathlib import Path

from PIL import Image

from import_kilix_land_cast import overlay_party_portraits
from native_roster_styles import (
    PORTRAIT_LABELS,
    PORTRAIT_SOURCE_COLUMNS,
    PORTRAIT_SOURCE_ROWS,
    PORTRAIT_STYLES,
    decorate_portrait,
    decorate_portrait_expression,
    recolor,
)
from native_items import icon
from native_ui_skin import interface_cells


ROOT = Path(__file__).resolve().parents[1]
ALPHA_THRESHOLD = 96


@dataclass(frozen=True)
class AtlasSpec:
    name: str
    source: Path
    source_size: tuple[int, int]
    source_sha256: str
    output: Path
    source_columns: int
    source_rows: int
    columns: int
    rows: int
    cell_width: int
    cell_height: int
    content_bounds: tuple[tuple[int, int], ...]
    palette_colors: tuple[int, ...]
    bottom_margin: int


ATLAS_SPECS = (
    AtlasSpec(
        "interface",
        ROOT / "assets/graphics/source/interface-transparent-source.png",
        (1536, 1024),
        "1b7d0f411cb337a313291be015465a283f34029f167721e3127c2a75a1bc6693",
        ROOT / "assets/graphics/atlases/interface.png",
        8,
        4,
        8,
        4,
        8,
        8,
        ((8, 8),) * 4,
        (7,) * 4,
        0,
    ),
    AtlasSpec(
        "items-effects",
        ROOT / "assets/graphics/source/items-effects-transparent-source.png",
        (1536, 1024),
        "edb247a43d743ab004b70599a602f2bf56b17ef2674343bc173cc3d7a010a672",
        ROOT / "assets/graphics/atlases/items-effects.png",
        8,
        4,
        8,
        4,
        24,
        24,
        ((16, 16), (16, 16), (22, 22), (16, 16)),
        (15, 15, 23, 15),
        1,
    ),
    AtlasSpec(
        "portraits",
        ROOT / "assets/graphics/source/portraits-transparent-source.png",
        (1776, 888),
        "c28ec591d10c5aef333456bd24b32a4c42da5ad41c55b6280b5365b53769ef5b",
        ROOT / "assets/graphics/atlases/portraits.png",
        4,
        2,
        len(PORTRAIT_LABELS),
        4,
        40,
        40,
        ((38, 38),) * 4,
        (31,) * 4,
        1,
    ),
)


def load_source(spec: AtlasSpec) -> Image.Image:
    encoded = spec.source.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != spec.source_sha256:
        raise ValueError(
            f"{spec.source} does not match its approved checksum"
        )
    with Image.open(io.BytesIO(encoded)) as loaded:
        if loaded.size != spec.source_size:
            raise ValueError(
                f"{spec.source} is {loaded.width}x{loaded.height}; "
                f"expected {spec.source_size[0]}x{spec.source_size[1]}"
            )
        return loaded.convert("RGBA")


def source_cell(
    source: Image.Image, spec: AtlasSpec, column: int, row: int
) -> Image.Image:
    cell_width = source.width // spec.source_columns
    cell_height = source.height // spec.source_rows
    cell = source.crop(
        (
            column * cell_width,
            row * cell_height,
            (column + 1) * cell_width,
            (row + 1) * cell_height,
        )
    )
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError(
            f"{spec.name} source cell ({column}, {row}) is empty"
        )
    return cell.crop(bounds)


def native_sprite(
    source: Image.Image, spec: AtlasSpec, row: int
) -> tuple[Image.Image, int]:
    sprite = source.copy()
    sprite.thumbnail(spec.content_bounds[row], Image.Resampling.LANCZOS)
    alpha = sprite.getchannel("A").point(
        lambda value: 255 if value >= ALPHA_THRESHOLD else 0
    )
    rgb = Image.new("RGB", sprite.size, (0, 0, 0))
    rgb.paste(sprite.convert("RGB"), mask=alpha)
    quantized = rgb.quantize(
        colors=spec.palette_colors[row],
        method=Image.Quantize.FASTOCTREE,
        dither=Image.Dither.NONE,
    ).convert("RGBA")
    quantized.putalpha(alpha)
    colors = quantized.getcolors(maxcolors=256)
    if colors is None:
        raise ValueError(
            f"{spec.name} cell row {row} exceeds its palette limit"
        )
    opaque_colors = {
        color[:3] for _count, color in colors if color[3] == 255
    }
    alpha_values = {color[3] for _count, color in colors}
    if (
        not opaque_colors
        or len(opaque_colors) > spec.palette_colors[row]
        or not alpha_values.issubset({0, 255})
    ):
        raise ValueError(
            f"{spec.name} cell row {row} violates its pixel contract"
        )
    return quantized, len(opaque_colors)


def quantize_cell(
    image: Image.Image, palette_colors: int
) -> tuple[Image.Image, int]:
    alpha = image.getchannel("A").point(
        lambda value: 255 if value >= ALPHA_THRESHOLD else 0
    )
    rgb = Image.new("RGB", image.size, (0, 0, 0))
    rgb.paste(image.convert("RGB"), mask=alpha)
    quantized = rgb.quantize(
        colors=palette_colors,
        method=Image.Quantize.FASTOCTREE,
        dither=Image.Dither.NONE,
    ).convert("RGBA")
    quantized.putalpha(alpha)
    colors = quantized.getcolors(maxcolors=256)
    if colors is None:
        raise ValueError("portrait variant exceeds its palette limit")
    opaque = {
        color[:3] for _count, color in colors if color[3] == 255
    }
    return quantized, len(opaque)


def build_skin_atlas(spec: AtlasSpec) -> tuple[Image.Image, list[str]]:
    """Author the interface atlas from the shared skin palette."""
    cells = interface_cells()
    if len(cells) != spec.columns * spec.rows:
        raise ValueError(
            f"{spec.name} skin declares {len(cells)} cells; "
            f"expected {spec.columns * spec.rows}"
        )
    atlas = Image.new(
        "RGBA",
        (spec.cell_width * spec.columns, spec.cell_height * spec.rows),
        (0, 0, 0, 0),
    )
    report: list[str] = []
    for index, (label, cell) in enumerate(cells):
        if cell.size != (spec.cell_width, spec.cell_height):
            raise ValueError(f"{spec.name} cell {label} is not 8x8")
        column = index % spec.columns
        row = index // spec.columns
        colors = set(cell.getdata())
        if len(colors) > spec.palette_colors[row]:
            raise ValueError(
                f"{spec.name} cell {label} uses {len(colors)} colors"
            )
        if not any(color[3] == 255 for color in colors):
            raise ValueError(f"{spec.name} cell {label} is empty")
        if {color[3] for color in colors} - {0, 255}:
            raise ValueError(f"{spec.name} cell {label} has soft alpha")
        atlas.paste(
            cell, (column * spec.cell_width, row * spec.cell_height)
        )
        report.append(
            f"atlas={spec.name} cell={column},{row} role={label} "
            f"content={spec.cell_width}x{spec.cell_height} "
            f"colors={len(colors)}"
        )
    return atlas, report


def build_atlas(spec: AtlasSpec) -> tuple[Image.Image, list[str]]:
    if spec.name == "interface":
        return build_skin_atlas(spec)
    source = load_source(spec)
    atlas = Image.new(
        "RGBA",
        (spec.cell_width * spec.columns, spec.cell_height * spec.rows),
        (0, 0, 0, 0),
    )
    report: list[str] = []
    for row in range(spec.rows):
        for column in range(spec.columns):
            if spec.name == "items-effects":
                label, sprite = icon(column, row)
                colors = sprite.getcolors()
                if not colors or any(c[3] not in (0, 255) for _, c in colors):
                    raise ValueError(f"{label} requires binary alpha")
                color_count = sum(1 for _, color in colors if color[3])
                if not 0 < color_count <= spec.palette_colors[row]:
                    raise ValueError(f"{label} is empty or over palette budget")
            else:
                label = PORTRAIT_LABELS[column]
                sprite, color_count = native_sprite(
                    source_cell(
                        source, spec, PORTRAIT_SOURCE_COLUMNS[column],
                        PORTRAIT_SOURCE_ROWS[row],
                    ),
                    spec,
                    row,
                )
            cell = Image.new(
                "RGBA",
                (spec.cell_width, spec.cell_height),
                (0, 0, 0, 0),
            )
            x = (spec.cell_width - sprite.width) // 2
            y = (
                (spec.cell_height - sprite.height) // 2
                if spec.name == "items-effects"
                else spec.cell_height - spec.bottom_margin - sprite.height
            )
            cell.alpha_composite(sprite, (x, y))
            if spec.name == "portraits" and column >= 4:
                style = PORTRAIT_STYLES[column]
                cell, color_count = quantize_cell(
                    decorate_portrait(recolor(cell, style), style),
                    spec.palette_colors[row],
                )
            if spec.name == "portraits" and row >= 2:
                cell, color_count = quantize_cell(
                    decorate_portrait_expression(
                        cell, PORTRAIT_STYLES[column], row
                    ),
                    spec.palette_colors[row],
                )
            atlas.alpha_composite(
                cell,
                (
                    column * spec.cell_width,
                    row * spec.cell_height,
                ),
            )
            report.append(
                f"atlas={spec.name} cell={column},{row} "
                f"identity={label} content={sprite.width}x{sprite.height} "
                f"colors={color_count}"
            )
    if spec.name == "portraits":
        # The four party identities are replaced with a section 7.3 reduction
        # of the owner's authored Kilix Land portrait sheet; the other 23
        # columns keep the recolour-and-decorate scaffold above.
        report.extend(overlay_party_portraits(atlas))
    return atlas, report


def png_bytes(image: Image.Image) -> bytes:
    output = io.BytesIO()
    image.save(output, format="PNG", compress_level=9, optimize=False)
    return output.getvalue()


def build_outputs() -> list[tuple[AtlasSpec, Image.Image, bytes, list[str]]]:
    outputs = []
    for spec in ATLAS_SPECS:
        atlas, report = build_atlas(spec)
        outputs.append((spec, atlas, png_bytes(atlas), report))
    return outputs


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace all three runtime atlases; otherwise verify them",
    )
    arguments = parser.parse_args()
    outputs = build_outputs()
    if arguments.write:
        for spec, atlas, encoded, report in outputs:
            spec.output.write_bytes(encoded)
            for line in report:
                print(line)
            print(
                f"WROTE {spec.output.relative_to(ROOT)} "
                f"{atlas.width}x{atlas.height}"
            )
        return 0
    stale = [
        spec.output.relative_to(ROOT)
        for spec, _atlas, encoded, _report in outputs
        if not spec.output.is_file() or spec.output.read_bytes() != encoded
    ]
    if stale:
        print(
            "UI atlases are stale; run "
            "python3 tools/repack_ui_atlases.py --write"
        )
        for path in stale:
            print(f"STALE {path}")
        return 1
    print(
        "PASS ui-atlases "
        + " ".join(
            f"{spec.name}={atlas.width}x{atlas.height}"
            for spec, atlas, _encoded, _report in outputs
        )
        + " binary-alpha=yes"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
