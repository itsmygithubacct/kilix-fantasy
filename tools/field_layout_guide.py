#!/usr/bin/env python3
"""Render a zone variant's authored blockout as a color-coded layout guide.

FF_AUTHENTIC_PRESENTATION.md: painted field plates are generated FROM the
authored 20x12 blockout so art and collision always correspond. The guide
is the generation input; the campaign data never changes.
"""

import argparse
import json
import pathlib

from PIL import Image, ImageDraw

CELL = 64  # 4x the 16px logical tile
COLORS = {
    "#": (58, 62, 70),      # blocked: walls, boulders, treelines
    ".": (96, 148, 72),     # walkable ground
    "~": (64, 118, 168),    # water
    ">": (208, 176, 96),    # exit / doorway opening
    "N": (200, 120, 160),   # NPC stand spot (walkable, keep clear)
    "V": (120, 96, 160),    # vehicle mooring (water edge dock)
    "!": (96, 148, 72),     # interaction: engine draws the object; keep clear ground
    "B": (232, 140, 88),    # board/sign
    "C": (150, 108, 70),    # checkpoint/waystone
    "S": (170, 170, 178),   # sign/stone marker
    "A": (140, 190, 190),   # animated feature
    "P": (150, 190, 120),   # prop
    "+": (216, 216, 120),   # door
}
FALLBACK = (96, 148, 72)


def zone_variant_rows(campaign: dict, zone_index: int, world_index: int):
    zone = campaign["zones"][zone_index]
    variant = zone["variants"][world_index]
    return zone, variant, variant["rows"]


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("zone", type=int)
    ap.add_argument("world", type=int)
    ap.add_argument("--campaign", type=pathlib.Path,
                    default=pathlib.Path("content/campaign.json"))
    ap.add_argument("--out", type=pathlib.Path, required=True)
    args = ap.parse_args()
    campaign = json.loads(args.campaign.read_text())
    zone, variant, rows = zone_variant_rows(campaign, args.zone, args.world)
    height = len(rows)
    width = len(rows[0])
    image = Image.new("RGB", (width * CELL, height * CELL))
    draw = ImageDraw.Draw(image)
    for y, row in enumerate(rows):
        for x, tile in enumerate(row):
            color = COLORS.get(tile, FALLBACK)
            draw.rectangle(
                (x * CELL, y * CELL, (x + 1) * CELL - 1, (y + 1) * CELL - 1),
                fill=color)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    image.save(args.out)
    print(f"guide {zone['id']} world={args.world} {width}x{height} "
          f"-> {args.out}")


if __name__ == "__main__":
    main()
