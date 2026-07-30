#!/usr/bin/env python3
"""Run the deterministic malformed-content compiler corpus."""

from __future__ import annotations

import argparse
from copy import deepcopy
from dataclasses import dataclass
import importlib.util
import json
from pathlib import Path
import re
import tempfile
from types import ModuleType
from typing import Any
import zlib


ROOT = Path(__file__).resolve().parents[1]
CAMPAIGN_PATH = ROOT / "content" / "campaign.json"
CINEMATIC_INDEX_PATH = ROOT / "assets" / "graphics" / "cinematics" / "index.json"
CINEMATIC_LOCALE_PATH = (
    ROOT / "content" / "locales" / "en-US" / "cinematics.json"
)
CINEMATIC_DERIVATIVES_PATH = (
    ROOT / "assets" / "graphics" / "cinematics" / "derivatives.json"
)
CASE_ID = re.compile(r"negative\.(?:record|relation|field)\.[a-z0-9-]+")

RECORD_CATEGORIES = (
    "campaign-root",
    "start",
    "story-flags",
    "progression",
    "commands",
    "spells",
    "equipment",
    "summons",
    "roster",
    "speakers",
    "forms",
    "world-states",
    "vehicles",
    "air-destinations",
    "zones",
    "maps",
    "enemies",
    "enemy-ai",
    "formations",
    "encounter-regions",
    "shops",
    "services",
    "scripts",
    "events",
    "map-interactions",
    "dungeon-templates",
    "town-templates",
    "encounter-templates",
    "character-stories",
    "field-guide-leads",
    "field-guide-tutorials",
    "cinematic-index",
    "cinematic-scenes",
    "cinematic-localization",
    "cinematic-derivatives",
)

RELATION_CATEGORIES = (
    "command-spell",
    "gear-spell",
    "gear-command",
    "summon-spell",
    "roster-gear",
    "roster-summon",
    "roster-command",
    "speaker-zone",
    "speaker-sprite",
    "speaker-portrait",
    "event-speaker",
    "event-expression",
    "speaker-coverage",
    "form-roster",
    "form-command",
    "vehicle-world",
    "vehicle-map",
    "destination-vehicle",
    "destination-world",
    "destination-map",
    "destination-story-flag",
    "destination-event",
    "destination-route",
    "start-world",
    "start-map",
    "zone-world",
    "zone-region",
    "formation-zone",
    "formation-enemy",
    "formation-cinematic",
    "region-zone",
    "region-world",
    "region-formation",
    "service-shop",
    "service-shop-partition",
    "service-world",
    "script-story-flag",
    "script-formation",
    "script-zone",
    "script-vehicle",
    "script-service",
    "script-roster",
    "script-form",
    "script-cinematic",
    "event-world",
    "event-story-flag",
    "event-script",
    "event-formation",
    "event-service",
    "event-vehicle",
    "event-map",
    "event-reachability",
    "interaction-zone",
    "interaction-world",
    "interaction-story-flag",
    "interaction-map",
    "interaction-destination",
    "dungeon-role",
    "dungeon-region",
    "dungeon-scripted-battle",
    "dungeon-checkpoint",
    "dungeon-boss-flag",
    "dungeon-recovery",
    "town-zone",
    "town-world",
    "town-role",
    "town-service",
    "enemy-sprite",
    "encounter-template-zone",
    "encounter-template-world",
    "encounter-template-region",
    "encounter-template-role",
    "encounter-template-clue",
    "encounter-template-scripted-battle",
    "encounter-template-checkpoint",
    "encounter-template-flags",
    "encounter-template-optional",
    "character-story-member",
    "character-story-event",
    "character-story-completion",
    "character-story-art",
    "field-guide-event",
    "field-guide-story-flag",
    "field-guide-tutorial-flag",
    "cinematic-localization",
    "cinematic-derivative",
    "derivative-asset",
    "cinematic-input-path",
)

SPELL_FIELDS = (
    "id",
    "name",
    "description",
    "category",
    "cost",
    "power",
    "element",
    "effect",
    "target",
    "status",
    "chance",
    "duration",
    "flags",
    "animation",
    "audio",
    "ai_value",
)


@dataclass(frozen=True)
class CorpusReport:
    cases: int
    records: int
    relations: int
    spell_fields: int
    campaign_cases: int
    cinematic_cases: int
    crc32: int


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"compiler negative corpus failed: {message}")


def load_module(name: str, path: Path) -> ModuleType:
    specification = importlib.util.spec_from_file_location(name, path)
    if specification is None or specification.loader is None:
        fail(f"cannot load {path}")
    module = importlib.util.module_from_spec(specification)
    specification.loader.exec_module(module)
    return module


def load_json(path: Path, context: str) -> Any:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"cannot read {context}: {exc}")


def replace_value(document: Any, path: list[Any], value: Any) -> Any:
    result = deepcopy(document)
    if not path:
        return deepcopy(value)
    current = result
    for component in path[:-1]:
        if isinstance(component, int):
            if not isinstance(current, list) or not 0 <= component < len(current):
                fail(f"mutation path does not resolve: {path!r}")
        elif isinstance(component, str):
            if not isinstance(current, dict) or component not in current:
                fail(f"mutation path does not resolve: {path!r}")
        else:
            fail(f"mutation path component is invalid: {component!r}")
        current = current[component]
    final = path[-1]
    if isinstance(final, int):
        if not isinstance(current, list) or not 0 <= final < len(current):
            fail(f"mutation path does not resolve: {path!r}")
    elif isinstance(final, str):
        if not isinstance(current, dict) or final not in current:
            fail(f"mutation path does not resolve: {path!r}")
    else:
        fail(f"mutation path component is invalid: {final!r}")
    current[final] = deepcopy(value)
    return result


def write_json(directory: Path, name: str, value: Any) -> Path:
    path = directory / name
    path.write_text(
        json.dumps(value, ensure_ascii=True, sort_keys=True),
        encoding="utf-8",
    )
    return path


def validate_manifest(manifest: Any) -> list[dict[str, Any]]:
    if (
        not isinstance(manifest, dict)
        or set(manifest) != {
            "schema_version", "records", "relations", "spell_fields", "cases"
        }
        or manifest.get("schema_version") != 2
        or manifest.get("records") != list(RECORD_CATEGORIES)
        or manifest.get("relations") != list(RELATION_CATEGORIES)
        or manifest.get("spell_fields") != list(SPELL_FIELDS)
        or not isinstance(manifest.get("cases"), list)
    ):
        fail("manifest contract is invalid")
    cases = manifest["cases"]
    expected_coverage = {
        *(f"record:{category}" for category in RECORD_CATEGORIES),
        *(f"relation:{category}" for category in RELATION_CATEGORIES),
        *(f"field:spell.{field}" for field in SPELL_FIELDS),
    }
    seen_ids: set[str] = set()
    seen_coverage: set[str] = set()
    for index, case in enumerate(cases):
        if (
            not isinstance(case, dict)
            or set(case) != {
                "id", "document", "coverage", "path", "value", "error"
            }
            or not isinstance(case.get("id"), str)
            or CASE_ID.fullmatch(case["id"]) is None
            or case["id"] in seen_ids
            or case.get("document") not in {
                "campaign", "cinematic-index", "cinematic-locale",
                "cinematic-derivatives",
            }
            or not isinstance(case.get("coverage"), str)
            or case["coverage"] not in expected_coverage
            or case["coverage"] in seen_coverage
            or not isinstance(case.get("path"), list)
            or any(not isinstance(value, (str, int)) for value in case["path"])
            or not isinstance(case.get("error"), str)
            or not case["error"]
        ):
            fail(f"case {index} contract is invalid")
        seen_ids.add(case["id"])
        seen_coverage.add(case["coverage"])
    if seen_coverage != expected_coverage or len(cases) != len(expected_coverage):
        fail("coverage is incomplete")
    return cases


def run_case(
    case: dict[str, Any],
    *,
    campaign: Any,
    cinematic_index: Any,
    cinematic_locale: Any,
    cinematic_derivatives: Any,
    campaign_compiler: ModuleType,
    cinematic_compiler: ModuleType,
    cinematic_ids: set[str],
) -> str:
    document_name = case["document"]
    documents = {
        "campaign": campaign,
        "cinematic-index": cinematic_index,
        "cinematic-locale": cinematic_locale,
        "cinematic-derivatives": cinematic_derivatives,
    }
    mutated = replace_value(
        documents[document_name], case["path"], case["value"]
    )
    with tempfile.TemporaryDirectory(prefix="kilix-negative-") as directory_name:
        directory = Path(directory_name)
        try:
            if document_name == "campaign":
                source = write_json(directory, "campaign.json", mutated)
                campaign_compiler.load_campaign(source, cinematic_ids)
            else:
                index_path = (
                    write_json(directory, "index.json", mutated)
                    if document_name == "cinematic-index"
                    else CINEMATIC_INDEX_PATH
                )
                locale_path = (
                    write_json(directory, "cinematics.json", mutated)
                    if document_name == "cinematic-locale"
                    else CINEMATIC_LOCALE_PATH
                )
                derivatives_path = (
                    write_json(directory, "derivatives.json", mutated)
                    if document_name == "cinematic-derivatives"
                    else CINEMATIC_DERIVATIVES_PATH
                )
                cinematic_compiler.load_cinematics(
                    index_path,
                    locale_path,
                    derivatives_path,
                    root=ROOT,
                    verify_input_links=False,
                )
        except SystemExit as exc:
            message = str(exc)
            if case["error"] not in message:
                fail(
                    f"{case['id']} produced {message!r}, "
                    f"expected {case['error']!r}"
                )
            return message
    fail(f"{case['id']} was accepted")


def validate_corpus(path: Path) -> CorpusReport:
    manifest = load_json(path, "negative corpus")
    cases = validate_manifest(manifest)
    campaign = load_json(CAMPAIGN_PATH, "campaign")
    cinematic_index = load_json(CINEMATIC_INDEX_PATH, "cinematic index")
    cinematic_locale = load_json(CINEMATIC_LOCALE_PATH, "cinematic locale")
    cinematic_derivatives = load_json(
        CINEMATIC_DERIVATIVES_PATH, "cinematic derivatives"
    )
    campaign_compiler = load_module(
        "negative_compile_campaign", ROOT / "tools" / "compile_campaign.py"
    )
    cinematic_compiler = load_module(
        "negative_compile_cinematics",
        ROOT / "tools" / "compile_cinematics.py",
    )
    cinematic_ids = campaign_compiler.load_cinematic_ids(
        CINEMATIC_INDEX_PATH
    )
    report_bytes = bytearray()
    campaign_cases = 0
    cinematic_cases = 0
    for case in cases:
        message = run_case(
            case,
            campaign=campaign,
            cinematic_index=cinematic_index,
            cinematic_locale=cinematic_locale,
            cinematic_derivatives=cinematic_derivatives,
            campaign_compiler=campaign_compiler,
            cinematic_compiler=cinematic_compiler,
            cinematic_ids=cinematic_ids,
        )
        if case["document"] == "campaign":
            campaign_cases += 1
        else:
            cinematic_cases += 1
        report_bytes.extend(case["id"].encode("ascii"))
        report_bytes.append(0)
        report_bytes.extend(message.encode("utf-8"))
        report_bytes.append(0)
    return CorpusReport(
        cases=len(cases),
        records=len(RECORD_CATEGORIES),
        relations=len(RELATION_CATEGORIES),
        spell_fields=len(SPELL_FIELDS),
        campaign_cases=campaign_cases,
        cinematic_cases=cinematic_cases,
        crc32=zlib.crc32(report_bytes),
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("corpus", type=Path)
    arguments = parser.parse_args()
    report = validate_corpus(arguments.corpus)
    print(
        f"PASS compiler-negative cases={report.cases} "
        f"records={report.records} relations={report.relations} "
        f"spell-fields={report.spell_fields} "
        f"campaign={report.campaign_cases} "
        f"cinematic={report.cinematic_cases} hash={report.crc32:08x}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
