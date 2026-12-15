#!/usr/bin/env python3
"""Validate and compile Kilix Fantasy's runtime localization catalog."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from typing import Any


GAME = "kilix-fantasy"
LOCALE = "en-US"
STRING_ID = re.compile(
    r"^[a-z][a-z0-9]*(?:\.[a-z0-9]+(?:-[a-z0-9]+)*)+$"
)
PLACEHOLDER = re.compile(r"\{([a-z][a-z0-9-]*)\}")
DOMAINS = ("dialogue", "battle", "equipment", "ability")
DOMAIN_ENUMS = {
    "dialogue": "GAME_LOCALIZATION_DIALOGUE",
    "battle": "GAME_LOCALIZATION_BATTLE",
    "equipment": "GAME_LOCALIZATION_EQUIPMENT",
    "ability": "GAME_LOCALIZATION_ABILITY",
}
LAYOUTS = {
    "dialogue": {
        "id": "layout.dialogue",
        "columns": 38,
        "lines": 5,
        "overflow": "reject",
    },
    "battle": {
        "id": "layout.battle",
        "columns": 47,
        "lines": 3,
        "overflow": "reject",
    },
    "equipment": {
        "id": "layout.equipment",
        "columns": 38,
        "lines": 3,
        "overflow": "reject",
    },
    "ability": {
        "id": "layout.ability",
        "columns": 47,
        "lines": 3,
        "overflow": "reject",
    },
}
DEFAULT_TEMPLATES = [
    {
        "id": "dialogue.scene-step",
        "domain": "dialogue",
        "variables": {},
        "one": "AUTHORED SCENE // STEP {count}",
        "other": "AUTHORED SCENE // STEP {count}",
    },
    {
        "id": "battle.hit-points",
        "domain": "battle",
        "variables": {
            "source": "Bellweather Clapper",
            "target": "Mira Stormwritten",
        },
        "one": "{source} hits {target} for {count} point.",
        "other": "{source} hits {target} for {count} points.",
    },
    {
        "id": "equipment.carried-count",
        "domain": "equipment",
        "variables": {},
        "one": "{count} good carried",
        "other": "{count} goods carried",
    },
    {
        "id": "ability.magic-cost",
        "domain": "ability",
        "variables": {
            "ability": "Unnecessarily Extended Ability",
        },
        "one": "{ability} costs {count} MP.",
        "other": "{ability} costs {count} MP.",
    },
]
TEXT_INSTRUCTION_OPS = {"dialogue", "choice", "objective"}
# Interface chrome owned by the runtime rather than by campaign content.
# Spec 10.2 requires ordinary labels in title case with no internal
# abbreviations, so the player-facing spelling lives here and the runtime
# reads it through game_localization_lookup().
INTERFACE_STRINGS: list[tuple[str, str, str]] = [
    ("battle", "command-attack", "Attack"),
    ("battle", "command-magic", "Magic"),
    ("battle", "command-item", "Item"),
    ("battle", "command-defend", "Defend"),
    ("battle", "command-row", "Row"),
    ("battle", "command-scan", "Scan"),
    ("battle", "command-unique", "Kit"),
    ("battle", "command-summon", "Summon"),
    ("battle", "command-unknown", "Command"),
    ("battle", "objective-defeat-all", "Defeat All"),
    ("battle", "objective-survive", "Survive"),
    ("battle", "objective-protect", "Protect"),
    ("battle", "objective-scripted", "Scripted"),
    ("battle", "condition-none", "OK"),
    ("battle", "condition-ko", "KO"),
    ("battle", "condition-poison", "Poison"),
    ("battle", "condition-silence", "Silence"),
    ("battle", "condition-blind", "Blind"),
    ("battle", "condition-sleep", "Sleep"),
    ("battle", "condition-confusion", "Confuse"),
    ("battle", "condition-berserk", "Berserk"),
    ("battle", "condition-charm", "Charm"),
    ("battle", "condition-haste", "Haste"),
    ("battle", "condition-slow", "Slow"),
    ("battle", "condition-stop", "Stop"),
    ("battle", "condition-reflect", "Reflect"),
    ("battle", "condition-regen", "Regen"),
    ("battle", "condition-sap", "Sap"),
    ("battle", "condition-float", "Float"),
    ("battle", "condition-doom", "Doom"),
    ("battle", "condition-vanish", "Vanish"),
    ("dialogue", "system-menu-resume", "Resume"),
    ("dialogue", "system-menu-save", "Save"),
    ("dialogue", "system-menu-load", "Load"),
    ("dialogue", "system-menu-items", "Items"),
    ("dialogue", "system-menu-ledger", "Ledger"),
    ("dialogue", "system-menu-guide", "Guide"),
    ("dialogue", "system-menu-settings", "Settings"),
    ("dialogue", "system-menu-battle", "Battle"),
    ("dialogue", "system-menu-quit", "Quit"),
    ("dialogue", "system-menu-unknown", "System"),
]


def fail(message: str) -> None:
    raise SystemExit(message)


def load_object(path: Path, label: str) -> dict[str, Any]:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"cannot read {label}: {exc}")
    if not isinstance(value, dict):
        fail(f"{label} must be an object")
    return value


def printable_ascii(value: object, maximum: int = 192) -> bool:
    return (
        isinstance(value, str)
        and 0 < len(value) <= maximum
        and all(32 <= ord(character) <= 126 for character in value)
    )


def source_string_id(domain: str, record_id: str, field: str) -> str:
    return f"{domain}.{record_id}.{field.replace('_', '-')}"


def extract_strings(
    campaign: dict[str, Any], rules: dict[str, Any]
) -> dict[str, tuple[str, str]]:
    """Return stable string ID -> (domain, source value)."""
    extracted: dict[str, tuple[str, str]] = {}

    def add(identifier: str, domain: str, value: object) -> None:
        if (
            domain not in DOMAINS
            or STRING_ID.fullmatch(identifier) is None
            or not printable_ascii(value)
            or identifier in extracted
        ):
            fail(f"localizable source is invalid: {identifier}")
        extracted[identifier] = (domain, str(value))

    for collection in ("commands", "spells", "summons"):
        singular = collection[:-1]
        for record in campaign.get(collection, []):
            record_id = record.get("id") if isinstance(record, dict) else None
            if not isinstance(record_id, str):
                fail(f"{collection} localization identity is invalid")
            add(
                source_string_id("ability", record_id, "name"),
                "ability",
                record.get("name"),
            )
            add(
                source_string_id("ability", record_id, "description"),
                "ability",
                record.get("description"),
            )
            if singular == "spell":
                add(
                    source_string_id("ability", record_id, "category"),
                    "ability",
                    record.get("category"),
                )

    for record in campaign.get("gear", []):
        record_id = record.get("id") if isinstance(record, dict) else None
        if not isinstance(record_id, str):
            fail("gear localization identity is invalid")
        add(
            source_string_id("equipment", record_id, "name"),
            "equipment",
            record.get("name"),
        )
        add(
            source_string_id("equipment", record_id, "description"),
            "equipment",
            record.get("description"),
        )

    for record in campaign.get("items", []):
        record_id = record.get("id") if isinstance(record, dict) else None
        if not isinstance(record_id, str):
            fail("item localization identity is invalid")
        add(
            source_string_id("battle", record_id, "name"),
            "battle",
            record.get("name"),
        )
        add(
            source_string_id("battle", record_id, "description"),
            "battle",
            record.get("description"),
        )

    try:
        enemy_ids = rules["stable_ids"]["collections"]["enemy"]
    except (KeyError, TypeError):
        fail("enemy stable IDs are absent from the rules contract")
    enemies = campaign.get("enemies")
    if (
        not isinstance(enemies, list)
        or not isinstance(enemy_ids, list)
        or len(enemies) != len(enemy_ids)
    ):
        fail("enemy localization catalog differs from stable IDs")
    for record, record_id in zip(enemies, enemy_ids, strict=True):
        if not isinstance(record, dict) or not isinstance(record_id, str):
            fail("enemy localization identity is invalid")
        add(
            source_string_id("battle", record_id, "name"),
            "battle",
            record.get("name"),
        )

    for record in campaign.get("speakers", []):
        record_id = record.get("id") if isinstance(record, dict) else None
        if not isinstance(record_id, str):
            fail("speaker localization identity is invalid")
        add(
            source_string_id("dialogue", record_id, "name"),
            "dialogue",
            record.get("name"),
        )

    for event in campaign.get("events", []):
        event_id = event.get("id") if isinstance(event, dict) else None
        lines = event.get("lines") if isinstance(event, dict) else None
        if not isinstance(event_id, str) or not isinstance(lines, list):
            fail("event localization identity is invalid")
        for index, value in enumerate(lines):
            if value:
                add(
                    source_string_id(
                        "dialogue", event_id, f"line-{index + 1}"
                    ),
                    "dialogue",
                    value,
                )

    for script in campaign.get("scripts", []):
        script_id = script.get("id") if isinstance(script, dict) else None
        if not isinstance(script_id, str):
            fail("script localization identity is invalid")
        for stream_name in ("program", "skip"):
            stream = script.get(stream_name)
            if not isinstance(stream, list):
                fail("script localization stream is invalid")
            for index, instruction in enumerate(stream):
                if (
                    isinstance(instruction, dict)
                    and instruction.get("op") in TEXT_INSTRUCTION_OPS
                    and instruction.get("text")
                ):
                    add(
                        source_string_id(
                            "dialogue",
                            script_id,
                            f"{stream_name}.step-{index + 1:03d}",
                        ),
                        "dialogue",
                        instruction["text"],
                    )

    for collection, namespace, fields in (
        (
            "map_interactions",
            "interaction",
            ("text", "locked_text"),
        ),
        (
            "air_destinations",
            "destination",
            ("name", "text", "locked_text"),
        ),
        ("services", "service", ("name", "message")),
    ):
        for record in campaign.get(collection, []):
            record_id = record.get("id") if isinstance(record, dict) else None
            if not isinstance(record_id, str):
                fail(f"{namespace} localization identity is invalid")
            for field in fields:
                value = record.get(field)
                if value:
                    add(
                        source_string_id("dialogue", record_id, field),
                        "dialogue",
                        value,
                    )

    field_guide = campaign.get("field_guide")
    if not isinstance(field_guide, dict):
        fail("field-guide localization catalog is invalid")
    for collection, fields in (
        ("leads", ("title", "summary", "location")),
        ("tutorials", ("title", "text")),
    ):
        for record in field_guide.get(collection, []):
            record_id = record.get("id") if isinstance(record, dict) else None
            if not isinstance(record_id, str):
                fail("field-guide localization identity is invalid")
            for field in fields:
                add(
                    source_string_id("dialogue", record_id, field),
                    "dialogue",
                    record.get(field),
                )

    for domain, record_id, value in INTERFACE_STRINGS:
        add(source_string_id(domain, record_id, "label"), domain, value)

    return dict(sorted(extracted.items()))


def pseudo_expand(source: str) -> str:
    output = ["["]
    for glyph in source:
        output.append(glyph)
        if glyph in "AEIOUaeiou":
            output.append("~")
    output.append("]")
    return "".join(output)


def wrap_complete(text: str, columns: int, line_capacity: int) -> bool:
    cursor = 0
    count = 0
    length = len(text)
    while cursor < length and count < line_capacity:
        while cursor < length and text[cursor] == " ":
            cursor += 1
        if cursor >= length:
            break
        remaining = length - cursor
        take = min(remaining, columns)
        if take < remaining:
            split = take
            while split > columns // 2 and text[cursor + split] != " ":
                split -= 1
            if split > columns // 2:
                take = split
        cursor += take
        while cursor < length and text[cursor] == " ":
            cursor += 1
        count += 1
    return cursor == length


def placeholder_names(value: str) -> list[str]:
    stripped = PLACEHOLDER.sub("", value)
    if "{" in stripped or "}" in stripped:
        fail("localization template contains malformed placeholders")
    return PLACEHOLDER.findall(value)


def validate_templates(value: object) -> list[dict[str, Any]]:
    if not isinstance(value, list) or len(value) != len(DEFAULT_TEMPLATES):
        fail("localization templates differ from the runtime contract")
    expected_ids = [entry["id"] for entry in DEFAULT_TEMPLATES]
    if [
        entry.get("id") if isinstance(entry, dict) else None
        for entry in value
    ] != expected_ids:
        fail("localization template order differs from the runtime contract")
    validated: list[dict[str, Any]] = []
    plural_count = 0
    for template, expected in zip(value, DEFAULT_TEMPLATES, strict=True):
        if (
            not isinstance(template, dict)
            or set(template)
            != {"id", "domain", "variables", "one", "other"}
            or template["domain"] != expected["domain"]
            or STRING_ID.fullmatch(template["id"]) is None
            or not isinstance(template["variables"], dict)
            or list(template["variables"]) != list(expected["variables"])
            or len(template["variables"]) > 3
            or any(
                not isinstance(name, str)
                or not re.fullmatch(r"[a-z][a-z0-9-]*", name)
                or name == "count"
                or not printable_ascii(sample, 48)
                for name, sample in template["variables"].items()
            )
            or not printable_ascii(template["one"])
            or not printable_ascii(template["other"])
        ):
            fail("localization template record is invalid")
        expected_placeholders = set(template["variables"]) | {"count"}
        for form in ("one", "other"):
            names = placeholder_names(template[form])
            if set(names) != expected_placeholders or len(names) != len(
                expected_placeholders
            ):
                fail(
                    f"localization template placeholders differ: "
                    f"{template['id']}"
                )
            rendered = template[form].replace("{count}", "999999")
            for name, sample in template["variables"].items():
                rendered = rendered.replace(f"{{{name}}}", sample)
            layout = LAYOUTS[template["domain"]]
            if not wrap_complete(
                pseudo_expand(rendered),
                layout["columns"],
                layout["lines"],
            ):
                fail(
                    f"pseudolocalized template exceeds layout: "
                    f"{template['id']}"
                )
        if template["one"] != template["other"]:
            plural_count += 1
        validated.append(template)
    if plural_count < 2:
        fail("localization contract must exercise plural selection")
    return validated


def load_localization(
    campaign_path: Path, rules_path: Path, locale_path: Path
) -> dict[str, Any]:
    campaign = load_object(campaign_path, "campaign")
    rules = load_object(rules_path, "rules")
    locale = load_object(locale_path, "runtime locale")
    result = validate_localization(campaign, rules, locale)
    result["locale_sha256"] = hashlib.sha256(locale_path.read_bytes()).hexdigest()
    return result


def validate_localization(
    campaign: dict[str, Any], rules: dict[str, Any], locale: dict[str, Any]
) -> dict[str, Any]:
    """Apply the same catalog contract to build inputs and packaged documents."""
    if not isinstance(locale, dict):
        fail("runtime locale must be an object")
    if (
        set(locale)
        != {
            "schema_version",
            "game",
            "locale",
            "fallback",
            "glyphs",
            "pseudo",
            "layouts",
            "templates",
            "strings",
        }
        or locale.get("schema_version") != 1
        or locale.get("game") != GAME
        or locale.get("locale") != LOCALE
        or locale.get("fallback") is not None
        or locale.get("glyphs") != "ascii-printable-32-126"
        or locale.get("pseudo")
        != {
            "mode": "ascii-expanded",
            "prefix": "[",
            "suffix": "]",
            "vowel_marker": "~",
        }
        or locale.get("layouts")
        != [LAYOUTS[domain] for domain in DOMAINS]
    ):
        fail("runtime locale identity or layout contract is invalid")
    expected = extract_strings(campaign, rules)
    strings = locale.get("strings")
    if not isinstance(strings, dict) or set(strings) != set(expected):
        missing = sorted(set(expected) - (set(strings) if isinstance(strings, dict) else set()))
        unknown = sorted(set(strings) - set(expected)) if isinstance(
            strings, dict
        ) else []
        fail(
            "runtime locale string set differs "
            f"(missing={missing[:3]} unknown={unknown[:3]})"
        )
    records: list[dict[str, str]] = []
    domain_counts = {domain: 0 for domain in DOMAINS}
    for identifier, (domain, source) in expected.items():
        value = strings[identifier]
        if value != source:
            fail(f"en-US localization differs from source: {identifier}")
        if not printable_ascii(value):
            fail(f"runtime locale uses an unsupported glyph: {identifier}")
        layout = LAYOUTS[domain]
        pseudo = pseudo_expand(value)
        if not wrap_complete(pseudo, layout["columns"], layout["lines"]):
            fail(f"pseudolocalized string exceeds layout: {identifier}")
        records.append({"id": identifier, "domain": domain, "text": value})
        domain_counts[domain] += 1
    templates = validate_templates(locale["templates"])
    return {
        "records": records,
        "templates": templates,
        "domain_counts": domain_counts,
    }


def apply_localized_strings(
    campaign: dict[str, Any], rules: dict[str, Any],
    records: list[dict[str, str]]
) -> None:
    """Overlay validated localized values onto compiler-normalized content."""
    strings = {record["id"]: record["text"] for record in records}

    def text(domain: str, record_id: str, field: str) -> str:
        identifier = source_string_id(domain, record_id, field)
        try:
            return strings[identifier]
        except KeyError:
            fail(f"localized compiler value is absent: {identifier}")

    for collection in ("commands", "spells", "summons"):
        for record in campaign[collection]:
            record["name"] = text(
                "ability", record["id"], "name"
            )
            record["description"] = text(
                "ability", record["id"], "description"
            )
            if collection == "spells":
                record["category"] = text(
                    "ability", record["id"], "category"
                )
    for record in campaign["gear"]:
        record["name"] = text("equipment", record["id"], "name")
        record["description"] = text(
            "equipment", record["id"], "description"
        )
    for record in campaign["items"]:
        record["name"] = text("battle", record["id"], "name")
        record["description"] = text(
            "battle", record["id"], "description"
        )
    enemy_ids = rules["stable_ids"]["collections"]["enemy"]
    for record, record_id in zip(
        campaign["enemies"], enemy_ids, strict=True
    ):
        record["name"] = text("battle", record_id, "name")
    for record in campaign["speakers"]:
        record["name"] = text("dialogue", record["id"], "name")
    for event in campaign["events"]:
        event["lines"] = [
            text("dialogue", event["id"], f"line-{index + 1}")
            if value else value
            for index, value in enumerate(event["lines"])
        ]
    for script in campaign["scripts"]:
        for stream_name in ("program", "skip"):
            for index, instruction in enumerate(script[stream_name]):
                if (
                    instruction["op"] in TEXT_INSTRUCTION_OPS
                    and instruction["text"]
                ):
                    instruction["text"] = text(
                        "dialogue",
                        script["id"],
                        f"{stream_name}.step-{index + 1:03d}",
                    )
    for collection, fields in (
        ("map_interactions", ("text", "locked_text")),
        ("air_destinations", ("name", "text", "locked_text")),
        ("services", ("name", "message")),
    ):
        for record in campaign[collection]:
            for field in fields:
                if record[field]:
                    record[field] = text(
                        "dialogue", record["id"], field
                    )
    for collection, fields in (
        ("leads", ("title", "summary", "location")),
        ("tutorials", ("title", "text")),
    ):
        for record in campaign["field_guide"][collection]:
            for field in fields:
                record[field] = text(
                    "dialogue", record["id"], field
                )


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def render_header(data: dict[str, Any]) -> str:
    lines = [
        "/* Generated by tools/compile_localization.py; do not edit. */",
        "#ifndef KILIX_FANTASY_LOCALIZATION_DATA_H",
        "#define KILIX_FANTASY_LOCALIZATION_DATA_H",
        f"#define GAME_LOCALIZATION_LOCALE_SHA256 "
        f"{c_string(data['locale_sha256'])}",
        f"#define GAME_LOCALIZED_STRING_COUNT {len(data['records'])}u",
        f"#define GAME_LOCALIZED_TEMPLATE_COUNT {len(data['templates'])}u",
    ]
    for domain in DOMAINS:
        lines.append(
            f"#define GAME_LOCALIZED_{domain.upper()}_COUNT "
            f"{data['domain_counts'][domain]}u"
        )
    lines.append(
        "static const game_localized_string "
        "GAME_LOCALIZED_STRINGS[GAME_LOCALIZED_STRING_COUNT] = {"
    )
    for record in data["records"]:
        lines.append(
            "    {"
            + ", ".join(
                (
                    c_string(record["id"]),
                    c_string(record["text"]),
                    DOMAIN_ENUMS[record["domain"]],
                )
            )
            + "},"
        )
    lines.extend(
        (
            "};",
            "static const game_localized_template "
            "GAME_LOCALIZED_TEMPLATES[GAME_LOCALIZED_TEMPLATE_COUNT] = {",
        )
    )
    for template in data["templates"]:
        names = list(template["variables"])
        samples = list(template["variables"].values())
        while len(names) < 3:
            names.append("")
            samples.append("")
        lines.append(
            "    {"
            + ", ".join(
                (
                    c_string(template["id"]),
                    c_string(template["one"]),
                    c_string(template["other"]),
                    DOMAIN_ENUMS[template["domain"]],
                    f"{len(template['variables'])}u",
                    "{" + ", ".join(c_string(name) for name in names) + "}",
                    "{" + ", ".join(c_string(sample) for sample in samples) + "}",
                )
            )
            + "},"
        )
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
        directory = os.open(
            path.parent, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0)
        )
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)


def render_template(
    campaign_path: Path, rules_path: Path
) -> str:
    campaign = load_object(campaign_path, "campaign")
    rules = load_object(rules_path, "rules")
    strings = {
        identifier: value
        for identifier, (_domain, value) in extract_strings(
            campaign, rules
        ).items()
    }
    document = {
        "schema_version": 1,
        "game": GAME,
        "locale": LOCALE,
        "fallback": None,
        "glyphs": "ascii-printable-32-126",
        "pseudo": {
            "mode": "ascii-expanded",
            "prefix": "[",
            "suffix": "]",
            "vowel_marker": "~",
        },
        "layouts": [LAYOUTS[domain] for domain in DOMAINS],
        "templates": DEFAULT_TEMPLATES,
        "strings": strings,
    }
    return json.dumps(document, indent=2, ensure_ascii=True) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("campaign", type=Path)
    parser.add_argument("rules", type=Path)
    parser.add_argument("locale", type=Path)
    parser.add_argument("output", nargs="?", type=Path)
    parser.add_argument("--check-only", action="store_true")
    parser.add_argument("--emit-template", action="store_true")
    args = parser.parse_args()
    if args.emit_template:
        if args.output is None:
            parser.error("output is required with --emit-template")
        write_atomic(
            args.output, render_template(args.campaign, args.rules)
        )
        print(f"WROTE runtime locale template {args.output}")
        return 0
    data = load_localization(args.campaign, args.rules, args.locale)
    if args.check_only:
        counts = data["domain_counts"]
        print(
            "PASS localization "
            f"locale={LOCALE} strings={len(data['records'])} "
            + " ".join(
                f"{domain}={counts[domain]}" for domain in DOMAINS
            )
            + f" templates={len(data['templates'])}"
        )
        return 0
    if args.output is None:
        parser.error("output is required unless --check-only is used")
    write_atomic(args.output, render_header(data))
    print(
        f"COMPILED runtime locale {args.locale} -> {args.output}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
