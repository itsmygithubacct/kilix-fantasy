#!/usr/bin/env python3
"""Validate native cinematic staging and compile it into a C header."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from typing import Any, NoReturn

# The compiler is also loaded by file path from the test suite, so it puts its
# own directory on the import path before reaching for a sibling catalog.
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

from native_character_catalog import (  # noqa: E402
    BATTLE_POSE_COLUMN_COUNT,
    FIELD_POSE_COLUMN_COUNT,
)


SCENE_ID = re.compile(r"cin\.[a-z0-9]+(?:-[a-z0-9]+)*")
SHA256 = re.compile(r"[0-9a-f]{64}")
COLOR = re.compile(r"#[0-9a-fA-F]{6}")
MAX_SCENES = 32
MAX_LAYERS = 48
MAX_KEYS = 4
MAX_PAGES = 5
KIND_IDS = {
    "rect": 0,
    "line": 1,
    "ellipse": 2,
    "character": 3,
    "item-effect": 4,
    "vehicle": 5,
    "enemy": 6,
    "party-battle": 7,
    "environment": 8,
    "interface": 9,
    "label": 10,
}
ATLAS_BOUNDS = {
    # Cinematics stage the roster rows only; the pose columns are the spec 8.6
    # field vocabulary and the spec 9.4 battle vocabulary, which are separate
    # sheets with separate column counts.
    "character": (FIELD_POSE_COLUMN_COUNT, 16),
    "item-effect": (8, 4),
    "vehicle": (4, 2),
    "enemy": (3, 125),
    "party-battle": (BATTLE_POSE_COLUMN_COUNT, 16),
    "environment": (128, 38),
    "interface": (8, 4),
}
BACKDROP_IDS = {
    "verdant-march": 0,
    "rootglass-hollow": 1,
    "sky-archive": 2,
    "crown-crater": 3,
}


def fail(message: str) -> NoReturn:
    raise SystemExit(f"native cinematic validation failed: {message}")


def load_object(path: Path, context: str) -> dict[str, Any]:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
        fail(f"cannot read {context}: {exc}")
    if not isinstance(value, dict):
        fail(f"{context} root must be an object")
    return value


def file_sha256(path: Path) -> str:
    digest = hashlib.sha256()
    try:
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
    except OSError as exc:
        fail(f"cannot hash {path}: {exc}")
    return digest.hexdigest()


def integer(value: object, context: str, minimum: int, maximum: int) -> int:
    if type(value) is not int or not minimum <= value <= maximum:
        fail(f"{context} must be an integer in {minimum}..{maximum}")
    return value


def boolean(value: object, context: str) -> bool:
    if type(value) is not bool:
        fail(f"{context} must be boolean")
    return value


def color(value: object, context: str) -> int:
    if not isinstance(value, str) or COLOR.fullmatch(value) is None:
        fail(f"{context} must be #RRGGBB")
    return int(value[1:], 16)


def track(
    value: object,
    context: str,
    loop_frames: int,
    minimum: int,
    maximum: int,
    *,
    required: bool = False,
) -> list[tuple[int, int]]:
    if value is None and not required:
        return []
    if (
        not isinstance(value, list)
        or not (2 if required else 1) <= len(value) <= MAX_KEYS
    ):
        qualifier = "2" if required else "1"
        fail(f"{context} must contain {qualifier}..{MAX_KEYS} keyframes")
    result: list[tuple[int, int]] = []
    previous = -1
    for position, record in enumerate(value):
        if not isinstance(record, dict) or set(record) != {"frame", "value"}:
            fail(f"{context}[{position}] must contain frame and value")
        frame = integer(
            record["frame"], f"{context}[{position}].frame", 0,
            loop_frames - 1,
        )
        item = integer(
            record["value"], f"{context}[{position}].value",
            minimum, maximum,
        )
        if frame <= previous:
            fail(f"{context} frames must be strictly increasing")
        previous = frame
        result.append((frame, item))
    if required and (
        result[0][0] != 0 or result[-1][0] != loop_frames - 1
    ):
        fail(f"{context} must span frame 0 through {loop_frames - 1}")
    return result


def page_mask(value: object, context: str, page_count: int) -> int:
    if value == "all":
        return (1 << page_count) - 1
    if (
        not isinstance(value, list)
        or not value
        or len(value) != len(set(value))
    ):
        fail(f"{context} must be 'all' or a unique non-empty page list")
    mask = 0
    for position, item in enumerate(value):
        page = integer(
            item, f"{context}[{position}]", 0, page_count - 1
        )
        mask |= 1 << page
    return mask


def load_scene_contract(index: dict[str, Any]) -> list[tuple[str, int]]:
    if (
        index.get("schema_version") != 1
        or index.get("game") != "kilix-fantasy"
    ):
        fail("cinematic index identity is invalid")
    scenes = index.get("scenes")
    if (
        not isinstance(scenes, list)
        or not 1 <= len(scenes) <= MAX_SCENES
        or any(not isinstance(scene, dict) for scene in scenes)
    ):
        fail("cinematic index scenes are invalid")
    result: list[tuple[str, int]] = []
    for position, scene in enumerate(scenes):
        identifier = scene.get("id")
        script = scene.get("script")
        if (
            not isinstance(identifier, str)
            or SCENE_ID.fullmatch(identifier) is None
            or scene.get("order") != position + 1
            or not isinstance(script, list)
            or not 1 <= len(script) <= MAX_PAGES
        ):
            fail(f"cinematic index scene {position} is invalid")
        result.append((identifier, len(script)))
    return result


def load_composition_contract(
    ledger: dict[str, Any],
    scene_contract: list[tuple[str, int]],
) -> list[str]:
    if (
        ledger.get("schema_version") != 1
        or ledger.get("game") != "kilix-fantasy"
        or ledger.get("provenance") != {
            "original_project_material_only": True,
            "source_masters_packaged": False,
        }
    ):
        fail("cinematic derivative ledger identity/provenance is invalid")
    scenes = ledger.get("scenes")
    if (
        not isinstance(scenes, list)
        or len(scenes) != len(scene_contract)
        or any(not isinstance(scene, dict) for scene in scenes)
    ):
        fail("cinematic derivative scene count is invalid")
    result: list[str] = []
    for position, (scene, expected) in enumerate(
        zip(scenes, scene_contract)
    ):
        identifier, _ = expected
        source_hash = scene.get("source_sha256")
        if (
            scene.get("id") != identifier
            or scene.get("order") != position + 1
            or not isinstance(source_hash, str)
            or SHA256.fullmatch(source_hash) is None
        ):
            fail(f"cinematic derivative scene {position} is invalid")
        result.append(source_hash)
    return result


def compile_layer(
    record: object,
    context: str,
    page_count: int,
    loop_frames: int,
) -> dict[str, Any]:
    if not isinstance(record, dict):
        fail(f"{context} must be an object")
    kind = record.get("kind")
    if kind not in KIND_IDS:
        fail(f"{context}.kind is unsupported")
    x = integer(record.get("x"), f"{context}.x", -96, 352)
    y = integer(record.get("y"), f"{context}.y", -96, 224)
    x2 = integer(record.get("x2", x), f"{context}.x2", -96, 352)
    y2 = integer(record.get("y2", y), f"{context}.y2", -96, 224)
    width = integer(record.get("width", 0), f"{context}.width", 0, 320)
    height = integer(
        record.get("height", 0), f"{context}.height", 0, 224
    )
    alpha = integer(record.get("alpha", 255), f"{context}.alpha", 0, 255)
    mirror = boolean(record.get("mirror", False), f"{context}.mirror")
    parallax = integer(
        record.get("parallax", 0), f"{context}.parallax", 0, 3
    )
    pages = page_mask(record.get("pages", "all"), f"{context}.pages", page_count)
    layer_color = color(record.get("color", "#ffffff"), f"{context}.color")
    column = 0
    row = 0
    if kind in ATLAS_BOUNDS:
        columns, rows = ATLAS_BOUNDS[kind]
        column = integer(
            record.get("column"), f"{context}.column", 0, columns - 1
        )
        row = integer(record.get("row"), f"{context}.row", 0, rows - 1)
    if kind == "rect" and (width == 0 or height == 0):
        fail(f"{context} rectangle dimensions must be positive")
    if kind == "line":
        width = integer(
            record.get("width", 1), f"{context}.width", 1, 8
        )
        if x == x2 and y == y2:
            fail(f"{context} line endpoints must differ")
    if kind == "ellipse" and (width == 0 or height == 0):
        fail(f"{context} ellipse radii must be positive")
    text = record.get("text", "")
    if kind == "label":
        if (
            not isinstance(text, str)
            or not 1 <= len(text) <= 31
            or any(ord(character) < 32 or ord(character) > 126
                   for character in text)
        ):
            fail(f"{context}.text must be 1..31 printable ASCII characters")
    elif text not in ("", None):
        fail(f"{context}.text is only valid for labels")
    return {
        "kind": KIND_IDS[kind],
        "column": column,
        "row": row,
        "x": x,
        "y": y,
        "x2": x2,
        "y2": y2,
        "width": width,
        "height": height,
        "color": layer_color,
        "alpha": alpha,
        "page_mask": pages,
        "mirror": int(mirror),
        "parallax": parallax,
        "text": text if isinstance(text, str) else "",
        "x_track": track(
            record.get("x_track"), f"{context}.x_track",
            loop_frames, -96, 352,
        ),
        "y_track": track(
            record.get("y_track"), f"{context}.y_track",
            loop_frames, -96, 224,
        ),
        "alpha_track": track(
            record.get("alpha_track"), f"{context}.alpha_track",
            loop_frames, 0, 255,
        ),
    }


def compile_manifest(
    document: dict[str, Any],
    contract: list[tuple[str, int]],
    composition_hashes: list[str],
) -> dict[str, Any]:
    if (
        document.get("schema_version") != 1
        or document.get("game") != "kilix-fantasy"
        or document.get("profile") != "classic-native"
    ):
        fail("native cinematic manifest identity is invalid")
    if document.get("canvas") != {
        "width": 256,
        "height": 224,
        "stage_height": 152,
        "fps": 60,
        "dialogue_safe_bottom": 72,
    }:
        fail("native cinematic canvas contract changed")
    if document.get("scaling") != "nearest-neighbor-integer-only":
        fail("native cinematic scaling policy changed")
    palette_budget = integer(
        document.get("palette_budget"), "palette_budget", 16, 256
    )
    scenes = document.get("scenes")
    if (
        not isinstance(scenes, list)
        or len(scenes) != len(contract)
        or len(composition_hashes) != len(contract)
        or any(not isinstance(scene, dict) for scene in scenes)
    ):
        fail("native scene count differs from cinematic index")
    compiled: list[dict[str, Any]] = []
    for position, (scene, expected) in enumerate(zip(scenes, contract)):
        identifier, page_count = expected
        context = f"scenes[{position}]"
        if scene.get("id") != identifier or scene.get("order") != position + 1:
            fail(f"{context} identity/order differs from cinematic index")
        source_hash = scene.get("composition_source_sha256")
        if (
            not isinstance(source_hash, str)
            or SHA256.fullmatch(source_hash) is None
        ):
            fail(f"{context}.composition_source_sha256 is invalid")
        if source_hash != composition_hashes[position]:
            fail(
                f"{context}.composition_source_sha256 differs from "
                "the derivative ledger"
            )
        backdrop = scene.get("backdrop")
        if backdrop not in BACKDROP_IDS:
            fail(f"{context}.backdrop is unsupported")
        loop_frames = integer(
            scene.get("loop_frames"), f"{context}.loop_frames", 30, 600
        )
        reduced_frame = integer(
            scene.get("reduced_motion_frame"),
            f"{context}.reduced_motion_frame", 0, loop_frames - 1,
        )
        camera_x = track(
            scene.get("camera_x"), f"{context}.camera_x",
            loop_frames, -32, 32, required=True,
        )
        camera_y = track(
            scene.get("camera_y"), f"{context}.camera_y",
            loop_frames, -32, 32, required=True,
        )
        tint_color = color(
            scene.get("tint_color"), f"{context}.tint_color"
        )
        tint_alpha = track(
            scene.get("tint_alpha"), f"{context}.tint_alpha",
            loop_frames, 0, 96, required=True,
        )
        layers = scene.get("layers")
        if (
            not isinstance(layers, list)
            or not 1 <= len(layers) <= MAX_LAYERS
        ):
            fail(f"{context}.layers must contain 1..{MAX_LAYERS} records")
        actor_size = integer(
            scene.get("actor_size", 0), f"{context}.actor_size", 0, 92
        )
        compiled_layers = [
            compile_layer(
                layer, f"{context}.layers[{layer_index}]",
                page_count, loop_frames,
            )
            for layer_index, layer in enumerate(layers)
        ]
        standing_area = scene.get("standing_area")
        if standing_area is not None:
            if not isinstance(standing_area, dict) or set(standing_area) != {
                "left", "top", "right", "bottom"
            }:
                fail(f"{context}.standing_area must contain left/top/right/bottom")
            left, right = [integer(standing_area[key], f"{context}.{key}", 0, 256)
                           for key in ("left", "right")]
            top, bottom = [integer(standing_area[key], f"{context}.{key}", 0, 152)
                           for key in ("top", "bottom")]
            if left >= right or top >= bottom:
                fail(f"{context}.standing_area must have positive extent")
            for layer_index, layer in enumerate(compiled_layers):
                if layer["kind"] != KIND_IDS["character"]:
                    continue
                # These areas name stable floors in the painted background.
                # Linear tracks stay inside a rectangle if all endpoints do.
                xs = [layer["x"]] + [value for _, value in layer["x_track"]]
                ys = [layer["y"]] + [value for _, value in layer["y_track"]]
                if (layer["parallax"] != 0 or min(xs) < left or max(xs) > right
                        or min(ys) < top or max(ys) > bottom):
                    fail(f"{context}.layers[{layer_index}] feet leave the painted standing area")
        compiled.append(
            {
                "id": identifier,
                "backdrop": BACKDROP_IDS[backdrop],
                "page_count": page_count,
                "loop_frames": loop_frames,
                "reduced_frame": reduced_frame,
                "actor_size": actor_size,
                "tint_color": tint_color,
                "camera_x": camera_x,
                "camera_y": camera_y,
                "tint_alpha": tint_alpha,
                "layers": compiled_layers,
            }
        )
    return {"palette_budget": palette_budget, "scenes": compiled}


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def c_track(keys: list[tuple[int, int]]) -> str:
    values = [f"{{{frame}, {value}}}" for frame, value in keys]
    values.extend("{0, 0}" for _ in range(MAX_KEYS - len(values)))
    return "{" + f"{len(keys)}, {{{', '.join(values)}}}" + "}"


def render_header(
    compiled: dict[str, Any],
    manifest_hash: str,
    index_hash: str,
    derivatives_hash: str,
) -> str:
    lines = [
        "/* Generated by tools/compile_native_cinematics.py; do not edit. */",
        "#ifndef KILIX_FANTASY_NATIVE_CINEMATIC_DATA_H",
        "#define KILIX_FANTASY_NATIVE_CINEMATIC_DATA_H",
        (
            "#define FANTASY_NATIVE_CINEMATIC_MANIFEST_SHA256 "
            f"{c_string(manifest_hash)}"
        ),
        (
            "#define FANTASY_NATIVE_CINEMATIC_INDEX_SHA256 "
            f"{c_string(index_hash)}"
        ),
        (
            "#define FANTASY_NATIVE_CINEMATIC_DERIVATIVES_SHA256 "
            f"{c_string(derivatives_hash)}"
        ),
        (
            "#define FANTASY_NATIVE_CINEMATIC_PALETTE_BUDGET "
            f"{compiled['palette_budget']}"
        ),
        (
            "#define FANTASY_NATIVE_CINEMATIC_SCENE_COUNT "
            f"{len(compiled['scenes'])}"
        ),
        "",
    ]
    for scene_index, scene in enumerate(compiled["scenes"]):
        lines.append(
            "static const fantasy_native_cinematic_layer "
            f"FANTASY_NATIVE_CINEMATIC_LAYERS_{scene_index}[] = {{"
        )
        for layer in scene["layers"]:
            lines.append(
                "    {"
                f"{layer['kind']}, {layer['column']}, {layer['row']}, "
                f"{layer['x']}, {layer['y']}, {layer['x2']}, {layer['y2']}, "
                f"{layer['width']}, {layer['height']}, "
                f"UINT32_C(0x{layer['color']:06x}), {layer['alpha']}, "
                f"UINT32_C(0x{layer['page_mask']:08x}), "
                f"{layer['mirror']}, {layer['parallax']}, "
                f"{c_string(layer['text'])}, "
                f"{c_track(layer['x_track'])}, "
                f"{c_track(layer['y_track'])}, "
                f"{c_track(layer['alpha_track'])}"
                "},"
            )
        lines.append("};")
        lines.append("")
    lines.append(
        "static const fantasy_native_cinematic_scene "
        "FANTASY_NATIVE_CINEMATIC_SCENES"
        "[FANTASY_NATIVE_CINEMATIC_SCENE_COUNT] = {"
    )
    for scene_index, scene in enumerate(compiled["scenes"]):
        lines.append(
            "    {"
            f"{c_string(scene['id'])}, {scene['backdrop']}, "
            f"{scene['page_count']}, {scene['loop_frames']}, "
            f"{scene['reduced_frame']}, {scene['actor_size']}, "
            f"UINT32_C(0x{scene['tint_color']:06x}), "
            f"{c_track(scene['camera_x'])}, "
            f"{c_track(scene['camera_y'])}, "
            f"{c_track(scene['tint_alpha'])}, "
            f"FANTASY_NATIVE_CINEMATIC_LAYERS_{scene_index}, "
            f"{len(scene['layers'])}"
            "},"
        )
    lines.extend(["};", "", "#endif", ""])
    return "\n".join(lines)


def write_atomic(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=path.name + ".", dir=path.parent
    )
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8", newline="\n") as stream:
            stream.write(text)
        os.replace(temporary_name, path)
    finally:
        try:
            os.unlink(temporary_name)
        except FileNotFoundError:
            pass


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("manifest", type=Path)
    parser.add_argument("index", type=Path)
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--derivatives", required=True, type=Path)
    parser.add_argument("--check-only", action="store_true")
    arguments = parser.parse_args()
    document = load_object(arguments.manifest, "native cinematic manifest")
    index = load_object(arguments.index, "cinematic index")
    derivatives = load_object(
        arguments.derivatives, "cinematic derivative ledger"
    )
    scene_contract = load_scene_contract(index)
    compiled = compile_manifest(
        document,
        scene_contract,
        load_composition_contract(derivatives, scene_contract),
    )
    header = render_header(
        compiled,
        file_sha256(arguments.manifest),
        file_sha256(arguments.index),
        file_sha256(arguments.derivatives),
    )
    if not arguments.check_only:
        if arguments.output is None:
            fail("output path is required unless --check-only is used")
        write_atomic(arguments.output, header)
    print(
        "PASS native-cinematics "
        f"scenes={len(compiled['scenes'])} "
        f"layers={sum(len(scene['layers']) for scene in compiled['scenes'])} "
        "canvas=256x224 fps=60 integer-tracks=yes"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
