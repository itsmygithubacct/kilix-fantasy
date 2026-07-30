#!/usr/bin/env python3
"""Freeze each enemy record to its record-specific native visual row."""

from __future__ import annotations

import argparse
import json

from native_enemy_catalog import (
    CAMPAIGN,
    ENEMY_RECORD_COUNT,
    load_documents,
    validate_campaign_sprite_rows,
)


def encoded(document: dict) -> str:
    return json.dumps(document, indent=2, ensure_ascii=False) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace the campaign sprite rows; otherwise verify them",
    )
    arguments = parser.parse_args()
    campaign, _scale = load_documents()
    if arguments.write:
        enemies = campaign.get("enemies")
        if not isinstance(enemies, list) or len(enemies) != ENEMY_RECORD_COUNT:
            raise ValueError("enemy catalog total differs")
        for index, enemy in enumerate(enemies):
            enemy["sprite"] = index
        CAMPAIGN.write_text(encoded(campaign), encoding="utf-8")
        print(
            f"WROTE {CAMPAIGN.name} "
            f"enemy-visual-rows={ENEMY_RECORD_COUNT}"
        )
        return 0
    validate_campaign_sprite_rows(campaign)
    print(
        f"PASS enemy-presentation-mapping "
        f"record-rows={ENEMY_RECORD_COUNT}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
