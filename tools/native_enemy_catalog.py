#!/usr/bin/env python3
"""Shared enemy-presentation catalog derived from authored campaign data."""

from __future__ import annotations

import json
import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CAMPAIGN = ROOT / "content" / "campaign.json"
SCALE = ROOT / "content" / "scale.json"

POSE_COUNT = 3
IDENTITIES_PER_GRID_ROW = 5
GRID_COLUMNS = POSE_COUNT * IDENTITIES_PER_GRID_ROW
CELL_WIDTH = 96
CELL_HEIGHT = 112

ENEMY_RECORD_COUNT = 100
ENEMY_FAMILY_COUNT = 50
BOSS_VISUAL_COUNT = 24
BOSS_VISUAL_START = ENEMY_RECORD_COUNT
FALLBACK_VISUAL = BOSS_VISUAL_START + BOSS_VISUAL_COUNT
VISUAL_IDENTITY_COUNT = FALLBACK_VISUAL + 1
GRID_ROWS = (
    VISUAL_IDENTITY_COUNT + IDENTITIES_PER_GRID_ROW - 1
) // IDENTITIES_PER_GRID_ROW

# ---------------------------------------------------------------------------
# Painted presentation profile
# ---------------------------------------------------------------------------
# PAINTED_PRESENTATION_PARITY.md section 5.2: an ordinary enemy is displayed at
# 136x68 and a set-piece composite may run up to 204x102, which is how Kilix
# Land already draws this bestiary.  The painted sheet therefore stores every
# creature in one 204x112 cell -- wide enough for the largest composite, tall
# enough that a raised attack pose is never clipped -- and the runtime trims
# each cell to its own content, so storage padding never reaches the screen.
PAINTED_CELL_WIDTH = 204
PAINTED_CELL_HEIGHT = 112
# The display box an ordinary painted creature's RESTING silhouette is fitted
# to, and the larger box a set-piece composite is allowed.
PAINTED_ORDINARY_BOX = (136, 68)
PAINTED_SETPIECE_BOX = (204, 102)
# Which visual identities the painted sheet covers, ascending.  The painted
# atlas stores them in exactly this order, one row per identity and one column
# per pose, and src/graphics.c carries the same table so the runtime can map a
# visual identity onto its painted row.  Nine authored Kilix Land creatures
# cover twelve identities: the proving-slice ordinary battle, the Crowned Wyrm
# set piece and its three targets, and the highest-traffic encounter records.
PAINTED_IDENTITIES = (6, 7, 8, 35, 36, 37, 38, 39, 46, 47, 48, 101)
PAINTED_IDENTITY_COUNT = len(PAINTED_IDENTITIES)


def slug(value: str) -> str:
    result = re.sub(r"[^a-z0-9]+", "-", value.casefold()).strip("-")
    if not result:
        raise ValueError("enemy presentation label is empty")
    return result


def load_documents() -> tuple[dict, dict]:
    campaign = json.loads(CAMPAIGN.read_text(encoding="utf-8"))
    scale = json.loads(SCALE.read_text(encoding="utf-8"))
    return campaign, scale


def family_rows(campaign: dict, scale: dict) -> tuple[int, ...]:
    enemies = campaign.get("enemies")
    families = scale.get("classifications", {}).get("enemy_families")
    if (
        not isinstance(enemies, list)
        or len(enemies) != ENEMY_RECORD_COUNT
        or not isinstance(families, list)
        or len(families) != ENEMY_FAMILY_COUNT
    ):
        raise ValueError("enemy presentation catalog totals differ")
    enemy_names = [enemy.get("name") for enemy in enemies]
    if (
        any(not isinstance(name, str) or not name for name in enemy_names)
        or len(set(enemy_names)) != len(enemy_names)
    ):
        raise ValueError("enemy names are absent or duplicated")
    rows: dict[str, int] = {}
    for family_index, family in enumerate(families):
        members = family.get("members")
        if (
            not isinstance(members, list)
            or not members
            or any(not isinstance(name, str) for name in members)
        ):
            raise ValueError(
                f"enemy family {family_index} has invalid members"
            )
        for name in members:
            if name in rows:
                raise ValueError(f"enemy {name!r} belongs to two families")
            rows[name] = family_index
    if set(rows) != set(enemy_names):
        raise ValueError("enemy families do not exactly cover the catalog")
    return tuple(rows[name] for name in enemy_names)


def boss_encounter_ids(campaign: dict) -> tuple[int, ...]:
    encounters = campaign.get("encounters")
    if not isinstance(encounters, list):
        raise ValueError("encounter catalog is absent")
    result = tuple(
        index
        for index, encounter in enumerate(encounters)
        if isinstance(encounter, dict) and encounter.get("boss") == 1
    )
    if len(result) != BOSS_VISUAL_COUNT:
        raise ValueError("boss presentation catalog total differs")
    return result


def visual_labels(campaign: dict, scale: dict) -> tuple[str, ...]:
    enemies = campaign["enemies"]
    labels = [
        f"enemy-{index:03d}-{slug(enemy['name'])}"
        for index, enemy in enumerate(enemies)
    ]
    for ordinal, encounter_id in enumerate(boss_encounter_ids(campaign)):
        encounter = campaign["encounters"][encounter_id]
        names = [
            slug(enemies[index]["name"])
            for index in encounter["enemies"]
        ]
        labels.append(
            f"boss-{ordinal:02d}-encounter-{encounter_id:03d}-"
            + "-".join(names)
        )
    labels.append("missing-enemy-fallback")
    if len(labels) != VISUAL_IDENTITY_COUNT or len(set(labels)) != len(labels):
        raise ValueError("enemy visual identity labels are invalid")
    family_rows(campaign, scale)
    return tuple(labels)


def pose_cell(identity: int, pose: int) -> tuple[int, int]:
    if not 0 <= identity < VISUAL_IDENTITY_COUNT:
        raise ValueError(f"enemy visual identity {identity} is invalid")
    if not 0 <= pose < POSE_COUNT:
        raise ValueError(f"enemy pose {pose} is invalid")
    return (
        (identity % IDENTITIES_PER_GRID_ROW) * POSE_COUNT + pose,
        identity // IDENTITIES_PER_GRID_ROW,
    )


def validate_campaign_sprite_rows(campaign: dict) -> None:
    enemies = campaign.get("enemies")
    if not isinstance(enemies, list) or len(enemies) != ENEMY_RECORD_COUNT:
        raise ValueError("enemy catalog total differs")
    for index, enemy in enumerate(enemies):
        if enemy.get("sprite") != index:
            raise ValueError(
                f"enemy {index} sprite is {enemy.get('sprite')!r}; "
                f"expected record-specific row {index}"
            )
