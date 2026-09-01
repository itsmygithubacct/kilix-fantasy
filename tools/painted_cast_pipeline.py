#!/usr/bin/env python3
"""Process codex-generated painted cast sheets into 92x92 runtime cells.

Authoring-side tool (FF_AUTHENTIC_PRESENTATION.md): takes a chroma-keyed
pose sheet master, removes the key, splits the declared grid, applies one
shared scale per identity, bottom-center anchors every pose at the PAINTED
contract foot anchor, and emits a per-identity strip plus a review contact
sheet. No palette quantization, no outlines, no binary-alpha crush.
"""

import argparse
import json
import pathlib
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


def remove_chroma(src: pathlib.Path, dst: pathlib.Path) -> None:
    cmd = [sys.executable, str(CHROMA_TOOL), "--input", str(src), "--out", str(dst),
           "--auto-key", "border", "--soft-matte", "--transparent-threshold", "18",
           "--opaque-threshold", "210", "--despill", "--edge-contract", "1", "--force"]
    subprocess.run(cmd, check=True, capture_output=True, text=True)


def alpha_stats(im: Image.Image):
    """Interior-partial fraction: partial-alpha pixels more than 3px from any
    opaque pixel are key damage inside the body (wrong key color for the
    palette); a thin partial band hugging the silhouette is normal soft
    matting for painterly art and is not penalized."""
    import numpy as np
    from scipy import ndimage as ndi
    a = np.asarray(im.convert("RGBA"))
    alpha = a[..., 3]
    partial = (alpha > 0) & (alpha < 255)
    opaque = int((alpha == 255).sum())
    if not opaque:
        return 0.0, 0
    edge_band = ndi.binary_dilation(alpha == 255, iterations=3)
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


def premultiplied_resize(im: Image.Image, size) -> Image.Image:
    import numpy as np
    a = np.asarray(im.convert("RGBA"), dtype=np.float32)
    alpha = a[..., 3:4] / 255.0
    pre = np.concatenate([a[..., :3] * alpha, a[..., 3:4]], axis=-1)
    small = Image.fromarray(pre.astype(np.uint8)).resize(size, Image.LANCZOS)
    s = np.asarray(small, dtype=np.float32)
    out_alpha = s[..., 3:4]
    with np.errstate(divide="ignore", invalid="ignore"):
        rgb = np.where(out_alpha > 0, s[..., :3] * 255.0 / out_alpha, 0)
    out = np.concatenate([np.clip(rgb, 0, 255), out_alpha], axis=-1)
    return Image.fromarray(out.astype(np.uint8))


def process(identity: str, movement: pathlib.Path, extra: pathlib.Path | None,
            outdir: pathlib.Path, min_coverage: float) -> dict:
    outdir.mkdir(parents=True, exist_ok=True)
    work = outdir / "work"
    work.mkdir(exist_ok=True)

    cells = {}
    movement_rows = 3 if len(MOVEMENT_GRID) == 12 else 4
    for kind, path, grid, rows, cols in (
        ("movement", movement, MOVEMENT_GRID, movement_rows, 4),
        ("extra", extra, EXTRA_GRID, 2, 4),
    ):
        if path is None:
            continue
        keyed = work / f"{identity}-{kind}-alpha.png"
        remove_chroma(path, keyed)
        sheet = Image.open(keyed).convert("RGBA")
        ratio, nonzero = alpha_stats(sheet)
        if ratio < min_coverage:
            raise SystemExit(
                f"REJECT {identity}/{kind}: opaque ratio {ratio:.3f} < {min_coverage} - regenerate")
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
    scale = BODY_MAX_H / max_h

    strip = Image.new("RGBA", (CELL * len(ATLAS_COLUMNS), CELL), (0, 0, 0, 0))
    report = {"identity": identity, "scale": round(scale, 4), "cells": {}}
    for name, im in cells.items():
        b = boxes[name]
        crop = im.crop(b)
        w = max(1, round((b[2] - b[0]) * scale))
        h = max(1, round((b[3] - b[1]) * scale))
        if w > CELL:  # wide poses (cloak spread, crate) squeeze to fit
            h = max(1, round(h * CELL / w))
            w = CELL
        resized = premultiplied_resize(crop, (w, h))
        col = ATLAS_COLUMNS.index(name)
        cx = col * CELL + FOOT_X - w // 2
        cy = FOOT_Y - h + 1
        strip.paste(resized, (max(col * CELL, min(cx, (col + 1) * CELL - w)), max(0, cy)))
        report["cells"][name] = {"w": w, "h": h}

    strip_path = outdir / f"{identity}-painted-strip.png"
    strip.save(strip_path)

    # Review contact sheet at 3x with a neutral checker background.
    scale3 = 3
    contact = Image.new("RGBA", (strip.width * scale3, CELL * scale3), (44, 46, 60, 255))
    for y in range(0, contact.height, 12):
        for x in range(0, contact.width, 12):
            if (x // 12 + y // 12) % 2:
                contact.paste((52, 54, 70, 255), (x, y, min(x + 12, contact.width), min(y + 12, contact.height)))
    contact.alpha_composite(strip.resize((strip.width * scale3, CELL * scale3), Image.NEAREST))
    contact_path = outdir / f"{identity}-contact.png"
    contact.save(contact_path)

    report["strip"] = str(strip_path)
    report["contact"] = str(contact_path)
    (outdir / f"{identity}-report.json").write_text(json.dumps(report, indent=1))
    return report


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("identity")
    ap.add_argument("movement_sheet", type=pathlib.Path)
    ap.add_argument("--extra-sheet", type=pathlib.Path)
    ap.add_argument("--battle", action="store_true",
                    help="movement_sheet is a 4x3 battle pose sheet")
    ap.add_argument("--out", type=pathlib.Path, required=True)
    ap.add_argument("--min-coverage", type=float, default=0.985,
                    help="minimum alpha soundness: 1 - interior-partial/opaque")
    args = ap.parse_args()
    if args.battle:
        global MOVEMENT_GRID, ATLAS_COLUMNS
        MOVEMENT_GRID = dict(BATTLE_GRID)
        ATLAS_COLUMNS = list(BATTLE_COLUMNS)
        report = process(args.identity + "-battle", args.movement_sheet,
                         None, args.out, args.min_coverage)
    else:
        report = process(args.identity, args.movement_sheet,
                         args.extra_sheet, args.out, args.min_coverage)
    print(f"OK {args.identity} scale={report['scale']} strip={report['strip']}")


if __name__ == "__main__":
    main()
