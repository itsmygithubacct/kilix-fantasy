#!/usr/bin/env python3
"""Shared native battle-backdrop catalog derived from campaign encounters."""

from __future__ import annotations

import json
from pathlib import Path

from native_enemy_catalog import (
    BOSS_VISUAL_COUNT,
    ROOT,
    boss_encounter_ids,
    load_documents,
    slug,
)


CORE_BACKDROP_IDS = (
    "verdant-march",
    "rootglass-hollow",
    "sky-archive",
    "crown-crater",
)
CORE_BACKDROP_COUNT = len(CORE_BACKDROP_IDS)
REGION_BACKDROP_START = CORE_BACKDROP_COUNT
REGION_BACKDROP_COUNT = 32
BOSS_BACKDROP_START = REGION_BACKDROP_START + REGION_BACKDROP_COUNT
BOSS_BACKDROP_COUNT = BOSS_VISUAL_COUNT
BACKDROP_COUNT = BOSS_BACKDROP_START + BOSS_BACKDROP_COUNT

BACKDROP_ROOT = ROOT / "assets" / "graphics" / "bitmaps" / "backdrops"
GENERATED_BACKDROP_PROVENANCE = (
    ROOT
    / "assets"
    / "graphics"
    / "source"
    / "generated-backdrops"
    / "provenance.json"
)
GENERATED_BACKDROP_COUNT = 60


def backdrop_catalog() -> tuple[dict, ...]:
    campaign, _scale = load_documents()
    regions = campaign.get("encounter_regions")
    if not isinstance(regions, list) or len(regions) != REGION_BACKDROP_COUNT:
        raise ValueError("encounter-region backdrop total differs")
    records: list[dict] = []
    for index, identifier in enumerate(CORE_BACKDROP_IDS):
        records.append(
            {
                "id": identifier,
                "kind": "core",
                "source_index": index,
                "path_stem": identifier,
            }
        )
    for index, region in enumerate(regions):
        identifier = region.get("id")
        if not isinstance(identifier, str) or not identifier:
            raise ValueError(f"encounter region {index} has no ID")
        records.append(
            {
                "id": f"battle-{identifier}",
                "kind": "region",
                "source_index": index,
                "path_stem": f"region-{index:02d}-{slug(identifier)}",
                "region": region,
            }
        )
    enemies = campaign["enemies"]
    for ordinal, encounter_id in enumerate(boss_encounter_ids(campaign)):
        encounter = campaign["encounters"][encounter_id]
        names = [
            slug(enemies[enemy]["name"])
            for enemy in encounter["enemies"]
        ]
        records.append(
            {
                "id": f"battle-boss-{ordinal:02d}",
                "kind": "boss",
                "source_index": ordinal,
                "path_stem": (
                    f"boss-{ordinal:02d}-encounter-{encounter_id:03d}-"
                    + "-".join(names)
                ),
                "encounter_id": encounter_id,
                "encounter": encounter,
            }
        )
    if len(records) != BACKDROP_COUNT:
        raise ValueError("native battle-backdrop catalog total differs")
    ids = [record["id"] for record in records]
    paths = [record["path_stem"] for record in records]
    if len(set(ids)) != len(ids) or len(set(paths)) != len(paths):
        raise ValueError("native battle-backdrop identities are duplicated")
    return tuple(records)


def png_path(record: dict) -> Path:
    return BACKDROP_ROOT / f"{record['path_stem']}.png"


def ppm_path(record: dict) -> Path:
    return BACKDROP_ROOT / f"{record['path_stem']}.ppm"


def generated_backdrop_catalog() -> tuple[dict, ...]:
    """Load and validate the accepted generated-backdrop source catalog."""
    document = json.loads(
        GENERATED_BACKDROP_PROVENANCE.read_text(encoding="utf-8")
    )
    if (
        document.get("schema_version") != 1
        or document.get("game") != "kilix-fantasy"
    ):
        raise ValueError("generated-backdrop provenance identity differs")
    assets = document.get("assets")
    if (
        not isinstance(assets, list)
        or len(assets) != GENERATED_BACKDROP_COUNT
    ):
        raise ValueError("generated-backdrop source total differs")
    records = {record["id"]: record for record in backdrop_catalog()}
    generated = []
    seen = set()
    for asset in assets:
        if not isinstance(asset, dict):
            raise ValueError("generated-backdrop source record is invalid")
        record_id = asset.get("record_id")
        if (
            not isinstance(record_id, str)
            or record_id not in records
            or record_id in seen
        ):
            raise ValueError("generated-backdrop identity differs")
        record = records[record_id]
        if (
            asset.get("runtime_png")
            != png_path(record).relative_to(ROOT).as_posix()
            or asset.get("runtime_ppm")
            != ppm_path(record).relative_to(ROOT).as_posix()
        ):
            raise ValueError(
                f"{record_id} generated-backdrop runtime target differs"
            )
        seen.add(record_id)
        generated.append(asset)
    return tuple(generated)


def generated_source_path(asset: dict, variant: str) -> Path:
    """Resolve one declared generated source inside this repository."""
    record = asset.get(variant)
    if not isinstance(record, dict):
        raise ValueError(
            f"{asset.get('record_id')} has no {variant} source record"
        )
    path = record.get("path")
    if (
        not isinstance(path, str)
        or not path.startswith(
            "assets/graphics/source/generated-backdrops/"
        )
    ):
        raise ValueError("generated-backdrop source path is invalid")
    return ROOT / path
