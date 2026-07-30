#!/usr/bin/env python3
"""Bind every encounter region to one stable native backdrop identity."""

from __future__ import annotations

import argparse
import json

from native_backdrop_catalog import (
    REGION_BACKDROP_COUNT,
    REGION_BACKDROP_START,
)
from native_enemy_catalog import CAMPAIGN, load_documents


def encoded(document: dict) -> str:
    return json.dumps(document, indent=2, ensure_ascii=False) + "\n"


def validate(campaign: dict) -> None:
    regions = campaign.get("encounter_regions")
    if not isinstance(regions, list) or len(regions) != REGION_BACKDROP_COUNT:
        raise ValueError("encounter-region catalog total differs")
    for index, region in enumerate(regions):
        expected = REGION_BACKDROP_START + index
        if region.get("backdrop") != expected:
            raise ValueError(
                f"encounter region {index} backdrop is "
                f"{region.get('backdrop')!r}; expected {expected}"
            )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace campaign backdrop bindings; otherwise verify them",
    )
    arguments = parser.parse_args()
    campaign, _scale = load_documents()
    if arguments.write:
        regions = campaign.get("encounter_regions")
        if (
            not isinstance(regions, list)
            or len(regions) != REGION_BACKDROP_COUNT
        ):
            raise ValueError("encounter-region catalog total differs")
        for index, region in enumerate(regions):
            region["backdrop"] = REGION_BACKDROP_START + index
        CAMPAIGN.write_text(encoded(campaign), encoding="utf-8")
        print(
            f"WROTE {CAMPAIGN.name} "
            f"region-backdrops={REGION_BACKDROP_COUNT}"
        )
        return 0
    validate(campaign)
    print(
        f"PASS backdrop-presentation-mapping "
        f"region-backdrops={REGION_BACKDROP_COUNT}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
