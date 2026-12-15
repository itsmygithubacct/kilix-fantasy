#!/usr/bin/env python3
"""Validate the native pixel contract declared by the graphics manifest."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path

from PIL import Image

from native_roster_styles import (
    FIELD_LABELS,
    NAMED_NPC_LABELS,
    PORTRAIT_LABELS,
    REUSABLE_NPC_LABELS,
)
from native_enemy_catalog import (
    CELL_HEIGHT as ENEMY_CELL_HEIGHT,
    CELL_WIDTH as ENEMY_CELL_WIDTH,
    ENEMY_FAMILY_COUNT,
    ENEMY_RECORD_COUNT,
    GRID_COLUMNS as ENEMY_GRID_COLUMNS,
    GRID_ROWS as ENEMY_GRID_ROWS,
    POSE_COUNT as ENEMY_POSE_COUNT,
    PAINTED_IDENTITIES as PAINTED_ENEMY_IDENTITIES,
    PAINTED_GRID_COLUMNS as PAINTED_ENEMY_GRID_COLUMNS,
    PAINTED_GRID_ROWS as PAINTED_ENEMY_GRID_ROWS,
    PAINTED_CELL_WIDTH as PAINTED_ENEMY_CELL_WIDTH,
    PAINTED_CELL_HEIGHT as PAINTED_ENEMY_CELL_HEIGHT,
    VISUAL_IDENTITY_COUNT as ENEMY_VISUAL_IDENTITY_COUNT,
    family_rows as enemy_family_rows,
    load_documents as load_enemy_documents,
    pose_cell as enemy_pose_cell,
    visual_labels as enemy_visual_labels,
)
from native_character_catalog import (
    BATTLE_BOTTOM_MARGIN,
    BATTLE_CELL_HEIGHT,
    BATTLE_CELL_WIDTH,
    BATTLE_POSE_LABELS,
    BATTLE_ROW_COUNT,
    FIELD_BOTTOM_MARGIN,
    FIELD_CELL_HEIGHT,
    FIELD_CELL_WIDTH,
    FIELD_POSE_LABELS,
    FIELD_ROW_COUNT,
    cropped_cell_content,
)
from native_backdrop_catalog import (
    BACKDROP_COUNT,
    backdrop_catalog,
)
from native_environment_catalog import (
    CELL_HEIGHT as ENVIRONMENT_CELL_HEIGHT,
    CELL_WIDTH as ENVIRONMENT_CELL_WIDTH,
    KIT_COUNT as ENVIRONMENT_KIT_COUNT,
    KIT_LABELS as ENVIRONMENT_KIT_LABELS,
    TILES_PER_KIT as ENVIRONMENT_TILES_PER_KIT,
)


ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "assets/graphics/manifest.json"
RULES = ROOT / "content/rules.json"
EXPECTED_ATLASES = {
    "characters": (
        len(FIELD_POSE_LABELS),
        FIELD_ROW_COUNT,
        FIELD_CELL_WIDTH,
        FIELD_CELL_HEIGHT,
    ),
    "enemies": (
        ENEMY_GRID_COLUMNS,
        ENEMY_GRID_ROWS,
        ENEMY_CELL_WIDTH,
        ENEMY_CELL_HEIGHT,
    ),
    "environment": (
        ENVIRONMENT_TILES_PER_KIT,
        ENVIRONMENT_KIT_COUNT,
        ENVIRONMENT_CELL_WIDTH,
        ENVIRONMENT_CELL_HEIGHT,
    ),
    "interface": (8, 4, 8, 8),
    "items-effects": (8, 4, 24, 24),
    "portraits": (27, 4, 40, 40),
    "vehicles": (4, 2, 48, 40),
    "party-battle": (
        len(BATTLE_POSE_LABELS),
        BATTLE_ROW_COUNT,
        BATTLE_CELL_WIDTH,
        BATTLE_CELL_HEIGHT,
    ),
}
# Spec 8.6/9.4: every cell of both character sheets stands on the same foot
# line, so an actor never floats or sinks between poses.
FOOT_LINE_SHEETS = {
    "characters": FIELD_BOTTOM_MARGIN,
    "party-battle": BATTLE_BOTTOM_MARGIN,
}
ROSTER_LABELS = [
    "arden",
    "mira",
    "sol",
    "tamsin",
    "nyra",
    "ilex",
    "oru",
    "fen",
    "kiva",
    "rue",
    "ione",
    "edda",
    "cairn",
    "mayor-pell",
    "neral-quoin",
]
# Painted banks retain authored color and soft alpha. Their grids follow
# (columns, cell_width, cell_height, legacy_identity_source); the complete
# identity order and pose coverage are validated below.
PAINTED_ATLASES = {
    "painted-characters": (len(FIELD_POSE_LABELS), 92, 92, "characters"),
    "painted-battle": (len(BATTLE_POSE_LABELS), 92, 92, "party-battle"),
    "enemies-painted": (PAINTED_ENEMY_GRID_COLUMNS, PAINTED_ENEMY_CELL_WIDTH,
                        PAINTED_ENEMY_CELL_HEIGHT, "enemies"),
    "painted-effects": (6, 64, 64, "effects"),
}

RETIRED_ATLASES = {"characters", "party-battle", "enemies", "portraits"}

EXPECTED_IDENTITY_LABELS = {
    "characters": {
        "row_labels": list(FIELD_LABELS),
        "column_labels": list(FIELD_POSE_LABELS),
    },
    "party-battle": {
        "row_labels": ROSTER_LABELS + ["mira-stormwritten"],
        "column_labels": list(BATTLE_POSE_LABELS),
    },
    "portraits": {
        "row_labels": ["neutral", "concern", "resolve", "injured"],
        "column_labels": list(PORTRAIT_LABELS),
    },
    "enemies": {
        "identity_labels": list(
            enemy_visual_labels(*load_enemy_documents())
        ),
    },
    "environment": {
        "row_labels": list(ENVIRONMENT_KIT_LABELS),
    },
}
BACKDROP_IDS = {
    record["id"] for record in backdrop_catalog()
}
BACKDROP_SIZE = (256, 152)
BACKDROP_COLORS = 128
CONTRACT_STATES = ["concept", "scaffold", "candidate", "approved"]
APPROVAL_KEYS = {"state", "authoring", "profile", "runtime_loaded", "review"}
REVIEW_KEYS = {
    "reviewer",
    "reviewer_kind",
    "date",
    "scene_ids",
    "gates",
    "approved_sha256",
}
APPROVAL_PROFILES = {"default", "accessibility"}
# The legacy palette-limited reductions remain scaffolds. Painted masters
# retaining their authored colour and alpha may enter review as candidates;
# neither a deterministic import nor this validator can approve artwork.
AUTHORING_CEILING = {
    "reference-derivative": "concept",
    "procedural-repack": "scaffold",
    "authored-source-reduction": "scaffold",
    "generated-source-reduction": "scaffold",
    "native-redraw": "candidate",
    "authored-painted-master": "candidate",
}
REVIEW_DATE = re.compile(r"[0-9]{4}-[0-9]{2}-[0-9]{2}")


def fail(message: str) -> None:
    raise ValueError(message)


def load_presentation_policy() -> tuple[list[str], str, list[str]]:
    rules = json.loads(RULES.read_text(encoding="utf-8"))
    presentation = rules.get("presentation")
    if not isinstance(presentation, dict):
        fail("content/rules.json declares no presentation contract")
    states = presentation.get("asset_states")
    if states != CONTRACT_STATES:
        fail("content/rules.json asset states are not the contract states")
    release_state = presentation.get("release_asset_state")
    if release_state != CONTRACT_STATES[-1]:
        fail("content/rules.json release asset state is not 'approved'")
    gates = presentation.get("approval_requires")
    if (
        not isinstance(gates, list)
        or not gates
        or any(not isinstance(gate, str) or not gate for gate in gates)
    ):
        fail("content/rules.json declares no approval gate list")
    policy = presentation.get("evidence_policy")
    if not isinstance(policy, dict) or any(
        value is not False for value in policy.values()
    ):
        fail("content/rules.json evidence policy admits technical proof")
    return list(states), release_state, list(gates)


ASSET_STATES, RELEASE_STATE, APPROVAL_GATES = load_presentation_policy()


def state_rank(state: str) -> int:
    if state not in ASSET_STATES:
        fail(f"unknown asset state {state!r}")
    return ASSET_STATES.index(state)


def lowest_state(states: list[str]) -> str:
    if not states:
        return ASSET_STATES[0]
    return min(states, key=state_rank)


def default_approval(
    state: str, authoring: str, runtime_loaded: bool
) -> dict:
    return {
        "state": state,
        "authoring": authoring,
        "profile": "default",
        "runtime_loaded": runtime_loaded,
        "review": None,
    }


def carried_approval(
    previous: dict | None, fallback: dict, repacked: bool
) -> dict:
    """Carry a per-record approval block forward across a regeneration."""
    if not isinstance(previous, dict) or set(previous) != APPROVAL_KEYS:
        return dict(fallback)
    approval = dict(previous)
    if not repacked:
        return approval
    authoring = approval.get("authoring")
    ceiling = AUTHORING_CEILING.get(authoring, ASSET_STATES[0])
    reset = lowest_state([ASSET_STATES[1], ceiling])
    if state_rank(approval["state"]) > state_rank(reset):
        approval["state"] = reset
    approval["review"] = None
    return approval


def record_checksum(record: dict) -> str | None:
    checksum = record.get("sha256")
    if checksum is None:
        checksum = record.get("sha256_png")
    return checksum if isinstance(checksum, str) else None


def validate_approval(
    record_id: str, record: dict, expect_runtime: bool
) -> str:
    """Validate one asset record's approval lifecycle block."""
    approval = record.get("approval")
    if not isinstance(approval, dict) or set(approval) != APPROVAL_KEYS:
        fail(f"{record_id} approval metadata is not fully typed")
    state = approval["state"]
    authoring = approval["authoring"]
    if state not in ASSET_STATES:
        fail(f"{record_id} declares unknown approval state {state!r}")
    if authoring not in AUTHORING_CEILING:
        fail(f"{record_id} declares unknown authoring method {authoring!r}")
    if authoring == "authored-painted-master" and not (
        record_id in PAINTED_ATLASES or record_id.startswith("painted.")
    ):
        fail(f"{record_id} is not a painted asset")
    if approval["profile"] not in APPROVAL_PROFILES:
        fail(f"{record_id} declares an unknown release profile")
    if approval["runtime_loaded"] is not expect_runtime:
        fail(f"{record_id} misreports whether the runtime loads it")
    if expect_runtime and state == ASSET_STATES[0]:
        fail(f"{record_id} is loaded by the runtime but is only a concept")
    ceiling = AUTHORING_CEILING[authoring]
    review = approval["review"]
    if state != RELEASE_STATE:
        if state_rank(state) > state_rank(ceiling):
            fail(
                f"{record_id} claims {state!r} from {authoring!r} authoring; "
                f"the ceiling is {ceiling!r}"
            )
        if review is not None:
            fail(f"{record_id} records a review without being approved")
        return state
    if ceiling != ASSET_STATES[2]:
        fail(f"{record_id} cannot be approved from {authoring!r} authoring")
    if not isinstance(review, dict) or set(review) != REVIEW_KEYS:
        fail(f"{record_id} is approved without a fully typed review")
    if not isinstance(review["reviewer"], str) or not review["reviewer"]:
        fail(f"{record_id} approval names no reviewer")
    if (not isinstance(review["reviewer_kind"], str)
            or review["reviewer_kind"] not in {"human", "owner-authorized-assistant"}):
        fail(f"{record_id} approval has an unknown reviewer kind")
    if (
        not isinstance(review["date"], str)
        or REVIEW_DATE.fullmatch(review["date"]) is None
    ):
        fail(f"{record_id} approval has no ISO review date")
    scene_ids = review["scene_ids"]
    if (
        not isinstance(scene_ids, list)
        or not scene_ids
        or any(not isinstance(scene, str) or not scene for scene in scene_ids)
    ):
        fail(f"{record_id} approval lists no in-context scenes")
    if review["gates"] != APPROVAL_GATES:
        fail(f"{record_id} approval does not record every contract gate")
    if review["approved_sha256"] != record_checksum(record):
        fail(
            f"{record_id} approval checksum is stale; the asset changed "
            "after its review"
        )
    return state


def release_records(records: list[dict]) -> list[dict]:
    """Select shipped default-profile assets after runtime flags are validated."""
    return [record for record in records
            if record["approval"]["profile"] == "default"
            and record["approval"]["runtime_loaded"] is True]


def derive_visual_approval(records: list[dict]) -> dict:
    """Keep catalog inventory separate from approval of the running game."""
    states = [record["approval"]["state"] for record in records]
    required = release_records(records)
    default_states = [record["approval"]["state"] for record in required]
    scenes = sorted(
        {
            scene
            for record in required
            if isinstance(record["approval"]["review"], dict)
            for scene in record["approval"]["review"]["scene_ids"]
        }
    )
    visually_approved = bool(default_states) and all(
        state == RELEASE_STATE for state in default_states
    )
    return {
        "contract_version": 3,
        "state": lowest_state(states),
        "default_profile_state": lowest_state(default_states),
        "release_scope": "runtime-default-profile",
        "release_required_count": len(required),
        "visually_approved": visually_approved,
        "human_approved": visually_approved and all(
            record["approval"]["review"].get("reviewer_kind") == "human"
            for record in required
        ),
        "approved_scene_ids": scenes,
        "technical_validation_is_approval": False,
    }


def approval_histogram(records: list[dict]) -> dict:
    histogram = {state: 0 for state in ASSET_STATES}
    for record in records:
        histogram[record["approval"]["state"]] += 1
    return histogram


def load_manifest() -> dict:
    data = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if data.get("schema_version") != 1:
        fail("graphics manifest schema is not version 1")
    if data.get("game") != "kilix-fantasy":
        fail("graphics manifest has the wrong game ID")
    return data


def validate_native_record(record: dict) -> tuple[int, int, int, int]:
    identifier = record.get("id")
    if identifier not in EXPECTED_ATLASES:
        fail(f"unexpected runtime atlas {identifier!r}")
    columns, rows, cell_width, cell_height = EXPECTED_ATLASES[identifier]
    grid = record.get("grid")
    native = record.get("native")
    if not isinstance(grid, dict) or not isinstance(native, dict):
        fail(f"{identifier} is missing typed grid/native metadata")
    expected_grid = {
        "columns": columns,
        "rows": rows,
        "width": columns * cell_width,
        "height": rows * cell_height,
        "cell_width": cell_width,
        "cell_height": cell_height,
    }
    for key, value in expected_grid.items():
        if grid.get(key) != value:
            fail(f"{identifier} grid {key} is not {value}")
    for key, labels in EXPECTED_IDENTITY_LABELS.get(identifier, {}).items():
        if record.get(key) != labels:
            fail(f"{identifier} {key} does not match campaign identity order")
    required_native = {
        "width",
        "height",
        "anchor_x",
        "anchor_y",
        "palette_colors",
        "binary_alpha",
    }
    if set(native) != required_native:
        fail(f"{identifier} native metadata is not fully typed")
    if native["width"] != cell_width or native["height"] != cell_height:
        fail(f"{identifier} native size does not match its cells")
    if (
        not isinstance(native["anchor_x"], int)
        or not 0 <= native["anchor_x"] < cell_width
        or not isinstance(native["anchor_y"], int)
        or not 0 <= native["anchor_y"] < cell_height
    ):
        fail(f"{identifier} anchor lies outside its native cell")
    if (
        not isinstance(native["palette_colors"], int)
        or native["palette_colors"] < 2
        or native["palette_colors"] > 128
        or native["binary_alpha"] is not True
    ):
        fail(f"{identifier} has an invalid palette/alpha contract")
    return columns, rows, cell_width, cell_height


def validate_identity_pixels(
    identifier: str,
    image: Image.Image,
    columns: int,
    rows: int,
    cell_width: int,
    cell_height: int,
) -> None:
    identities: list[bytes] = []
    if identifier in {"characters", "party-battle"}:
        for row in range(rows):
            identities.append(
                image.crop(
                    (0, row * cell_height, columns * cell_width,
                     (row + 1) * cell_height)
                ).tobytes()
            )
    elif identifier == "portraits":
        for column in range(columns):
            identities.append(
                image.crop(
                    (column * cell_width, 0,
                     (column + 1) * cell_width, rows * cell_height)
                ).tobytes()
            )
    elif identifier == "enemies":
        for identity in range(ENEMY_VISUAL_IDENTITY_COUNT):
            poses = []
            for pose in range(ENEMY_POSE_COUNT):
                column, row = enemy_pose_cell(identity, pose)
                poses.append(
                    image.crop(
                        (
                            column * cell_width,
                            row * cell_height,
                            (column + 1) * cell_width,
                            (row + 1) * cell_height,
                        )
                    ).tobytes()
                )
            if len(set(poses)) != ENEMY_POSE_COUNT:
                fail(f"enemy identity {identity} contains duplicate poses")
            identities.append(b"".join(poses))
    if identities and len(set(identities)) != len(identities):
        fail(f"{identifier} contains duplicate visual identities")
    if identifier == "characters":
        reusable_start = len(ROSTER_LABELS) + 1
        named_start = reusable_start + len(REUSABLE_NPC_LABELS)
        if rows != named_start + len(NAMED_NPC_LABELS):
            fail("character NPC identity ranges do not fill the field atlas")
        npc_masks = []
        for row in range(reusable_start, rows):
            strip = image.crop(
                (
                    0,
                    row * cell_height,
                    columns * cell_width,
                    (row + 1) * cell_height,
                )
            )
            npc_masks.append(
                bytes(255 if alpha else 0 for alpha in strip.getchannel("A").getdata())
            )
        if len(set(npc_masks)) != len(npc_masks):
            fail("character NPC bank contains duplicate silhouettes")
    if identifier == "portraits":
        for column in range(columns):
            expressions = {
                image.crop(
                    (
                        column * cell_width,
                        row * cell_height,
                        (column + 1) * cell_width,
                        (row + 1) * cell_height,
                    )
                ).tobytes()
                for row in range(rows)
            }
            if len(expressions) != rows:
                fail(
                    f"portrait identity {column} lacks four expressions"
                )
    if identifier == "enemies":
        campaign, scale = load_enemy_documents()
        families = enemy_family_rows(campaign, scale)
        masks = []
        for identity in range(ENEMY_VISUAL_IDENTITY_COUNT):
            column, row = enemy_pose_cell(identity, 0)
            cell = image.crop(
                (
                    column * cell_width,
                    row * cell_height,
                    (column + 1) * cell_width,
                    (row + 1) * cell_height,
                )
            )
            masks.append(
                bytes(
                    255 if alpha else 0
                    for alpha in cell.getchannel("A").getdata()
                )
            )
        if len(set(masks)) != ENEMY_VISUAL_IDENTITY_COUNT:
            fail("enemy catalog contains duplicate silhouettes")
        family_masks = [
            masks[families.index(family)]
            for family in range(ENEMY_FAMILY_COUNT)
        ]
        if len(set(family_masks)) != ENEMY_FAMILY_COUNT:
            fail("enemy families do not have distinct silhouettes")
        if len(set(masks[:ENEMY_RECORD_COUNT])) != ENEMY_RECORD_COUNT:
            fail("enemy records do not have distinct silhouettes")
    if identifier == "environment":
        kit_strips = [
            image.crop(
                (
                    0,
                    row * cell_height,
                    columns * cell_width,
                    (row + 1) * cell_height,
                )
            ).tobytes()
            for row in range(rows)
        ]
        if len(set(kit_strips)) != ENVIRONMENT_KIT_COUNT:
            fail("environment kit bank contains duplicate identities")


def validate_painted_atlas(record: dict) -> int:
    identifier = record["id"]
    columns, cell_width, cell_height, base = PAINTED_ATLASES[identifier]
    grid = record.get("grid")
    native = record.get("native")
    row_labels = record.get("row_labels")
    if not isinstance(grid, dict) or not isinstance(native, dict):
        fail(f"{identifier} is missing typed grid/native metadata")
    if not isinstance(row_labels, list) or not row_labels:
        fail(f"{identifier} must declare at least one identity row")
    if base == "effects":
        from repack_painted_effects import ROWS, POSES
        if row_labels != ROWS:
            fail(f"{identifier} rows do not match the painted effect families")
        pose_labels = POSES
    elif base == "enemies":
        base_rows = [f"identities-{row * 5:03d}-{row * 5 + 4:03d}"
                     for row in range(PAINTED_ENEMY_GRID_ROWS)]
        if row_labels != base_rows or record.get("identity_labels") != list(
                enemy_visual_labels(*load_enemy_documents())):
            fail(f"{identifier} rows do not match the painted identity table")
        pose_labels = [f"slot-{slot}-{pose}" for slot in range(5)
                       for pose in ("idle", "attack", "defeated")]
    else:
        base_rows = EXPECTED_IDENTITY_LABELS[base]["row_labels"]
        if row_labels != base_rows[: len(row_labels)]:
            fail(f"{identifier} rows are not a prefix of the base identity order")
        pose_labels = EXPECTED_IDENTITY_LABELS[base]["column_labels"]
    if record.get("column_labels") != pose_labels:
        fail(f"{identifier} column_labels do not match the base pose order")
    rows = len(row_labels)
    expected_grid = {
        "columns": columns,
        "rows": rows,
        "width": columns * cell_width,
        "height": rows * cell_height,
        "cell_width": cell_width,
        "cell_height": cell_height,
    }
    for key, value in expected_grid.items():
        if grid.get(key) != value:
            fail(f"{identifier} grid {key} is not {value}")
    if set(native) != {"width", "height", "anchor_x", "anchor_y",
                       "binary_alpha"}:
        fail(f"{identifier} native metadata is not fully typed")
    if native["width"] != cell_width or native["height"] != cell_height:
        fail(f"{identifier} native size does not match its cells")
    if (
        not isinstance(native["anchor_x"], int)
        or not 0 <= native["anchor_x"] < cell_width
        or not isinstance(native["anchor_y"], int)
        or not 0 <= native["anchor_y"] < cell_height
        or native["binary_alpha"] is not False
    ):
        fail(f"{identifier} painted anchor/alpha contract is invalid")
    path = ROOT / record["path"]
    encoded = path.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != record.get("sha256"):
        fail(f"{identifier} checksum does not match its manifest record")
    validate_approval(identifier, record, True)
    with Image.open(path) as loaded:
        if loaded.size != (columns * cell_width, rows * cell_height):
            fail(f"{identifier} image dimensions do not match its grid")
        image = loaded.convert("RGBA")
    for row in range(rows):
        strip = image.crop(
            (0, row * cell_height, columns * cell_width,
             (row + 1) * cell_height))
        alphas = {color[3] for color in set(strip.getdata())}
        if not any(a == 0 for a in alphas) or not any(a > 0 for a in alphas):
            fail(f"{identifier} row {row} lacks painted content over alpha")
    if base == "enemies":
        silhouettes = []
        for identity in PAINTED_ENEMY_IDENTITIES:
            poses = []
            for pose in range(ENEMY_POSE_COUNT):
                column, row = enemy_pose_cell(identity, pose)
                cell = image.crop((column * cell_width, row * cell_height,
                                   (column + 1) * cell_width, (row + 1) * cell_height))
                if not cell.getchannel("A").getbbox():
                    fail(f"{identifier} identity {identity} pose {pose} is empty")
                poses.append(cell.tobytes())
                if pose == 0:
                    silhouettes.append(cell.getchannel("A").point(
                        lambda value: 255 if value > 8 else 0).tobytes())
            if len(set(poses)) != ENEMY_POSE_COUNT:
                fail(f"{identifier} identity {identity} lacks three authored poses")
        if len(set(silhouettes[:ENEMY_RECORD_COUNT])) != ENEMY_RECORD_COUNT:
            fail(f"{identifier} ordinary identities reuse a silhouette")
    return columns * rows


# The archived concept sheets above do not supply these pixels. Track
# the actual pixel tables and their palettes alongside the packed digest.
NATIVE_SOURCES = {
    "environment": (
        "tools/native_landscape.py", "tools/native_environment_catalog.py",
        "tools/repack_environment_atlas.py",
    ),
    "interface": ("tools/native_ui_skin.py",),
    "items-effects": ("tools/native_items.py", "tools/native_tiles.py"),
    "vehicles": ("tools/native_vessels.py", "tools/native_tiles.py"),
}


def native_sources(identifier: str) -> list[dict]:
    return [
        {"path": name, "sha256": hashlib.sha256((ROOT / name).read_bytes()).hexdigest()}
        for name in NATIVE_SOURCES[identifier]
    ]


def validate_atlas(record: dict) -> int:
    identifier = record["id"]
    if identifier in PAINTED_ATLASES:
        return validate_painted_atlas(record)
    columns, rows, cell_width, cell_height = validate_native_record(record)
    if identifier in NATIVE_SOURCES and (
        record.get("native_sources") != native_sources(identifier) or
        record["approval"].get("authoring") != "native-redraw"
    ):
        fail(f"{identifier} native pixel sources differ")
    path = ROOT / record["path"]
    encoded = path.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != record.get("sha256"):
        fail(f"{identifier} checksum does not match its manifest record")
    validate_approval(identifier, record, identifier not in RETIRED_ATLASES)
    with Image.open(path) as loaded:
        if loaded.size != (columns * cell_width, rows * cell_height):
            fail(f"{identifier} image dimensions do not match its grid")
        image = loaded.convert("RGBA")
    validate_identity_pixels(
        identifier, image, columns, rows, cell_width, cell_height
    )
    palette_limit = record["native"]["palette_colors"]
    transparent_required = record.get("alpha_required") is True
    cells = 0
    saw_transparent = False
    for row in range(rows):
        for column in range(columns):
            cell = image.crop(
                (
                    column * cell_width,
                    row * cell_height,
                    (column + 1) * cell_width,
                    (row + 1) * cell_height,
                )
            )
            colors = set(cell.getdata())
            alpha = {color[3] for color in colors}
            if not colors or alpha - {0, 255}:
                fail(f"{identifier} cell ({column}, {row}) has soft alpha")
            if 0 in alpha:
                saw_transparent = True
            if len(colors) > palette_limit:
                fail(
                    f"{identifier} cell ({column}, {row}) uses "
                    f"{len(colors)} colors; limit is {palette_limit}"
                )
            if (
                identifier == "enemies"
                and row * 5 + column // ENEMY_POSE_COUNT
                    < ENEMY_RECORD_COUNT
                and len(colors) > 24
            ):
                fail(
                    f"ordinary enemy cell ({column}, {row}) uses "
                    f"{len(colors)} colors; limit is 24"
                )
            if not any(color[3] == 255 for color in colors):
                fail(f"{identifier} cell ({column}, {row}) is empty")
            if identifier in FOOT_LINE_SHEETS:
                bounds = cell.getchannel("A").getbbox()
                foot_line = cell_height - FOOT_LINE_SHEETS[identifier]
                if bounds is None or bounds[3] != foot_line:
                    fail(
                        f"{identifier} cell ({column}, {row}) does not stand "
                        f"on the foot line y={foot_line - 1}"
                    )
            cells += 1
    if transparent_required and not saw_transparent:
        fail(f"{identifier} declares alpha but has no transparent pixel")
    return cells


def sheet_contents(record: dict) -> set[bytes]:
    grid = record["grid"]
    with Image.open(ROOT / record["path"]) as loaded:
        image = loaded.convert("RGBA")
    cell_width = grid["cell_width"]
    cell_height = grid["cell_height"]
    return {
        cropped_cell_content(
            image,
            (
                column * cell_width,
                row * cell_height,
                (column + 1) * cell_width,
                (row + 1) * cell_height,
            ),
        )
        for row in range(grid["rows"])
        for column in range(grid["columns"])
    }


def validate_separately_authored(records: dict) -> int:
    """Spec 7.4: the battle sheet may not reuse field frames.

    Cells are compared after cropping to their alpha bounding box, so a
    battle cell built by re-pasting or rescaling a field cell is caught even
    though the two sheets have different cell sizes.
    """
    field = sheet_contents(records["characters"])
    battle = sheet_contents(records["party-battle"])
    shared = field & battle
    if shared:
        fail(
            f"{len(shared)} party-battle cells reuse field cell content; "
            "spec 7.4 prohibits reusing field-walk frames as a battle sheet"
        )
    return len(battle)


def validate_backdrops(bitmaps: list[dict]) -> int:
    records = {
        record.get("id"): record
        for record in bitmaps
        if record.get("id") in BACKDROP_IDS
    }
    if set(records) != BACKDROP_IDS:
        fail("native battle backdrop set is incomplete")
    for identifier in sorted(BACKDROP_IDS):
        record = records[identifier]
        if (record.get("width"), record.get("height")) != BACKDROP_SIZE:
            fail(f"{identifier} is not a native 256x152 backdrop")
        path = ROOT / record["png"]
        encoded = path.read_bytes()
        if hashlib.sha256(encoded).hexdigest() != record.get("sha256_png"):
            fail(f"{identifier} PNG checksum does not match")
        validate_approval(identifier, record, False)
        with Image.open(path) as loaded:
            if loaded.size != BACKDROP_SIZE or loaded.mode not in ("RGB", "P"):
                fail(f"{identifier} is not an opaque native bitmap")
            colors = loaded.convert("RGB").getcolors(
                maxcolors=BACKDROP_COLORS + 1
            )
        if colors is None or len(colors) > BACKDROP_COLORS:
            fail(f"{identifier} exceeds its backdrop palette")
    if len(records) != BACKDROP_COUNT:
        fail("native battle backdrop total differs")
    return len(records)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--release",
        action="store_true",
        help="fail unless every runtime-loaded default-profile record is approved",
    )
    arguments = parser.parse_args()
    manifest = load_manifest()
    atlases = manifest.get("atlases")
    bitmaps = manifest.get("bitmaps")
    if not isinstance(atlases, list) or not isinstance(bitmaps, list):
        fail("graphics manifest has invalid resource arrays")
    records = {record.get("id"): record for record in atlases}
    expected_ids = set(EXPECTED_ATLASES) | set(PAINTED_ATLASES)
    if set(records) != expected_ids:
        missing = sorted(expected_ids - set(records))
        extra = sorted(set(records) - expected_ids)
        fail(f"native atlas set differs: missing={missing} extra={extra}")
    cells = sum(validate_atlas(records[key]) for key in sorted(records))
    battle_cells = validate_separately_authored(records)
    backdrops = validate_backdrops(bitmaps)
    derived = [
        record for record in bitmaps if record.get("id") not in BACKDROP_IDS
    ]
    for record in derived:
        # Painted plates are runtime-loaded variants; composition references
        # remain authoring-side media.
        validate_approval(
            record.get("id"), record,
            str(record.get("id", "")).startswith("painted."))
    catalog = atlases + bitmaps
    aggregate = derive_visual_approval(catalog)
    if manifest.get("visual_approval") != aggregate:
        fail("graphics manifest visual approval is not the derived aggregate")
    histogram = approval_histogram(catalog)
    print(
        f"PASS native-graphics atlases={len(records)} cells={cells} "
        f"backdrops={backdrops} legacy-binary-alpha=yes painted-soft-alpha=yes legacy-palettes=bounded"
    )
    print(
        "PASS native-graphics-character-sheets "
        f"field={len(FIELD_POSE_LABELS)}x{FIELD_ROW_COUNT}"
        f"@{FIELD_CELL_WIDTH}x{FIELD_CELL_HEIGHT} "
        f"battle={len(BATTLE_POSE_LABELS)}x{BATTLE_ROW_COUNT}"
        f"@{BATTLE_CELL_WIDTH}x{BATTLE_CELL_HEIGHT} "
        f"distinct-battle-cells={battle_cells} "
        "foot-line=stable separately-authored=yes"
    )
    print(
        "PASS native-graphics-approval "
        f"records={len(catalog)} "
        + " ".join(f"{state}={histogram[state]}" for state in ASSET_STATES)
        + f" runtime-loaded={sum(record['approval']['runtime_loaded'] for record in catalog)}"
        f" state={aggregate['state']}"
        f" default-profile-state={aggregate['default_profile_state']}"
    )
    if arguments.release:
        required = release_records(catalog)
        blocked = [record for record in required
                   if record["approval"]["state"] != RELEASE_STATE]
        if blocked:
            print(
                "RELEASE-BLOCKED native-graphics "
                f"unapproved-default-profile={len(blocked)} "
                f"of={len(required)} required-state={RELEASE_STATE}"
            )
            return 1
        print(
            f"PASS native-graphics-release records={len(required)} "
            f"state={RELEASE_STATE}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
