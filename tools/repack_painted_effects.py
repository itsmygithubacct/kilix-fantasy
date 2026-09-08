#!/usr/bin/env python3
"""Derive the painted spell atlas from its committed six-by-eight master."""

from __future__ import annotations

import argparse
import hashlib
import io
import json
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets/graphics/source/painted/spells-master.png"
PROMPT = SOURCE.with_name("spells-prompt.txt")
OUTPUT = ROOT / "assets/graphics/atlases/painted-effects.png"
ROWS = ["fire", "ice", "lightning", "wind", "water", "earth", "heal", "shadow"]
POSES = ["gather", "anticipate", "release", "contact", "response", "recover"]
CELL = 64


def build() -> bytes:
    with Image.open(SOURCE) as loaded:
        master = loaded.convert("RGBA")
    if master.width % len(POSES) or master.height % len(ROWS):
        raise ValueError("painted spell master does not have an integral grid")
    width, height = master.width // len(POSES), master.height // len(ROWS)
    atlas = Image.new("RGBA", (CELL * len(POSES), CELL * len(ROWS)))
    for row in range(len(ROWS)):
        for column in range(len(POSES)):
            source = master.crop((column * width, row * height,
                                  (column + 1) * width, (row + 1) * height))
            minimum, maximum = source.getchannel("A").getextrema()
            if minimum != 0 or maximum < 240:
                raise ValueError(f"{ROWS[row]}/{POSES[column]} lacks solid effect content over alpha")
            # Pillow's RGBA resampler already premultiplies alpha. Resize the
            # entire authored frame once, retaining registration and scale
            # through gather, contact and recovery. No per-pose auto-fit.
            cell = source.resize((CELL, CELL), Image.Resampling.LANCZOS)
            atlas.paste(cell, (column * CELL, row * CELL))
    encoded = io.BytesIO()
    atlas.save(encoded, format="PNG", optimize=False, compress_level=9)
    return encoded.getvalue()


def write(encoded: bytes) -> None:
    from validate_native_graphics import derive_visual_approval

    OUTPUT.write_bytes(encoded)
    manifest_path = ROOT / "assets/graphics/manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    record = {
        "id": "painted-effects", "path": OUTPUT.relative_to(ROOT).as_posix(),
        "source": SOURCE.relative_to(ROOT).as_posix(),
        "sha256": hashlib.sha256(encoded).hexdigest(), "alpha_required": True,
        "grid": {"columns": len(POSES), "rows": len(ROWS),
                 "width": CELL * len(POSES), "height": CELL * len(ROWS),
                 "cell_width": CELL, "cell_height": CELL},
        "row_labels": ROWS, "column_labels": POSES,
        "native": {"width": CELL, "height": CELL, "anchor_x": CELL // 2,
                   "anchor_y": CELL - 1, "binary_alpha": False},
        "prompt_brief": "Original painted spell sequences: anticipation, release, contact, response and recovery at one fixed authored scale.",
        "approval": {"state": "candidate", "authoring": "authored-painted-master",
                     "profile": "default", "runtime_loaded": True, "review": None},
        "derivation": {"tool": "tools/repack_painted_effects.py",
                       "method": "fixed-frame-alpha-reduction",
                       "source_sha256": hashlib.sha256(SOURCE.read_bytes()).hexdigest(),
                       "prompt": PROMPT.relative_to(ROOT).as_posix(),
                       "prompt_sha256": hashlib.sha256(PROMPT.read_bytes()).hexdigest()},
    }
    manifest["atlases"] = [r for r in manifest["atlases"] if r["id"] != record["id"]]
    manifest["atlases"].append(record)
    manifest["visual_approval"] = derive_visual_approval(manifest["atlases"] + manifest["bitmaps"])
    manifest_path.write_text(json.dumps(manifest, indent=1) + "\n", encoding="utf-8")
    sources_path = ROOT / "assets/graphics/source-manifest.json"
    sources = json.loads(sources_path.read_text(encoding="utf-8"))
    source = {"path": record["source"], "sha256": record["derivation"]["source_sha256"],
              "used_by": [record["path"]],
              "lineage": {"relationship": "original-generated-master",
                          "generator": "OpenAI image generation",
                          "prompt": record["derivation"]["prompt"],
                          "prompt_sha256": record["derivation"]["prompt_sha256"]}}
    sources["assets"] = [r for r in sources["assets"] if r["path"] != source["path"]]
    sources["assets"].append(source)
    sources_path.write_text(json.dumps(sources, indent=1) + "\n", encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    encoded = build()
    if args.write:
        write(encoded)
    elif not OUTPUT.is_file() or OUTPUT.read_bytes() != encoded:
        raise SystemExit("FAIL painted-effects atlas is stale; run with --write")
    print(f"PASS painted-effects families={len(ROWS)} frames={len(POSES)} fixed-scale=yes")


if __name__ == "__main__":
    main()
