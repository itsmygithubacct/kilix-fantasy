#!/usr/bin/env python3
"""Build a portable review gallery without changing any approval ledger."""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import html
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]


def build_page(report: dict, output: Path) -> None:
    """Render the existing capture report, including any recorded motion clips."""
    labels = {
        "exact-1x": "Standard", "integer-4x": "4× capture",
        "grayscale": "Grayscale", "large-text": "Large text",
        "high-contrast": "High contrast", "reduced-flash": "Reduced flash",
        "text-revealed": "Full dialogue",
    }
    titles = {
        "lumen-exterior": "Lumen · town", "lumen-shop-interior": "Lumen · shop",
        "crowned-overworld": "The overworld", "rootglass-hollow": "Rootglass Hollow",
        "ordinary-battle": "Party battle", "crowned-wyrm-battle": "The Crowned Wyrm",
        "physical-attack": "Physical attack", "fire-spell": "Fire spell",
        "main-menu": "Party menu", "items": "Items & equipment",
        "field-dialogue": "Field dialogue", "crown-unbound": "Crown Unbound",
    }
    campaign = json.loads((ROOT / "content/campaign.json").read_text())
    cinematic_index = json.loads((ROOT / "assets/graphics/cinematics/index.json").read_text())
    from native_backdrop_catalog import backdrop_catalog, generated_backdrop_catalog
    backdrop_ids = [row["id"] for row in backdrop_catalog()]
    backdrop_titles = {row["record_id"]: Path(row["high_resolution"]["path"]).stem[3:].replace("-", " ").title()
                       for row in generated_backdrop_catalog()}
    scenes, cards, navigation = [], [], []
    for index, (identifier, variants) in enumerate(report["scenes"].items()):
        native = next(row for row in variants if row["variant"] == "exact-1x")
        title = titles.get(native["slug"], native["slug"].replace("-", " ").title())
        if match := re.fullmatch(r"field-z(\d+)-w(\d+)", native["slug"]):
            zone, world = map(int, match.groups())
            variant = campaign["zones"][zone]["variants"][world]
            title = variant["name"] + " · " + ["Crowned", "Overprint", "Manyroad"][world]
        elif match := re.fullmatch(r"battle-stage-(\d+)", native["slug"]):
            title = backdrop_titles[backdrop_ids[int(match[1])]]
        elif match := re.fullmatch(r"cinematic-(\d+)-page-(\d+)", native["slug"]):
            scene, page = map(int, match.groups())
            title = cinematic_index["scenes"][scene]["id"].removeprefix("cin.").replace("-", " ").title()
            title += f" · page {page}"
        elif match := re.fullmatch(r"cast-group-(\d+)-(ready|actions|critical|victory)", native["slug"]):
            group, pose = match.groups()
            names = ["Arden, Mira, Sol & Tamsin", "Nyra, Ilex, Oru & Fen",
                     "Kiva, Rue, Ione & Edda", "Cairn, Stormwritten Mira, Quoin & Arden"]
            title = names[int(group) - 1] + " · " + pose.title()
        elif match := re.fullmatch(r"field-npc-(\d+)", native["slug"]):
            title = report["field_identities"][int(match[1])].replace("-", " ").title() + " · in the field"
        elif match := re.fullmatch(r"enemy-(\d+)-(idle|attack|defeated)", native["slug"]):
            identity, pose = match.groups()
            title = report["enemy_identities"][int(identity)] + " · " + pose.title()
        note = native["must_prove"][:1].upper() + native["must_prove"][1:] + "."
        scenes.append({"title": title, "note": note, "variants": [
            dict(row, label=labels.get(row["variant"], row["variant"])) for row in variants
        ]})
        options = "".join(
            f'<option value="{html.escape(row["png"], quote=True)}"'
            + (' selected' if row is native else '')
            + f'>{html.escape(labels.get(row["variant"], row["variant"]))}</option>'
            for row in variants)
        navigation.append(f'<a href="#{identifier}"><span>{index + 1:02}</span> {html.escape(title)}</a>')
        cards.append(f'''
<article class="scene-card" id="{identifier}" data-scene="{index}">
  <div class="card-heading"><span class="number">{index + 1:02}</span><h3>{html.escape(title)}</h3></div>
  <a class="scene-image" data-open="{index}" href="{html.escape(native['png'], quote=True)}"
     aria-label="Enlarge {html.escape(title, quote=True)}">
    <img loading="lazy" src="{html.escape(native['png'], quote=True)}" width="{native['width']}"
         height="{native['height']}" alt="{html.escape(title, quote=True)}">
    <span class="image-hint">View larger ↗</span>
  </a>
  <div class="card-details"><p>{html.escape(note)}</p>
    <div class="variant-row"><label for="variant-{index}">Capture</label>
      <select id="variant-{index}" class="card-variant">{options}</select>
      <span class="dimensions">{native['width']} × {native['height']}</span>
    </div>
  </div>
</article>''')
    motion_cards = []
    descriptions = {
        "gameplay.mp4": ("Field to battle", "Movement, an encounter, and Attack, Fire and Cure in motion.", "lumen-exterior"),
        "crown-unbound.mp4": ("Crown Unbound", "Four story pages: Cairn’s emergence and the two roads.", "crown-unbound"),
        "tideward-witness.mp4": ("Tideward Witness", "Sol, Edda, Oru and Nyra aboard the lantern barge.", "cinematic-06-page-1"),
        "skyward-revision.mp4": ("Skyward Revision", "Mira’s group revises the route from the starling kite’s deck.", "cinematic-07-page-1"),
        "pale-orchard-reunion.mp4": ("Pale Orchard Reunion", "Twelve companions and Cairn gather among the living and silver trees.", "cinematic-08-page-1"),
    }
    for clip in report.get("motion", {}).get("clips", []):
        title, description, poster_slug = descriptions.get(
            clip["file"], (Path(clip["file"]).stem.replace("-", " ").title(), "Captured from the game.", ""))
        poster = next((row["png"] for variants in report["scenes"].values() for row in variants
                       if row["slug"] == poster_slug and row["variant"] == "exact-1x"), "")
        source = html.escape(clip["file"], quote=True)
        motion_cards.append(f'''
<article class="motion-card">
  <div class="card-heading"><h3>{html.escape(title)}</h3><span class="duration">{clip['seconds']} seconds</span></div>
  <video controls playsinline preload="metadata" poster="{html.escape(poster, quote=True)}"
         aria-label="{html.escape(title, quote=True)} video">
    <source src="{source}" type="video/mp4">
    <p><a href="{source}">Open the video</a></p>
  </video>
  <div class="card-details"><p>{html.escape(description)}</p><a href="{source}" target="_blank" rel="noopener">Open video in a tab ↗</a></div>
</article>''')
    scene_count = len(scenes)
    capture_count = sum(len(scene["variants"]) for scene in scenes)
    document = '''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="dark">
<title>Kilix Fantasy — Scenes & Videos</title>
<style>
:root{color-scheme:dark;font:16px/1.5 system-ui,sans-serif;background:#10151b;color:#f2ede3;--muted:#abb5bf;--gold:#e8c282;--line:#35414d}
*{box-sizing:border-box}html{scroll-behavior:smooth;scroll-padding-top:90px}body{margin:0}a{color:var(--gold)}
button,select{font:inherit;color:inherit;background:#1c2833;border:1px solid #56616b;border-radius:6px;padding:8px 12px}
button,a,select{-webkit-tap-highlight-color:transparent}button,select{cursor:pointer}button:hover,select:hover{border-color:var(--gold)}
:focus-visible{outline:3px solid var(--gold);outline-offset:4px}a:hover{color:#fff3d8}button:disabled{opacity:.4;cursor:default}
.wrap{max-width:1440px;margin:auto;padding:0 36px}.topbar{position:sticky;top:0;z-index:2;background:#10151bf5;border-bottom:1px solid var(--line)}
.topbar .wrap{min-height:66px;display:flex;align-items:center;justify-content:space-between;gap:20px}.brand{font-weight:750;letter-spacing:.06em;color:#f2ede3;text-decoration:none}
.topbar nav{display:flex;gap:24px;font-size:.9rem}.topbar nav a{text-decoration:none}.hero{padding:44px 0 30px;max-width:850px}
.eyebrow{color:var(--gold);font-size:.75rem;font-weight:700;letter-spacing:.16em;text-transform:uppercase;margin:0 0 10px}
h1{font-size:clamp(2rem,4vw,3.25rem);line-height:1.12;letter-spacing:-.04em;margin:0 0 18px}h2{font-size:1.65rem;margin:0;letter-spacing:-.025em}
h3{font-size:1rem;margin:0;font-weight:650}p{color:var(--muted);margin:0;line-height:1.6}.hero p{max-width:68ch}.stats{color:var(--gold);margin-top:18px;font-size:.9rem}
.section-heading{display:flex;align-items:baseline;justify-content:space-between;gap:16px;margin:24px 0 18px}.section-heading p{font-size:.9rem}
.gallery{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:24px}.motion-card,.scene-card{background:#19222c;border:1px solid var(--line);border-radius:10px;overflow:hidden}
.card-heading{display:flex;align-items:center;gap:12px;padding:16px 20px}.number{font-size:.78rem;color:var(--gold);font-variant-numeric:tabular-nums}.duration{margin-left:auto;font-size:.8rem;color:var(--muted)}
video{display:block;width:100%;aspect-ratio:16/9;background:#070c11;image-rendering:pixelated}.card-details{padding:16px 20px 20px}
.card-details p{font-size:.86rem}.motion-card .card-details a{display:inline-block;margin-top:10px;font-size:.8rem;text-decoration:none}
.scene-nav{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px;margin:0 0 24px}.scene-nav a{padding:10px 12px;border:1px solid var(--line);border-radius:6px;text-decoration:none;color:#d0d6dc;font-size:.78rem}
details{margin-bottom:24px}summary{cursor:pointer;color:var(--gold);padding:12px 0}input[type=search]{width:min(100%,480px);font:inherit;background:#19222c;color:inherit;border:1px solid #56616b;border-radius:6px;padding:10px 14px;margin:0 0 20px}[hidden]{display:none!important}
.scene-nav a:hover{background:#263341;border-color:#65707a}.scene-nav span{color:var(--gold);margin-right:6px}.scene-card{scroll-margin-top:12px}
.scene-image{position:relative;display:block;background:#070c11;cursor:zoom-in}.scene-image img{display:block;width:100%;height:auto;aspect-ratio:16/9;image-rendering:pixelated}
.image-hint{position:absolute;right:12px;bottom:12px;padding:5px 10px;border:1px solid #647079;border-radius:5px;background:#10151bed;color:#f2ede3;font-size:.75rem;opacity:0}
.scene-image:hover .image-hint,.scene-image:focus-visible .image-hint{opacity:1}.variant-row{display:flex;align-items:center;flex-wrap:wrap;gap:10px;margin-top:16px;font-size:.8rem}
.variant-row label{color:var(--muted)}.variant-row select{padding:6px 10px}.dimensions{margin-left:auto;color:var(--muted);font-variant-numeric:tabular-nums}
footer{border-top:1px solid var(--line);margin-top:40px;padding:24px 0 40px;color:var(--muted);font-size:.8rem}footer a{text-decoration:none}
dialog{width:min(1380px,96vw);max-height:96vh;padding:0;border:1px solid #67717c;border-radius:12px;background:#141d27;color:#f2ede3}
dialog::backdrop{background:#03080eea}dialog header{display:flex;gap:20px;justify-content:space-between;align-items:center;padding:16px 22px;border-bottom:1px solid var(--line)}
dialog h2{font-size:1.15rem}dialog header p{font-size:.8rem;margin-top:3px}.viewer-stage{padding:16px;overflow:auto;max-height:68vh;background:#080e15;text-align:center}
.viewer-stage img{display:block;width:100%;height:auto;max-height:62vh;object-fit:contain;image-rendering:pixelated;margin:auto}.viewer-stage.native img{width:auto;max-width:none;max-height:none}
.viewer-controls{display:flex;align-items:center;flex-wrap:wrap;gap:10px;padding:16px 22px}.viewer-controls label{font-size:.85rem;color:var(--muted)}.viewer-controls a{font-size:.85rem;margin-left:auto}
.key-hint{padding:0 22px 16px;font-size:.8rem}.skip-link{position:fixed;top:-100px;left:20px;z-index:5;background:#10151b;padding:12px}.skip-link:focus{top:10px}
@media(max-width:800px){.wrap{padding:0 18px}.gallery{grid-template-columns:1fr}.hero{padding-top:30px}.scene-nav{grid-template-columns:repeat(2,minmax(0,1fr))}.section-heading{display:block}.section-heading p{margin-top:4px}.topbar nav{gap:16px}.viewer-controls a{margin-left:0}.key-hint{display:none}}
@media(prefers-reduced-motion:reduce){html{scroll-behavior:auto}}
</style>
</head>
<body id="top">
<a class="skip-link" href="#scenes">Skip to scenes</a>
<header class="topbar"><div class="wrap"><a class="brand" href="#top">KILIX FANTASY</a><nav aria-label="Review sections"><a href="#motion">Videos</a><a href="#scenes">Scenes</a></nav></div></header>
<main class="wrap">
  <div class="hero"><div class="eyebrow">Presentation candidate</div><h1>Scenes &amp; motion</h1>
    <p>Explore the world, battles, menus, and story. Play the videos with sound, then open any scene for a closer look or switch between its capture variants.</p>
    <div class="stats">__SCENE_COUNT__ scenes &nbsp;·&nbsp; __CAPTURE_COUNT__ captures &nbsp;·&nbsp; __CLIP_COUNT__ videos</div>
  </div>
  <section id="motion" aria-labelledby="motion-title"><div class="section-heading"><h2 id="motion-title">In motion</h2><p>Game footage with original game audio. Press play to start.</p></div>
    <div class="gallery">__MOTION__</div>
  </section>
  <section id="scenes" aria-labelledby="scenes-title"><div class="section-heading"><h2 id="scenes-title">Scene gallery</h2><p>Click an image to enlarge it. Use ← and → to browse in the viewer.</p></div>
    __SCENE_NAVIGATION__
    <div class="gallery">__CARDS__</div>
  </section>
  <footer>Captured from the running game. This candidate is ready for your review. &nbsp; <a href="review.json" target="_blank" rel="noopener">Capture details ↗</a></footer>
</main>
<dialog id="viewer" aria-labelledby="viewer-title">
  <header><div><h2 id="viewer-title"></h2><p id="viewer-note"></p></div><button id="close-viewer" aria-label="Close image viewer">Close ✕</button></header>
  <div class="viewer-stage"><img id="viewer-image" alt=""></div>
  <div class="viewer-controls"><button id="previous">← Previous</button><button id="next">Next →</button>
    <label for="viewer-variant">Capture</label><select id="viewer-variant"></select>
    <button id="actual-size" aria-pressed="false">Actual pixels</button><a id="original" target="_blank" rel="noopener">Open original ↗</a>
  </div>
  <p class="key-hint">← → Browse scenes &nbsp;·&nbsp; Escape closes the viewer. Actual pixels shows the capture at its saved resolution.</p>
</dialog>
<script>
'use strict';
const scenes = __SCENES_JSON__;
const viewer = document.getElementById('viewer');
const viewerVariant = document.getElementById('viewer-variant');
const stage = document.querySelector('.viewer-stage');
let current = 0;
function selectedVariant(index) {
  const path = document.getElementById('variant-' + index).value;
  return scenes[index].variants.find(row => row.png === path);
}
function updateCard(index) {
  const row = selectedVariant(index);
  const card = document.querySelector('[data-scene="' + index + '"]');
  const img = card.querySelector('img');
  img.src = row.png;
  img.width = row.width;
  img.height = row.height;
  img.alt = scenes[index].title + ' — ' + row.label;
  card.querySelector('.scene-image').href = row.png;
  card.querySelector('.dimensions').textContent = row.width + ' × ' + row.height;
}
function updateViewer() {
  const scene = scenes[current];
  const row = selectedVariant(current);
  document.getElementById('viewer-title').textContent = (current + 1) + ' / ' + scenes.length + ' · ' + scene.title;
  document.getElementById('viewer-note').textContent = scene.note;
  viewerVariant.replaceChildren(...scene.variants.map(variant => new Option(variant.label, variant.png, false, variant.png === row.png)));
  const img = document.getElementById('viewer-image');
  img.src = row.png;
  img.alt = scene.title + ' — ' + row.label;
  document.getElementById('original').href = row.png;
  document.getElementById('previous').disabled = current === 0;
  document.getElementById('next').disabled = current === scenes.length - 1;
  stage.scrollTop = stage.scrollLeft = 0;
}
function moveScene(delta) {
  current = Math.max(0, Math.min(scenes.length - 1, current + delta));
  updateViewer();
}
document.querySelectorAll('[data-open]').forEach(link => link.addEventListener('click', event => {
  if (event.button !== 0 || event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) return;
  event.preventDefault();
  current = Number(link.dataset.open);
  updateViewer();
  viewer.showModal();
}));
document.querySelectorAll('.card-variant').forEach(select => select.addEventListener('change', () => {
  updateCard(Number(select.closest('[data-scene]').dataset.scene));
}));
viewerVariant.addEventListener('change', () => {
  document.getElementById('variant-' + current).value = viewerVariant.value;
  updateCard(current);
  updateViewer();
});
document.getElementById('close-viewer').addEventListener('click', () => viewer.close());
document.getElementById('previous').addEventListener('click', () => moveScene(-1));
document.getElementById('next').addEventListener('click', () => moveScene(1));
document.getElementById('actual-size').addEventListener('click', event => {
  const actual = stage.classList.toggle('native');
  event.currentTarget.setAttribute('aria-pressed', String(actual));
  event.currentTarget.textContent = actual ? 'Fit to window' : 'Actual pixels';
});
viewer.addEventListener('keydown', event => {
  if (event.target.tagName === 'SELECT') return;
  if (event.key === 'ArrowLeft' || event.key === 'ArrowRight') {
    event.preventDefault();
    moveScene(event.key === 'ArrowLeft' ? -1 : 1);
  }
});
viewer.addEventListener('click', event => {
  const bounds = viewer.getBoundingClientRect();
  if (event.target === viewer && (event.clientX < bounds.left || event.clientX > bounds.right || event.clientY < bounds.top || event.clientY > bounds.bottom)) viewer.close();
});
document.querySelectorAll('video').forEach(video => video.addEventListener('play', () => {
  document.querySelectorAll('video').forEach(other => { if (other !== video) other.pause(); });
}));
const search = document.getElementById('scene-search');
if (search) search.addEventListener('input', () => {
  const query = search.value.trim().toLowerCase();
  document.querySelectorAll('[data-scene]').forEach(card => {
    card.hidden = !scenes[Number(card.dataset.scene)].title.toLowerCase().includes(query);
  });
});
</script>
</body>
</html>
'''
    navigation_html = '<nav class="scene-nav" aria-label="Jump to a scene">' + "\n".join(navigation) + '</nav>'
    if scene_count > 20:
        navigation_html = ('<input type="search" id="scene-search" aria-label="Find scenes" placeholder="Find a place, character, enemy, or story…">'
                           '<details><summary>Jump to a scene</summary>' + navigation_html + '</details>')
    if not motion_cards:
        document = re.sub(r'  <section id="motion".*?</section>', '', document, flags=re.S)
        document = document.replace('<a href="#motion">Videos</a>', '')
        document = document.replace('Play the videos with sound, then open any scene', 'Open any scene')
        document = document.replace(' &nbsp;·&nbsp; __CLIP_COUNT__ videos', '')
        document = document.replace('Scenes & Videos', 'Campaign Scenes')
        document = document.replace('Scenes &amp; motion', 'Campaign scenes')
    if report.get("scope") == "campaign":
        document = document.replace('Presentation candidate', 'Campaign work in progress')
        document = document.replace(
            'Explore the world, battles, menus, and story. Open any scene for a closer look or switch between its capture variants.',
            'Browse the painted locations, battle stages, cast, and story scenes. Some environment and story artwork is still in progress. Open any scene for a closer look or switch between its capture variants.')
        if (output.parent / "review/index.html").is_file():
            document = document.replace('<a href="#scenes">Scenes</a>',
                '<a href="../review/index.html">Original scenes &amp; videos</a><a href="#scenes">Campaign scenes</a>')
    for placeholder, replacement in {
        "__SCENE_COUNT__": str(scene_count), "__CAPTURE_COUNT__": str(capture_count),
        "__CLIP_COUNT__": str(len(motion_cards)), "__MOTION__": "\n".join(motion_cards),
        "__SCENE_NAVIGATION__": navigation_html, "__CARDS__": "\n".join(cards),
        "__SCENES_JSON__": json.dumps(scenes, ensure_ascii=False).replace("<", "\\u003c"),
    }.items():
        document = document.replace(placeholder, replacement)
    (output / "index.html").write_text(document, encoding="utf-8")


def build_motion(output: Path, cinematic: str | None = None) -> dict:
    if shutil.which("ffmpeg") is None:
        raise RuntimeError("motion review requires ffmpeg")
    with tempfile.TemporaryDirectory(prefix="kilix-review-", dir=output) as directory:
        root = Path(directory)
        command = [str(ROOT / "kilix-fantasy")]
        if cinematic:
            command += ["--cinematic-motion-capture", cinematic, directory]
        else:
            command += ["--review-motion-capture", directory]
        subprocess.run(command, cwd=ROOT, check=True)
        report = json.loads((root / "motion.json").read_text())
        expected_video = report["width"] * report["height"] * 4 * report["frames"]
        if (root / "motion-rgba.raw").stat().st_size != expected_video:
            raise ValueError("incomplete motion frame stream")
        if (root / "motion-s16le.raw").stat().st_size != report["audio_frames"] * 2:
            raise ValueError("incomplete motion audio stream")
        if report["frames"] / report["fps"] != report["audio_frames"] / report["sample_rate"]:
            raise ValueError("motion and sound durations disagree")
        report["clips"] = []
        clips = [(cinematic.removeprefix("cin."), 0, report["ticks"] // 60)] if cinematic else [
            ("gameplay", 0, 15), ("crown-unbound", 15, 8)]
        for slug, start, seconds in clips:
            destination = output / f"{slug}.mp4"
            encoded = root / destination.name
            subprocess.run([
                "ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y",
                "-f", "rawvideo", "-pixel_format", "rgba", "-video_size", "960x540",
                "-framerate", "30", "-i", str(root / "motion-rgba.raw"),
                "-f", "s16le", "-ar", "44100", "-ac", "1", "-i", str(root / "motion-s16le.raw"),
                "-ss", str(start), "-t", str(seconds),
                "-c:v", "libx264", "-threads", "2", "-preset", "medium", "-crf", "18",
                "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "128k",
                "-movflags", "+faststart", str(encoded),
            ], check=True)
            encoded.replace(destination)
            report["clips"].append({
                "file": destination.name, "start_seconds": start, "seconds": seconds,
                "sha256": hashlib.sha256(destination.read_bytes()).hexdigest(),
            })
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--captures", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--motion", action="store_true", help="include gameplay and story videos with game audio")
    parser.add_argument("--cinematic-motion", action="append", default=[], metavar="SCENE_ID",
                        help="include every page of this cinematic with game audio; repeat for more scenes")
    parser.add_argument("--page-only", action="store_true", help="refresh the page using the existing review.json and media")
    parser.add_argument("--campaign", action="store_true", help="build the expanded campaign presentation gallery")
    args = parser.parse_args()
    if args.page_only:
        if args.captures or args.motion or args.cinematic_motion or args.campaign:
            parser.error("--page-only uses the existing review report; no capture options are accepted")
        report = json.loads((args.output / "review.json").read_text())
        build_page(report, args.output)
        print(f"PASS review-page scenes={len(report['scenes'])} output={args.output / 'index.html'}")
        return
    if args.captures is None:
        parser.error("--captures is required unless --page-only is used")
    capture_report = json.loads((args.captures / "candidates.json").read_text())
    captures = capture_report["captures"]
    expected_kind = "campaign-presentation-candidates" if args.campaign else "proving-slice-candidates"
    if capture_report["kind"] != expected_kind:
        raise ValueError(f"expected {expected_kind} captures")
    args.output.mkdir(parents=True, exist_ok=True)
    images = args.output / "images"
    images.mkdir(exist_ok=True)
    previous_report = args.output / "review.json"
    previous = json.loads(previous_report.read_text()) if previous_report.is_file() else {}
    previous_rows = {(row["id"], row["variant"]): row
                     for rows in previous.get("scenes", {}).values() for row in rows}
    reused_count = 0
    groups: dict[str, list[dict]] = {}
    for capture in captures:
        source = args.captures / capture["file"]
        filename = source.with_suffix(".png").name
        destination = images / filename
        source_sha = hashlib.sha256(source.read_bytes()).hexdigest()
        prior = previous_rows.get((capture["id"], capture["variant"]), {})
        with Image.open(source) as loaded:
            if loaded.size != (capture["width"], capture["height"]):
                raise ValueError(f"capture dimensions differ: {source.name}")
            reuse = False
            if (destination.is_file() and prior.get("png") == "images/" + filename
                    and hashlib.sha256(destination.read_bytes()).hexdigest() == prior.get("sha256")):
                if prior.get("source_sha256") == source_sha:
                    reuse = True
                elif "source_sha256" not in prior:
                    # Upgrade an earlier gallery only after an exact pixel
                    # comparison; an informational render CRC is insufficient.
                    with Image.open(destination) as saved:
                        reuse = (saved.size == loaded.size and saved.mode == loaded.mode
                                 and saved.tobytes() == loaded.tobytes())
            if reuse:
                reused_count += 1
            else:
                temporary = destination.with_suffix(".tmp")
                loaded.save(temporary, format="PNG", compress_level=6)
                temporary.replace(destination)
        row = dict(capture, png="images/" + filename,
                   source_sha256=source_sha,
                   sha256=hashlib.sha256(destination.read_bytes()).hexdigest())
        groups.setdefault(capture["id"], []).append(row)
    expected_count = capture_report.get("scene_count") if args.campaign else 12
    if len(groups) != expected_count or not groups:
        raise ValueError("review capture scene count is incomplete")
    manifest_path = ROOT / "assets/graphics/manifest.json"
    manifest = json.loads(manifest_path.read_text())
    records = manifest["atlases"] + manifest["bitmaps"]
    counts = {state: sum(record["approval"]["state"] == state for record in records)
              for state in ["concept", "scaffold", "candidate", "approved"]}
    from native_enemy_catalog import boss_encounter_ids, load_documents
    campaign, _ = load_documents()
    enemy_names = [enemy["name"] for enemy in campaign["enemies"]]
    boss_names = [enemy_names[campaign["encounters"][encounter]["enemies"][0]] + " · boss"
                  for encounter in boss_encounter_ids(campaign)]
    report = {
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "binary_sha256": hashlib.sha256((ROOT / "kilix-fantasy").read_bytes()).hexdigest(),
        "graphics_manifest_sha256": hashlib.sha256(manifest_path.read_bytes()).hexdigest(),
        "graphics_states": counts, "human_approved": False,
        "scenes": groups,
        "field_identities": next(record["row_labels"] for record in manifest["atlases"]
                                 if record["id"] == "painted-characters"),
        "enemy_identities": enemy_names + boss_names + ["Missing creature sprite"],
        "scope": "campaign" if args.campaign else "proving-slice",
    }
    if args.motion:
        report["motion"] = build_motion(args.output)
    for cinematic in args.cinematic_motion:
        if re.fullmatch(r"cin\.[a-z0-9]+(?:-[a-z0-9]+)*", cinematic) is None:
            raise ValueError("invalid cinematic ID")
        capture = build_motion(args.output, cinematic)
        motion = report.setdefault("motion", {"clips": []})
        motion["clips"].extend(capture["clips"])
        motion.setdefault("cinematic_captures", []).append(capture)
    (args.output / "review.json").write_text(json.dumps(report, indent=2) + "\n")
    build_page(report, args.output)
    print(f"PASS review-gallery scenes={len(groups)} captures={len(captures)} reused={reused_count} approval=pending")


if __name__ == "__main__":
    main()
