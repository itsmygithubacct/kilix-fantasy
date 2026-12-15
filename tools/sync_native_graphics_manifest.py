#!/usr/bin/env python3
"""Synchronize generated native-graphics dimensions, labels, and hashes."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image

from native_enemy_catalog import (
    CELL_HEIGHT as ENEMY_CELL_HEIGHT,
    CELL_WIDTH as ENEMY_CELL_WIDTH,
    GRID_COLUMNS as ENEMY_GRID_COLUMNS,
    GRID_ROWS as ENEMY_GRID_ROWS,
    ROOT,
    load_documents,
    visual_labels,
)
from native_backdrop_catalog import (
    BACKDROP_COUNT,
    backdrop_catalog,
    generated_backdrop_catalog,
    generated_source_path,
    png_path as backdrop_png_path,
    ppm_path as backdrop_ppm_path,
)
from native_environment_catalog import (
    CELL_HEIGHT as ENVIRONMENT_CELL_HEIGHT,
    CELL_WIDTH as ENVIRONMENT_CELL_WIDTH,
    KIT_COUNT as ENVIRONMENT_KIT_COUNT,
    KIT_LABELS as ENVIRONMENT_KIT_LABELS,
    TILES_PER_KIT as ENVIRONMENT_TILES_PER_KIT,
)
from validate_native_graphics import (
    NATIVE_SOURCES,
    native_sources,
    PAINTED_ATLASES,
    RETIRED_ATLASES,
    carried_approval,
    default_approval,
    derive_visual_approval,
)


MANIFEST = ROOT / "assets" / "graphics" / "manifest.json"
SOURCE_MANIFEST = (
    ROOT / "assets" / "graphics" / "source-manifest.json"
)
# Authoring foot line for the archived 256x152 reductions. This is not the
# current renderer's actor baseline; retain existing per-record annotations.
DEFAULT_BACKDROP_GROUND_Y = 104


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def synchronize(document: dict) -> dict:
    campaign, scale = load_documents()
    labels = list(visual_labels(campaign, scale))
    atlases = document.get("atlases")
    if not isinstance(atlases, list):
        raise ValueError("graphics manifest atlas catalog is absent")
    previous_atlases = {
        record.get("id"): record.get("sha256")
        for record in atlases
        if isinstance(record, dict)
    }
    previous_bitmaps = {
        record.get("id"): record
        for record in document.get("bitmaps", [])
        if isinstance(record, dict)
    }
    records = {record.get("id"): record for record in atlases}
    if "enemies" not in records:
        raise ValueError("graphics manifest enemy atlas is absent")
    enemy = records["enemies"]
    path = ROOT / enemy["path"]
    with Image.open(path) as image:
        expected_size = (
            ENEMY_GRID_COLUMNS * ENEMY_CELL_WIDTH,
            ENEMY_GRID_ROWS * ENEMY_CELL_HEIGHT,
        )
        if image.size != expected_size:
            raise ValueError(
                f"enemy atlas is {image.width}x{image.height}; "
                f"expected {expected_size[0]}x{expected_size[1]}"
            )
    enemy["sha256"] = sha256(path)
    enemy["grid"] = {
        "columns": ENEMY_GRID_COLUMNS,
        "rows": ENEMY_GRID_ROWS,
        "width": expected_size[0],
        "height": expected_size[1],
        "cell_width": ENEMY_CELL_WIDTH,
        "cell_height": ENEMY_CELL_HEIGHT,
    }
    enemy["identity_labels"] = labels
    enemy.pop("row_labels", None)
    enemy["column_labels"] = [
        f"bank-{bank + 1}-{pose}"
        for bank in range(ENEMY_GRID_COLUMNS // 3)
        for pose in ("idle", "action", "hurt-or-defeated")
    ]
    enemy["native"] = {
        "width": ENEMY_CELL_WIDTH,
        "height": ENEMY_CELL_HEIGHT,
        "anchor_x": ENEMY_CELL_WIDTH // 2,
        "anchor_y": ENEMY_CELL_HEIGHT - 1,
        "palette_colors": 48,
        "binary_alpha": True,
    }
    enemy["prompt_brief"] = (
        "One hundred record-specific native enemy identities organized "
        "into 50 coherent families, 24 boss/set-piece composites, and one "
        "explicit missing-asset fallback, each with idle, action, and "
        "defeat poses."
    )
    if "environment" not in records:
        raise ValueError("graphics manifest environment atlas is absent")
    environment = records["environment"]
    environment_path = ROOT / environment["path"]
    environment_size = (
        ENVIRONMENT_TILES_PER_KIT * ENVIRONMENT_CELL_WIDTH,
        ENVIRONMENT_KIT_COUNT * ENVIRONMENT_CELL_HEIGHT,
    )
    with Image.open(environment_path) as image:
        if image.size != environment_size:
            raise ValueError(
                f"environment atlas is {image.width}x{image.height}; "
                f"expected {environment_size[0]}x{environment_size[1]}"
            )
    environment["sha256"] = sha256(environment_path)
    environment["grid"] = {
        "columns": ENVIRONMENT_TILES_PER_KIT,
        "rows": ENVIRONMENT_KIT_COUNT,
        "width": environment_size[0],
        "height": environment_size[1],
        "cell_width": ENVIRONMENT_CELL_WIDTH,
        "cell_height": ENVIRONMENT_CELL_HEIGHT,
    }
    environment["row_labels"] = list(ENVIRONMENT_KIT_LABELS)
    environment["column_labels"] = [
        (
            "ground" if column < 16
            else "structure" if column < 32
            else "animated" if column < 48
            else "entrance" if column < 64
            else "decoration" if column < 80
            else "interaction" if column < 96
            else "overhead" if column < 112
            else "weather"
        ) + f"-{column % 16 + 1:02d}"
        for column in range(ENVIRONMENT_TILES_PER_KIT)
    ]
    environment["native"] = {
        "width": ENVIRONMENT_CELL_WIDTH,
        "height": ENVIRONMENT_CELL_HEIGHT,
        "anchor_x": 0,
        "anchor_y": 0,
        "palette_colors": 8,
        "binary_alpha": True,
    }
    environment["alpha_required"] = True
    environment["prompt_brief"] = (
        "Thirty-eight native field kits and 4,864 exact 16x16 cells "
        "cover three overworlds, ten settlement exteriors, five interiors, "
        "twelve dungeons, four utilities, and four vehicle/special themes "
        "with animated, interaction, overhead, and weather banks."
    )
    for record in atlases:
        if record["id"] in PAINTED_ATLASES:
            continue
        if record["id"] in NATIVE_SOURCES:
            identifier = record["id"]
            record["sha256"] = sha256(ROOT / record["path"])
            record["native_sources"] = native_sources(identifier)
            if identifier == "items-effects":
                record["native"]["anchor_y"] = 12
            if (record.get("approval", {}).get("authoring") != "native-redraw" or
                    previous_atlases[identifier] != record["sha256"]):
                record["approval"] = default_approval("candidate", "native-redraw", True)
            continue
        record["approval"] = carried_approval(
            record.get("approval"),
            default_approval("scaffold", "procedural-repack",
                             record["id"] not in RETIRED_ATLASES),
            record.get("sha256") != previous_atlases.get(record.get("id")),
        )
        record["approval"]["runtime_loaded"] = record["id"] not in RETIRED_ATLASES
    bitmaps = document.get("bitmaps")
    if not isinstance(bitmaps, list):
        raise ValueError("graphics manifest bitmap catalog is absent")
    cinematics = [
        record
        for record in bitmaps
        if isinstance(record, dict)
        and isinstance(record.get("id"), str)
        and record["id"].startswith("cin.")
    ]
    for record in cinematics:
        record["approval"] = carried_approval(
            record.get("approval"),
            default_approval("concept", "reference-derivative", False),
            False,
        )
        record["approval"]["runtime_loaded"] = False
    generated = {
        asset["record_id"]: asset
        for asset in generated_backdrop_catalog()
    }
    backdrops = []
    for record in backdrop_catalog():
        png = backdrop_png_path(record)
        ppm = backdrop_ppm_path(record)
        with Image.open(png) as image:
            if image.size != (256, 152):
                raise ValueError(
                    f"{png.relative_to(ROOT)} is not 256x152"
                )
        previous = previous_bitmaps.get(record["id"], {})
        ground_y = previous.get("ground_y")
        if not isinstance(ground_y, int) or not 0 <= ground_y < 152:
            ground_y = DEFAULT_BACKDROP_GROUND_Y
        entry = {
            "id": record["id"],
            "png": png.relative_to(ROOT).as_posix(),
            "ppm": ppm.relative_to(ROOT).as_posix(),
            "width": 256,
            "height": 152,
            "ground_y": ground_y,
            "sha256_png": sha256(png),
            "sha256_ppm": sha256(ppm),
        }
        authoring = (
            "generated-source-reduction"
            if record["id"] in generated
            else "procedural-repack"
        )
        previous_approval = previous.get("approval")
        if (
            isinstance(previous_approval, dict)
            and previous_approval.get("authoring") != authoring
        ):
            previous_approval = None
        entry["approval"] = carried_approval(
            previous_approval,
            default_approval("scaffold", authoring, False),
            previous.get("sha256_png") != entry["sha256_png"],
        )
        entry["approval"]["runtime_loaded"] = False
        backdrops.append(entry)
    if len(backdrops) != BACKDROP_COUNT:
        raise ValueError("native backdrop manifest total differs")
    # This synchronizer owns only the legacy reductions and reference images.
    # Preserve painted bindings, their derivations and checksum-bound reviews.
    document["bitmaps"] = backdrops + cinematics + [
        record for record in bitmaps
        if str(record.get("id", "")).startswith("painted.")
    ]
    document["visual_approval"] = derive_visual_approval(
        atlases + document["bitmaps"]
    )
    return document


def synchronize_sources(document: dict) -> dict:
    assets = document.get("assets")
    if not isinstance(assets, list):
        raise ValueError("graphics source asset catalog is absent")
    backdrop_source = next(
        (
            record
            for record in assets
            if record.get("path") ==
                "assets/graphics/source/backdrops.png"
        ),
        None,
    )
    generated = {
        asset["record_id"]: asset
        for asset in generated_backdrop_catalog()
    }
    targets = []
    for record in backdrop_catalog():
        if record["id"] in generated:
            continue
        targets.extend(
            (
                backdrop_png_path(record).relative_to(ROOT).as_posix(),
                backdrop_ppm_path(record).relative_to(ROOT).as_posix(),
            )
        )
    insertion = (
        assets.index(backdrop_source)
        if backdrop_source is not None
        else 0
    )
    if targets:
        if backdrop_source is None:
            raise ValueError("graphics backdrop source record is absent")
        backdrop_source["used_by"] = targets
        insertion += 1
    elif backdrop_source is not None:
        assets.remove(backdrop_source)
    previous = {record["path"]: record for record in assets}

    def source_record(path: str, checksum: str, targets: list[str]) -> dict:
        # Revisions can derive from these masters too. Refresh the legacy
        # edges without deleting later lineage, prompts or painted consumers.
        record = dict(previous.get(path, {}))
        record.update(path=path, sha256=checksum)
        record["used_by"] = list(dict.fromkeys(record.get("used_by", []) + targets))
        return record

    generated_records = []
    for asset in generated.values():
        high = asset["high_resolution"]
        native = asset["native_candidate"]
        high_path = generated_source_path(asset, "high_resolution")
        native_path = generated_source_path(asset, "native_candidate")
        if sha256(high_path) != high["sha256"]:
            raise ValueError(
                f"{asset['record_id']} high-resolution checksum differs"
            )
        if sha256(native_path) != native["sha256"]:
            raise ValueError(
                f"{asset['record_id']} native candidate checksum differs"
            )
        generated_records.extend(
            (
                source_record(high["path"], high["sha256"], [native["path"]]),
                source_record(native["path"], native["sha256"],
                              [asset["runtime_png"], asset["runtime_ppm"]]),
            )
        )
    replacements = {record["path"]: record for record in generated_records}
    assets[:] = [replacements.pop(record["path"], record) for record in assets]
    assets[insertion:insertion] = replacements.values()
    return document


def encoded(document: dict) -> str:
    return json.dumps(document, indent=2, ensure_ascii=False) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace the graphics manifest; otherwise verify it",
    )
    arguments = parser.parse_args()
    current = json.loads(MANIFEST.read_text(encoding="utf-8"))
    current_sources = json.loads(
        SOURCE_MANIFEST.read_text(encoding="utf-8")
    )
    synchronized = synchronize(json.loads(json.dumps(current)))
    synchronized_sources = synchronize_sources(
        json.loads(json.dumps(current_sources))
    )
    expected = encoded(synchronized)
    expected_sources = encoded(synchronized_sources)
    if arguments.write:
        MANIFEST.write_text(expected, encoding="utf-8")
        SOURCE_MANIFEST.write_text(
            expected_sources, encoding="utf-8"
        )
        enemy = next(
            record
            for record in synchronized["atlases"]
            if record["id"] == "enemies"
        )
        print(
            "WROTE assets/graphics/manifest.json "
            f"enemy-grid={ENEMY_GRID_COLUMNS}x{ENEMY_GRID_ROWS} "
            f"identities={len(enemy['identity_labels'])} "
            f"environment-kits={ENVIRONMENT_KIT_COUNT} "
            f"backdrops={BACKDROP_COUNT}"
        )
        return 0
    if (
        MANIFEST.read_text(encoding="utf-8") != expected
        or SOURCE_MANIFEST.read_text(encoding="utf-8") !=
            expected_sources
    ):
        print(
            "graphics manifest is stale; run "
            "python3 tools/sync_native_graphics_manifest.py --write"
        )
        return 1
    enemy = next(
        record
        for record in synchronized["atlases"]
        if record["id"] == "enemies"
    )
    print(
        "PASS graphics-manifest "
        f"enemy-grid={ENEMY_GRID_COLUMNS}x{ENEMY_GRID_ROWS} "
        f"identities={len(enemy['identity_labels'])} "
        f"environment-kits={ENVIRONMENT_KIT_COUNT} "
        f"backdrops={BACKDROP_COUNT}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
