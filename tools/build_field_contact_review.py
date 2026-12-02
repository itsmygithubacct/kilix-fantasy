#!/usr/bin/env python3
"""Annotate a field painting with collision cells and runtime foot contacts.

This is a visual review aid, not a pixel classifier or an approval check.
The source painting and campaign data are read only.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re

from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parents[1]
FIELD_ID = re.compile(r"painted\.field\.z([0-9]+)\.w([0-9]+)\Z")


def field_rows(root: Path, identifier: str) -> tuple[str, str, list[str]]:
    match = FIELD_ID.fullmatch(identifier)
    if match is None:
        raise ValueError("asset must be a painted.field.zNN.wN identifier")
    zone_index, world_index = map(int, match.groups())
    campaign = json.loads((root / "content/campaign.json").read_text())
    try:
        zone = campaign["zones"][zone_index]
        world = campaign["world_states"][world_index]["id"]
    except IndexError as error:
        raise ValueError("asset selects an unknown zone or world") from error
    variant = next((item for item in zone["variants"]
                    if item["world"] == world), None)
    if variant is None:
        raise ValueError("zone has no map for the selected world")
    rows = variant["rows"]
    if len(rows) != 12 or any(len(row) != 20 for row in rows):
        raise ValueError("field topology differs from the runtime 20 by 12 board")
    return variant["name"], world, rows


def build_review(root: Path, identifier: str, output: Path,
                 preview: Path | None = None) -> dict:
    if output.suffix.lower() != ".png":
        raise ValueError("review output must have a .png extension")
    name, world, rows = field_rows(root, identifier)
    manifest = json.loads((root / "assets/graphics/manifest.json").read_text())
    record = next((item for item in manifest["bitmaps"]
                   if item["id"] == identifier), None)
    if record is None:
        raise ValueError("asset has no registered field painting")
    source = preview if preview is not None else root / record["png"]
    if (output.resolve() == source.resolve() or
            (root / "assets/graphics").resolve() in output.resolve().parents):
        raise ValueError("review output must not overwrite the source painting")
    with Image.open(source) as loaded:
        painting = loaded.convert("RGBA")
    width, height = painting.size
    overlay = Image.new("RGBA", painting.size)
    draw = ImageDraw.Draw(overlay)
    contacts = []
    blocked = []
    radius = max(2, round(width / 400))
    for row_index, row in enumerate(rows):
        for column, tile in enumerate(row):
            left, right = column * width / 20, (column + 1) * width / 20
            top, bottom = row_index * height / 12, (row_index + 1) * height / 12
            if tile == "#":
                draw.rectangle((left, top, right - 1, bottom - 1),
                               fill=(240, 40, 40, 45), outline=(255, 90, 90, 190))
                blocked.append([column, row_index])
                continue
            # render.c anchors field actors at the cell's horizontal center
            # and bottom edge. Tile-center dots would hide the very overlap
            # this review is intended to reveal.
            x, y = (column + 0.5) * width / 20, bottom
            # Keep the same shallow/deep/mountain distinction as
            # game.c:tile_terrain; only ordinary land is walkable on foot.
            terrain = {"~": "shallow-water", "=": "deep-water",
                       "^": "mountain"}.get(tile, "land")
            color = ((35, 225, 255, 255) if tile in "~=" else
                     (255, 185, 30, 255) if tile == "^" else (80, 255, 45, 255))
            draw.ellipse((x - radius, y - radius, x + radius, y + radius),
                         fill=color, outline=(0, 0, 0, 255), width=1)
            contacts.append({"column": column, "row": row_index, "tile": tile,
                             "terrain": terrain,
                             "x": x, "y": y})
    annotated = Image.alpha_composite(painting, overlay).convert("RGB")
    sheet = Image.new("RGB", (width, height + 46), "#161b28")
    sheet.paste(annotated, (0, 0))
    caption = ImageDraw.Draw(sheet)
    caption.text((8, height + 6), f"{identifier}: {name} ({world})", fill="white")
    caption.text((8, height + 24),
                 "Green: land. Cyan: shallow/deep water. Amber: mountain. Red cells: blocked. Review only.",
                 fill="white")
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output, format="PNG")
    report = {
        "kind": "field-contact-review", "asset": identifier,
        "world": world, "image": source.name,
        "image_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
        "image_size": [width, height], "board_size": [20, 12],
        "contact_rule": "x=(column+0.5)*width/20; y=(row+1)*height/12",
        "blocked_cells": blocked, "contacts": contacts,
        "visual_approval": False,
    }
    output.with_suffix(".json").write_text(json.dumps(report, indent=2) + "\n")
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--asset", required=True, help="painted.field.zNN.wN ID")
    parser.add_argument("--output", required=True, type=Path, help="review PNG path")
    parser.add_argument("--preview", type=Path, help="uninstalled painting to inspect")
    parser.add_argument("--root", type=Path, default=ROOT, help="game source root")
    args = parser.parse_args()
    try:
        report = build_review(args.root, args.asset, args.output, args.preview)
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
    print(f"Wrote {args.output} and {args.output.with_suffix('.json')}: "
          f"{len(report['contacts'])} contacts, "
          f"{len(report['blocked_cells'])} blocked cells; visual review required")


if __name__ == "__main__":
    main()
