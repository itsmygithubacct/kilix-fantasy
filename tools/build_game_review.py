#!/usr/bin/env python3
"""Build a portable review gallery without changing any approval ledger."""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import html
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]


def build_motion(output: Path) -> dict:
    if shutil.which("ffmpeg") is None:
        raise RuntimeError("motion review requires ffmpeg")
    with tempfile.TemporaryDirectory(prefix="kilix-review-") as directory:
        root = Path(directory)
        subprocess.run([str(ROOT / "kilix-fantasy"), "--review-motion-capture", directory],
                       cwd=ROOT, check=True)
        report = json.loads((root / "motion.json").read_text())
        expected_video = report["width"] * report["height"] * 4 * report["frames"]
        if (root / "motion-rgba.raw").stat().st_size != expected_video:
            raise ValueError("incomplete motion frame stream")
        if (root / "motion-s16le.raw").stat().st_size != report["audio_frames"] * 2:
            raise ValueError("incomplete motion audio stream")
        if report["frames"] / report["fps"] != report["audio_frames"] / report["sample_rate"]:
            raise ValueError("motion and sound durations disagree")
        report["clips"] = []
        for slug, start, seconds in [("gameplay", 0, 15), ("crown-unbound", 15, 8)]:
            destination = output / f"{slug}.mp4"
            subprocess.run([
                "ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y",
                "-f", "rawvideo", "-pixel_format", "rgba", "-video_size", "960x540",
                "-framerate", "30", "-i", str(root / "motion-rgba.raw"),
                "-f", "s16le", "-ar", "44100", "-ac", "1", "-i", str(root / "motion-s16le.raw"),
                "-ss", str(start), "-t", str(seconds),
                "-c:v", "libx264", "-threads", "2", "-preset", "medium", "-crf", "18",
                "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "128k",
                "-movflags", "+faststart", str(destination),
            ], check=True)
            report["clips"].append({
                "file": destination.name, "start_seconds": start, "seconds": seconds,
                "sha256": hashlib.sha256(destination.read_bytes()).hexdigest(),
            })
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--captures", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--motion", action="store_true", help="include gameplay and story videos with game audio")
    args = parser.parse_args()
    captures = json.loads((args.captures / "candidates.json").read_text())["captures"]
    args.output.mkdir(parents=True, exist_ok=True)
    images = args.output / "images"
    images.mkdir(exist_ok=True)
    groups: dict[str, list[dict]] = {}
    for capture in captures:
        source = args.captures / capture["file"]
        filename = source.with_suffix(".png").name
        destination = images / filename
        with Image.open(source) as loaded:
            if loaded.size != (capture["width"], capture["height"]):
                raise ValueError(f"capture dimensions differ: {source.name}")
            loaded.save(destination, format="PNG", compress_level=9)
        row = dict(capture, png="images/" + filename,
                   sha256=hashlib.sha256(destination.read_bytes()).hexdigest())
        groups.setdefault(capture["id"], []).append(row)
    if len(groups) != 12:
        raise ValueError("review requires all twelve proving scenes")
    manifest_path = ROOT / "assets/graphics/manifest.json"
    manifest = json.loads(manifest_path.read_text())
    records = manifest["atlases"] + manifest["bitmaps"]
    counts = {state: sum(record["approval"]["state"] == state for record in records)
              for state in ["concept", "scaffold", "candidate", "approved"]}
    report = {
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "binary_sha256": hashlib.sha256((ROOT / "kilix-fantasy").read_bytes()).hexdigest(),
        "graphics_manifest_sha256": hashlib.sha256(manifest_path.read_bytes()).hexdigest(),
        "graphics_states": counts, "human_approved": False,
        "scenes": groups,
    }
    if args.motion:
        report["motion"] = build_motion(args.output)
    (args.output / "review.json").write_text(json.dumps(report, indent=2) + "\n")
    cards = []
    for identifier, variants in groups.items():
        native = next(row for row in variants if row["variant"] == "exact-1x")
        options = "".join(
            f'<option value="{html.escape(row["png"], quote=True)}"'
            + (' selected' if row is native else '')
            + f'>{html.escape(row["variant"])}</option>' for row in variants)
        cards.append(
            f'<section><h2>{html.escape(identifier)} · {html.escape(native["slug"].replace("-", " "))}</h2>'
            f'<p>{html.escape(native["must_prove"])}</p>'
            f'<label>View <select aria-label="{html.escape(identifier)} capture">{options}</select></label>'
            f'<a href="{native["png"]}"><img loading="lazy" src="{native["png"]}" '
            f'alt="{html.escape(native["slug"].replace("-", " "))}"></a></section>')
    document = '''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Kilix Fantasy · painted presentation review</title>
<style>
:root{color-scheme:dark;font:16px/1.5 system-ui,sans-serif;background:#0c1321;color:#edf2fa}
body{max-width:1320px;margin:40px auto;padding:0 24px}h1{font-size:2rem;line-height:1.2}
h2{font-size:1.1rem;text-transform:capitalize}p{max-width:80ch;color:#bac8dc}a{color:#b9dcff}
.gallery{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,440px),1fr));gap:24px}
section{background:#152239;border:1px solid #354964;border-radius:8px;padding:16px}
section p{min-height:3em;font-size:.9rem}img{display:block;width:100%;height:auto;margin-top:12px;border-radius:3px}
video{display:block;width:100%;height:auto;border-radius:3px}.motion{margin:24px 0}
select{font:inherit;margin-left:8px;padding:5px;background:#0c1321;color:inherit;border:1px solid #536b8d}
footer{margin:32px 0;overflow-wrap:anywhere}code{color:#e4c586}
</style><h1>Kilix Fantasy</h1>
<p>Painted presentation candidate. These are captures from the running game, including
the standard and accessibility layouts. Choose a variant or click an image to inspect it at full size.</p>
<p>Review the readability of actors, targets and text; the room and route layout; and the
consistency between fields, combat and story scenes. The owner review is pending.</p>
<p>Play from the project directory with <code>./kilix-fantasy</code>. Open Help in the game
for the current keyboard and controller bindings.</p>'''
    if args.motion:
        document += '''<div class="gallery motion"><section><h2>Field to battle</h2>
<p>Fifteen seconds of scripted play: movement, encounter, attack, Fire and Cure.
The game runs at its normal speed and supplies the audio.</p>
<video controls playsinline preload="metadata" src="gameplay.mp4"></video></section>
<section><h2>Crown Unbound</h2><p>Eight seconds across the four story pages,
including Cairn's emergence and the two roads.</p>
<video controls playsinline preload="metadata" src="crown-unbound.mp4"></video></section></div>'''
    document += '<main class="gallery">'
    document += "\n".join(cards)
    document += '</main><footer><a href="review.json">Capture checksums and asset status</a><p>Binary SHA-256: <code>'
    document += report["binary_sha256"]
    document += '''</code></p><p>Human approval, physical device observations and the literal
24-hour soak remain separate release requirements.</p></footer>
<script>document.querySelectorAll('select').forEach(select=>select.addEventListener('change',()=>{
const card=select.closest('section');card.querySelector('img').src=select.value;card.querySelector('a').href=select.value;
}));</script></html>'''
    (args.output / "index.html").write_text(document, encoding="utf-8")
    print(f"PASS review-gallery scenes={len(groups)} captures={len(captures)} approval=pending")


if __name__ == "__main__":
    main()
