#!/usr/bin/env python3
"""Shared native battle-backdrop catalog derived from campaign encounters."""

from __future__ import annotations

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
