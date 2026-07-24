#!/usr/bin/env python3
"""Validate and compile Kilix Fantasy's authored campaign into C data."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile

WIDTH = 20
HEIGHT = 12
MAX_ENEMIES = 3
MAX_INVENTORY_ITEMS = 4
MAX_GEAR = 9
MAX_SHOP_SLOTS = 4
MAX_AI_PATTERN = 4
MAX_U32 = (1 << 32) - 1
EVENT_KINDS = {
    "dialogue": "FANTASY_EVENT_DIALOGUE",
    "transition": "FANTASY_EVENT_TRANSITION",
    "shop": "FANTASY_EVENT_SHOP",
    "save_point": "FANTASY_EVENT_SAVE_POINT",
    "boss": "FANTASY_EVENT_BOSS",
    "vehicle": "FANTASY_EVENT_VEHICLE",
    "chest": "FANTASY_EVENT_CHEST",
    "cutscene": "FANTASY_EVENT_CUTSCENE",
}
ELEMENTS = {
    "none": "FANTASY_ELEMENT_NONE",
    "fire": "FANTASY_ELEMENT_FIRE",
    "ice": "FANTASY_ELEMENT_ICE",
    "lightning": "FANTASY_ELEMENT_LIGHTNING",
    "water": "FANTASY_ELEMENT_WATER",
    "earth": "FANTASY_ELEMENT_EARTH",
    "wind": "FANTASY_ELEMENT_WIND",
    "holy": "FANTASY_ELEMENT_HOLY",
    "shadow": "FANTASY_ELEMENT_SHADOW",
}
STATUSES = {
    "ko": "FANTASY_STATUS_KO",
    "poison": "FANTASY_STATUS_POISON",
    "silence": "FANTASY_STATUS_SILENCE",
    "blind": "FANTASY_STATUS_BLIND",
    "sleep": "FANTASY_STATUS_SLEEP",
    "confusion": "FANTASY_STATUS_CONFUSION",
    "berserk": "FANTASY_STATUS_BERSERK",
    "charm": "FANTASY_STATUS_CHARM",
    "haste": "FANTASY_STATUS_HASTE",
    "slow": "FANTASY_STATUS_SLOW",
    "stop": "FANTASY_STATUS_STOP",
    "reflect": "FANTASY_STATUS_REFLECT",
    "regen": "FANTASY_STATUS_REGEN",
    "sap": "FANTASY_STATUS_SAP",
    "float": "FANTASY_STATUS_FLOAT",
    "doom": "FANTASY_STATUS_DOOM",
    "vanish": "FANTASY_STATUS_VANISH",
}
ENEMY_TRAITS = {
    "counter": "FANTASY_TRAIT_COUNTER",
    "final-action": "FANTASY_TRAIT_FINAL_ACTION",
    "transform": "FANTASY_TRAIT_TRANSFORM",
    "spawn-add": "FANTASY_TRAIT_SPAWN_ADD",
}
FORMATIONS = {
    "normal": "FANTASY_FORMATION_NORMAL",
    "preemptive": "FANTASY_FORMATION_PREEMPTIVE",
    "back": "FANTASY_FORMATION_BACK",
    "pincer": "FANTASY_FORMATION_PINCER",
    "side": "FANTASY_FORMATION_SIDE",
}
OBJECTIVES = {
    "defeat-all": "FANTASY_OBJECTIVE_DEFEAT_ALL",
    "survive": "FANTASY_OBJECTIVE_SURVIVE",
    "protect": "FANTASY_OBJECTIVE_PROTECT",
    "scripted": "FANTASY_OBJECTIVE_SCRIPTED",
}
CINEMATIC_ID = re.compile(r"cin\.[a-z0-9]+(?:-[a-z0-9]+)*")


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"campaign validation failed: {message}")


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def is_integer(value: object) -> bool:
    """JSON booleans are not valid campaign integers."""
    return type(value) is int


def valid_text(value: object, maximum: int) -> bool:
    return (
        isinstance(value, str)
        and 0 < len(value) <= maximum
        and all(ord(character) >= 32 and ord(character) != 127 for character in value)
    )


def load_campaign(path: Path) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(str(exc))
    if not isinstance(data, dict):
        fail("root must be an object")
    if not is_integer(data.get("schema_version")) or data["schema_version"] != 3:
        fail("schema_version must be 3")
    campaign_id = data.get("campaign_id")
    if not isinstance(campaign_id, str) or not re.fullmatch(r"[a-z0-9-]+", campaign_id):
        fail("campaign_id must be a lowercase slug")
    zones = data.get("zones")
    if not isinstance(zones, list) or not 2 <= len(zones) <= 16:
        fail("zones must contain 2..16 entries")
    zone_ids: set[str] = set()
    for index, zone in enumerate(zones):
        if not isinstance(zone, dict):
            fail(f"zone {index} must be an object")
        zone_id = zone.get("id", "")
        if (not isinstance(zone_id, str) or
                not re.fullmatch(r"[a-z0-9-]+", zone_id) or zone_id in zone_ids):
            fail(f"zone {index} has an invalid or duplicate id")
        zone_ids.add(zone_id)
        if not valid_text(zone.get("name"), 48) or not valid_text(zone.get("kind"), 24):
            fail(f"zone {zone_id} needs a bounded printable name and kind")
        rows = zone.get("rows")
        if not isinstance(rows, list) or len(rows) != HEIGHT:
            fail(f"zone {zone_id} must have {HEIGHT} rows")
        for row in rows:
            if not isinstance(row, str) or len(row) != WIDTH:
                fail(f"zone {zone_id} rows must be {WIDTH} characters")
            if any(tile not in "#.~NSCV!B>" for tile in row):
                fail(f"zone {zone_id} contains an unknown tile")
        if not is_integer(zone.get("encounter_stride")) or not 0 <= zone["encounter_stride"] <= 10000:
            fail(f"zone {zone_id} encounter_stride is invalid")
    start = data.get("start", {})
    if not isinstance(start, dict) or not all(is_integer(start.get(key)) for key in ("zone", "x", "y")):
        fail("start is invalid")
    if not 0 <= start["zone"] < len(zones):
        fail("start zone is invalid")
    if not 0 <= start["x"] < WIDTH or not 0 <= start["y"] < HEIGHT:
        fail("start position is outside its zone")
    if zones[start["zone"]]["rows"][start["y"]][start["x"]] in "#~":
        fail("start tile is blocked")

    enemies = data.get("enemies")
    if not isinstance(enemies, list) or not enemies:
        fail("at least one enemy is required")
    for index, enemy in enumerate(enemies):
        if not isinstance(enemy, dict):
            fail(f"enemy {index} must be an object")
        if not valid_text(enemy.get("name"), 48):
            fail(f"enemy {index} needs a name")
        if not is_integer(enemy.get("hp")) or not 1 <= enemy["hp"] <= 100000:
            fail(f"enemy {index} field hp is invalid")
        if not is_integer(enemy.get("level")) or not 1 <= enemy["level"] <= 99:
            fail(f"enemy {index} field level is invalid")
        for field in ("attack", "defense", "magic_defense", "xp", "gil"):
            if not is_integer(enemy.get(field)) or not 0 <= enemy[field] <= 100000:
                fail(f"enemy {index} field {field} is invalid")
        if not is_integer(enemy.get("ai")) or not 0 <= enemy["ai"] <= MAX_AI_PATTERN:
            fail(f"enemy {index} field ai is invalid")
        element = enemy.get("element")
        weakness = enemy.get("weakness")
        if (not isinstance(element, str) or not isinstance(weakness, str) or
                element not in ELEMENTS or weakness not in ELEMENTS):
            fail(f"enemy {index} element is invalid")
        for field in ("resists", "immune", "absorbs"):
            values = enemy.get(field)
            if (
                not isinstance(values, list)
                or any(
                    not isinstance(value, str)
                    or value == "none"
                    or value not in ELEMENTS
                    for value in values
                )
                or len(values) != len(set(values))
            ):
                fail(f"enemy {index} field {field} is invalid")
        affinity_values = (
            ([] if weakness == "none" else [weakness])
            + enemy["resists"]
            + enemy["immune"]
            + enemy["absorbs"]
        )
        if len(affinity_values) != len(set(affinity_values)):
            fail(f"enemy {index} element affinities overlap")
        immunities = enemy.get("status_immunities")
        if (
            not isinstance(immunities, list)
            or any(
                not isinstance(value, str) or value not in STATUSES
                for value in immunities
            )
            or len(immunities) != len(set(immunities))
        ):
            fail(f"enemy {index} status immunities are invalid")
        traits = enemy.get("traits")
        if (
            not isinstance(traits, list)
            or any(
                not isinstance(value, str) or value not in ENEMY_TRAITS
                for value in traits
            )
            or len(traits) != len(set(traits))
        ):
            fail(f"enemy {index} traits are invalid")
        if "spawn-add" in traits and "transform" not in traits:
            fail(f"enemy {index} spawn-add trait requires transform")

    encounters = data.get("encounters")
    if not isinstance(encounters, list) or not encounters:
        fail("at least one encounter is required")
    cinematic_hooks: set[str] = set()
    for index, encounter in enumerate(encounters):
        if not isinstance(encounter, dict):
            fail(f"encounter {index} must be an object")
        formation = encounter.get("enemies")
        if not isinstance(formation, list) or not 1 <= len(formation) <= MAX_ENEMIES:
            fail(f"encounter {index} formation size is invalid")
        if not is_integer(encounter.get("zone")) or not 0 <= encounter["zone"] < len(zones):
            fail(f"encounter {index} zone is invalid")
        if not is_integer(encounter.get("boss")) or encounter["boss"] not in (0, 1):
            fail(f"encounter {index} boss marker is invalid")
        if any(not is_integer(enemy) or not 0 <= enemy < len(enemies) for enemy in formation):
            fail(f"encounter {index} references an unknown enemy")
        formation_kind = encounter.get("formation")
        if (
            not isinstance(formation_kind, str)
            or formation_kind not in FORMATIONS
        ):
            fail(f"encounter {index} formation type is invalid")
        objective = encounter.get("objective")
        if (
            not isinstance(objective, dict)
            or set(objective) != {"kind", "value", "target"}
            or not isinstance(objective.get("kind"), str)
            or objective["kind"] not in OBJECTIVES
            or not is_integer(objective.get("value"))
            or not 0 <= objective["value"] <= 1000000
            or not is_integer(objective.get("target"))
            or not -1 <= objective["target"] < MAX_ENEMIES
        ):
            fail(f"encounter {index} objective is invalid")
        if (
            objective["kind"] == "survive"
            and objective["value"] < 1
        ):
            fail(f"encounter {index} survive objective needs a duration")
        if (
            objective["kind"] == "protect"
            and not 0 <= objective["target"] < len(formation)
        ):
            fail(f"encounter {index} protect objective needs a target")
        if (
            objective["kind"] == "protect"
            and objective["value"] != 0
        ):
            fail(f"encounter {index} protect objective value must be zero")
        if (
            objective["kind"] == "scripted"
            and not 0 <= objective["value"] < 32
        ):
            fail(f"encounter {index} scripted objective needs a flag bit")
        if (
            objective["kind"] in {"defeat-all", "survive", "scripted"}
            and objective["target"] != -1
        ):
            fail(f"encounter {index} objective target is not applicable")
        if (
            objective["kind"] == "defeat-all"
            and objective["value"] != 0
        ):
            fail(f"encounter {index} defeat-all objective value must be zero")
        if encounter.get("escape") not in ("normal", "locked"):
            fail(f"encounter {index} escape policy is invalid")
        if encounter["boss"] == 1 and encounter["escape"] != "locked":
            fail(f"encounter {index} boss escape policy must be locked")
        cinematic = encounter.get("on_complete_cinematic")
        if cinematic is not None:
            if (
                not isinstance(cinematic, str)
                or CINEMATIC_ID.fullmatch(cinematic) is None
                or cinematic in cinematic_hooks
            ):
                fail(f"encounter {index} cinematic hook is invalid or duplicated")
            if encounter["boss"] != 1:
                fail(f"encounter {index} cinematic hook requires a boss")
            cinematic_hooks.add(cinematic)
    if {encounter["formation"] for encounter in encounters} != set(FORMATIONS):
        fail("campaign must exercise every formation type")
    if {
        encounter["objective"]["kind"] for encounter in encounters
    } != set(OBJECTIVES):
        fail("campaign must exercise every objective type")
    affinity_outcomes = {
        field
        for enemy in enemies
        for field in ("resists", "immune", "absorbs")
        if enemy[field]
    }
    if affinity_outcomes != {"resists", "immune", "absorbs"}:
        fail("campaign must exercise resist, immune, and absorb affinities")

    events = data.get("events")
    if not isinstance(events, list) or not events:
        fail("at least one event is required")
    positions: set[tuple[int, int, int]] = set()
    event_flags: set[int] = set()
    produced_flags = 0
    required_tiles = {
        "dialogue": "N",
        "transition": ">",
        "shop": "S",
        "save_point": "C",
        "boss": "B",
        "vehicle": "V",
        "chest": "!",
        "cutscene": "N",
    }
    for index, event in enumerate(events):
        if not isinstance(event, dict):
            fail(f"event {index} must be an object")
        zone = event.get("zone")
        x = event.get("x")
        y = event.get("y")
        if not all(is_integer(value) for value in (zone, x, y)):
            fail(f"event {index} position is invalid")
        if not 0 <= zone < len(zones) or not 0 <= x < WIDTH or not 0 <= y < HEIGHT:
            fail(f"event {index} is outside its zone")
        position = (zone, x, y)
        if position in positions:
            fail(f"duplicate event position {position}")
        positions.add(position)
        if not isinstance(event.get("kind"), str) or event["kind"] not in EVENT_KINDS:
            fail(f"event {index} kind is invalid")
        lines = event.get("lines")
        if (not isinstance(lines, list) or len(lines) != 3 or
                any(not isinstance(line, str) or len(line) > 94 or
                    any(ord(character) < 32 or ord(character) == 127 for character in line)
                    for line in lines)):
            fail(f"event {index} must contain three <=94 character lines")
        for field in ("arg", "flag", "requires", "next_zone", "next_x", "next_y"):
            if not is_integer(event.get(field)):
                fail(f"event {index} field {field} is invalid")
        if not 0 <= event["flag"] <= MAX_U32 or not 0 <= event["requires"] <= MAX_U32:
            fail(f"event {index} flag mask is invalid")
        if event["flag"] != 0:
            if event["flag"] & (event["flag"] - 1) or event["flag"] in event_flags:
                fail(f"event {index} completion flag must be a unique single bit")
            event_flags.add(event["flag"])
            produced_flags |= event["flag"]
        kind = event["kind"]
        if kind == "boss":
            if not 0 <= event["arg"] < len(encounters) or encounters[event["arg"]]["boss"] != 1:
                fail(f"event {index} boss encounter is invalid")
        elif kind == "shop" and event["arg"] != 0:
            fail(f"event {index} shop id is invalid")
        elif kind == "chest" and not 0 <= event["arg"] < MAX_INVENTORY_ITEMS:
            fail(f"event {index} chest item is invalid")
        if kind == "transition":
            next_zone = event["next_zone"]
            next_x = event["next_x"]
            next_y = event["next_y"]
            if not 0 <= next_zone < len(zones):
                fail(f"event {index} transition zone is invalid")
            if not 0 <= next_x < WIDTH or not 0 <= next_y < HEIGHT:
                fail(f"event {index} transition destination is outside its zone")
            if zones[next_zone]["rows"][next_y][next_x] in "#~":
                fail(f"event {index} transition destination is blocked")
        if zones[zone]["rows"][y][x] in "#~":
            fail(f"event {index} anchor is blocked")
        symbol = required_tiles[kind]
        symbol_nearby = any(
            0 <= x + dx < WIDTH
            and 0 <= y + dy < HEIGHT
            and zones[zone]["rows"][y + dy][x + dx] == symbol
            for dx, dy in ((0, 0), (-1, 0), (1, 0), (0, -1), (0, 1))
        )
        if not symbol_nearby:
            fail(f"event {index} has no nearby {kind} map symbol")

    for index, event in enumerate(events):
        if event["requires"] & ~produced_flags:
            fail(f"event {index} requires a flag no event produces")

    zone_entries: dict[int, set[tuple[int, int]]] = {
        start["zone"]: {(start["x"], start["y"])}
    }
    for event in events:
        if event["kind"] == "transition":
            zone_entries.setdefault(event["next_zone"], set()).add(
                (event["next_x"], event["next_y"])
            )
    for zone_index, zone in enumerate(zones):
        frontier = list(zone_entries.get(zone_index, set()))
        reachable = set(frontier)
        while frontier:
            current_x, current_y = frontier.pop()
            for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                position = (current_x + dx, current_y + dy)
                next_x, next_y = position
                if (position in reachable or not 0 <= next_x < WIDTH or not 0 <= next_y < HEIGHT):
                    continue
                if zone["rows"][next_y][next_x] == "#":
                    continue
                reachable.add(position)
                frontier.append(position)
        for event_index, event in enumerate(events):
            if (event["zone"] == zone_index and (event["x"], event["y"]) not in reachable):
                fail(f"event {event_index} is unreachable from every zone entry")

    accessible_zones = {start["zone"]}
    attainable_flags = 0
    changed = True
    while changed:
        changed = False
        for event in events:
            if (event["zone"] not in accessible_zones or
                    event["requires"] & ~attainable_flags):
                continue
            if event["kind"] == "transition" and event["next_zone"] not in accessible_zones:
                accessible_zones.add(event["next_zone"])
                changed = True
            new_flags = attainable_flags | event["flag"]
            if new_flags != attainable_flags:
                attainable_flags = new_flags
                changed = True
    for event_index, event in enumerate(events):
        if (event["zone"] not in accessible_zones or
                event["requires"] & ~attainable_flags):
            fail(f"event {event_index} is gated behind an unattainable campaign path")

    shop = data.get("shop")
    if not isinstance(shop, list) or not 1 <= len(shop) <= MAX_SHOP_SLOTS:
        fail(f"shop must contain 1..{MAX_SHOP_SLOTS} slots")
    for index, entry in enumerate(shop):
        if not isinstance(entry, dict):
            fail(f"shop slot {index} must be an object")
        if not valid_text(entry.get("name"), 32):
            fail(f"shop slot {index} has no name")
        if not is_integer(entry.get("price")) or not 1 <= entry["price"] <= 100000:
            fail(f"shop slot {index} price is invalid")
        if not is_integer(entry.get("item")) or not is_integer(entry.get("gear")):
            fail(f"shop slot {index} reward is invalid")
        item_valid = entry["item"] == -1 or 0 <= entry["item"] < MAX_INVENTORY_ITEMS
        gear_valid = entry["gear"] == -1 or 0 <= entry["gear"] < MAX_GEAR
        if not item_valid or not gear_valid:
            fail(f"shop slot {index} reward is out of range")
        if (entry["item"] != -1) == (entry["gear"] != -1):
            fail(f"shop slot {index} must grant exactly one reward")
    return data


def render_header(data: dict, source: Path) -> str:
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    lines = [
        "/* Generated by tools/compile_campaign.py; do not edit. */",
        "#ifndef KILIX_FANTASY_CAMPAIGN_DATA_H",
        "#define KILIX_FANTASY_CAMPAIGN_DATA_H",
        f"#define FANTASY_CAMPAIGN_SOURCE_SHA256 {c_string(digest)}",
        f"#define FANTASY_ZONE_COUNT {len(data['zones'])}",
        f"#define FANTASY_EVENT_COUNT {len(data['events'])}",
        f"#define FANTASY_ENEMY_CATALOG_COUNT {len(data['enemies'])}",
        f"#define FANTASY_ENCOUNTER_COUNT {len(data['encounters'])}",
        f"#define FANTASY_SHOP_COUNT {len(data['shop'])}",
        f"#define FANTASY_START_ZONE {data['start']['zone']}",
        f"#define FANTASY_START_X {data['start']['x']}",
        f"#define FANTASY_START_Y {data['start']['y']}",
        "static const fantasy_zone_data FANTASY_ZONES[FANTASY_ZONE_COUNT] = {",
    ]
    for zone in data["zones"]:
        rows = ", ".join(c_string(row) for row in zone["rows"])
        lines.append(
            "    {" + ", ".join((c_string(zone["id"]), c_string(zone["name"]),
                                 c_string(zone["kind"]), str(zone["encounter_stride"]),
                                 "{" + rows + "}")) + "},"
        )
    lines.append("};")
    lines.append("static const fantasy_event_data FANTASY_EVENTS[FANTASY_EVENT_COUNT] = {")
    for event in data["events"]:
        values = [str(event[field]) for field in ("zone", "x", "y")]
        values.append(EVENT_KINDS[event["kind"]])
        values.extend(str(event[field]) for field in ("arg", "flag", "requires", "next_zone", "next_x", "next_y"))
        values.append("{" + ", ".join(c_string(line) for line in event["lines"]) + "}")
        lines.append("    {" + ", ".join(values) + "},")
    lines.append("};")
    lines.append("static const fantasy_enemy_data FANTASY_ENEMY_CATALOG[FANTASY_ENEMY_CATALOG_COUNT] = {")
    for enemy in data["enemies"]:
        element_mask_fields = []
        for field in ("resists", "immune", "absorbs"):
            expression = " | ".join(
                f"FANTASY_ELEMENT_BIT({ELEMENTS[value]})"
                for value in enemy[field]
            )
            element_mask_fields.append(expression or "UINT32_C(0)")
        immunity_expression = " | ".join(
            f"FANTASY_STATUS_BIT({STATUSES[value]})"
            for value in enemy["status_immunities"]
        ) or "UINT32_C(0)"
        trait_expression = " | ".join(
            ENEMY_TRAITS[value] for value in enemy["traits"]
        ) or "UINT32_C(0)"
        values = [
            c_string(enemy["name"]),
            str(enemy["level"]),
            str(enemy["hp"]),
            str(enemy["attack"]),
            str(enemy["defense"]),
            str(enemy["magic_defense"]),
            ELEMENTS[enemy["element"]],
            f"FANTASY_ELEMENT_BIT({ELEMENTS[enemy['weakness']]})"
            if enemy["weakness"] != "none" else "UINT32_C(0)",
            *element_mask_fields,
            immunity_expression,
            trait_expression,
            str(enemy["ai"]),
            str(enemy["xp"]),
            str(enemy["gil"]),
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.append("};")
    lines.append("static const fantasy_encounter_data FANTASY_ENCOUNTERS[FANTASY_ENCOUNTER_COUNT] = {")
    for encounter in data["encounters"]:
        formation = encounter["enemies"] + [0] * (MAX_ENEMIES - len(encounter["enemies"]))
        cinematic = encounter.get("on_complete_cinematic")
        cinematic_value = c_string(cinematic) if cinematic is not None else "NULL"
        objective = encounter["objective"]
        lines.append(
            f"    {{{encounter['zone']}, {encounter['boss']}, "
            f"{FORMATIONS[encounter['formation']]}, "
            f"{OBJECTIVES[objective['kind']]}, {objective['value']}, "
            f"{objective['target']}, "
            f"{1 if encounter['escape'] == 'normal' else 0}, "
            f"{len(encounter['enemies'])}, "
            + "{" + ", ".join(map(str, formation)) + "}, "
            + cinematic_value + "},"
        )
    lines.append("};")
    lines.append("static const fantasy_shop_data FANTASY_SHOP[FANTASY_SHOP_COUNT] = {")
    for entry in data["shop"]:
        lines.append(f"    {{{c_string(entry['name'])}, {entry['item']}, {entry['price']}, {entry['gear']}}},")
    lines.extend(("};", "#endif", ""))
    return "\n".join(lines)


def write_atomic(path: Path, contents: str) -> None:
    """Durably replace generated output without exposing a partial header."""
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w",
            encoding="utf-8",
            dir=path.parent,
            prefix=f".{path.name}.",
            suffix=".tmp",
            delete=False,
        ) as stream:
            temporary_path = Path(stream.name)
            stream.write(contents)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary_path, path)
        temporary_path = None
        directory = os.open(path.parent, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("output", nargs="?", type=Path)
    parser.add_argument("--check-only", action="store_true")
    args = parser.parse_args()
    data = load_campaign(args.source)
    if args.check_only:
        print(f"PASS campaign id={data['campaign_id']} zones={len(data['zones'])} "
              f"events={len(data['events'])} encounters={len(data['encounters'])}")
        return 0
    if args.output is None:
        parser.error("output is required unless --check-only is used")
    output = render_header(data, args.source)
    write_atomic(args.output, output)
    print(f"COMPILED campaign {args.source} -> {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
