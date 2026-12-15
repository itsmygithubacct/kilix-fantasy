#!/usr/bin/env python3
"""Pack authored enemy drawings without generating or repainting creatures.

A source master contains two identities, each with idle, attack and defeated
drawings in a three-column row. Empty gutters separate complete drawings.
The selected identity retains one body scale and the source's painted alpha.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import tempfile

import numpy as np
from PIL import Image

from painted_cast_pipeline import (
    alpha_stats,
    bbox_of,
    foot_center,
    premultiplied_resize,
    remove_chroma,
)


CELL_WIDTH = 204
CELL_HEIGHT = 112
POSES = ("idle", "attack", "defeated")
ORDINARY_BOX = (136, 68)
SETPIECE_BOX = (204, 102)
MIN_COVERAGE = 0.95


def empty_gutters(ink: np.ndarray, dimension: int, count: int) -> list[int]:
    """Find separators near nominal cells, rejecting paint across a gutter."""
    occupied = ink.any(axis=1 - dimension)
    size = len(occupied)
    step = size / count
    bounds = [0]
    for index in range(1, count):
        center, radius = round(step * index), int(step / 5)
        empty = [pixel for pixel in range(center - radius, center + radius + 1)
                 if not occupied[pixel]]
        if not empty:
            raise ValueError("creature poses overlap without an empty gutter")
        bounds.append(min(empty, key=lambda pixel: abs(pixel - center)))
    bounds.append(size)
    if min(right - left for left, right in zip(bounds, bounds[1:])) < 222:
        raise ValueError("source gutters leave less than 222 pixels per pose")
    return bounds


def pack_identity(sheet: Image.Image, source_row: int, *,
                  setpiece: bool = False) -> tuple[Image.Image, dict]:
    if source_row not in (0, 1):
        raise ValueError("source row must select one of the two identities")
    if sheet.size != (1536, 1024):
        raise ValueError("enemy master must be a 1536x1024 three-by-two sheet")
    sheet = sheet.convert("RGBA")
    ink = np.asarray(sheet.getchannel("A")) > 8
    ys = empty_gutters(ink, 0, 2)
    xs = empty_gutters(ink, 1, 3)
    # Each row is a different creature, sometimes with a different palette.
    # Validate the actual identity selected for installation; an unused row
    # is never evidence for this identity's alpha quality.
    coverage, solid = alpha_stats(sheet.crop(
        (0, ys[source_row], sheet.width, ys[source_row + 1])))
    if coverage < MIN_COVERAGE:
        raise ValueError(f"selected identity alpha {coverage:.4f} below .95")
    cells = [sheet.crop((xs[column], ys[source_row],
                         xs[column + 1], ys[source_row + 1]))
             for column in range(len(POSES))]
    boxes = [bbox_of(cell) for cell in cells]
    if any(box is None for box in boxes):
        raise ValueError("selected identity has an empty creature pose")
    feet = [foot_center(cell, box) for cell, box in zip(cells, boxes)]
    rest = boxes[0]
    display_box = SETPIECE_BOX if setpiece else ORDINARY_BOX
    scale = min(display_box[0] / (rest[2] - rest[0]),
                display_box[1] / (rest[3] - rest[1]))
    # One scale includes the full attack drawing, so a raised limb or spell
    # stays intact and a defeated creature keeps its naturally lower height.
    scale = min(scale, SETPIECE_BOX[1] / max(b[3] - b[1] for b in boxes),
                101 / max(f - b[0] for f, b in zip(feet, boxes)),
                100 / max(b[2] - f for f, b in zip(feet, boxes)))
    strip = Image.new("RGBA", (CELL_WIDTH * len(POSES), CELL_HEIGHT))
    packed_cells = []
    for column, (cell, box, foot) in enumerate(zip(cells, boxes, feet)):
        width = max(1, round((box[2] - box[0]) * scale))
        height = max(1, round((box[3] - box[1]) * scale))
        x = CELL_WIDTH // 2 - round((foot - box[0]) * scale)
        y = CELL_HEIGHT - height
        if x < 0 or x + width > CELL_WIDTH or y < 0:
            raise ValueError("scaled creature exceeds its storage cell")
        image = premultiplied_resize(cell.crop(box), (width, height))
        strip.paste(image, (column * CELL_WIDTH + x, y))
        packed_cells.append({"pose": POSES[column], "source_box": list(box),
                             "source_foot_x": foot,
                             "destination": [x, y, width, height]})
    if len({strip.crop((column * CELL_WIDTH, 0,
                       (column + 1) * CELL_WIDTH, CELL_HEIGHT)).tobytes()
            for column in range(len(POSES))}) != len(POSES):
        raise ValueError("creature needs three distinct authored poses")
    return strip, {
        "source_grid_cuts": {"x": xs, "y": ys},
        "source_row": source_row,
        "shared_scale": scale,
        "display_box": list(display_box),
        "alpha_soundness": coverage,
        "solid_source_pixels": solid,
        "stored_facing": "left",
        "cells": packed_cells,
    }


def pack_battle_actor(sheet: Image.Image, actor_row: int, *,
                      setpiece: bool = False) -> tuple[Image.Image, dict]:
    """Keep a recurring character's authored battle identity as an opponent."""
    if sheet.width != 12 * 92 or sheet.height % 92 or not (
            0 <= actor_row < sheet.height // 92):
        raise ValueError("actor row must select a complete painted battle identity")
    columns = (0, 3, 9)  # idle, attack-contact, KO from the twelve-pose cast
    cells = [sheet.convert("RGBA").crop((column * 92, actor_row * 92,
                                           (column + 1) * 92, (actor_row + 1) * 92))
             for column in columns]
    boxes = [bbox_of(cell) for cell in cells]
    if any(box is None for box in boxes):
        raise ValueError("battle actor has an empty selected pose")
    display_box = SETPIECE_BOX if setpiece else ORDINARY_BOX
    rest = boxes[0]
    scale = min(1.0, display_box[0] / (rest[2] - rest[0]),
                display_box[1] / (rest[3] - rest[1]))
    strip = Image.new("RGBA", (CELL_WIDTH * len(POSES), CELL_HEIGHT))
    for pose, (cell, box) in enumerate(zip(cells, boxes)):
        width = max(1, round((box[2] - box[0]) * scale))
        height = max(1, round((box[3] - box[1]) * scale))
        image = premultiplied_resize(cell.crop(box), (width, height))
        # The cast importer already measured the body/KO anchor at x=46.
        x = CELL_WIDTH // 2 - round((46 - box[0]) * scale)
        strip.paste(image, (pose * CELL_WIDTH + x, CELL_HEIGHT - height))
    return strip, {"kind": "painted-battle-actor", "actor_row": actor_row,
                   "source_pose_columns": list(columns), "shared_scale": scale,
                   "display_box": list(display_box), "stored_facing": "left"}


def process(source: Path, source_row: int | None, output: Path, *,
            setpiece: bool = False, actor_row: int | None = None) -> dict:
    output.mkdir(parents=True, exist_ok=True)
    if actor_row is not None:
        with Image.open(source) as sheet:
            strip, report = pack_battle_actor(sheet, actor_row, setpiece=setpiece)
        selected = f"actor-{actor_row}"
    else:
        keyed = output / (source.stem + "-keyed.png")
        remove_chroma(source, keyed)
        with Image.open(keyed) as sheet:
            strip, report = pack_identity(sheet, source_row, setpiece=setpiece)
        selected = f"row-{source_row}"
    target = output / f"{source.stem}-{selected}-strip.png"
    strip.save(target)
    report.update({
        "source": str(source),
        "source_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
        "strip": str(target),
        "strip_sha256": hashlib.sha256(target.read_bytes()).hexdigest(),
    })
    target.with_suffix(".json").write_text(json.dumps(report, indent=2) + "\n")
    return report


def recorded_cast(root: Path, current: dict, report: dict) -> Path:
    """Verify the installed cast and locate the exact drawing used at import."""
    if report["via_atlas"] != current["path"]:
        raise ValueError("recurring character must come from the battle cast")
    atlas = root / current["path"]
    if hashlib.sha256(atlas.read_bytes()).hexdigest() != current["sha256"]:
        raise ValueError("installed battle cast checksum changed")
    digest = report["via_atlas_sha256"]
    if digest == current["sha256"]:
        return atlas
    # A later repaint can change a cast row after the enemy was imported.
    # Keep that intermediate available even in source archives without Git.
    if not re.fullmatch(r"[0-9a-f]{64}", digest):
        raise ValueError("invalid recurring cast checksum")
    original = root / "tools" / "derivations" / (digest + ".png")
    if not original.is_file() or hashlib.sha256(original.read_bytes()).hexdigest() != digest:
        raise ValueError("recorded battle cast missing or changed")
    return original


def check_atlas(root: Path) -> None:
    """Rederive every shipped creature from its pinned authored source."""
    from native_enemy_catalog import VISUAL_IDENTITY_COUNT, load_documents, visual_labels

    manifest = json.loads((root / "assets/graphics/manifest.json").read_text())
    record = next(item for item in manifest["atlases"] if item["id"] == "enemies-painted")
    reports = record["derivation"]["authored_identities"]
    labels = visual_labels(*load_documents())
    if (len(reports) != VISUAL_IDENTITY_COUNT or
            [item["identity"] for item in reports] != list(range(VISUAL_IDENTITY_COUNT)) or
            [item["label"] for item in reports] != list(labels)):
        raise ValueError("painted enemy derivations do not cover the complete catalog")
    with Image.open(root / record["path"]) as opened:
        atlas = opened.convert("RGBA")
    if atlas.size != (15 * CELL_WIDTH, 25 * CELL_HEIGHT):
        raise ValueError("painted enemy atlas has an incomplete grid")
    with tempfile.TemporaryDirectory(prefix="kilix-enemy-check-") as directory:
        keyed_sources = {}
        for report in reports:
            identity = report["identity"]
            source = root / report["source"]
            if hashlib.sha256(source.read_bytes()).hexdigest() != report["source_sha256"]:
                raise ValueError(f"enemy {identity} source checksum changed")
            if report.get("method") == "retained-authored-wyrm":
                from import_kilix_land_cast import ENEMIES, ENEMY_IMPORTS, painted_enemy_cells
                if identity not in (6, 7, 8, 101) or source.resolve() != ENEMIES.vendored.resolve():
                    raise ValueError("retained Wyrm source is not the original cast master")
                spec = next(item for item in ENEMY_IMPORTS if item.identity == identity)
                with ENEMIES.open() as sheet:
                    cells = painted_enemy_cells(sheet, spec)
                strip = Image.new("RGBA", (CELL_WIDTH * 3, CELL_HEIGHT))
                for pose, cell in enumerate(cells):
                    strip.paste(cell, (pose * CELL_WIDTH, 0))
            elif report.get("method") == "painted-cast-triplet":
                current = next(item for item in manifest["atlases"]
                               if item["id"] == "painted-battle")
                cast = recorded_cast(root, current, report)
                with Image.open(cast) as sheet:
                    strip, _ = pack_battle_actor(sheet, report["actor_row"],
                                                 setpiece=100 <= identity < 124)
            else:
                if source not in keyed_sources:
                    keyed = Path(directory) / f"source-{len(keyed_sources):03d}.png"
                    remove_chroma(source, keyed)
                    keyed_sources[source] = keyed
                with Image.open(keyed_sources[source]) as sheet:
                    strip, derived = pack_identity(sheet, report["source_row"],
                                                    setpiece=100 <= identity < 124)
                for key in ("source_grid_cuts", "shared_scale", "cells"):
                    if derived[key] != report[key]:
                        raise ValueError(f"enemy {identity} {key} derivation changed")
            x, y = identity % 5 * CELL_WIDTH * 3, identity // 5 * CELL_HEIGHT
            installed = atlas.crop((x, y, x + CELL_WIDTH * 3, y + CELL_HEIGHT))
            if installed.tobytes() != strip.tobytes():
                raise ValueError(f"enemy {identity} differs from its authored source")
    print("PASS painted-enemies identities=125 poses=375 sources=pinned "
          "derivation=byte-identical alpha=preserved")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, nargs="?")
    parser.add_argument("--check-atlas", action="store_true",
                        help="rederive and compare every installed painted enemy")
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--source-row", type=int, choices=(0, 1))
    selection.add_argument("--actor-row", type=int,
                           help="source is an existing complete painted battle atlas")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--setpiece", action="store_true")
    args = parser.parse_args()
    if args.check_atlas:
        if args.source or args.source_row is not None or args.actor_row is not None or args.out or args.setpiece:
            parser.error("--check-atlas takes no source or packing options")
        check_atlas(Path(__file__).resolve().parents[1])
        return
    if args.source is None or args.out is None or (args.source_row is None and args.actor_row is None):
        parser.error("packing requires a source, --out and either --source-row or --actor-row")
    report = process(args.source, args.source_row, args.out,
                     setpiece=args.setpiece, actor_row=args.actor_row)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
