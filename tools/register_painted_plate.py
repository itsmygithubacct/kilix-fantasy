#!/usr/bin/env python3
"""Register a painted plate (battle backdrop or field board) in the manifests.

FF_AUTHENTIC_PRESENTATION.md: copies the generated master into the source
tree, installs the runtime PNG plus the PPM companion the shared tooling
requires, and writes the manifest bitmap record and source lineage. Count
constants in the validators/tests are updated separately and deliberately.
"""

import argparse
import hashlib
import json
import pathlib
import shutil

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "assets/graphics/manifest.json"
SOURCES = ROOT / "assets/graphics/source-manifest.json"


def sha256(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("record_id", help="e.g. painted.field.z00.w0")
    ap.add_argument("master", type=pathlib.Path)
    ap.add_argument("--ground-y", type=int, default=330)
    args = ap.parse_args()
    if not args.record_id.startswith("painted."):
        raise SystemExit("record id must start with painted.")
    with Image.open(args.master) as im:
        width, height = im.size
        rgb = im.convert("RGB")
    slug = args.record_id.replace("painted.", "").replace(".", "-")
    subdir = "painted-fields" if ".field." in args.record_id else \
        "painted-backdrops"
    out_dir = ROOT / "assets/graphics/bitmaps" / subdir
    out_dir.mkdir(parents=True, exist_ok=True)
    png = out_dir / f"{slug}.png"
    ppm = out_dir / f"{slug}.ppm"
    shutil.copyfile(args.master, png)
    rgb.save(ppm)
    source = ROOT / "assets/graphics/source/painted" / f"{slug}-master.png"
    source.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.master, source)

    manifest = json.loads(MANIFEST.read_text())
    manifest["bitmaps"] = [
        b for b in manifest["bitmaps"] if b["id"] != args.record_id
    ]
    manifest["bitmaps"].append({
        "id": args.record_id,
        "png": str(png.relative_to(ROOT)),
        "ppm": str(ppm.relative_to(ROOT)),
        "width": width,
        "height": height,
        "ground_y": args.ground_y,
        "sha256_png": sha256(png),
        "sha256_ppm": sha256(ppm),
        "approval": {
            "state": "scaffold",
            "authoring": "generated-source-reduction",
            "profile": "default",
            "runtime_loaded": True,
            "review": None,
        },
    })
    MANIFEST.write_text(json.dumps(manifest, indent=1))

    sources = json.loads(SOURCES.read_text())
    src_rel = str(source.relative_to(ROOT))
    sources["assets"] = [
        a for a in sources["assets"] if a["path"] != src_rel
    ]
    sources["assets"].append({
        "path": src_rel,
        "sha256": sha256(source),
        "used_by": [str(png.relative_to(ROOT)),
                    str(ppm.relative_to(ROOT))],
    })
    SOURCES.write_text(json.dumps(sources, indent=1))
    print(f"registered {args.record_id} {width}x{height} -> {png.name}")


if __name__ == "__main__":
    main()
