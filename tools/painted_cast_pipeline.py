#!/usr/bin/env python3
"""Process codex-generated painted cast sheets into 92x92 runtime cells.

Authoring-side tool for the painted presentation: takes a chroma-keyed
pose sheet master, removes the key, splits the declared grid, applies one
shared scale per identity, bottom-center anchors every pose at the PAINTED
contract foot anchor, and emits a per-identity strip plus a review contact
sheet. No palette quantization, no outlines, no binary-alpha crush.
"""

import argparse
from collections import Counter
import hashlib
import json
import pathlib
import shutil
import subprocess
import sys

from PIL import Image

CHROMA_TOOL = pathlib.Path.home() / ".codex/skills/.system/imagegen/scripts/remove_chroma_key.py"

CELL = 92
FOOT_X, FOOT_Y = 46, 91  # PAINTED contract anchor inside a 92x92 cell
BODY_MAX_H = 88  # tallest pose height after the shared scale
MOVEMENT_COLUMNS = [
    "idle-down", "idle-left", "idle-right", "idle-up",
    "walk-down-a", "walk-down-b", "walk-down-c",
    "walk-left-a", "walk-left-b", "walk-left-c",
    "walk-right-a", "walk-right-b", "walk-right-c",
    "walk-up-a", "walk-up-b", "walk-up-c",
]
EXTRA_COLUMNS = [
    "turn-attention", "talk-gesture", "surprise", "kneel-hurt",
    "celebrate", "signature-work", "sit-rest", "carry-haul",
]
ATLAS_COLUMNS = MOVEMENT_COLUMNS + EXTRA_COLUMNS

# sheet layout -> atlas column, per generated sheet kind
MOVEMENT_GRID = {  # 4x4: rows by facing, columns idle/A/B/C
    (0, 0): "idle-down", (0, 1): "walk-down-a", (0, 2): "walk-down-b", (0, 3): "walk-down-c",
    (1, 0): "idle-left", (1, 1): "walk-left-a", (1, 2): "walk-left-b", (1, 3): "walk-left-c",
    (2, 0): "idle-right", (2, 1): "walk-right-a", (2, 2): "walk-right-b", (2, 3): "walk-right-c",
    (3, 0): "idle-up", (3, 1): "walk-up-a", (3, 2): "walk-up-b", (3, 3): "walk-up-c",
}
BATTLE_COLUMNS = [
    "idle-a", "idle-b-ready", "step-lunge", "attack-contact",
    "cast-anticipation", "cast-release", "hit-recoil", "critical-low-hp",
    "defend-brace", "ko", "victory", "signature-command",
]
BATTLE_GRID = {  # 4x3: reading order matches BATTLE_COLUMNS
    (0, 0): "idle-a", (0, 1): "idle-b-ready", (0, 2): "step-lunge",
    (0, 3): "attack-contact",
    (1, 0): "cast-anticipation", (1, 1): "cast-release",
    (1, 2): "hit-recoil", (1, 3): "critical-low-hp",
    (2, 0): "defend-brace", (2, 1): "ko", (2, 2): "victory",
    (2, 3): "signature-command",
}

EXTRA_GRID = {  # 4x2 in manifest order
    (0, 0): "turn-attention", (0, 1): "talk-gesture", (0, 2): "surprise", (0, 3): "kneel-hurt",
    (1, 0): "celebrate", (1, 1): "signature-work", (1, 2): "sit-rest", (1, 3): "carry-haul",
}
COMPLETE_FIELD_GRID = dict(MOVEMENT_GRID)
COMPLETE_FIELD_GRID.update({(row + 4, column): name
                           for (row, column), name in EXTRA_GRID.items()})


def remove_chroma(src: pathlib.Path, dst: pathlib.Path) -> None:
    with Image.open(src) as loaded:
        if loaded.mode == "RGBA" and loaded.getchannel("A").getextrema()[0] == 0:
            shutil.copyfile(src, dst)
            return
        # An opaque checkerboard is a failed transparent export, not a key.
        # Refuse it before the keyer can erase grey costume details.
        rgb = loaded.convert("RGB")
        border = (list(rgb.crop((0, 0, rgb.width, 1)).getdata()) +
                  list(rgb.crop((0, rgb.height - 1, rgb.width, rgb.height)).getdata()) +
                  list(rgb.crop((0, 0, 1, rgb.height)).getdata()) +
                  list(rgb.crop((rgb.width - 1, 0, rgb.width, rgb.height)).getdata()))
        bucket = Counter(tuple(channel // 16 for channel in pixel)
                         for pixel in border).most_common(1)[0][0]
        key = tuple(channel * 16 + 8 for channel in bucket)
        uniform = sum(max(abs(a - b) for a, b in zip(pixel, key)) <= 48
                      for pixel in border) / len(border)
        if max(key) - min(key) < 80 or max(key) < 128 or uniform < 0.8:
            raise ValueError(f"{src}: expected real alpha or a uniform saturated chroma key")
    cmd = [sys.executable, str(CHROMA_TOOL), "--input", str(src), "--out", str(dst),
           "--auto-key", "border", "--soft-matte", "--transparent-threshold", "18",
           "--opaque-threshold", "210", "--despill", "--edge-contract", "1", "--force"]
    subprocess.run(cmd, check=True, capture_output=True, text=True)


def remove_flat_key(src: pathlib.Path, dst: pathlib.Path) -> None:
    """Unmix a uniform key around the silhouette while keeping costume paint opaque."""
    import numpy as np
    from scipy import ndimage
    with Image.open(src) as source:
        rgb = np.asarray(source.convert("RGB"), dtype=np.float32)
    key = np.median(np.concatenate((rgb[0], rgb[-1], rgb[:, 0], rgb[:, -1])), axis=0)
    if np.ptp(key) < 128:
        raise ValueError(f"{src}: expected a saturated flat key")
    distance = np.max(np.abs(rgb - key), axis=2)
    # Only pixels next to the actual backdrop need edge decontamination.
    background = distance <= 46
    edge = ndimage.binary_dilation(background, iterations=2)
    alpha = np.where(edge, np.clip((distance - 46) / 105, 0, 1), 1)
    alpha = alpha[..., None]
    color = np.clip((rgb - key * (1 - alpha)) / np.maximum(alpha, 1/255), 0, 255)
    rgba = np.concatenate((color, 255 * alpha), axis=2).round().astype(np.uint8)
    Image.fromarray(rgba).save(dst)


def alpha_stats(im: Image.Image):
    """Interior-partial fraction: partial-alpha pixels more than 3px from any
    near-opaque pixel are key damage inside the body (wrong key color for
    the palette). Alpha >= 250 is solid for this measurement; generated
    transparent masters commonly use 253 throughout an opaque-looking body.
    Alpha <= 8 is transport noise. This only measures; it never crushes or
    rewrites the painted alpha channel."""
    import numpy as np
    from scipy import ndimage as ndi
    a = np.asarray(im.convert("RGBA"))
    alpha = a[..., 3]
    partial = (alpha > 8) & (alpha < 250)
    opaque = int((alpha >= 250).sum())
    if not opaque:
        return 0.0, 0
    edge_band = ndi.binary_dilation(alpha >= 250, iterations=3)
    interior = int((partial & ~edge_band).sum())
    return 1.0 - interior / opaque, opaque


def bbox_of(im: Image.Image):
    return im.getchannel("A").point(lambda a: 255 if a > 8 else 0).getbbox()


def load_cells(sheet: Image.Image, grid: dict, rows: int, cols: int):
    cw, ch = sheet.width // cols, sheet.height // rows
    cells = {}
    for (r, c), name in grid.items():
        cells[name] = sheet.crop((c * cw, r * ch, (c + 1) * cw, (r + 1) * ch))
    return cells


def load_gutter_cells(sheet: Image.Image, grid: dict, rows: int, cols: int,
                      *, minimum_cell_size: int = 1,
                      columns_per_row: bool = False):
    """Separate poses at empty gutters, preserving paint across nominal cuts.

    Battle weapon spans can require different column cuts in each row.
    Complete field sheets retain their shared column boundaries.
    """
    import numpy as np
    ink = np.asarray(sheet.getchannel("A")) > 8

    def boundaries(occupied, count, label):
        size = len(occupied)
        step = size / count
        bounds = [0]
        for index in range(1, count):
            center, radius = round(step * index), int(step / 4)
            empty = [pixel for pixel in range(center - radius, center + radius + 1)
                     if not occupied[pixel]]
            if not empty:
                raise ValueError(f"{label} {index}: poses overlap without an empty separating gutter")
            bounds.append(min(empty, key=lambda pixel: abs(pixel - center)))
        bounds.append(size)
        if min(right - left for left, right in zip(bounds, bounds[1:])) < minimum_cell_size:
            raise ValueError(f"pose gutters leave less than {minimum_cell_size} pixels per pose")
        return bounds

    vertical = boundaries(ink.any(axis=1), rows, "row boundary")
    if columns_per_row:
        horizontal = [boundaries(ink[vertical[row]:vertical[row + 1]].any(axis=0),
                                 cols, f"column boundary in row {row + 1}")
                      for row in range(rows)]
        cuts = {"x_by_row": horizontal, "y": vertical}
    else:
        shared = boundaries(ink.any(axis=0), cols, "column boundary")
        horizontal = [shared] * rows
        cuts = {"x": shared, "y": vertical}
    cells = {name: sheet.crop((horizontal[row][column], vertical[row],
                              horizontal[row][column + 1], vertical[row + 1]))
             for (row, column), name in grid.items()}
    return cells, cuts


def load_complete_field_cells(sheet: Image.Image):
    return load_gutter_cells(sheet, COMPLETE_FIELD_GRID, 6, 4,
                             minimum_cell_size=222)


def premultiplied_resize(im: Image.Image, size) -> Image.Image:
    # Pillow premultiplies RGBA internally. Premultiplying again darkens
    # the painted contour and the deliberately translucent spell edges.
    return im.convert("RGBA").resize(size, Image.Resampling.LANCZOS)


def foot_center(im: Image.Image, box: tuple) -> float:
    """Anchor on the sole band, so an extended weapon cannot shift a body."""
    band = max(2, min(80, (box[3] - box[1]) // 4))
    soles = im.getchannel("A").crop((0, box[3] - band, im.width, box[3]))
    bounds = soles.point(lambda a: 255 if a > 192 else 0).getbbox()
    return (bounds[0] + bounds[2]) / 2 if bounds else (box[0] + box[2]) / 2


def emit_strip(identity: str, strip: Image.Image, report: dict,
               outdir: pathlib.Path) -> dict:
    strip_path = outdir / f"{identity}-painted-strip.png"
    strip.save(strip_path)
    contact = Image.new("RGBA", (strip.width * 3, CELL * 3), (44, 46, 60, 255))
    for y in range(0, contact.height, 12):
        for x in range(0, contact.width, 12):
            if (x // 12 + y // 12) % 2:
                contact.paste((52, 54, 70, 255),
                              (x, y, min(x + 12, contact.width), min(y + 12, contact.height)))
    contact.alpha_composite(strip.resize(contact.size, Image.Resampling.NEAREST))
    contact_path = outdir / f"{identity}-contact.png"
    contact.save(contact_path)
    report["strip"] = str(strip_path)
    report["contact"] = str(contact_path)
    (outdir / f"{identity}-report.json").write_text(json.dumps(report, indent=1))
    return report


def process_field_extras(identity: str, extra: pathlib.Path,
                         outdir: pathlib.Path, min_coverage: float,
                         *, root: pathlib.Path | None = None) -> dict:
    """Replace idle copies with eight gestures, preserving all movement pixels.

    A new sheet can have a different source resolution. Calibrate one uniform
    scale for its eight drawings against the installed movement row's height;
    never resize a kneeling or sitting body separately to fill its cell.
    """
    root = root or pathlib.Path(__file__).resolve().parents[1]
    manifest = json.loads((root / "assets/graphics/manifest.json").read_text())
    record = next(r for r in manifest["atlases"] if r["id"] == "painted-characters")
    row = record["row_labels"].index(identity)
    with Image.open(root / record["path"]) as loaded:
        strip = loaded.convert("RGBA").crop((0, row * CELL, CELL * 24, (row + 1) * CELL))
    movement = strip.crop((0, 0, CELL * 16, CELL))
    reference_hash = hashlib.sha256(movement.tobytes()).hexdigest()
    prior = record.get("row_derivations", {}).get(identity, {})
    if prior.get("kind") == "field-extra" and prior.get("preserved_movement_sha256") != reference_hash:
        raise ValueError(f"{identity}: movement reference pixels changed")
    movement_boxes = [bbox_of(movement.crop((column * CELL, 0, (column + 1) * CELL, CELL)))
                      for column in range(16)]
    if any(box is None for box in movement_boxes):
        raise ValueError(f"{identity}: cannot calibrate gestures against an empty movement pose")
    target_height = min(BODY_MAX_H, max(box[3] - box[1] for box in movement_boxes))
    outdir.mkdir(parents=True, exist_ok=True)
    work = outdir / "work"
    work.mkdir(exist_ok=True)
    keyed = work / f"{identity}-extra-alpha.png"
    remove_chroma(extra, keyed)
    with Image.open(keyed) as loaded:
        sheet = loaded.convert("RGBA")
    soundness, _ = alpha_stats(sheet)
    if soundness < min_coverage:
        raise ValueError(f"{identity}/extra: alpha soundness {soundness:.3f} < {min_coverage}")
    cells = load_cells(sheet, EXTRA_GRID, 2, 4)
    boxes = {name: bbox_of(cell) for name, cell in cells.items()}
    if any(box is None for box in boxes.values()):
        raise ValueError(f"{identity}: empty field gesture")
    feet = {name: foot_center(cell, boxes[name]) for name, cell in cells.items()}
    standing = [name for name in cells if name not in ("kneel-hurt", "sit-rest")]
    maximum_height = max(boxes[name][3] - boxes[name][1] for name in standing)
    left = max(feet[name] - boxes[name][0] for name in cells)
    right = max(boxes[name][2] - feet[name] for name in cells)
    scale = min(target_height / maximum_height, (FOOT_X - 1) / max(1, left),
                (CELL - FOOT_X - 1) / max(1, right))
    strip.paste((0, 0, 0, 0), (CELL * 16, 0, strip.width, CELL))
    report = {"identity": identity, "kind": "field-extra", "scale": round(scale, 4),
              "preserved_movement_sha256": reference_hash, "cells": {}}
    for name, cell in cells.items():
        box = boxes[name]
        width = max(1, round((box[2] - box[0]) * scale))
        height = max(1, round((box[3] - box[1]) * scale))
        column = len(MOVEMENT_COLUMNS) + EXTRA_COLUMNS.index(name)
        x = column * CELL + FOOT_X - round((feet[name] - box[0]) * scale)
        y = FOOT_Y - height + 1
        if x < column * CELL or x + width > (column + 1) * CELL or y < 0:
            raise ValueError(f"{identity}/{name}: gesture does not fit at the shared scale")
        strip.paste(premultiplied_resize(cell.crop(box), (width, height)), (x, y))
        report["cells"][name] = {"w": width, "h": height, "foot_x": feet[name]}
    return emit_strip(identity, strip, report, outdir)


def process(identity: str, movement: pathlib.Path, extra: pathlib.Path | None,
            outdir: pathlib.Path, min_coverage: float, *,
            field_complete: bool = False, battle: bool = False,
            body_max_h: int = BODY_MAX_H, flat_key: bool = False) -> dict:
    if battle and (field_complete or extra is not None):
        raise ValueError("a battle sheet cannot include field poses")
    if field_complete and extra is not None:
        raise ValueError("a complete field sheet already contains its gestures")
    outdir.mkdir(parents=True, exist_ok=True)
    work = outdir / "work"
    work.mkdir(exist_ok=True)

    cells = {}
    source_grid_cuts = None
    alpha_sources = {}
    movement_rows = 6 if field_complete else (3 if battle else 4)
    movement_grid = (COMPLETE_FIELD_GRID if field_complete else
                     BATTLE_GRID if battle else MOVEMENT_GRID)
    columns = BATTLE_COLUMNS if battle else ATLAS_COLUMNS
    for kind, path, grid, rows, cols in (
        ("movement", movement, movement_grid, movement_rows, 4),
        ("extra", extra, EXTRA_GRID, 2, 4),
    ):
        if path is None:
            continue
        if field_complete:
            with Image.open(path) as source:
                if source.width // cols < 222 or source.height // rows < 222:
                    raise ValueError("complete field masters need at least 222x222 pixels per pose")
        keyed = work / f"{identity}-{kind}-alpha.png"
        (remove_flat_key if flat_key else remove_chroma)(path, keyed)
        sheet = Image.open(keyed).convert("RGBA")
        ratio, nonzero = alpha_stats(sheet)
        alpha_sources[kind] = {"soundness": round(ratio, 6), "opaque_pixels": nonzero}
        if ratio < min_coverage:
            raise SystemExit(
                f"REJECT {identity}/{kind}: opaque ratio {ratio:.3f} < {min_coverage} - regenerate")
        if field_complete:
            complete, source_grid_cuts = load_complete_field_cells(sheet)
            cells.update(complete)
        elif battle:
            complete, source_grid_cuts = load_gutter_cells(
                sheet, grid, rows, cols, columns_per_row=True)
            cells.update(complete)
        else:
            cells.update(load_cells(sheet, grid, rows, cols))

    boxes = {n: bbox_of(im) for n, im in cells.items()}
    missing = [n for n, b in boxes.items() if b is None]
    if missing:
        raise SystemExit(f"REJECT {identity}: empty cells {missing}")

    # Shared scale: tallest STANDING pose defines the identity height so
    # kneel/sit stay proportionate rather than being blown up to full height.
    standing = [n for n in cells
                if n not in ("kneel-hurt", "sit-rest", "ko")]
    max_h = max(boxes[n][3] - boxes[n][1] for n in standing)
    feet = {name: (boxes[name][0] + boxes[name][2]) / 2
            if name == "ko" else foot_center(im, boxes[name])
            for name, im in cells.items()}
    left = max(feet[n] - boxes[n][0] for n in cells)
    right = max(boxes[n][2] - feet[n] for n in cells)
    scale = min(body_max_h / max_h, (FOOT_X - 1) / max(1, left),
                (CELL - FOOT_X - 1) / max(1, right))

    strip = Image.new("RGBA", (CELL * len(columns), CELL), (0, 0, 0, 0))
    report = {"identity": identity, "scale": round(scale, 4), "cells": {},
              "alpha_min_coverage": min_coverage, "alpha_sources": alpha_sources}
    if flat_key:
        report["key_method"] = "flat-edge"
    if field_complete or battle:
        report.update(kind="battle" if battle else "field-complete",
                      body_max_height=body_max_h,
                      source_grid_cuts=source_grid_cuts)
    for name, im in cells.items():
        b = boxes[name]
        crop = im.crop(b)
        w = max(1, round((b[2] - b[0]) * scale))
        h = max(1, round((b[3] - b[1]) * scale))
        resized = premultiplied_resize(crop, (w, h))
        col = columns.index(name)
        cx = col * CELL + FOOT_X - round((feet[name] - b[0]) * scale)
        cy = FOOT_Y - h + 1
        if cx < col * CELL or cx + w > (col + 1) * CELL or cy < 0:
            raise ValueError(f"{identity}/{name} does not fit at the shared scale")
        strip.paste(resized, (cx, cy))
        report["cells"][name] = {"w": w, "h": h, "foot_x": feet[name]}

    return emit_strip(identity, strip, report, outdir)


def install_row(identity: str, report: dict, sources: list[pathlib.Path],
                prompt: pathlib.Path | None, battle: bool, check: bool) -> None:
    """Install one authored row while retaining every other identity's pixels."""
    from validate_native_graphics import derive_visual_approval

    root = pathlib.Path(__file__).resolve().parents[1]
    manifest_path = root / "assets/graphics/manifest.json"
    document = json.loads(manifest_path.read_text())
    identifier = "painted-battle" if battle else "painted-characters"
    base_id = "party-battle" if battle else "characters"
    record = next(r for r in document["atlases"] if r["id"] == identifier)
    base = next(r for r in document["atlases"] if r["id"] == base_id)
    row = base["row_labels"].index(identity)
    rows = record["grid"]["rows"]
    if row > rows:
        raise ValueError(f"install preceding identities before {identity}")
    with Image.open(report["strip"]) as loaded:
        strip = loaded.convert("RGBA")
    path = root / record["path"]
    with Image.open(path) as loaded:
        previous = loaded.convert("RGBA")
    if check:
        actual = previous.crop((0, row * CELL, previous.width, (row + 1) * CELL))
        if row >= rows or actual.tobytes() != strip.tobytes():
            raise ValueError(f"{identifier}/{identity} differs from its source derivation")
        print(f"PASS {identifier}/{identity} deterministic-source-row")
        return
    # Validate every source and prompt before touching an installed atlas.
    source_path = root / "assets/graphics/source-manifest.json"
    source_document = json.loads(source_path.read_text())
    source_relatives = [p.resolve().relative_to(root).as_posix() for p in sources]
    lineage = None
    if prompt:
        lineage = {
            "relationship": "original-generated-master", "generator": "OpenAI image generation",
            "prompt": prompt.resolve().relative_to(root).as_posix(),
            "prompt_sha256": hashlib.sha256(prompt.read_bytes()).hexdigest(),
        }
    for source, relative in zip(sources, source_relatives):
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        entry = next((r for r in source_document["assets"] if r["path"] == relative), None)
        if entry is None:
            entry = {"path": relative, "sha256": digest, "used_by": []}
            source_document["assets"].append(entry)
        if entry["sha256"] != digest:
            raise ValueError(f"source checksum changed: {relative}")
        if record["path"] not in entry["used_by"]:
            entry["used_by"].append(record["path"])
        if lineage:
            entry["lineage"] = dict(lineage)
    if strip.size != (record["grid"]["columns"] * CELL, CELL):
        raise ValueError(f"{identifier}/{identity}: incorrect strip dimensions")
    for column in range(record["grid"]["columns"]):
        if bbox_of(strip.crop((column * CELL, 0, (column + 1) * CELL, CELL))) is None:
            raise ValueError(f"{identifier}/{identity}: cannot install an empty pose {column}")
    atlas = Image.new("RGBA", (strip.width, CELL * max(rows, row + 1)))
    atlas.paste(previous, (0, 0))
    atlas.paste(strip, (0, row * CELL))
    temporary = path.with_suffix(".pending.png")
    atlas.save(temporary, compress_level=6)
    temporary.replace(path)
    record["sha256"] = hashlib.sha256(path.read_bytes()).hexdigest()
    record["grid"]["rows"] = atlas.height // CELL
    record["grid"]["height"] = atlas.height
    record["row_labels"] = base["row_labels"][:atlas.height // CELL]
    record["approval"]["review"] = None
    authored = battle or report.get("kind") in ("field-extra", "field-complete")
    record["approval"]["state"] = "candidate" if authored else "scaffold"
    record["approval"]["authoring"] = "authored-painted-master" if authored else "generated-source-reduction"
    derivations = record.setdefault("row_derivations", {})
    derivations[identity] = {
        "tool": "tools/painted_cast_pipeline.py", "shared_scale": report["scale"],
        "anchor": "measured-sole-band", "sources": source_relatives,
    }
    if "key_method" in report:
        derivations[identity]["key_method"] = report["key_method"]
    if "alpha_min_coverage" in report:
        derivations[identity]["alpha_min_coverage"] = report["alpha_min_coverage"]
        derivations[identity]["alpha_sources"] = report["alpha_sources"]
    if report.get("kind") == "field-extra":
        derivations[identity]["kind"] = "field-extra"
        derivations[identity]["preserved_movement_sha256"] = report["preserved_movement_sha256"]
    elif report.get("kind") in ("field-complete", "battle"):
        derivations[identity].update(kind=report["kind"], body_max_height=report["body_max_height"],
                                    source_grid_cuts=report["source_grid_cuts"])
    document["visual_approval"] = derive_visual_approval(document["atlases"] + document["bitmaps"])
    manifest_path.write_text(json.dumps(document, indent=2) + "\n")
    source_path.write_text(json.dumps(source_document, indent=2) + "\n")
    print(f"INSTALLED {identifier}/{identity} row={row} rows={atlas.height // CELL}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("identity")
    ap.add_argument("movement_sheet", type=pathlib.Path)
    ap.add_argument("--extra-sheet", type=pathlib.Path)
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--battle", action="store_true",
                    help="movement_sheet is a 4x3 battle pose sheet")
    mode.add_argument("--field-extra", action="store_true",
                      help="movement_sheet is a 4x2 gesture sheet; retain the installed movement poses")
    mode.add_argument("--field-complete", action="store_true",
                      help="movement_sheet is a 4x6 sheet of all 24 field poses")
    ap.add_argument("--flat-key", action="store_true", help="unmix edges on an opaque uniform-key master")
    ap.add_argument("--body-height", type=int, default=BODY_MAX_H,
                    help="maximum standing height for a complete field identity (32 through 88 pixels)")
    ap.add_argument("--out", type=pathlib.Path, required=True)
    action = ap.add_mutually_exclusive_group()
    action.add_argument("--install", action="store_true", help="install this identity into the runtime atlas")
    action.add_argument("--check", action="store_true", help="compare this derivation to its installed runtime row")
    ap.add_argument("--prompt", type=pathlib.Path, help="committed original generation prompt")
    ap.add_argument("--min-coverage", type=float, default=0.985,
                    help="minimum alpha soundness: 1 - interior-partial/opaque")
    args = ap.parse_args()
    if args.battle and args.extra_sheet:
        ap.error("--battle uses its own twelve poses and cannot take --extra-sheet")
    if args.field_extra and args.extra_sheet:
        ap.error("--field-extra uses the positional sheet and cannot take --extra-sheet")
    if args.field_complete and args.extra_sheet:
        ap.error("--field-complete contains its own gestures and cannot take --extra-sheet")
    if not 32 <= args.body_height <= BODY_MAX_H:
        ap.error("--body-height must be between 32 and 88")
    if not args.field_complete and args.body_height != BODY_MAX_H:
        ap.error("--body-height is only available with --field-complete")
    if args.field_extra:
        report = process_field_extras(args.identity, args.movement_sheet, args.out, args.min_coverage)
    elif args.battle:
        report = process(args.identity + "-battle", args.movement_sheet,
                         None, args.out, args.min_coverage, battle=True, flat_key=args.flat_key)
    else:
        report = process(args.identity, args.movement_sheet,
                         args.extra_sheet, args.out, args.min_coverage,
                         field_complete=args.field_complete, body_max_h=args.body_height, flat_key=args.flat_key)
    if args.install or args.check:
        sources = [args.movement_sheet] + ([args.extra_sheet] if args.extra_sheet else [])
        install_row(args.identity, report, sources, args.prompt, args.battle, args.check)
    print(f"OK {args.identity} scale={report['scale']} strip={report['strip']}")


if __name__ == "__main__":
    main()
