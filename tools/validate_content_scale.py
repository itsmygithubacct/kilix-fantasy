#!/usr/bin/env python3
"""Validate and report Kilix Fantasy's primary-profile content dashboard."""

from __future__ import annotations

import argparse
from collections import Counter
from datetime import date
import json
from pathlib import Path
import re
import sys
from typing import Any


GAME = "kilix-fantasy"
DATE = re.compile(r"20[0-9]{2}-[01][0-9]-[0-3][0-9]")
STABLE_ID = re.compile(r"[a-z][a-z0-9]*\.[a-z0-9]+(?:-[a-z0-9]+)*")
TARGETS = {
    "permanent_roster": 12,
    "temporary_guests_forms": 4,
    "world_regions_states": 2,
    "major_hubs": 10,
    "major_sites": 24,
    "minor_interiors": 80,
    "enemy_role_families": 20,
    "enemy_records": 100,
    "encounter_formations": 160,
    "weapons": 48,
    "defensive_gear": 72,
    "relics": 48,
    "goods": 80,
    "spells_arts": 48,
    "summons_mentors": 18,
    "shop_inventories": 30,
    "optional_sequences": 24,
}
SUBTARGETS = {
    "distinct_command_kits": 10,
    "boss_setpieces": 24,
    "multipart_phase_designs": 12,
}
INTERIOR_ROLES = {
    "shop": 30,
    "service": 11,
    "treasure": 6,
    "story": 33,
}


class ScaleError(ValueError):
    """The content dashboard is malformed or does not bind to the campaign."""


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ScaleError(message)


def require_object(
    value: Any, keys: set[str], label: str
) -> dict[str, Any]:
    require(isinstance(value, dict), f"{label} must be an object")
    require(set(value) == keys, f"{label} fields differ")
    return value


def require_id(value: Any, namespace: str, label: str) -> str:
    require(
        isinstance(value, str)
        and STABLE_ID.fullmatch(value) is not None
        and value.startswith(namespace + "."),
        f"{label} has an invalid ID",
    )
    return value


def validate_classification_entries(
    entries: Any,
    keys: set[str],
    namespace: str,
    label: str,
) -> list[dict[str, Any]]:
    require(isinstance(entries, list), f"{label} must be an array")
    result: list[dict[str, Any]] = []
    identifiers: set[str] = set()
    for index, raw in enumerate(entries):
        entry = require_object(raw, keys, f"{label} {index}")
        identifier = require_id(
            entry.get("id"), namespace, f"{label} {index}"
        )
        require(identifier not in identifiers, f"{label} IDs must be unique")
        identifiers.add(identifier)
        result.append(entry)
    return result


def validate_dashboard(
    dashboard: Any, campaign: Any, rules: Any
) -> dict[str, Any]:
    document = require_object(
        dashboard,
        {
            "schema_version",
            "game",
            "updated_at",
            "basis",
            "targets",
            "subtargets",
            "classifications",
        },
        "scale dashboard",
    )
    require(document["schema_version"] == 1, "scale schema must be 1")
    require(document["game"] == GAME, "scale game identity differs")
    require(
        isinstance(document["updated_at"], str)
        and DATE.fullmatch(document["updated_at"]) is not None,
        "scale updated_at must be an ISO date",
    )
    try:
        date.fromisoformat(document["updated_at"])
    except ValueError as exc:
        raise ScaleError("scale updated_at must be a valid date") from exc
    require(
        document["basis"] == "Primary-profile original content scale target",
        "scale basis differs",
    )
    require(document["targets"] == TARGETS, "scale targets differ")
    require(document["subtargets"] == SUBTARGETS, "scale subtargets differ")
    require(isinstance(campaign, dict), "campaign must be an object")
    require(campaign.get("schema_version") == 12, "campaign schema must be 12")
    require(campaign.get("campaign_id") == "kilix-fantasy-crystal-road",
            "campaign identity differs")
    require(isinstance(rules, dict), "rules must be an object")
    try:
        item_ids = rules["stable_ids"]["collections"]["item"]
        formation_ids = rules["stable_ids"]["collections"]["formation"]
    except (KeyError, TypeError) as exc:
        raise ScaleError("rules item or formation collection is absent") from exc
    require(isinstance(item_ids, list), "rules item collection must be an array")
    require(
        isinstance(formation_ids, list),
        "rules formation collection must be an array",
    )

    classifications = require_object(
        document["classifications"],
        {
            "hubs",
            "sites",
            "interiors",
            "enemy_families",
            "optional_sequences",
            "character_stories",
        },
        "scale classifications",
    )
    hubs = validate_classification_entries(
        classifications["hubs"], {"id", "zone"}, "hub", "hub"
    )
    sites = validate_classification_entries(
        classifications["sites"],
        {"id", "zone", "event"},
        "site",
        "site",
    )
    interiors = validate_classification_entries(
        classifications["interiors"],
        {"id", "zone", "anchor", "entrance", "exit", "role"},
        "interior",
        "interior",
    )
    families = validate_classification_entries(
        classifications["enemy_families"],
        {"id", "members", "role"},
        "family",
        "enemy family",
    )
    optional = validate_classification_entries(
        classifications["optional_sequences"],
        {"id", "event"},
        "optional",
        "optional sequence",
    )
    character_stories = validate_classification_entries(
        classifications["character_stories"],
        {"id", "member", "event", "completion", "art", "theme"},
        "sidequest",
        "character story",
    )

    zones = campaign.get("zones")
    events = campaign.get("events")
    enemies = campaign.get("enemies")
    encounters = campaign.get("encounters")
    roster = campaign.get("roster")
    forms = campaign.get("forms")
    gear = campaign.get("gear")
    spells = campaign.get("spells")
    commands = campaign.get("commands")
    summons = campaign.get("summons")
    services = campaign.get("services")
    shop = campaign.get("shop")
    worlds = campaign.get("world_states")
    interactions = campaign.get("map_interactions")
    regions = campaign.get("encounter_regions")
    scripts = campaign.get("scripts")
    campaign_character_stories = campaign.get("character_stories")
    for label, collection in (
        ("zones", zones),
        ("events", events),
        ("enemies", enemies),
        ("encounters", encounters),
        ("roster", roster),
        ("forms", forms),
        ("gear", gear),
        ("spells", spells),
        ("commands", commands),
        ("summons", summons),
        ("services", services),
        ("shop listings", shop),
        ("world states", worlds),
        ("map interactions", interactions),
        ("encounter regions", regions),
        ("scripts", scripts),
        ("character stories", campaign_character_stories),
    ):
        require(isinstance(collection, list), f"campaign {label} must be an array")

    zone_ids = {zone.get("id") for zone in zones if isinstance(zone, dict)}
    event_ids = {event.get("id") for event in events if isinstance(event, dict)}
    interaction_ids = {
        interaction.get("id")
        for interaction in interactions
        if isinstance(interaction, dict)
    }
    enemy_names = [
        enemy.get("name") for enemy in enemies if isinstance(enemy, dict)
    ]
    require(
        len(zone_ids) == len(zones)
        and all(isinstance(identifier, str) for identifier in zone_ids),
        "campaign zone IDs are absent or not unique",
    )
    require(
        len(event_ids) == len(events)
        and all(isinstance(identifier, str) for identifier in event_ids),
        "campaign event IDs are absent or not unique",
    )
    require(
        len(interaction_ids) == len(interactions)
        and all(
            isinstance(identifier, str)
            for identifier in interaction_ids
        ),
        "campaign interaction IDs are absent or not unique",
    )
    require(
        len(enemy_names) == len(enemies)
        and all(isinstance(name, str) for name in enemy_names)
        and len(set(enemy_names)) == len(enemies),
        "campaign enemy names are absent or not unique",
    )
    require(
        len({entry["zone"] for entry in hubs}) == len(hubs),
        "hub zones must be unique",
    )
    require(
        len({entry["event"] for entry in sites}) == len(sites),
        "site events must be unique",
    )
    require(
        len({entry["anchor"] for entry in interiors}) == len(interiors),
        "interior anchors must be unique",
    )
    require(
        len({entry["zone"] for entry in interiors}) == len(interiors),
        "interior zones must be unique",
    )
    require(
        len({entry["entrance"] for entry in interiors}) == len(interiors),
        "interior entrances must be unique",
    )
    require(
        len({entry["exit"] for entry in interiors}) == len(interiors),
        "interior exits must be unique",
    )
    require(
        Counter(entry["role"] for entry in interiors) == INTERIOR_ROLES,
        "interior role coverage differs",
    )
    require(
        len({entry["event"] for entry in optional}) == len(optional),
        "optional sequence events must be unique",
    )
    for entry in hubs:
        require(entry["zone"] in zone_ids, f"{entry['id']} references no zone")
    for entry in sites:
        require(entry["zone"] in zone_ids, f"{entry['id']} references no zone")
        require(entry["event"] in event_ids, f"{entry['id']} references no event")
    zone_by_id = {
        zone["id"]: zone for zone in zones if isinstance(zone, dict)
    }
    event_by_id = {
        event["id"]: event for event in events if isinstance(event, dict)
    }
    interaction_by_id = {
        interaction["id"]: interaction
        for interaction in interactions if isinstance(interaction, dict)
    }
    role_event_kinds = {
        "shop": {"shop"},
        "service": {"save_point", "service"},
        "treasure": {"chest"},
        "story": {"dialogue"},
    }
    interior_zone_ids = {
        identifier for identifier, zone in zone_by_id.items()
        if zone.get("kind") == "minor-interior"
    }
    require(
        len(interior_zone_ids) == len(interiors),
        "minor-interior zone catalog must match the dashboard exactly",
    )
    require(
        sum(
            1 for event in events
            if isinstance(event, dict)
            and isinstance(event.get("id"), str)
            and event["id"].startswith("event.interior-")
        ) == len(interiors),
        "interior event catalog must match the dashboard exactly",
    )
    require(
        sum(
            1 for interaction in interactions
            if isinstance(interaction, dict)
            and isinstance(interaction.get("id"), str)
            and (
                interaction["id"].startswith("interaction.enter-minor-")
                or interaction["id"].startswith("interaction.leave-minor-")
            )
        ) == len(interiors) * 2,
        "interior route catalog must match the dashboard exactly",
    )
    layout_signatures: list[set[tuple[str, ...]]] = [
        set() for _ in worlds
    ]
    for entry in interiors:
        slug = entry["id"].split(".", 1)[1]
        expected_zone = f"minor-{slug}"
        expected_anchor = f"event.interior-{slug}"
        expected_entrance = f"interaction.enter-{expected_zone}"
        expected_exit = f"interaction.leave-{expected_zone}"
        require(
            entry["zone"] == expected_zone
            and entry["anchor"] == expected_anchor
            and entry["entrance"] == expected_entrance
            and entry["exit"] == expected_exit,
            f"{entry['id']} stable interior bindings differ",
        )
        zone = zone_by_id.get(entry["zone"])
        anchor = event_by_id.get(entry["anchor"])
        entrance = interaction_by_id.get(entry["entrance"])
        exit_route = interaction_by_id.get(entry["exit"])
        require(
            zone is not None and zone.get("kind") == "minor-interior",
            f"{entry['id']} references no minor-interior zone",
        )
        require(
            anchor is not None
            and isinstance(anchor.get("zone"), int)
            and 0 <= anchor["zone"] < len(zones)
            and zones[anchor["zone"]]["id"] == entry["zone"]
            and anchor.get("kind") in role_event_kinds[entry["role"]],
            f"{entry['id']} anchor role or zone differs",
        )
        require(
            entrance is not None
            and entrance.get("kind") == "one-way"
            and entrance.get("worlds") == [
                "world.crowned", "world.overprint", "world.manyroad"
            ]
            and entrance.get("next_zone") == entry["zone"]
            and entrance.get("zone") not in interior_zone_ids,
            f"{entry['id']} entrance route differs",
        )
        require(
            exit_route is not None
            and exit_route.get("kind") == "one-way"
            and exit_route.get("worlds") == [
                "world.crowned", "world.overprint", "world.manyroad"
            ]
            and exit_route.get("zone") == entry["zone"]
            and exit_route.get("next_zone") == entrance.get("zone"),
            f"{entry['id']} exit route differs",
        )
        variants = zone.get("variants")
        require(
            isinstance(variants, list)
            and len(variants) == len(worlds)
            and all(
                isinstance(variant, dict)
                and variant.get("encounter_region") is None
                and isinstance(variant.get("rows"), list)
                for variant in variants
            ),
            f"{entry['id']} variant map contract differs",
        )
        for world_index, variant in enumerate(variants):
            signature = tuple(variant["rows"])
            require(
                signature not in layout_signatures[world_index],
                "minor-interior layouts must be distinct in every world",
            )
            layout_signatures[world_index].add(signature)
    require(
        interior_zone_ids == {entry["zone"] for entry in interiors},
        "minor-interior zones must all be classified",
    )
    for entry in optional:
        require(entry["event"] in event_ids, f"{entry['id']} references no event")
    permanent_ids = [
        member.get("id")
        for member in roster
        if isinstance(member, dict) and member.get("role") == "permanent"
    ]
    require(
        len(character_stories) == 12
        and [entry["member"] for entry in character_stories] ==
            permanent_ids,
        "character stories must cover every permanent member in order",
    )
    require(
        len({entry["event"] for entry in character_stories}) == 12
        and len({entry["completion"] for entry in character_stories}) == 12
        and len({entry["art"] for entry in character_stories}) == 12,
        "character story events, completion flags, and arts must be unique",
    )
    command_by_id = {
        command.get("id"): command
        for command in commands
        if isinstance(command, dict)
    }
    optional_events = {entry["event"] for entry in optional}
    require(
        all(
            entry["event"] in optional_events
            and entry["art"] in command_by_id
            and command_by_id[entry["art"]].get("behavior") == "direct"
            and isinstance(entry["theme"], str)
            and 12 <= len(entry["theme"]) <= 80
            for entry in character_stories
        ),
        "character stories must be optional, award direct arts, "
        "and have bounded themes",
    )
    permanent_by_id = {
        member.get("id"): member
        for member in roster
        if isinstance(member, dict) and member.get("role") == "permanent"
    }
    require(
        all(
            isinstance(
                permanent_by_id[entry["member"]].get("commands"), list
            )
            and permanent_by_id[entry["member"]]["commands"][-1:] ==
                [entry["art"]]
            and len(permanent_by_id[entry["member"]]["commands"]) == 2
            for entry in character_stories
        ),
        "character story arts must complete two-command permanent kits",
    )
    require(
        [
            {
                key: entry.get(key)
                for key in ("id", "member", "event", "completion", "art")
            }
            for entry in campaign_character_stories
            if isinstance(entry, dict)
        ] == [
            {
                key: entry[key]
                for key in ("id", "member", "event", "completion", "art")
            }
            for entry in character_stories
        ],
        "character story classifications differ from the campaign catalog",
    )
    event_by_id = {
        event.get("id"): event
        for event in events
        if isinstance(event, dict)
    }
    require(
        all(
            isinstance(event_by_id.get(entry["event"]), dict)
            and event_by_id[entry["event"]].get("kind") == "script"
            and event_by_id[entry["event"]].get("flag") ==
                entry["completion"]
            and event_by_id[entry["event"]].get("worlds") ==
                ["world.manyroad"]
            for entry in character_stories
        ),
        "character story event bindings are invalid",
    )

    classified_enemies: list[str] = []
    for family in families:
        members = family["members"]
        require(
            isinstance(members, list)
            and members
            and all(isinstance(member, str) for member in members)
            and len(members) == len(set(members)),
            f"{family['id']} members are invalid",
        )
        require(
            isinstance(family["role"], str)
            and 3 <= len(family["role"]) <= 64,
            f"{family['id']} role is invalid",
        )
        classified_enemies.extend(members)
    require(
        sorted(classified_enemies) == sorted(enemy_names)
        and len(classified_enemies) == len(set(classified_enemies)),
        "enemy families must classify every enemy exactly once",
    )
    referenced_enemies = {
        enemy
        for encounter in encounters
        if isinstance(encounter, dict)
        for enemy in encounter.get("enemies", [])
        if isinstance(enemy, int) and not isinstance(enemy, bool)
    }
    require(
        referenced_enemies == set(range(len(enemies))),
        "enemy records must all appear in authored encounters",
    )
    reachable_encounters = {
        encounter
        for region in regions
        if isinstance(region, dict)
        for encounter in region.get("encounters", [])
        if isinstance(encounter, int) and not isinstance(encounter, bool)
    }
    reachable_encounters.update(
        event["arg"]
        for event in events
        if (
            isinstance(event, dict)
            and event.get("kind") == "boss"
            and isinstance(event.get("arg"), int)
            and not isinstance(event["arg"], bool)
        )
    )
    reachable_encounters.update(
        instruction["args"][0]
        for script in scripts
        if isinstance(script, dict)
        for instruction in script.get("program", [])
        if (
            isinstance(instruction, dict)
            and instruction.get("op") == "battle"
            and isinstance(instruction.get("args"), list)
            and instruction["args"]
            and isinstance(instruction["args"][0], int)
            and not isinstance(instruction["args"][0], bool)
        )
    )
    require(
        reachable_encounters == set(range(len(encounters))),
        "encounter formations must all be reachable from regions or events",
    )
    require(
        len(formation_ids) == len(encounters),
        "stable formation IDs must cover every encounter exactly once",
    )
    require(
        formation_ids[-7:] == [
            "formation.reedmaze-flood-court",
            "formation.registry-drowned-appeal",
            "formation.blackwake-sounding-choir",
            "formation.meridian-ordinance-rain",
            "formation.rootward-canopy-vote",
            "formation.tideward-living-migration",
            "formation.skyward-starline-revision",
        ],
        "boss expansion stable formation bindings differ",
    )
    boss_encounters = [
        encounter
        for encounter in encounters
        if isinstance(encounter, dict) and encounter.get("boss") == 1
    ]
    boss_signatures = [
        (
            encounter.get("zone"),
            encounter.get("formation"),
            tuple(encounter.get("enemies", [])),
        )
        for encounter in boss_encounters
    ]
    require(
        len(boss_signatures) == len(set(boss_signatures)),
        "boss set-piece signatures must be unique",
    )
    require(
        all(
            encounter.get("escape") == "locked"
            and isinstance(encounter.get("objective"), dict)
            and encounter["objective"].get("kind") == "defeat-all"
            and isinstance(encounter.get("enemies"), list)
            and encounter["enemies"]
            for encounter in boss_encounters
        ),
        "boss set-pieces must be locked defeat-all encounters",
    )

    shop_services = [
        (index, service)
        for index, service in enumerate(services)
        if isinstance(service, dict) and service.get("kind") == "shop"
    ]
    shop_events = [
        event
        for event in events
        if isinstance(event, dict) and event.get("kind") == "shop"
    ]
    shop_event_services = [
        event.get("arg") for event in shop_events
    ]
    require(
        all(
            isinstance(service_index, int)
            and not isinstance(service_index, bool)
            for service_index in shop_event_services
        )
        and Counter(shop_event_services) == {
            index: 2 for index, _ in shop_services
        }
        and all(
            sum(
                1
                for event in shop_events
                if event["arg"] == service_index
                and zones[event["zone"]]["id"] in interior_zone_ids
            ) == 1
            for service_index, _ in shop_services
        ),
        "each shop inventory needs one hub event and one interior event",
    )
    covered_shop_slots: list[int] = []
    shop_ranges: set[tuple[int, int]] = set()
    for _, service in shop_services:
        start = service.get("shop_start")
        count = service.get("shop_count")
        require(
            isinstance(start, int)
            and not isinstance(start, bool)
            and isinstance(count, int)
            and not isinstance(count, bool)
            and start >= 0
            and count > 0
            and start + count <= len(shop),
            "shop inventory range is invalid",
        )
        shop_range = (start, count)
        require(
            shop_range not in shop_ranges,
            "shop inventory ranges must be unique",
        )
        shop_ranges.add(shop_range)
        covered_shop_slots.extend(range(start, start + count))
    require(
        sorted(covered_shop_slots) == list(range(len(shop))),
        "shop inventories must partition every listing exactly once",
    )
    service_by_index = dict(shop_services)
    require(
        all(
            isinstance(event.get("worlds"), list)
            and len(event["worlds"]) == 1
            and service_by_index[event["arg"]].get("worlds") ==
                event["worlds"]
            for event in shop_events
        ),
        "shop events must bind one matching world inventory",
    )
    world_ids = [
        world.get("id")
        for world in worlds
        if isinstance(world, dict)
    ]
    hub_zone_ids = {entry["zone"] for entry in hubs}
    shop_coverage = {
        (zones[event["zone"]]["id"], event["worlds"][0])
        for event in shop_events
        if (
            isinstance(event.get("zone"), int)
            and not isinstance(event["zone"], bool)
            and 0 <= event["zone"] < len(zones)
        )
    }
    require(
        {
            (zone_id, world_id)
            for zone_id in hub_zone_ids
            for world_id in world_ids
        }.issubset(shop_coverage),
        "shop network must cover every hub in every world",
    )

    permanent = [
        member for member in roster
        if isinstance(member, dict) and member.get("role") == "permanent"
    ]
    temporary = len(roster) - len(permanent) + len(forms)
    gear_slots = {
        slot: sum(
            1 for item in gear
            if isinstance(item, dict) and item.get("slot") == slot
        )
        for slot in ("weapon", "offhand", "head", "body", "relic")
    }
    metrics = {
        "permanent_roster": len(permanent),
        "temporary_guests_forms": temporary,
        "world_regions_states": len(worlds),
        "major_hubs": len(hubs),
        "major_sites": len(sites),
        "minor_interiors": len(interiors),
        "enemy_role_families": len(families),
        "enemy_records": len(enemies),
        "encounter_formations": len(encounters),
        "weapons": gear_slots["weapon"],
        "defensive_gear":
            gear_slots["offhand"] + gear_slots["head"] + gear_slots["body"],
        "relics": gear_slots["relic"],
        "goods": len(item_ids),
        "spells_arts": len(spells) + len(commands),
        "summons_mentors": len(summons),
        "shop_inventories": len(shop_services),
        "optional_sequences": len(optional),
        "character_stories": len(character_stories),
    }
    transform_enemies = {
        index
        for index, enemy in enumerate(enemies)
        if isinstance(enemy, dict)
        and "transform" in enemy.get("traits", [])
    }
    submetrics = {
        "distinct_command_kits": len({
            tuple(member.get("commands", [])) for member in permanent
        }),
        "boss_setpieces": sum(
            1 for encounter in encounters
            if isinstance(encounter, dict) and encounter.get("boss") == 1
        ),
        "multipart_phase_designs": sum(
            1 for encounter in encounters
            if isinstance(encounter, dict)
            and encounter.get("boss") == 1
            and (
                len(encounter.get("enemies", [])) > 1
                or any(
                    enemy in transform_enemies
                    for enemy in encounter.get("enemies", [])
                )
            )
        ),
    }
    met = sum(metrics[key] >= TARGETS[key] for key in TARGETS)
    subtargets_met = sum(
        submetrics[key] >= SUBTARGETS[key] for key in SUBTARGETS
    )
    return {
        "metrics": metrics,
        "targets": dict(TARGETS),
        "met": met,
        "total": len(TARGETS),
        "submetrics": submetrics,
        "subtargets": dict(SUBTARGETS),
        "subtargets_met": subtargets_met,
        "subtargets_total": len(SUBTARGETS),
    }


def load_json(path: Path) -> Any:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise ScaleError(f"cannot read {path}: {exc}") from exc
    except json.JSONDecodeError as exc:
        raise ScaleError(f"invalid JSON in {path}: {exc}") from exc


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("dashboard", type=Path)
    parser.add_argument("campaign", type=Path)
    parser.add_argument("rules", type=Path)
    parser.add_argument("--json", action="store_true", dest="as_json")
    parser.add_argument("--require-complete", action="store_true")
    args = parser.parse_args()
    try:
        report = validate_dashboard(
            load_json(args.dashboard),
            load_json(args.campaign),
            load_json(args.rules),
        )
    except ScaleError as exc:
        print(f"FAIL content-scale: {exc}", file=sys.stderr)
        return 1
    deficits = [
        key for key, target in report["targets"].items()
        if report["metrics"][key] < target
    ]
    subdeficits = [
        key for key, target in report["subtargets"].items()
        if report["submetrics"][key] < target
    ]
    if args.as_json:
        print(json.dumps(report, sort_keys=True))
    elif args.require_complete and (deficits or subdeficits):
        print(
            "FAIL content-scale: incomplete targets: "
            + ", ".join(deficits + subdeficits),
            file=sys.stderr,
        )
        return 1
    else:
        print(
            "PASS content-scale "
            f"targets={report['met']}/{report['total']} "
            f"subtargets={report['subtargets_met']}/"
            f"{report['subtargets_total']} "
            f"hubs={report['metrics']['major_hubs']}/"
            f"{report['targets']['major_hubs']} "
            f"sites={report['metrics']['major_sites']}/"
            f"{report['targets']['major_sites']} "
            f"enemies={report['metrics']['enemy_records']}/"
            f"{report['targets']['enemy_records']} "
            f"formations={report['metrics']['encounter_formations']}/"
            f"{report['targets']['encounter_formations']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
