#!/usr/bin/env python3
"""Shared native field-environment kit and cell contract."""

from __future__ import annotations


KIT_LABELS = (
    "overworld-crowned",
    "overworld-overprint",
    "overworld-manyroad",
    "lumen-exterior",
    "bracken-exterior",
    "meridian-exterior",
    "mosswake-exterior",
    "bellweather-exterior",
    "emberstep-exterior",
    "blackwake-exterior",
    "orrery-exterior",
    "orchard-exterior",
    "parliament-exterior",
    "hearth-interior",
    "market-interior",
    "civic-interior",
    "workshop-interior",
    "sanctuary-interior",
    "rootglass-dungeon",
    "archive-dungeon",
    "crater-dungeon",
    "lantern-cut-dungeon",
    "registry-dungeon",
    "blackwake-dungeon",
    "parliament-dungeon",
    "orrery-dungeon",
    "orchard-dungeon",
    "last-atlas-dungeon",
    "reedmaze-dungeon",
    "meridian-dungeon",
    "cave-utility",
    "route-utility",
    "vault-utility",
    "service-utility",
    "skiff-special",
    "barge-special",
    "rootstrider-special",
    "starling-special",
)

KIT_COUNT = len(KIT_LABELS)

COLOR_FAMILY_LABELS = (
    "moss-green",
    "fen-green",
    "overprint-teal",
    "manyroad-sky",
    "warm-stone",
    "timber-hearth",
    "civic-slate",
    "vault-steel",
    "rootglass-cyan",
    "archive-violet",
    "orrery-indigo",
    "crater-ember",
    "hall-oxblood",
    "blackwake-ink",
    "survey-brass",
    "orchard-amber",
    "reed-marsh",
    "cave-umber",
    "sanctuary-ivory",
    "lantern-gold",
    "deep-water",
    "sky-pale",
)

# Spec 6.3 assigns a colour family per context and spec 8.5 forbids one
# ramp standing in for several places. Every kit names its family here so
# the assignment is explicit and reviewable instead of falling out of an
# index formula.
KIT_COLOR_FAMILIES = {
    "overworld-crowned": "moss-green",
    "overworld-overprint": "overprint-teal",
    "overworld-manyroad": "manyroad-sky",
    "lumen-exterior": "warm-stone",
    "bracken-exterior": "reed-marsh",
    "meridian-exterior": "survey-brass",
    "mosswake-exterior": "fen-green",
    "bellweather-exterior": "civic-slate",
    "emberstep-exterior": "crater-ember",
    "blackwake-exterior": "blackwake-ink",
    "orrery-exterior": "orrery-indigo",
    "orchard-exterior": "orchard-amber",
    "parliament-exterior": "hall-oxblood",
    "hearth-interior": "timber-hearth",
    "market-interior": "orchard-amber",
    "civic-interior": "civic-slate",
    "workshop-interior": "survey-brass",
    "sanctuary-interior": "sanctuary-ivory",
    "rootglass-dungeon": "rootglass-cyan",
    "archive-dungeon": "archive-violet",
    "crater-dungeon": "crater-ember",
    "lantern-cut-dungeon": "lantern-gold",
    "registry-dungeon": "archive-violet",
    "blackwake-dungeon": "blackwake-ink",
    "parliament-dungeon": "hall-oxblood",
    "orrery-dungeon": "orrery-indigo",
    "orchard-dungeon": "fen-green",
    "last-atlas-dungeon": "vault-steel",
    "reedmaze-dungeon": "reed-marsh",
    "meridian-dungeon": "survey-brass",
    "cave-utility": "cave-umber",
    "route-utility": "manyroad-sky",
    "vault-utility": "vault-steel",
    "service-utility": "civic-slate",
    "skiff-special": "deep-water",
    "barge-special": "deep-water",
    "rootstrider-special": "rootglass-cyan",
    "starling-special": "sky-pale",
}

if set(KIT_COLOR_FAMILIES) != set(KIT_LABELS):
    raise ValueError("kit colour families do not cover every environment kit")
if set(KIT_COLOR_FAMILIES.values()) - set(COLOR_FAMILY_LABELS):
    raise ValueError("a kit names a colour family that does not exist")

TILES_PER_KIT = 128
CELL_WIDTH = 16
CELL_HEIGHT = 16

GROUND_START = 0
GROUND_COUNT = 16
STRUCTURE_START = 16
STRUCTURE_COUNT = 16
ANIMATED_START = 32
ANIMATED_COUNT = 16
ENTRANCE_START = 48
ENTRANCE_COUNT = 16
DECORATION_START = 64
DECORATION_COUNT = 16
INTERACTION_START = 80
INTERACTION_COUNT = 16
OVERHEAD_START = 96
OVERHEAD_COUNT = 16
WEATHER_START = 112
WEATHER_COUNT = 16


def color_family_for_kit(kit: int) -> str:
    return KIT_COLOR_FAMILIES[KIT_LABELS[kit]]


def family_variation_for_kit(kit: int) -> int:
    """Rank of a kit inside its colour family, 0 for the first kit."""
    family = color_family_for_kit(kit)
    return sum(
        1
        for earlier in range(kit)
        if color_family_for_kit(earlier) == family
    )


def kit_for_zone(zone: int, world: int) -> int:
    if zone == 0:
        return max(0, min(2, world))
    major = (
        0,
        3,
        18,
        19,
        20,
        21,
        4,
        22,
        23,
        5,
        6,
        24,
        25,
        26,
        27,
        7,
        8,
    )
    if 0 < zone < len(major):
        return major[zone]
    if zone >= 17:
        cycle = (zone - 17) % 29
        return 9 + cycle if cycle < 4 else 13 + cycle - 4
    return 30
