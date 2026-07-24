#!/usr/bin/env python3
"""Validate cinematic assets and compile localized scene data into C."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import struct
import sys
import tempfile
from typing import Any


MAX_SCENES = 32
MAX_SCRIPT_PAGES = 5
MAX_U32 = (1 << 32) - 1
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
SCENE_ID = re.compile(r"cin\.[a-z0-9]+(?:-[a-z0-9]+)*")
SEMANTIC_ID = re.compile(r"[a-z0-9]+(?:[.-][a-z0-9]+)*")
TEXT_ID = re.compile(r"[a-z0-9]+(?:[.-][a-z0-9]+)*")
SHA256 = re.compile(r"[0-9a-f]{64}")


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"cinematic validation failed: {message}")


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


def safe_path(value: object, context: str) -> PurePosixPath:
    if not isinstance(value, str):
        fail(f"{context} must be a relative path")
    path = PurePosixPath(value)
    if (
        not value
        or path.is_absolute()
        or path.as_posix() != value
        or "." in path.parts
        or ".." in path.parts
        or any(not part for part in path.parts)
    ):
        fail(f"{context} is unsafe")
    return path


def resolve_file(root: Path, value: object, context: str) -> Path:
    relative = safe_path(value, context)
    path = root.joinpath(*relative.parts)
    try:
        resolved = path.resolve(strict=True)
        resolved.relative_to(root)
    except (OSError, ValueError) as exc:
        fail(f"{context} does not resolve inside the project: {exc}")
    if not resolved.is_file():
        fail(f"{context} must resolve to a regular file")
    return resolved


def png_size(path: Path) -> tuple[int, int]:
    try:
        header = path.read_bytes()[:29]
    except OSError as exc:
        fail(f"cannot read PNG {path}: {exc}")
    if (
        len(header) != 29
        or header[:8] != PNG_SIGNATURE
        or header[12:16] != b"IHDR"
    ):
        fail(f"invalid PNG header: {path}")
    width, height, _depth, _color, compression, filtering, interlace = (
        struct.unpack(">IIBBBBB", header[16:29])
    )
    if compression != 0 or filtering != 0 or interlace not in (0, 1):
        fail(f"unsupported PNG methods: {path}")
    return width, height


def ppm_size(path: Path) -> tuple[int, int]:
    try:
        data = path.read_bytes()
    except OSError as exc:
        fail(f"cannot read PPM {path}: {exc}")
    if not data.startswith(b"P6"):
        fail(f"invalid P6 PPM: {path}")
    tokens: list[bytes] = []
    cursor = 2
    while len(tokens) < 3:
        while cursor < len(data) and data[cursor] in b" \t\r\n":
            cursor += 1
        if cursor < len(data) and data[cursor] == ord("#"):
            while cursor < len(data) and data[cursor] not in b"\r\n":
                cursor += 1
            continue
        start = cursor
        while cursor < len(data) and data[cursor] not in b" \t\r\n":
            cursor += 1
        if start == cursor:
            fail(f"truncated PPM header: {path}")
        tokens.append(data[start:cursor])
    try:
        width, height, maximum = (int(token) for token in tokens)
    except ValueError as exc:
        fail(f"invalid PPM dimensions: {path}: {exc}")
    if width <= 0 or height <= 0 or maximum != 255:
        fail(f"unsupported PPM header: {path}")
    if cursor >= len(data) or data[cursor] not in b" \t\r\n":
        fail(f"missing PPM payload delimiter: {path}")
    cursor += 2 if data[cursor : cursor + 2] == b"\r\n" else 1
    if len(data) - cursor != width * height * 3:
        fail(f"PPM payload size mismatch: {path}")
    return width, height


def integer(value: object, context: str, minimum: int, maximum: int) -> int:
    if type(value) is not int or not minimum <= value <= maximum:
        fail(f"{context} must be an integer in {minimum}..{maximum}")
    return value


def semantic_id(value: object, pattern: re.Pattern[str], context: str) -> str:
    if not isinstance(value, str) or pattern.fullmatch(value) is None:
        fail(f"{context} is not a valid semantic ID")
    return value


def localized_string(
    strings: dict[str, Any], value: object, context: str, used: set[str]
) -> tuple[str, str]:
    identifier = semantic_id(value, TEXT_ID, context)
    text = strings.get(identifier)
    if (
        not isinstance(text, str)
        or not 1 <= len(text) <= 160
        or any(ord(character) < 32 or ord(character) == 127 for character in text)
    ):
        fail(f"{context} has no bounded printable localization")
    used.add(identifier)
    return identifier, text


def validate_derivatives(
    document: dict[str, Any], root: Path
) -> dict[str, dict[str, Any]]:
    if document.get("schema_version") != 1 or document.get("game") != "kilix-fantasy":
        fail("derivative ledger identity is invalid")
    provenance = document.get("provenance")
    if (
        not isinstance(provenance, dict)
        or provenance.get("original_project_material_only") is not True
        or provenance.get("source_masters_packaged") is not False
    ):
        fail("derivative provenance is incomplete")
    transform = document.get("transform")
    if not isinstance(transform, dict) or transform != {
        "color_mode": "RGB",
        "crop": {"bottom": 3, "left": 4, "right": 4, "top": 2},
        "cropped_height": 936,
        "cropped_width": 1664,
        "resampler": "Lanczos",
        "source_height": 941,
        "source_width": 1672,
    }:
        fail("derivative transform contract changed")
    records = document.get("scenes")
    if (
        not isinstance(records, list)
        or not 1 <= len(records) <= MAX_SCENES
        or any(not isinstance(record, dict) for record in records)
    ):
        fail("derivative scenes must be a bounded object list")
    by_id: dict[str, dict[str, Any]] = {}
    orders: set[int] = set()
    paths: set[str] = set()
    for record in records:
        identifier = semantic_id(record.get("id"), SCENE_ID, "derivative.id")
        order = integer(record.get("order"), f"{identifier}.order", 1, len(records))
        if identifier in by_id or order in orders:
            fail("derivative IDs and orders must be unique")
        source_hash = record.get("source_sha256")
        if not isinstance(source_hash, str) or SHA256.fullmatch(source_hash) is None:
            fail(f"{identifier}.source_sha256 is invalid")
        source_filename = record.get("source_filename")
        if (
            not isinstance(source_filename, str)
            or PurePosixPath(source_filename).name != source_filename
            or not source_filename.endswith(".png")
        ):
            fail(f"{identifier}.source_filename is invalid")
        for variant, size in (("hd", (640, 360)), ("runtime", (320, 180))):
            item = record.get(variant)
            if not isinstance(item, dict):
                fail(f"{identifier}.{variant} must be an object")
            if (item.get("width"), item.get("height")) != size:
                fail(f"{identifier}.{variant} dimensions are invalid")
            png_value = item.get("png")
            png = resolve_file(root, png_value, f"{identifier}.{variant}.png")
            png_logical = safe_path(
                png_value, f"{identifier}.{variant}.png"
            ).as_posix()
            expected_prefix = f"assets/graphics/cinematics/{variant}/"
            if variant == "runtime":
                expected_prefix = "assets/graphics/cinematics/runtime/"
            if not png_logical.startswith(expected_prefix) or png_logical in paths:
                fail(f"{identifier}.{variant}.png path is invalid or duplicated")
            paths.add(png_logical)
            expected_hash = item.get("sha256_png")
            if (
                not isinstance(expected_hash, str)
                or SHA256.fullmatch(expected_hash) is None
                or file_sha256(png) != expected_hash
                or png_size(png) != size
            ):
                fail(f"{identifier}.{variant}.png integrity check failed")
        runtime = record["runtime"]
        ppm_value = runtime.get("ppm")
        ppm = resolve_file(root, ppm_value, f"{identifier}.runtime.ppm")
        ppm_logical = safe_path(ppm_value, f"{identifier}.runtime.ppm").as_posix()
        expected_ppm = runtime.get("sha256_ppm")
        if (
            not ppm_logical.startswith("assets/graphics/cinematics/runtime/")
            or ppm_logical in paths
            or not isinstance(expected_ppm, str)
            or SHA256.fullmatch(expected_ppm) is None
            or file_sha256(ppm) != expected_ppm
            or ppm_size(ppm) != (320, 180)
        ):
            fail(f"{identifier}.runtime.ppm integrity check failed")
        paths.add(ppm_logical)
        by_id[identifier] = record
        orders.add(order)
    return by_id


def load_cinematics(
    index_path: Path,
    locale_path: Path,
    derivatives_path: Path,
    *,
    root: Path | None = None,
    verify_input_links: bool = True,
) -> dict[str, Any]:
    if root is None:
        try:
            root = index_path.resolve(strict=True).parents[3]
        except (OSError, IndexError) as exc:
            fail(f"cannot infer project root: {exc}")
    try:
        root = root.resolve(strict=True)
    except OSError as exc:
        fail(f"cannot resolve project root: {exc}")
    index = load_object(index_path, "cinematic index")
    locale = load_object(locale_path, "cinematic locale")
    derivatives = load_object(derivatives_path, "derivative ledger")
    if index.get("schema_version") != 1 or index.get("game") != "kilix-fantasy":
        fail("cinematic index identity is invalid")
    if locale.get("schema_version") != 1 or locale.get("locale") != "en-US":
        fail("cinematic locale identity is invalid")
    expected_derivatives = safe_path(
        index.get("derivatives"), "index.derivatives"
    )
    expected_locale = safe_path(index.get("default_locale"), "index.default_locale")
    if verify_input_links:
        try:
            derivatives_relative = derivatives_path.resolve(strict=True).relative_to(
                root
            )
            locale_relative = locale_path.resolve(strict=True).relative_to(root)
        except (OSError, ValueError) as exc:
            fail(f"cinematic inputs must be inside the project: {exc}")
        if (
            expected_derivatives.as_posix() != derivatives_relative.as_posix()
            or expected_locale.as_posix() != locale_relative.as_posix()
        ):
            fail("cinematic index input links do not match compiler inputs")
    strings = locale.get("strings")
    if not isinstance(strings, dict):
        fail("cinematic locale strings must be an object")
    derivative_records = validate_derivatives(derivatives, root)
    scenes = index.get("scenes")
    if (
        not isinstance(scenes, list)
        or not 1 <= len(scenes) <= MAX_SCENES
        or any(not isinstance(scene, dict) for scene in scenes)
    ):
        fail("cinematic scenes must be a bounded object list")
    if len(scenes) != len(derivative_records):
        fail("cinematic and derivative scene counts differ")
    identifiers: set[str] = set()
    triggers: set[str] = set()
    replay_keys: set[str] = set()
    completion_ids: set[str] = set()
    orders: set[int] = set()
    used_strings: set[str] = set()
    compiled: list[dict[str, Any]] = []
    for scene in scenes:
        identifier = semantic_id(scene.get("id"), SCENE_ID, "scene.id")
        order = integer(scene.get("order"), f"{identifier}.order", 1, len(scenes))
        trigger = semantic_id(
            scene.get("trigger_id"), SEMANTIC_ID, f"{identifier}.trigger_id"
        )
        replay_key = semantic_id(
            scene.get("replay_key"), SEMANTIC_ID, f"{identifier}.replay_key"
        )
        if (
            identifier in identifiers
            or trigger in triggers
            or replay_key in replay_keys
            or order in orders
        ):
            fail("scene IDs, triggers, replay keys, and orders must be unique")
        derivative = derivative_records.get(identifier)
        if derivative is None or derivative["order"] != order:
            fail(f"{identifier} has no matching ordered derivative")
        title_id, title = localized_string(
            strings, scene.get("title_text_id"), f"{identifier}.title", used_strings
        )
        chapter_id, chapter = localized_string(
            strings,
            scene.get("chapter_text_id"),
            f"{identifier}.chapter",
            used_strings,
        )
        location_id, location = localized_string(
            strings,
            scene.get("location_text_id"),
            f"{identifier}.location",
            used_strings,
        )
        alt_id, alt = localized_string(
            strings, scene.get("alt_text_id"), f"{identifier}.alt", used_strings
        )
        script = scene.get("script")
        if (
            not isinstance(script, list)
            or not 1 <= len(script) <= MAX_SCRIPT_PAGES
            or any(not isinstance(page, dict) for page in script)
        ):
            fail(f"{identifier}.script must contain 1..{MAX_SCRIPT_PAGES} pages")
        pages: list[dict[str, str]] = []
        page_text_ids: set[str] = set()
        for page_index, page in enumerate(script):
            speaker_id, speaker = localized_string(
                strings,
                page.get("speaker_text_id"),
                f"{identifier}.script[{page_index}].speaker",
                used_strings,
            )
            text_id, text = localized_string(
                strings,
                page.get("text_id"),
                f"{identifier}.script[{page_index}].text",
                used_strings,
            )
            if text_id in page_text_ids:
                fail(f"{identifier} repeats a script text ID")
            page_text_ids.add(text_id)
            pages.append(
                {
                    "speaker_id": speaker_id,
                    "speaker": speaker,
                    "text_id": text_id,
                    "text": text,
                }
            )
        requires = integer(
            scene.get("requires_world_flags"),
            f"{identifier}.requires_world_flags",
            0,
            MAX_U32,
        )
        completion = scene.get("on_complete")
        if not isinstance(completion, dict):
            fail(f"{identifier}.on_complete must be an object")
        completion_id = semantic_id(
            completion.get("id"), SEMANTIC_ID, f"{identifier}.on_complete.id"
        )
        if completion_id in completion_ids:
            fail("cinematic completion IDs must be unique")
        completion_flags = integer(
            completion.get("world_flags"),
            f"{identifier}.on_complete.world_flags",
            0,
            MAX_U32,
        )
        completion_stage = integer(
            completion.get("quest_stage_minimum"),
            f"{identifier}.on_complete.quest_stage_minimum",
            0,
            99,
        )
        completion_message_id, completion_message = localized_string(
            strings,
            completion.get("message_text_id"),
            f"{identifier}.on_complete.message",
            used_strings,
        )
        fallback_zone = integer(
            scene.get("fallback_zone"), f"{identifier}.fallback_zone", 0, 15
        )
        safe_bottom = scene.get("dialogue_safe_bottom")
        if (
            not isinstance(safe_bottom, (int, float))
            or isinstance(safe_bottom, bool)
            or not 0.2 <= float(safe_bottom) <= 0.4
        ):
            fail(f"{identifier}.dialogue_safe_bottom is invalid")
        if scene.get("skippable") is not True:
            fail(f"{identifier} must explicitly be skippable")
        compiled.append(
            {
                "id": identifier,
                "order": order,
                "trigger": trigger,
                "replay_key": replay_key,
                "title_id": title_id,
                "title": title,
                "chapter_id": chapter_id,
                "chapter": chapter,
                "location_id": location_id,
                "location": location,
                "alt_id": alt_id,
                "alt": alt,
                "runtime_path": derivative["runtime"]["png"],
                "hd_path": derivative["hd"]["png"],
                "pages": pages,
                "requires": requires,
                "completion_id": completion_id,
                "completion_flags": completion_flags,
                "completion_stage": completion_stage,
                "completion_message_id": completion_message_id,
                "completion_message": completion_message,
                "fallback_zone": fallback_zone,
            }
        )
        identifiers.add(identifier)
        triggers.add(trigger)
        replay_keys.add(replay_key)
        completion_ids.add(completion_id)
        orders.add(order)
    unknown_strings = set(strings) - used_strings
    if unknown_strings:
        fail(f"locale contains unused strings: {sorted(unknown_strings)}")
    compiled.sort(key=lambda scene: scene["order"])
    return {
        "scenes": compiled,
        "index_sha256": file_sha256(index_path),
        "locale_sha256": file_sha256(locale_path),
        "derivatives_sha256": file_sha256(derivatives_path),
    }


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def render_header(data: dict[str, Any]) -> str:
    scenes = data["scenes"]
    lines = [
        "/* Generated by tools/compile_cinematics.py; do not edit. */",
        "#ifndef KILIX_FANTASY_CINEMATIC_DATA_H",
        "#define KILIX_FANTASY_CINEMATIC_DATA_H",
        f"#define FANTASY_CINEMATIC_INDEX_SHA256 {c_string(data['index_sha256'])}",
        f"#define FANTASY_CINEMATIC_LOCALE_SHA256 {c_string(data['locale_sha256'])}",
        (
            "#define FANTASY_CINEMATIC_DERIVATIVES_SHA256 "
            f"{c_string(data['derivatives_sha256'])}"
        ),
        f"#define FANTASY_CINEMATIC_COUNT {len(scenes)}",
        (
            "static const fantasy_cinematic_data "
            "FANTASY_CINEMATICS[FANTASY_CINEMATIC_COUNT] = {"
        ),
    ]
    for scene in scenes:
        pages = [
            "{" + ", ".join(
                c_string(page[field])
                for field in ("speaker_id", "speaker", "text_id", "text")
            ) + "}"
            for page in scene["pages"]
        ]
        pages.extend("{0}" for _ in range(MAX_SCRIPT_PAGES - len(pages)))
        values = [
            c_string(scene["id"]),
            c_string(scene["trigger"]),
            c_string(scene["replay_key"]),
            c_string(scene["title_id"]),
            c_string(scene["title"]),
            c_string(scene["chapter_id"]),
            c_string(scene["chapter"]),
            c_string(scene["location_id"]),
            c_string(scene["location"]),
            c_string(scene["alt_id"]),
            c_string(scene["alt"]),
            c_string(scene["runtime_path"]),
            c_string(scene["hd_path"]),
            str(scene["requires"]),
            c_string(scene["completion_id"]),
            str(scene["completion_flags"]),
            str(scene["completion_stage"]),
            c_string(scene["completion_message_id"]),
            c_string(scene["completion_message"]),
            str(scene["fallback_zone"]),
            str(len(scene["pages"])),
            "true",
            "{" + ", ".join(pages) + "}",
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend(("};", "#endif", ""))
    return "\n".join(lines)


def write_atomic(path: Path, contents: str) -> None:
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
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("index", type=Path)
    parser.add_argument("locale", type=Path)
    parser.add_argument("derivatives", type=Path)
    parser.add_argument("output", nargs="?", type=Path)
    parser.add_argument("--check-only", action="store_true")
    args = parser.parse_args()
    data = load_cinematics(args.index, args.locale, args.derivatives)
    if args.check_only:
        print(
            f"PASS cinematics scenes={len(data['scenes'])} "
            f"locale=en-US assets={len(data['scenes']) * 3}"
        )
        return 0
    if args.output is None:
        parser.error("output is required unless --check-only is used")
    write_atomic(args.output, render_header(data))
    print(f"COMPILED cinematics {args.index} -> {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
