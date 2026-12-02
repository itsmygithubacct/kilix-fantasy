#!/usr/bin/env python3
"""Validate Kilix Fantasy's proving-slice render-golden approval ledger."""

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
BASIS = "Spec 19 golden scene matrix approval ledger"
DATE = re.compile(r"20[0-9]{2}-[01][0-9]-[0-3][0-9]")
GOLDEN_ID = re.compile(r"G-V1-[0-9]{2}")
SLUG = re.compile(r"[a-z][a-z0-9]*(?:-[a-z0-9]+)*")
CHECKSUM = re.compile(r"[0-9a-f]{8}")
CAPTURE_ROOT = "build/goldens/v1/"
SOURCE_ROOT = "build/proving-slice/"
APPROVED = "approved"
BASE_VARIANTS = ["standard", "grayscale"]
FLASH_VARIANTS = ["reduced-flash", "flash-off"]
# Spec 19.1 gives each row a "Must prove" column. A row may report that it
# shows what the column asks and is still waiting for the spec 20.1 gate, but
# there is deliberately no value here that means met, done or approved: only a
# visual reviewer moves a scene past candidate. The owner permits assistant
# review; automated measurements alone still cannot supply that approval.
MUST_PROVE_STATES = ("unmet", "partial", "shown-pending-review")
DOCUMENT_KEYS = {
    "schema_version",
    "game",
    "phase",
    "updated_at",
    "basis",
    "limitations",
    "goldens",
}
GOLDEN_KEYS = {
    "id",
    "scene",
    "must_prove",
    "must_prove_status",
    "approval_state",
    "reviewer",
    "approved_at",
    "checksum",
    "variants",
    "capture",
    "notes",
}
CAPTURE_KEYS = {
    "native_png",
    "scaled_png",
    "scale",
    "motion_seconds",
    "palette_report",
    "variant_pngs",
    "source",
}


class GoldenError(ValueError):
    """The golden ledger is malformed or violates the approval invariant."""


def require(condition: bool, message: str) -> None:
    if not condition:
        raise GoldenError(message)


def require_object(value: Any, keys: set[str], label: str) -> dict[str, Any]:
    require(isinstance(value, dict), f"{label} must be an object")
    actual = set(value)
    require(actual == keys, f"{label} keys differ: {sorted(actual ^ keys)}")
    return value


def require_date(value: Any, label: str) -> str:
    require(
        isinstance(value, str) and DATE.fullmatch(value) is not None,
        f"{label} must be an ISO date",
    )
    try:
        date.fromisoformat(value)
    except ValueError as exc:
        raise GoldenError(f"{label} must be a valid date") from exc
    return value


def require_path(value: Any, suffix: str, identifier: str, label: str) -> str:
    require(
        isinstance(value, str)
        and value.startswith(CAPTURE_ROOT)
        and value.endswith(suffix)
        and identifier in value,
        f"{label} must be {CAPTURE_ROOT}<id>...{suffix}",
    )
    return value


def read_proving_slice(rules: Any) -> tuple[str, list[str], list[str]]:
    require(isinstance(rules, dict), "rules must be an object")
    presentation = rules.get("presentation")
    require(isinstance(presentation, dict), "rules presentation is absent")
    proving_slice = presentation.get("proving_slice")
    require(
        isinstance(proving_slice, dict),
        "rules presentation proving slice is absent",
    )
    phase = proving_slice.get("phase")
    identifiers = proving_slice.get("goldens")
    scenes = proving_slice.get("scenes")
    require(isinstance(phase, str) and phase, "proving slice phase is invalid")
    require(
        isinstance(identifiers, list)
        and identifiers
        and all(
            isinstance(identifier, str)
            and GOLDEN_ID.fullmatch(identifier) is not None
            for identifier in identifiers
        )
        and len(set(identifiers)) == len(identifiers),
        "proving slice golden IDs are invalid",
    )
    require(
        isinstance(scenes, list)
        and all(
            isinstance(scene, str) and SLUG.fullmatch(scene) is not None
            for scene in scenes
        )
        and len(set(scenes)) == len(scenes)
        and len(scenes) == len(identifiers),
        "proving slice scene slugs are invalid",
    )
    return phase, identifiers, scenes


def read_approval_vocabulary(rules: Any) -> tuple[list[str], list[str]]:
    presentation = rules["presentation"]
    states = presentation.get("asset_states")
    require(
        isinstance(states, list)
        and len(states) == 4
        and all(isinstance(state, str) and state for state in states)
        and APPROVED in states,
        "rules asset states are invalid",
    )
    policy = presentation.get("evidence_policy")
    require(isinstance(policy, dict), "rules evidence policy is absent")
    require(
        policy.get("freeze_golden_before_visual_approval") is False,
        "rules must forbid freezing a golden before approval",
    )
    settings = rules.get("settings")
    require(isinstance(settings, dict), "rules settings are absent")
    modes = settings.get("presentation_modes")
    require(
        isinstance(modes, list)
        and all(isinstance(mode, str) and mode for mode in modes),
        "rules presentation modes are invalid",
    )
    variants = list(BASE_VARIANTS)
    variants.extend(mode for mode in modes if mode not in variants)
    variants.extend(FLASH_VARIANTS)
    return states, variants


def validate_variants(value: Any, allowed: list[str], label: str) -> list[str]:
    require(
        isinstance(value, list)
        and all(isinstance(variant, str) for variant in value),
        f"{label} variants must be an array of strings",
    )
    require(
        len(set(value)) == len(value),
        f"{label} variants must be unique",
    )
    unknown = [variant for variant in value if variant not in allowed]
    require(not unknown, f"{label} has unknown variants: {sorted(unknown)}")
    require(
        value[:1] == BASE_VARIANTS[:1] and BASE_VARIANTS[1] in value,
        f"{label} must capture standard first and grayscale",
    )
    require(
        any(variant not in BASE_VARIANTS for variant in value),
        f"{label} must capture a relevant access variant",
    )
    return value


def require_prose(value: Any, label: str) -> list[str]:
    """A notes/limitations block must be real sentences, not a placeholder."""
    require(
        isinstance(value, list) and value,
        f"{label} must be a non-empty array",
    )
    require(
        all(
            isinstance(note, str) and len(note.strip()) >= 24
            for note in value
        ),
        f"{label} entries must be non-trivial strings",
    )
    return value


def validate_capture(value: Any, identifier: str, variants: list[str],
                     label: str) -> dict[str, Any]:
    capture = require_object(value, CAPTURE_KEYS, f"{label} capture")
    native = require_path(
        capture["native_png"], ".png", identifier, f"{label} native_png"
    )
    scaled = require_path(
        capture["scaled_png"], ".png", identifier, f"{label} scaled_png"
    )
    require_path(
        capture["palette_report"],
        ".json",
        identifier,
        f"{label} palette_report",
    )
    require(native != scaled, f"{label} 1x and scaled captures must differ")
    scale = capture["scale"]
    require(
        isinstance(scale, int)
        and not isinstance(scale, bool)
        and 2 <= scale <= 8,
        f"{label} scale must be an integer between 2 and 8",
    )
    require(
        scaled.endswith(f"-x{scale}.png"),
        f"{label} scaled capture must name its integer scale",
    )
    seconds = capture["motion_seconds"]
    require(
        seconds is None
        or (
            isinstance(seconds, int)
            and not isinstance(seconds, bool)
            and 3 <= seconds <= 10
        ),
        f"{label} motion capture must be null or 3 to 10 seconds",
    )
    source = capture["source"]
    require(
        isinstance(source, str)
        and source.startswith(SOURCE_ROOT)
        and source.endswith(".ppm")
        and identifier in source,
        f"{label} source must be {SOURCE_ROOT}<id>....ppm",
    )
    # Every declared variant past "standard" must name the artifact that
    # carries it. Spec 19 asks each row for its grayscale and access variants;
    # listing a variant with no capture behind it would be exactly the kind of
    # unbacked claim section 3.2 rules out.
    variant_pngs = capture["variant_pngs"]
    require(
        isinstance(variant_pngs, dict),
        f"{label} variant_pngs must be an object",
    )
    require(
        set(variant_pngs) == set(variants[1:]),
        f"{label} variant_pngs {sorted(variant_pngs)} do not match the "
        f"declared variants {sorted(variants[1:])}",
    )
    for variant, path in sorted(variant_pngs.items()):
        require_path(
            path, ".png", identifier, f"{label} {variant} capture"
        )
    return capture


def validate_approval(entry: dict[str, Any], states: list[str],
                      label: str) -> None:
    state = entry["approval_state"]
    require(state in states, f"{label} approval state is not a rules state")
    reviewer = entry["reviewer"]
    require(
        reviewer is None or (isinstance(reviewer, str) and reviewer.strip()),
        f"{label} reviewer must be null or a non-empty name",
    )
    checksum = entry["checksum"]
    require(
        checksum is None
        or (
            isinstance(checksum, str)
            and CHECKSUM.fullmatch(checksum) is not None
        ),
        f"{label} checksum must be null or lowercase 8-hex",
    )
    approved_at = entry["approved_at"]
    if state == APPROVED:
        require(
            isinstance(reviewer, str) and reviewer.strip(),
            f"{label} approval requires a reviewer",
        )
        require_date(approved_at, f"{label} approved_at")
        require(
            isinstance(checksum, str),
            f"{label} approval requires a frozen checksum",
        )
    else:
        require(
            approved_at is None,
            f"{label} approved_at must be null before approval",
        )
        require(
            checksum is None,
            f"{label} checksum must stay null until the scene is approved",
        )


def validate_render_goldens(ledger: Any, rules: Any) -> dict[str, Any]:
    document = require_object(ledger, DOCUMENT_KEYS, "golden ledger")
    require(document["schema_version"] == 1, "golden schema must be 1")
    require(document["game"] == GAME, "golden game identity differs")
    require_date(document["updated_at"], "golden updated_at")
    require(document["basis"] == BASIS, "golden basis differs")
    require_prose(document["limitations"], "golden ledger limitations")
    phase, identifiers, scenes = read_proving_slice(rules)
    states, allowed_variants = read_approval_vocabulary(rules)
    require(
        document["phase"] == phase,
        "golden phase differs from the rules proving slice",
    )
    goldens = document["goldens"]
    require(isinstance(goldens, list), "golden rows must be an array")
    require(
        len(goldens) == len(identifiers),
        f"golden ledger must carry {len(identifiers)} rows",
    )
    captures: set[str] = set()
    for index, raw in enumerate(goldens):
        label = identifiers[index]
        entry = require_object(raw, GOLDEN_KEYS, f"golden {label}")
        require(
            entry["id"] == identifiers[index]
            and entry["scene"] == scenes[index],
            f"golden {label} must bind the rules proving slice row in order",
        )
        require(
            isinstance(entry["must_prove"], str)
            and len(entry["must_prove"].strip()) >= 8,
            f"golden {label} must carry its spec 19.1 Must prove column",
        )
        require(
            entry["must_prove_status"] in MUST_PROVE_STATES,
            f"golden {label} must_prove_status must be one of "
            f"{list(MUST_PROVE_STATES)}",
        )
        require_prose(entry["notes"], f"golden {label} notes")
        validate_approval(entry, states, f"golden {label}")
        variants = validate_variants(
            entry["variants"], allowed_variants, f"golden {label}"
        )
        capture = validate_capture(
            entry["capture"], entry["id"], variants, f"golden {label}"
        )
        artifacts = [capture[key] for key in
                     ("native_png", "scaled_png", "palette_report")]
        artifacts.extend(capture["variant_pngs"].values())
        for artifact in artifacts:
            require(
                artifact not in captures,
                f"golden {label} reuses capture artifact {artifact}",
            )
            captures.add(artifact)
    tally = Counter(entry["approval_state"] for entry in goldens)
    evidence = Counter(entry["must_prove_status"] for entry in goldens)
    frozen = sum(1 for entry in goldens if entry["checksum"] is not None)
    return {
        "phase": phase,
        "rows": len(goldens),
        "approved": tally.get(APPROVED, 0),
        "frozen": frozen,
        "states": dict(tally),
        "evidence": dict(evidence),
    }


def load_json(path: Path) -> Any:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise GoldenError(f"cannot read {path}: {exc}") from exc
    except json.JSONDecodeError as exc:
        raise GoldenError(f"invalid JSON in {path}: {exc}") from exc


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("ledger", type=Path)
    parser.add_argument("rules", type=Path)
    parser.add_argument("--json", action="store_true", dest="as_json")
    args = parser.parse_args()
    try:
        report = validate_render_goldens(
            load_json(args.ledger),
            load_json(args.rules),
        )
    except GoldenError as exc:
        print(f"FAIL render-goldens: {exc}", file=sys.stderr)
        return 1
    if args.as_json:
        print(json.dumps(report, sort_keys=True))
    else:
        print(
            "PASS render-goldens "
            f"phase={report['phase']} "
            f"rows={report['rows']} "
            f"approved={report['approved']}/{report['rows']} "
            f"frozen={report['frozen']} "
            + " ".join(
                f"{state}={count}"
                for state, count in sorted(report["states"].items())
            )
            + " evidence: "
            + " ".join(
                f"{state}={count}"
                for state, count in sorted(report["evidence"].items())
            )
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
