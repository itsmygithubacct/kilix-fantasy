#!/usr/bin/env python3
"""Validate the authored Phase 5 world graph and its recovery boundaries."""

from __future__ import annotations

import argparse
import copy
import json
import sys
from pathlib import Path
from typing import Any


BLOCKED_ON_FOOT = frozenset("#~=^")
TERRAIN_BY_TILE = {
    "#": "blocked",
    "~": "shallow",
    "=": "deep",
    "^": "mountain",
}
REQUIRED_FEATURES = {
    "%": "hazard",
    "+": "shortcut",
    "!": "treasure",
    "A": "landing marker",
    "P": "scripted puzzle",
}
VEHICLE_ROLE_TERRAIN = {
    "vehicle.reed-skiff": "shallow",
    "vehicle.lantern-barge": "deep",
    "vehicle.rootstrider": "mountain",
    "vehicle.starling-kite": "mountain",
}
SUSPENDING_EVENT_OPS = frozenset(
    {"dialogue", "choice", "wait", "battle", "service", "cinematic"}
)


class WorldGraphError(ValueError):
    """An authored world cannot satisfy the Phase 5 traversal contract."""


def fail(message: str) -> None:
    raise WorldGraphError(message)


def tile_terrain(tile: str) -> str:
    return TERRAIN_BY_TILE.get(tile, "land")


def load_campaign(path: Path) -> dict[str, Any]:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"cannot read campaign: {exc}")
    if not isinstance(data, dict):
        fail("campaign root must be an object")
    return data


def variant_for(
    data: dict[str, Any], world_id: str, zone_index: int
) -> dict[str, Any]:
    try:
        variants = data["zones"][zone_index]["variants"]
    except (KeyError, IndexError, TypeError):
        fail(f"zone {zone_index} has no variants")
    for variant in variants:
        if variant.get("world") == world_id:
            return variant
    fail(f"zone {zone_index} has no {world_id} variant")
    raise AssertionError("unreachable")


def build_foot_components(
    data: dict[str, Any], world_ids: list[str]
) -> tuple[
    dict[tuple[str, int], list[set[tuple[int, int]]]],
    dict[tuple[str, int, int, int], int],
]:
    components: dict[
        tuple[str, int], list[set[tuple[int, int]]]
    ] = {}
    cell_component: dict[tuple[str, int, int, int], int] = {}
    closed_doors = {
        (world, interaction["zone"], interaction["x"], interaction["y"])
        for interaction in data.get("map_interactions", [])
        if (
            isinstance(interaction, dict)
            and interaction.get("kind") == "door"
        )
        for world in interaction.get("worlds", [])
    }
    zone_indexes = {
        zone["id"]: index for index, zone in enumerate(data["zones"])
    }
    for world_id in world_ids:
        for zone_index in range(len(data["zones"])):
            rows = variant_for(data, world_id, zone_index)["rows"]
            seen: set[tuple[int, int]] = set()
            zone_components: list[set[tuple[int, int]]] = []
            for y, row in enumerate(rows):
                for x, tile in enumerate(row):
                    zone_id = data["zones"][zone_index]["id"]
                    if (
                        tile in BLOCKED_ON_FOOT or
                        (
                            world_id, zone_id, x, y
                        ) in closed_doors or
                        (x, y) in seen
                    ):
                        continue
                    frontier = [(x, y)]
                    seen.add((x, y))
                    component: set[tuple[int, int]] = set()
                    while frontier:
                        current_x, current_y = frontier.pop()
                        component.add((current_x, current_y))
                        for next_x, next_y in (
                            (current_x - 1, current_y),
                            (current_x + 1, current_y),
                            (current_x, current_y - 1),
                            (current_x, current_y + 1),
                        ):
                            position = (next_x, next_y)
                            if (
                                position in seen
                                or next_y < 0
                                or next_y >= len(rows)
                                or next_x < 0
                                or next_x >= len(rows[next_y])
                                or rows[next_y][next_x]
                                in BLOCKED_ON_FOOT
                                or (
                                    world_id,
                                    data["zones"][zone_index]["id"],
                                    next_x,
                                    next_y,
                                ) in closed_doors
                            ):
                                continue
                            seen.add(position)
                            frontier.append(position)
                    component_index = len(zone_components)
                    zone_components.append(component)
                    for cell_x, cell_y in component:
                        cell_component[
                            (world_id, zone_index, cell_x, cell_y)
                        ] = component_index
            components[(world_id, zone_index)] = zone_components
    if len(zone_indexes) != len(data["zones"]):
        fail("zone IDs are not unique")
    return components, cell_component


def interaction_components(
    data: dict[str, Any],
    event_index: int,
    world_id: str,
    cell_component: dict[tuple[str, int, int, int], int],
) -> set[tuple[str, int, int]]:
    event = data["events"][event_index]
    candidates = (
        (event["x"], event["y"]),
        (event["x"] - 1, event["y"]),
        (event["x"] + 1, event["y"]),
        (event["x"], event["y"] - 1),
        (event["x"], event["y"] + 1),
    )
    result: set[tuple[str, int, int]] = set()
    for x, y in candidates:
        key = (world_id, event["zone"], x, y)
        if key not in cell_component:
            continue
        shadowed = False
        for earlier in data["events"][:event_index]:
            if (
                world_id in earlier["worlds"]
                and earlier["zone"] == event["zone"]
                and abs(earlier["x"] - x) + abs(earlier["y"] - y) <= 1
            ):
                shadowed = True
                break
        if not shadowed:
            result.add(
                (world_id, event["zone"], cell_component[key])
            )
    return result


def map_interaction_components(
    data: dict[str, Any],
    interaction: dict[str, Any],
    world_id: str,
    cell_component: dict[tuple[str, int, int, int], int],
) -> set[tuple[str, int, int]]:
    zone_indexes = {
        zone["id"]: index for index, zone in enumerate(data["zones"])
    }
    zone = zone_indexes.get(interaction["zone"])
    if zone is None:
        fail(f"{interaction['id']} references no zone")
    candidates = [(interaction["x"], interaction["y"])]
    if interaction["kind"] not in {"hazard", "one-way"}:
        candidates.extend((
            (interaction["x"] - 1, interaction["y"]),
            (interaction["x"] + 1, interaction["y"]),
            (interaction["x"], interaction["y"] - 1),
            (interaction["x"], interaction["y"] + 1),
        ))
    return {
        (world_id, zone, cell_component[(world_id, zone, x, y)])
        for x, y in candidates
        if (world_id, zone, x, y) in cell_component
    }


def new_script_state(
    world: str,
    zone: int,
    x: int,
    y: int,
    flags: set[str],
    unlocked: int,
    party_group: int,
    checkpoint: tuple[str, int, int, int],
) -> dict[str, Any]:
    return {
        "world": world,
        "zone": zone,
        "x": x,
        "y": y,
        "flags": set(flags),
        "unlocked": unlocked,
        "party_group": party_group,
        "checkpoint": checkpoint,
        "vehicle_mode": 0,
        "money": 0,
        "items": {},
        "gear": {},
        "roster": {},
        "parties": {},
        "quest_stage": 0,
        "cinematic_seen": set(),
        "forms": {},
    }


def durable_script_signature(state: dict[str, Any]) -> tuple[Any, ...]:
    return (
        state["world"],
        state["zone"],
        state["x"],
        state["y"],
        tuple(sorted(state["flags"])),
        state["unlocked"],
        state["party_group"],
        state["checkpoint"],
        state["vehicle_mode"],
        state["money"],
        tuple(sorted(state["items"].items())),
        tuple(sorted(state["gear"].items())),
        tuple(sorted(state["roster"].items())),
        tuple(sorted(state["parties"].items())),
        state["quest_stage"],
        tuple(sorted(state["cinematic_seen"])),
        tuple(sorted(state["forms"].items())),
    )


def execute_script(
    data: dict[str, Any],
    script_id: str,
    part: str,
    initial: dict[str, Any],
) -> tuple[dict[str, Any], set[int], set[int], bool]:
    script = next(
        (entry for entry in data["scripts"] if entry["id"] == script_id),
        None,
    )
    if script is None:
        fail(f"missing script {script_id}")
    instructions = script[part]
    state = copy.deepcopy(initial)
    variables = [0, 0, 0, 0]
    services: set[int] = set()
    party_groups = {state["party_group"]}
    checkpoint_needed = False
    pc = 0
    budget = len(instructions) + 1
    while budget > 0:
        budget -= 1
        if pc < 0 or pc >= len(instructions):
            fail(f"{script_id} {part} leaves its instruction range")
        instruction = instructions[pc]
        op = instruction["op"]
        a, b, c = instruction["args"]
        if op == "choice":
            variables[a] = b
        elif op == "variable":
            variables[b] = c if a == 0 else variables[b] + c
        elif op == "flag":
            if a == 0:
                state["flags"].add(b)
            elif a == 1:
                state["flags"].discard(b)
            else:
                if b in state["flags"]:
                    state["flags"].remove(b)
                else:
                    state["flags"].add(b)
        elif op == "goods":
            collection = state["items"] if a == 0 else state["gear"]
            collection[b] = collection.get(b, 0) + c
        elif op == "money":
            state["money"] += a
        elif op == "wager":
            variables[a] = 1
            state["money"] -= b
        elif op == "roster":
            state["roster"][a] = b
        elif op == "party":
            state["parties"][a] = (b, c)
        elif op == "transition":
            state["zone"], state["x"], state["y"] = a, b, c
            state["vehicle_mode"] = 0
        elif op == "vehicle":
            if a == 0:
                state["unlocked"] |= 1 << b
            elif a == 1:
                state["vehicle_mode"] = b + 1
            else:
                state["vehicle_mode"] = 0
        elif op == "service":
            if a < 0 or a >= len(data["services"]):
                fail(f"{script_id} references invalid service {a}")
            if state["world"] not in data["services"][a]["worlds"]:
                fail(
                    f"{script_id} opens service {a} outside its world"
                )
            services.add(a)
        elif op == "world":
            next_world = data["world_states"][a]["id"]
            if next_world != state["world"]:
                checkpoint_needed = True
            state["world"] = next_world
            state["zone"] = b
            state["x"], state["y"] = c // 256, c % 256
            state["vehicle_mode"] = 0
        elif op == "party-switch":
            state["party_group"] = a
            party_groups.add(a)
        elif op == "checkpoint":
            if a == 0:
                (
                    state["world"],
                    state["zone"],
                    state["x"],
                    state["y"],
                ) = state["checkpoint"]
                state["vehicle_mode"] = 0
            else:
                state["checkpoint"] = (
                    state["world"],
                    state["zone"],
                    state["x"],
                    state["y"],
                )
                checkpoint_needed = False
        elif op == "objective":
            state["quest_stage"] = max(state["quest_stage"], a)
        elif op == "cinematic":
            state["cinematic_seen"].add(instruction["text"])
        elif op == "form":
            if b < 0:
                state["forms"].pop(a, None)
            else:
                state["forms"][a] = b
        elif op == "branch":
            pc = c if variables[a] == b else pc + 1
            continue
        elif op == "branch-flag":
            present = b in state["flags"]
            pc = c if present == (a == 1) else pc + 1
            continue
        elif op == "end":
            return state, services, party_groups, checkpoint_needed
        pc += 1
    fail(f"{script_id} {part} exceeded its finite execution budget")
    raise AssertionError("unreachable")


def require_land(
    data: dict[str, Any],
    world: str,
    zone: int,
    x: int,
    y: int,
    label: str,
) -> None:
    rows = variant_for(data, world, zone)["rows"]
    if (
        y < 0
        or y >= len(rows)
        or x < 0
        or x >= len(rows[y])
        or tile_terrain(rows[y][x]) != "land"
    ):
        fail(f"{label} is not a land recovery position")


def validate_vehicle_roles(
    data: dict[str, Any],
    reached: set[tuple[str, int, int]],
    unlocked: int,
    cell_component: dict[tuple[str, int, int, int], int],
) -> set[int]:
    exercised: set[int] = set()
    for vehicle_index, vehicle in enumerate(data["vehicles"]):
        if (unlocked & (1 << vehicle_index)) == 0:
            fail(f"{vehicle['id']} is never unlocked")
        required_terrain = VEHICLE_ROLE_TERRAIN.get(vehicle["id"])
        if required_terrain is None:
            fail(f"{vehicle['id']} has no traversal-role assertion")
        if required_terrain not in vehicle["movement"]:
            fail(
                f"{vehicle['id']} cannot traverse its role terrain "
                f"{required_terrain}"
            )
        origin = vehicle["start"]
        for world in vehicle["worlds"]:
            rows = variant_for(data, world, origin["zone"])["rows"]
            origin_position = (origin["x"], origin["y"])
            boardable = False
            for x, y in (
                origin_position,
                (origin["x"] - 1, origin["y"]),
                (origin["x"] + 1, origin["y"]),
                (origin["x"], origin["y"] - 1),
                (origin["x"], origin["y"] + 1),
            ):
                component = cell_component.get(
                    (world, origin["zone"], x, y)
                )
                if (
                    component is not None
                    and (world, origin["zone"], component) in reached
                ):
                    boardable = True
                    break
            if not boardable:
                continue
            frontier = [origin_position]
            visited = {origin_position}
            while frontier:
                current_x, current_y = frontier.pop()
                for next_x, next_y in (
                    (current_x - 1, current_y),
                    (current_x + 1, current_y),
                    (current_x, current_y - 1),
                    (current_x, current_y + 1),
                ):
                    if (
                        (next_x, next_y) in visited
                        or next_y < 0
                        or next_y >= len(rows)
                        or next_x < 0
                        or next_x >= len(rows[next_y])
                        or tile_terrain(rows[next_y][next_x])
                        not in vehicle["movement"]
                    ):
                        continue
                    visited.add((next_x, next_y))
                    frontier.append((next_x, next_y))
            crosses_role = any(
                tile_terrain(rows[y][x]) == required_terrain
                for x, y in visited
            )
            can_land = any(
                0 <= next_y < len(rows)
                and 0 <= next_x < len(rows[next_y])
                and tile_terrain(rows[next_y][next_x])
                in vehicle["landing"]
                for x, y in visited
                for next_x, next_y in (
                    (x - 1, y),
                    (x + 1, y),
                    (x, y - 1),
                    (x, y + 1),
                )
            )
            if crosses_role and can_land:
                exercised.add(vehicle_index)
                break
        if vehicle_index not in exercised:
            fail(
                f"{vehicle['id']} has no reachable "
                f"{required_terrain}-traversal and landing route"
            )
    return exercised


def validate_air_destinations(
    data: dict[str, Any],
    reached: set[tuple[str, int, int]],
    reached_events: set[int],
    flags: set[str],
    unlocked: int,
    cell_component: dict[tuple[str, int, int, int], int],
) -> tuple[int, int]:
    destinations = data.get("air_destinations")
    if not isinstance(destinations, list) or not destinations:
        fail("air destination catalog is absent")
    vehicle_indexes = {
        vehicle["id"]: index
        for index, vehicle in enumerate(data["vehicles"])
    }
    event_indexes = {
        event["id"]: index
        for index, event in enumerate(data["events"])
    }
    optional_events: set[int] = set()
    exercised = 0
    for destination in destinations:
        identifier = destination.get("id", "air destination")
        vehicle_index = vehicle_indexes.get(destination.get("vehicle"))
        if vehicle_index is None:
            fail(f"{identifier} references an unknown vehicle")
        vehicle = data["vehicles"][vehicle_index]
        world = destination.get("world")
        zone_id = destination.get("zone")
        zone_indexes = {
            zone["id"]: index
            for index, zone in enumerate(data["zones"])
        }
        zone = zone_indexes.get(zone_id)
        if (
            (unlocked & (1 << vehicle_index)) == 0
            or world not in vehicle["worlds"]
            or zone is None
            or not set(destination.get("requires", [])).issubset(flags)
            or set(destination.get("forbids", [])) & flags
        ):
            fail(f"{identifier} is unavailable on the completed world graph")
        try:
            approach_x = destination["approach_x"]
            approach_y = destination["approach_y"]
            landing_x = destination["landing_x"]
            landing_y = destination["landing_y"]
            rows = variant_for(data, world, zone)["rows"]
            approach_tile = rows[approach_y][approach_x]
            landing_tile = rows[landing_y][landing_x]
        except (KeyError, IndexError, TypeError):
            fail(f"{identifier} has an invalid landing route")
        if approach_tile != "A":
            fail(f"{identifier} approach is not an authored landing marker")
        if tile_terrain(approach_tile) not in vehicle["movement"]:
            fail(f"{identifier} approach is outside vehicle traversal")
        if tile_terrain(landing_tile) not in vehicle["landing"]:
            fail(f"{identifier} landing is unsafe")
        if abs(approach_x - landing_x) + abs(approach_y - landing_y) != 1:
            fail(f"{identifier} craft and party landing cells are not adjacent")
        component = cell_component.get(
            (world, zone, landing_x, landing_y)
        )
        landing_component = (
            world,
            zone,
            component if component is not None else -1,
        )
        if component is None or landing_component not in reached:
            fail(f"{identifier} landing reaches no traversable component")
        event_id = destination.get("event")
        if event_id is not None:
            event_index = event_indexes.get(event_id)
            if (
                event_index is None
                or event_index not in reached_events
                or event_index in optional_events
                or landing_component not in interaction_components(
                    data, event_index, world, cell_component
                )
            ):
                fail(
                    f"{identifier} does not reach its optional authored event"
                )
            optional_events.add(event_index)
        exercised += 1
    if not optional_events:
        fail("air destinations do not expose optional authored content")
    return exercised, len(optional_events)


def validate_world_graph(data: dict[str, Any]) -> dict[str, int]:
    world_ids = [entry["id"] for entry in data["world_states"]]
    if len(world_ids) < 2 or len(world_ids) != len(set(world_ids)):
        fail("world graph requires distinct pre/post world states")
    if any(event["forbids"] for event in data["events"]):
        fail("world graph proof requires monotonic event availability")
    if any(
        interaction["forbids"]
        for interaction in data.get("map_interactions", [])
    ):
        fail("world graph proof requires monotonic interaction availability")
    if any(
        destination["forbids"]
        for destination in data.get("air_destinations", [])
    ):
        fail("world graph proof requires monotonic air-route availability")
    for script in data["scripts"]:
        for instruction in script["skip"]:
            if instruction["op"] == "flag" and instruction["args"][0] != 0:
                fail("world graph proof requires monotonic skip flags")

    _, cell_component = build_foot_components(data, world_ids)
    start = data["start"]
    require_land(
        data,
        start["world"],
        start["zone"],
        start["x"],
        start["y"],
        "campaign start",
    )
    start_component = cell_component.get(
        (start["world"], start["zone"], start["x"], start["y"])
    )
    if start_component is None:
        fail("campaign start has no foot component")

    reached = {(start["world"], start["zone"], start_component)}
    reached_events: set[int] = set()
    reached_interactions: set[int] = set()
    processed: set[tuple[int, tuple[str, int, int]]] = set()
    processed_interactions: set[
        tuple[int, tuple[str, int, int]]
    ] = set()
    flags: set[str] = set()
    unlocked = 0
    party_group = 0
    party_groups = {0}
    checkpoint = (
        start["world"],
        start["zone"],
        start["x"],
        start["y"],
    )
    services_seen: set[int] = set()

    changed = True
    while changed:
        changed = False
        for interaction_index, interaction in enumerate(
            data.get("map_interactions", [])
        ):
            if (
                interaction["flag"] is not None and
                interaction_index in reached_interactions
            ):
                continue
            for world in interaction["worlds"]:
                components = map_interaction_components(
                    data, interaction, world, cell_component
                )
                for component in sorted(components & reached):
                    process_key = (interaction_index, component)
                    if (
                        interaction["flag"] is None and
                        process_key in processed_interactions
                    ):
                        continue
                    if (
                        not set(interaction["requires"]).issubset(flags)
                        or set(interaction["forbids"]) & flags
                    ):
                        continue
                    processed_interactions.add(process_key)
                    reached_interactions.add(interaction_index)
                    changed = True
                    if interaction["flag"] is not None:
                        flags.add(interaction["flag"])
                    if interaction["kind"] == "door":
                        reached.update(components)
                    if interaction["kind"] in {"one-way", "shortcut"}:
                        zone_indexes = {
                            zone["id"]: index
                            for index, zone in enumerate(data["zones"])
                        }
                        destination_zone = zone_indexes[
                            interaction["next_zone"]
                        ]
                        require_land(
                            data, world, destination_zone,
                            interaction["next_x"], interaction["next_y"],
                            interaction["id"],
                        )
                        destination_component = cell_component.get((
                            world,
                            destination_zone,
                            interaction["next_x"],
                            interaction["next_y"],
                        ))
                        if destination_component is None:
                            fail(
                                f"{interaction['id']} reaches no "
                                "foot component"
                            )
                        reached.add((
                            world,
                            destination_zone,
                            destination_component,
                        ))
                    break
                if (
                    interaction["flag"] is not None and
                    interaction_index in reached_interactions
                ):
                    break
        for event_index, event in enumerate(data["events"]):
            if event["flag"] is not None and event_index in reached_events:
                continue
            for world in event["worlds"]:
                components = interaction_components(
                    data, event_index, world, cell_component
                )
                for component in sorted(components & reached):
                    process_key = (event_index, component)
                    if event["flag"] is None and process_key in processed:
                        continue
                    if (
                        not set(event["requires"]).issubset(flags)
                        or set(event["forbids"]) & flags
                    ):
                        continue
                    processed.add(process_key)
                    reached_events.add(event_index)
                    changed = True
                    destination_world = world
                    destination_zone = event["zone"]
                    destination_x = event["x"]
                    destination_y = event["y"]
                    kind = event["kind"]
                    if kind == "transition":
                        destination_zone = event["next_zone"]
                        destination_x = event["next_x"]
                        destination_y = event["next_y"]
                    elif kind == "vehicle":
                        unlocked |= 1 << event["arg"]
                    elif kind in {"shop", "save_point", "service"}:
                        services_seen.add(event["arg"])
                        service = data["services"][event["arg"]]
                        if world not in service["worlds"]:
                            fail(
                                f"{event['id']} opens an unavailable service"
                            )
                        if service["kind"] in {"inn", "checkpoint"}:
                            checkpoint = (
                                world,
                                event["zone"],
                                event["x"],
                                event["y"],
                            )
                    elif kind == "script":
                        initial = new_script_state(
                            world,
                            event["zone"],
                            event["x"],
                            event["y"],
                            flags,
                            unlocked,
                            party_group,
                            checkpoint,
                        )
                        full, full_services, full_groups, full_needs_save = (
                            execute_script(
                                data, event["script"], "program", initial
                            )
                        )
                        skipped, _, skip_groups, skip_needs_save = (
                            execute_script(
                                data, event["script"], "skip", initial
                            )
                        )
                        if durable_script_signature(full) != (
                            durable_script_signature(skipped)
                        ):
                            fail(
                                f"{event['id']} full and skip "
                                "postconditions diverge"
                            )
                        if full_needs_save or skip_needs_save:
                            fail(
                                f"{event['id']} transforms the world "
                                "without recording a checkpoint"
                            )
                        services_seen.update(full_services)
                        party_groups.update(full_groups)
                        party_groups.update(skip_groups)
                        flags = skipped["flags"]
                        unlocked = skipped["unlocked"]
                        party_group = skipped["party_group"]
                        checkpoint = skipped["checkpoint"]
                        destination_world = skipped["world"]
                        destination_zone = skipped["zone"]
                        destination_x = skipped["x"]
                        destination_y = skipped["y"]
                    if event["flag"] is not None:
                        flags.add(event["flag"])
                    if kind in {"transition", "script"}:
                        require_land(
                            data,
                            destination_world,
                            destination_zone,
                            destination_x,
                            destination_y,
                            event["id"],
                        )
                        destination_component = cell_component.get(
                            (
                                destination_world,
                                destination_zone,
                                destination_x,
                                destination_y,
                            )
                        )
                        if destination_component is None:
                            fail(
                                f"{event['id']} reaches no foot component"
                            )
                        reached.add(
                            (
                                destination_world,
                                destination_zone,
                                destination_component,
                            )
                        )
                    break
                if event["flag"] is not None and event_index in reached_events:
                    break

    if len(reached_events) != len(data["events"]):
        missing = [
            event["id"]
            for index, event in enumerate(data["events"])
            if index not in reached_events
        ]
        fail("unreachable authored events: " + ", ".join(missing))
    if len(reached_interactions) != len(
        data.get("map_interactions", [])
    ):
        missing = [
            interaction["id"]
            for index, interaction in enumerate(
                data.get("map_interactions", [])
            )
            if index not in reached_interactions
        ]
        fail("unreachable authored interactions: " + ", ".join(missing))
    reached_worlds = {world for world, _, _ in reached}
    if reached_worlds != set(world_ids):
        fail("not every world state is reachable")
    reached_world_zones = {(world, zone) for world, zone, _ in reached}
    expected_world_zones = {
        (world, zone)
        for world in world_ids
        for zone in range(len(data["zones"]))
    }
    if reached_world_zones != expected_world_zones:
        fail("not every pre/post world zone is reachable")

    service_kinds = {
        data["services"][index]["kind"] for index in services_seen
    }
    expected_service_kinds = {
        service["kind"] for service in data["services"]
    }
    if services_seen != set(range(len(data["services"]))):
        fail("not every authored service has a reachable runtime entry")
    if service_kinds != expected_service_kinds:
        fail("not every service role is reachable")

    for world in world_ids:
        recovery = False
        for event_index in reached_events:
            event = data["events"][event_index]
            if (
                world in event["worlds"]
                and event["kind"] in {"save_point", "service"}
                and data["services"][event["arg"]]["kind"]
                in {"inn", "checkpoint"}
            ):
                recovery = True
                break
        if not recovery:
            fail(f"{world} has no reachable defeat-recovery service")
    require_land(data, *checkpoint, "final checkpoint")

    if party_groups != set(range(3)):
        fail("the campaign does not transfer control across all parties")
    exercised_vehicles = validate_vehicle_roles(
        data, reached, unlocked, cell_component
    )
    air_destinations, air_optional = validate_air_destinations(
        data,
        reached,
        reached_events,
        flags,
        unlocked,
        cell_component,
    )

    route_trial_index = next(
        (
            index
            for index, event in enumerate(data["events"])
            if event["id"] == "event.phase-five-finale"
        ),
        -1,
    )
    if route_trial_index < 0 or route_trial_index not in reached_events:
        fail("the Open Margin route trial is unreachable")
    route_trial = data["events"][route_trial_index]
    route_trial_script = next(
        script
        for script in data["scripts"]
        if script["id"] == route_trial["script"]
    )
    if not any(
        instruction["op"] == "battle"
        for instruction in route_trial_script["program"]
    ):
        fail("the Open Margin route trial does not enter an encounter")
    if route_trial["flag"] not in flags:
        fail("the Open Margin route completion flag is unattainable")

    finale_index = next(
        (
            index
            for index, event in enumerate(data["events"])
            if event["id"] == "event.last-atlas-confrontation"
        ),
        -1,
    )
    if finale_index < 0 or finale_index not in reached_events:
        fail("the Last Atlas game ending is unreachable")
    finale = data["events"][finale_index]
    finale_script = next(
        (
            script
            for script in data["scripts"]
            if script["id"] == finale["script"]
        ),
        None,
    )
    if finale_script is None:
        fail("the Last Atlas game ending has no script")
    if not any(
        instruction["op"] == "battle"
        for instruction in finale_script["program"]
    ):
        fail("the Last Atlas confrontation has no manual battle path")
    if not any(
        instruction["op"] == "branch-flag"
        and instruction["args"][1] == "quoin.surrender-available"
        for instruction in finale_script["program"]
    ):
        fail("the Last Atlas confrontation has no surrender path")
    if finale["flag"] != "story.last-atlas-complete" or \
            finale["flag"] not in flags:
        fail("the Last Atlas completion flag is unattainable")

    ending_flags = {
        "ending.common-road",
        "ending.open-margin",
        "ending.living-atlas",
    }
    ending_profiles = (
        ("ending.common-road", set()),
        ("ending.open-margin", {"story.phase-five-finale"}),
        (
            "ending.living-atlas",
            {"story.phase-five-finale", "quoin.surrender-available"},
        ),
    )
    for expected_ending, eligibility in ending_profiles:
        initial = new_script_state(
            "world.manyroad",
            finale["zone"],
            finale["x"],
            finale["y"],
            eligibility,
            0,
            0,
            ("world.manyroad", finale["zone"], finale["x"], finale["y"]),
        )
        full, _, _, full_needs_save = execute_script(
            data, finale["script"], "program", initial
        )
        skipped, _, _, skip_needs_save = execute_script(
            data, finale["script"], "skip", initial
        )
        if durable_script_signature(full) != durable_script_signature(skipped):
            fail(
                f"{expected_ending} full and skip postconditions diverge"
            )
        actual_endings = full["flags"] & ending_flags
        if actual_endings != {expected_ending}:
            fail(
                f"{expected_ending} eligibility selects "
                f"{sorted(actual_endings)}"
            )
        if (
            full_needs_save
            or skip_needs_save
            or full["world"] != "world.manyroad"
            or full["zone"] != 1
            or (full["x"], full["y"]) != (2, 1)
            or full["checkpoint"] != ("world.manyroad", 1, 2, 1)
            or full["quest_stage"] != 99
            or {
                "cin.last-atlas-confrontation",
                "cin.lumen-crossroads-ending",
            } - full["cinematic_seen"]
        ):
            fail(f"{expected_ending} does not settle into traversable postgame")

    symbols = {
        tile
        for world in world_ids
        for zone in range(len(data["zones"]))
        for row in variant_for(data, world, zone)["rows"]
        for tile in row
    }
    missing_features = [
        label
        for symbol, label in REQUIRED_FEATURES.items()
        if symbol not in symbols
    ]
    if missing_features:
        fail("missing world features: " + ", ".join(missing_features))

    reached_regions = {
        variant_for(data, world, zone)["encounter_region"]
        for world, zone in reached_world_zones
        if variant_for(data, world, zone)["encounter_region"] is not None
    }
    expected_regions = {
        region["id"] for region in data["encounter_regions"]
    }
    if reached_regions != expected_regions:
        fail("not every encounter region is on the reachable world graph")

    suspending_ops = {
        instruction["op"]
        for script in data["scripts"]
        for instruction in script["program"]
        if instruction["op"] in SUSPENDING_EVENT_OPS
    }
    if suspending_ops != SUSPENDING_EVENT_OPS:
        fail("event programs do not cover every resumable boundary")

    return {
        "worlds": len(reached_worlds),
        "world_zones": len(reached_world_zones),
        "events": len(reached_events),
        "interactions": len(reached_interactions),
        "vehicles": len(exercised_vehicles),
        "air_destinations": air_destinations,
        "air_optional": air_optional,
        "party_groups": len(party_groups),
        "services": len(services_seen),
        "encounter_regions": len(reached_regions),
        "features": len(REQUIRED_FEATURES),
        "endings": len(ending_profiles),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="validate the authored pre/post world reachability graph"
    )
    parser.add_argument("campaign", type=Path)
    parser.add_argument("--json", action="store_true", dest="as_json")
    arguments = parser.parse_args(argv)
    try:
        report = validate_world_graph(load_campaign(arguments.campaign))
    except WorldGraphError as exc:
        print(f"FAIL world-graph: {exc}", file=sys.stderr)
        return 1
    if arguments.as_json:
        print(json.dumps(report, sort_keys=True))
    else:
        print(
            "PASS world-graph "
            + " ".join(f"{key.replace('_', '-')}={value}" for key, value in report.items())
            + " finale=reachable recovery=all-worlds"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
