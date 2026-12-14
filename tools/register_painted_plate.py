#!/usr/bin/env python3
"""Register a painted plate (battle backdrop or field board) in the manifests.

PRESENTATION.md: copies the generated master into the source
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
from validate_native_graphics import derive_visual_approval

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
    ap.add_argument("--prompt", type=pathlib.Path,
                    help="retain and checksum the original generation prompt")
    ap.add_argument("--crop", type=int, nargs=4, metavar=("LEFT", "TOP", "RIGHT", "BOTTOM"),
                    help="derive the runtime plate from this rectangle of the unchanged master")
    ap.add_argument("--channel-bits", type=int, choices=range(1, 9), default=8,
                    help="precision per RGB channel in the runtime PNG and PPM")
    args = ap.parse_args()
    if not args.record_id.startswith("painted."):
        raise SystemExit("record id must start with painted.")
    with Image.open(args.master) as im:
        rgb = im.convert("RGB")
    if args.crop:
        left, top, right, bottom = args.crop
        if not (0 <= left < right <= rgb.width and 0 <= top < bottom <= rgb.height):
            raise SystemExit("crop must lie inside the source master")
        rgb = rgb.crop(tuple(args.crop))
    if args.channel_bits < 8:
        mask = (255 << (8 - args.channel_bits)) & 255
        rgb = rgb.point(lambda channel: channel & mask)
    width, height = rgb.size
    if width < 960 or height < 540:
        raise SystemExit("painted scene masters must be at least 960x540")
    slug = args.record_id.replace("painted.", "").replace(".", "-")
    subdir = "painted-fields" if ".field." in args.record_id else \
        "painted-backdrops"
    out_dir = ROOT / "assets/graphics/bitmaps" / subdir
    out_dir.mkdir(parents=True, exist_ok=True)
    png = out_dir / f"{slug}.png"
    ppm = out_dir / f"{slug}.ppm"
    if args.crop or args.channel_bits < 8:
        rgb.save(png)
    else:
        shutil.copyfile(args.master, png)
    rgb.save(ppm)
    source_root = ROOT / "assets/graphics/source"
    if args.master.resolve().is_relative_to(source_root):
        source = args.master.resolve()
    else:
        source = source_root / "painted" / f"{slug}-master.png"
        source.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(args.master, source)

    manifest = json.loads(MANIFEST.read_text())
    manifest["bitmaps"] = [
        b for b in manifest["bitmaps"] if b["id"] != args.record_id
    ]
    bitmap = {
        "id": args.record_id,
        "png": str(png.relative_to(ROOT)),
        "ppm": str(ppm.relative_to(ROOT)),
        "width": width,
        "height": height,
        "ground_y": args.ground_y,
        "sha256_png": sha256(png),
        "sha256_ppm": sha256(ppm),
        "approval": {
            "state": "candidate",
            "authoring": "authored-painted-master",
            "profile": "default",
            "runtime_loaded": True,
            "review": None,
        },
    }
    if args.channel_bits < 8:
        bitmap["channel_bits"] = args.channel_bits
    if args.crop:
        bitmap["source_crop"] = args.crop
    manifest["bitmaps"].append(bitmap)
    manifest["visual_approval"] = derive_visual_approval(
        manifest["atlases"] + manifest["bitmaps"])
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n")

    sources = json.loads(SOURCES.read_text())
    src_rel = str(source.relative_to(ROOT))
    record = next((a for a in sources["assets"] if a["path"] == src_rel), None)
    if record is None:
        record = {"path": src_rel, "sha256": sha256(source), "used_by": []}
        sources["assets"].append(record)
    if record["sha256"] != sha256(source):
        raise SystemExit("source master differs from its pinned checksum")
    for path in [png, ppm]:
        target = str(path.relative_to(ROOT))
        if target not in record["used_by"]:
            record["used_by"].append(target)
    if args.prompt:
        prompt = source.with_name(f"{slug}-prompt.txt")
        if args.prompt.resolve() != prompt.resolve():
            shutil.copyfile(args.prompt, prompt)
        record["lineage"] = {
            "relationship": "original-generated-master",
            "generator": "OpenAI image generation",
            "prompt": prompt.relative_to(ROOT).as_posix(),
            "prompt_sha256": sha256(prompt),
        }
    SOURCES.write_text(json.dumps(sources, indent=2) + "\n")
    print(f"registered {args.record_id} {width}x{height} -> {png.name}")


if __name__ == "__main__":
    main()
