#!/usr/bin/env python3
"""Validate and compile Kilix Fantasy's authored visual field maps.

A field map is a presentation document (spec 16.2): it selects which tile a
cell draws, and nothing else.  Collision, reachability, events and the
interaction symbols all stay in content/campaign.json.  The hard invariant
enforced here is that a field map can never disagree with that grid: every
cell the blockout calls blocking mass must already be a campaign '#', and
every cell it calls walkable, route or focal must already be a non-'#'.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile

WIDTH = 20
HEIGHT = 12
CELL_COUNT = WIDTH * HEIGHT
TILE_COUNT = 128
FAMILY_SPAN = 16
EXPECTED_WORLD_IDS = [
    "world.crowned", "world.overprint", "world.manyroad",
]
FAMILY_BASES = {
    "ground": 0,
    "structure": 16,
    "animated": 32,
    "entrance": 48,
    "decoration": 64,
    "interaction": 80,
    "overhead": 96,
    "weather": 112,
}
HEX_DIGITS = "0123456789abcdef"
BLOCKOUT_MASS = "#"
BLOCKOUT_WALKABLE = ".=@"
FALLBACK_MODES = {"hash": 1, "none": 0}


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"field map validation failed: {message}")


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def load_object(path: Path, label: str) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        fail(f"{label} {path} is unreadable: {error}")
    if not isinstance(data, dict):
        fail(f"{label} {path} must hold an object")
    return data


def grid_rows(block: dict, label: str) -> list[str]:
    rows = block.get("rows")
    if not isinstance(rows, list) or len(rows) != HEIGHT:
        fail(f"{label} needs exactly {HEIGHT} rows")
    for index, row in enumerate(rows):
        if not isinstance(row, str) or len(row) != WIDTH:
            fail(f"{label} row {index} needs exactly {WIDTH} columns")
    return rows


def fallback_mode(block: dict, label: str) -> int:
    mode = block.get("fallback")
    if mode not in FALLBACK_MODES:
        fail(f"{label} needs a fallback of {sorted(FALLBACK_MODES)}")
    return FALLBACK_MODES[mode]


def hex_layer(
    block: dict, label: str, family: str, terrain: list[str],
    on_mass: bool | None
) -> list[int]:
    """Decode a hex-digit layer into absolute tile ids, -1 where absent.

    ``on_mass`` pins the layer to one side of the campaign collision grid:
    True for lower structure, False for ground, None for the overhead layer,
    which deliberately spans both so a roof can overhang a walkable cell.
    """
    if block.get("family") != family:
        fail(f"{label} must declare family {family!r}")
    rows = grid_rows(block, label)
    base = FAMILY_BASES[family]
    values = [-1] * CELL_COUNT
    for y, row in enumerate(rows):
        for x, symbol in enumerate(row):
            if symbol == "-":
                continue
            if symbol not in HEX_DIGITS:
                fail(f"{label} cell ({x},{y}) has an unknown symbol {symbol!r}")
            mass = terrain[y][x] == "#"
            if on_mass is not None and mass != on_mass:
                kind = "blocking" if on_mass else "walkable"
                fail(
                    f"{label} cell ({x},{y}) authors a {kind} tile over a "
                    f"campaign {terrain[y][x]!r}"
                )
            values[y * WIDTH + x] = base + HEX_DIGITS.index(symbol)
    return values


def symbol_layer(
    block: dict, label: str, key: str
) -> tuple[list[int], list[int]]:
    """Decode a legend-driven layer into tile ids and frame counts."""
    legend = block.get("legend")
    if not isinstance(legend, dict) or "-" not in legend:
        fail(f"{label} needs a legend that defines '-'")
    tiles: dict[str, int] = {}
    frames: dict[str, int] = {}
    for symbol, entry in legend.items():
        if len(symbol) != 1:
            fail(f"{label} legend key {symbol!r} must be one character")
        if not isinstance(entry, dict) or "cause" not in entry:
            fail(f"{label} legend {symbol!r} needs a cause")
        tile = entry.get("tile")
        if tile is None:
            tiles[symbol] = -1
            frames[symbol] = 0
            continue
        if not isinstance(tile, int) or not 0 <= tile < TILE_COUNT:
            fail(f"{label} legend {symbol!r} has an out-of-range tile")
        count = entry.get("frames", 0)
        if count not in (0, 4):
            fail(f"{label} legend {symbol!r} needs 0 or 4 frames")
        if count and tile % FAMILY_SPAN > FAMILY_SPAN - count:
            fail(f"{label} legend {symbol!r} animates past its family")
        tiles[symbol] = tile
        frames[symbol] = count
    if tiles["-"] != -1:
        fail(f"{label} legend '-' must be the empty cell")
    rows = grid_rows(block, label)
    values = [-1] * CELL_COUNT
    counts = [0] * CELL_COUNT
    for y, row in enumerate(rows):
        for x, symbol in enumerate(row):
            if symbol not in tiles:
                fail(f"{label} cell ({x},{y}) has an unknown symbol {symbol!r}")
            values[y * WIDTH + x] = tiles[symbol]
            counts[y * WIDTH + x] = frames[symbol]
    if key == "decoration" and all(value < 0 for value in values):
        fail(f"{label} authors nothing")
    return values, counts


def check_blockout(block: dict, terrain: list[str], label: str) -> dict:
    rows = grid_rows(block, label)
    tally = {"mass": 0, "interior_mass": 0, "ground": 0, "route": 0, "focal": 0}
    for y, row in enumerate(rows):
        for x, symbol in enumerate(row):
            mass = terrain[y][x] == "#"
            frame = x in (0, WIDTH - 1) or y in (0, HEIGHT - 1)
            if symbol == BLOCKOUT_MASS:
                if not frame:
                    tally["interior_mass"] += 1
                if not mass:
                    fail(
                        f"{label} calls ({x},{y}) blocking mass but the "
                        f"campaign grid holds {terrain[y][x]!r}"
                    )
                tally["mass"] += 1
            elif symbol in BLOCKOUT_WALKABLE:
                if mass:
                    fail(
                        f"{label} calls ({x},{y}) traversable but the "
                        "campaign grid holds a wall"
                    )
                tally[
                    {".": "ground", "=": "route", "@": "focal"}[symbol]
                ] += 1
            else:
                fail(f"{label} cell ({x},{y}) has an unknown symbol {symbol!r}")
    return tally


def apply_animated(
    bindings: object,
    base: list[int],
    animated: list[int],
    terrain: list[str],
    label: str,
) -> int:
    if not isinstance(bindings, list) or not bindings:
        fail(f"{label} needs at least one animated tile binding")
    bound = 0
    for index, binding in enumerate(bindings):
        where = f"{label} binding {index}"
        if not isinstance(binding, dict):
            fail(f"{where} must be an object")
        if set(binding) != {"label", "tile", "frames", "rate", "cells"}:
            fail(f"{where} fields are invalid")
        tile = binding["tile"]
        frames = binding["frames"]
        if not isinstance(tile, int) or not 0 <= tile < TILE_COUNT:
            fail(f"{where} has an out-of-range tile")
        if frames != 4 or binding["rate"] != 8:
            fail(f"{where} must run four frames at the shared rate of 8")
        if tile % FAMILY_SPAN > FAMILY_SPAN - frames:
            fail(f"{where} animates past its family")
        cells = binding["cells"]
        if not isinstance(cells, list) or not cells:
            fail(f"{where} needs at least one cell")
        for cell in cells:
            if (
                not isinstance(cell, list) or len(cell) != 2
                or not all(isinstance(value, int) for value in cell)
            ):
                fail(f"{where} has a malformed cell")
            x, y = cell
            if not 0 <= x < WIDTH or not 0 <= y < HEIGHT:
                fail(f"{where} cell ({x},{y}) is outside the map")
            if terrain[y][x] == "#":
                fail(f"{where} cell ({x},{y}) would animate a wall")
            offset = y * WIDTH + x
            if animated[offset]:
                fail(f"{where} cell ({x},{y}) is already bound")
            base[offset] = tile
            animated[offset] = 1
            bound += 1
    return bound


def compile_map(record: dict, zones: list[dict], index: int) -> dict:
    label = f"map {index}"
    zone_id = record.get("zone")
    world_id = record.get("world")
    zone_index = next(
        (
            position for position, zone in enumerate(zones)
            if zone.get("id") == zone_id
        ),
        None,
    )
    if zone_index is None:
        fail(f"{label} names an unknown zone {zone_id!r}")
    if world_id not in EXPECTED_WORLD_IDS:
        fail(f"{label} names an unknown world {world_id!r}")
    world_index = EXPECTED_WORLD_IDS.index(world_id)
    variant = zones[zone_index]["variants"][world_index]
    terrain = variant["rows"]
    label = f"map {zone_id}/{world_id}"
    if record.get("name") != variant["name"]:
        fail(f"{label} name disagrees with the campaign variant")
    if record.get("columns") != WIDTH or record.get("rows") != HEIGHT:
        fail(f"{label} must declare the shared {WIDTH}x{HEIGHT} bounds")

    tally = check_blockout(record.get("blockout", {}), terrain, f"{label} blockout")

    layers = record.get("layers")
    if not isinstance(layers, dict) or set(layers) != {
        "ground", "structure", "overhead", "decoration"
    }:
        fail(f"{label} must declare the ground, structure, overhead and "
             "decoration layers")
    ground = hex_layer(
        layers["ground"], f"{label} ground", "ground", terrain, False)
    structure = hex_layer(
        layers["structure"], f"{label} structure", "structure", terrain, True)
    overhead = hex_layer(
        layers["overhead"], f"{label} overhead", "overhead", terrain, None)
    decoration, _ = symbol_layer(
        layers["decoration"], f"{label} decoration", "decoration")
    weather_block = record.get("weather")
    if not isinstance(weather_block, dict):
        fail(f"{label} needs a weather block")
    weather, weather_animated = symbol_layer(
        weather_block, f"{label} weather", "weather")

    base = [-1] * CELL_COUNT
    animated = [0] * CELL_COUNT
    for offset in range(CELL_COUNT):
        if ground[offset] >= 0:
            base[offset] = ground[offset]
        if structure[offset] >= 0:
            base[offset] = structure[offset]
    bound = apply_animated(
        record.get("animated"), base, animated, terrain, label)

    quiet = sum(1 for value in ground if value == FAMILY_BASES["ground"])
    authored_ground = sum(1 for value in ground if value >= 0)
    props = (
        sum(1 for value in overhead if value >= 0)
        + sum(1 for value in decoration if value >= 0)
    )
    cells = float(CELL_COUNT)
    report = {
        "mass": 100.0 * tally["mass"] / cells,
        "interior_mass": 100.0 * tally["interior_mass"] / cells,
        "ground": 100.0 * tally["ground"] / cells,
        "route": 100.0 * tally["route"] / cells,
        "focal": 100.0 * tally["focal"] / cells,
        "props": 100.0 * props / cells,
        "quiet_ground": (
            100.0 * quiet / authored_ground if authored_ground else 0.0
        ),
        "animated_cells": bound,
    }
    check_measured(record, report, label)
    return {
        "zone": zone_id,
        "world": world_id,
        "name": record["name"],
        "zone_index": zone_index,
        "world_index": world_index,
        "base": base,
        "base_animated": animated,
        "decoration": decoration,
        "overhead": overhead,
        "weather": weather,
        "weather_animated": weather_animated,
        "decoration_fallback": fallback_mode(
            layers["decoration"], f"{label} decoration"),
        "overhead_fallback": fallback_mode(
            layers["overhead"], f"{label} overhead"),
        "weather_fallback": fallback_mode(weather_block, f"{label} weather"),
        "report": report,
    }


def check_measured(record: dict, report: dict, label: str) -> None:
    """Keep the reviewed composition numbers in the document honest."""
    composition = record.get("composition")
    if not isinstance(composition, dict):
        fail(f"{label} needs a composition block")
    measured = composition.get("measured")
    if not isinstance(measured, dict):
        fail(f"{label} composition needs a measured block")
    expected = {
        key: (
            round(value, 1) if isinstance(value, float) else value
        )
        for key, value in report.items()
    }
    if measured != expected:
        fail(
            f"{label} composition.measured is stale; recompute it as "
            f"{json.dumps(expected, sort_keys=True)}"
        )


def load_field_maps(source: Path, campaign: Path) -> list[dict]:
    data = load_object(source, "field maps")
    if data.get("schema_version") != 1:
        fail("field maps must declare schema_version 1")
    if data.get("tile_families") != dict(FAMILY_BASES, span=FAMILY_SPAN):
        fail("field map tile families disagree with the runtime atlas layout")
    state = data.get("authoring_state")
    if not isinstance(state, dict) or state.get("human_approved") is not False:
        fail("field maps must record that no human has approved them")
    if state.get("approval_state") != "scaffold":
        fail("field maps are a scaffold until the kit tiles are redrawn")
    zones = load_object(campaign, "campaign").get("zones")
    if not isinstance(zones, list):
        fail("campaign holds no zones")
    maps = data.get("maps")
    if not isinstance(maps, list) or not maps:
        fail("field maps must hold at least one map")
    compiled = [
        compile_map(record, zones, index) for index, record in enumerate(maps)
    ]
    seen = set()
    for record in compiled:
        key = (record["zone_index"], record["world_index"])
        if key in seen:
            fail(f"duplicate field map for {record['zone']}/{record['world']}")
        seen.add(key)
    return compiled


def render_array(values: list[int], indent: str) -> str:
    lines = []
    for start in range(0, len(values), WIDTH):
        row = ", ".join(f"{value:4d}" for value in values[start:start + WIDTH])
        lines.append(f"{indent}{row},")
    return "\n".join(lines)


def render_header(compiled: list[dict], source: Path) -> str:
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    lines = [
        "/* Generated by tools/compile_field_maps.py; do not edit. */",
        "#ifndef KILIX_FANTASY_FIELD_MAP_DATA_H",
        "#define KILIX_FANTASY_FIELD_MAP_DATA_H",
        f"#define FANTASY_FIELD_MAP_SOURCE_SHA256 {c_string(digest)}",
        f"#define FANTASY_FIELD_MAP_COUNT {len(compiled)}",
        "",
        "static const fantasy_field_map "
        "FANTASY_FIELD_MAPS[FANTASY_FIELD_MAP_COUNT] = {",
    ]
    for record in compiled:
        lines.append("    {")
        lines.append(
            f"        {c_string(record['zone'])}, "
            f"{c_string(record['world'])}, {c_string(record['name'])},"
        )
        lines.append(
            f"        {record['zone_index']}, {record['world_index']},"
        )
        lines.append(
            f"        {record['decoration_fallback']}, "
            f"{record['overhead_fallback']}, {record['weather_fallback']},"
        )
        for key in (
            "base", "base_animated", "decoration",
            "overhead", "weather", "weather_animated",
        ):
            lines.append("        {")
            lines.append(render_array(record[key], "            "))
            lines.append("        },")
        lines.append("    },")
    lines.append("};")
    lines.append("")
    lines.append("#endif")
    lines.append("")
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
        directory = os.open(
            path.parent, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--campaign", type=Path, required=True)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", nargs="?", type=Path)
    parser.add_argument("--check-only", action="store_true")
    parser.add_argument("--report", action="store_true")
    args = parser.parse_args()
    compiled = load_field_maps(args.source, args.campaign)
    if args.report or args.check_only:
        for record in compiled:
            report = record["report"]
            print(
                f"PASS field map {record['zone']}/{record['world']} "
                f"mass={report['mass']:.1f}% ground={report['ground']:.1f}% "
                f"route={report['route']:.1f}% focal={report['focal']:.1f}% "
                f"props={report['props']:.1f}% "
                f"quiet-ground={report['quiet_ground']:.1f}% "
                f"animated={report['animated_cells']}"
            )
    if args.check_only:
        return 0
    if args.output is None:
        parser.error("output is required unless --check-only is used")
    write_atomic(args.output, render_header(compiled, args.source))
    print(f"COMPILED field maps {args.source} -> {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
