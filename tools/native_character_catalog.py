#!/usr/bin/env python3
"""Declared pose grids for the separately authored field and battle sheets.

Spec 7.4 names "reusing field-walk frames as a complete battle sheet" as a
prohibited shortcut, so the two sheets are declared here as independent pose
vocabularies with independent cell geometry:

* spec 8.6 field frame: 16x24, bottom-center foot anchor, twenty-four pose
  columns (four-direction idle, a three-frame walk cycle per direction, and
  the turn/talk/surprise/kneel/celebrate/signature-work reads the section
  requires).  The two trailing columns carry spec 8.8's sitting and carrying
  reads, which the reusable NPC bank needs and which give a permanent member
  a second story slot.
* spec 9.4 battle frame: 24x32 -- the section's "allow 24x32 only for a
  silhouette that needs it" allowance -- with the twelve pose columns in the
  exact order the section lists.

The pixels that land in these slots are procedurally generated scaffold.  This
module declares geometry and slot semantics only; it makes no claim that any
cell is authored art.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]

FIELD_CELL_WIDTH = 16
FIELD_CELL_HEIGHT = 24
FIELD_BOTTOM_MARGIN = 0
FIELD_ANCHOR_X = FIELD_CELL_WIDTH // 2
FIELD_ANCHOR_Y = FIELD_CELL_HEIGHT - 1 - FIELD_BOTTOM_MARGIN

BATTLE_CELL_WIDTH = 24
# Spec 9.4 allows 24x32 "only for a silhouette that needs it"; the reviewer
# selected that allowance for the whole party sheet so the imported Kilix Land
# cast keeps its hats, cloaks and raised props on the native grid.
BATTLE_CELL_HEIGHT = 32
BATTLE_BOTTOM_MARGIN = 0
BATTLE_ANCHOR_X = BATTLE_CELL_WIDTH // 2
BATTLE_ANCHOR_Y = BATTLE_CELL_HEIGHT - 1 - BATTLE_BOTTOM_MARGIN

PALETTE_COLORS = 15
FIELD_ROW_COUNT = 68
BATTLE_ROW_COUNT = 16


@dataclass(frozen=True)
class FieldPose:
    """One declared column of the spec 8.6 field sheet."""

    name: str
    facing: str
    action: str
    phase: int = 0


@dataclass(frozen=True)
class BattlePose:
    """One declared column of the spec 9.4 battle sheet."""

    name: str
    action: str


FIELD_POSE_COLUMNS = (
    FieldPose("idle-down", "down", "idle"),
    FieldPose("idle-left", "left", "idle"),
    FieldPose("idle-right", "right", "idle"),
    FieldPose("idle-up", "up", "idle"),
    FieldPose("walk-down-a", "down", "walk", 0),
    FieldPose("walk-down-b", "down", "walk", 1),
    FieldPose("walk-down-c", "down", "walk", 2),
    FieldPose("walk-left-a", "left", "walk", 0),
    FieldPose("walk-left-b", "left", "walk", 1),
    FieldPose("walk-left-c", "left", "walk", 2),
    FieldPose("walk-right-a", "right", "walk", 0),
    FieldPose("walk-right-b", "right", "walk", 1),
    FieldPose("walk-right-c", "right", "walk", 2),
    FieldPose("walk-up-a", "up", "walk", 0),
    FieldPose("walk-up-b", "up", "walk", 1),
    FieldPose("walk-up-c", "up", "walk", 2),
    FieldPose("turn-attention", "right", "turn"),
    FieldPose("talk-gesture", "down", "talk"),
    FieldPose("surprise", "down", "surprise"),
    FieldPose("kneel-hurt", "down", "kneel"),
    FieldPose("celebrate", "down", "celebrate"),
    FieldPose("signature-work", "down", "work"),
    FieldPose("sit-rest", "down", "sit"),
    FieldPose("carry-haul", "down", "carry"),
)

BATTLE_POSE_COLUMNS = (
    BattlePose("idle-a", "idle-a"),
    BattlePose("idle-b-ready", "idle-b"),
    BattlePose("step-lunge", "lunge"),
    BattlePose("attack-contact", "attack"),
    BattlePose("cast-anticipation", "cast-in"),
    BattlePose("cast-release", "cast-out"),
    BattlePose("hit-recoil", "recoil"),
    BattlePose("critical-low-hp", "critical"),
    BattlePose("defend-brace", "defend"),
    BattlePose("ko", "ko"),
    BattlePose("victory", "victory"),
    BattlePose("signature-command", "signature"),
)

FIELD_POSE_COLUMN_COUNT = len(FIELD_POSE_COLUMNS)
BATTLE_POSE_COLUMN_COUNT = len(BATTLE_POSE_COLUMNS)
FIELD_POSE_LABELS = tuple(pose.name for pose in FIELD_POSE_COLUMNS)
BATTLE_POSE_LABELS = tuple(pose.name for pose in BATTLE_POSE_COLUMNS)

# ---------------------------------------------------------------------------
# Painted presentation profile
# ---------------------------------------------------------------------------
# PAINTED_PRESENTATION_PARITY.md section 5.2 fixes the actor cell at 92x92 with
# a bottom-centre foot anchor at (46, 91), because that is the size the sibling
# Kilix Land project already draws this exact cast at on a 480x270 canvas
# (STANDARD_PLAYER_RENDER_SIZE in kilix-land/src/render.c).  The two painted
# party sheets below carry ONLY the four identities the authored Kilix Land
# cast sheet actually contains; every other roster row, every reusable NPC and
# every named speaker is still the small procedural scaffold on the legacy
# `characters` and `party-battle` sheets, and the runtime falls back to those.
# Keeping the painted sheets to the four authored rows is what lets their
# manifest records be honestly wholly-painted instead of a mixture.
PAINTED_CELL_WIDTH = 92
PAINTED_CELL_HEIGHT = 92
PAINTED_ANCHOR_X = PAINTED_CELL_WIDTH // 2
PAINTED_ANCHOR_Y = PAINTED_CELL_HEIGHT - 1
# The four authored Kilix Land fantasy identities, in cast-sheet row order.
PAINTED_ROW_LABELS = ("arden", "mira", "sol", "tamsin")
PAINTED_ROW_COUNT = len(PAINTED_ROW_LABELS)

# Spec 8.7 names one required signature field pose per permanent member.  The
# label selects the arm/prop geometry the generator uses for the
# "signature-work" field column and the "signature-command" battle column; it
# does not claim the resulting pixels are an authored illustration.
SIGNATURE_WORK_POSES = {
    "arden": "lower-shield",
    "mira": "correct-notation",
    "sol": "kneel-and-check",
    "tamsin": "brace-mechanism",
    "nyra": "produce-document",
    "ilex": "turn-facet",
    "oru": "raise-footnote",
    "fen": "listen-at-ground",
    "kiva": "test-wind",
    "rue": "measure-reading",
    "ione": "open-lantern",
    "edda": "cast-chain",
    "cairn": "set-marker",
    "mayor-pell": "address-assembly",
    "neral-quoin": "sight-survey",
    "mira-stormwritten": "raise-storm-notation",
}

# Each signature label resolves to a deterministic knob set: which hand leads,
# how far the prop sits from the shoulder, and whether the pose crouches.
SIGNATURE_GEOMETRY = {
    "lower-shield": ("front", -3, 4, 0),
    "correct-notation": ("front", 3, 2, 0),
    "kneel-and-check": ("front", 2, 5, 3),
    "brace-mechanism": ("back", 3, 4, 1),
    "produce-document": ("front", 4, 1, 0),
    "turn-facet": ("front", 2, -1, 0),
    "raise-footnote": ("front", 3, -2, 0),
    "listen-at-ground": ("front", 1, 6, 4),
    "test-wind": ("back", 4, -3, 0),
    "measure-reading": ("front", 3, 3, 0),
    "open-lantern": ("front", 4, 2, 0),
    "cast-chain": ("back", 5, 0, 0),
    "set-marker": ("front", 2, 6, 2),
    "address-assembly": ("back", 4, -2, 0),
    "sight-survey": ("front", 4, -1, 0),
    "raise-storm-notation": ("back", 3, -4, 0),
    # Every reusable and named NPC row resolves through this fallback: the
    # declared trade prop is presented at working height.
    "present-trade-prop": ("front", 3, 3, 0),
}

DEFAULT_SIGNATURE_POSE = "present-trade-prop"


def signature_pose(identity: str) -> str:
    return SIGNATURE_WORK_POSES.get(identity, DEFAULT_SIGNATURE_POSE)


def signature_geometry(identity: str) -> tuple[str, int, int, int]:
    return SIGNATURE_GEOMETRY[signature_pose(identity)]


def field_foot_line() -> int:
    return FIELD_CELL_HEIGHT - 1 - FIELD_BOTTOM_MARGIN


def battle_foot_line() -> int:
    return BATTLE_CELL_HEIGHT - 1 - BATTLE_BOTTOM_MARGIN


SPREAD_RADICES = (3, 3, 2, 2, 2)
SPREAD_KEYS = ("tress", "pouch", "crown", "collar", "boot")
SPREAD_CAPACITY = 3 * 3 * 2 * 2 * 2


def spread(index: int) -> dict[str, int]:
    """Mixed-radix silhouette spread over the field bank.

    Spec 8.8 requires civilian silhouettes to vary by age, height, build, and
    mobility.  The declared silhouette keyword carries the coarse read; these
    five small outside-the-body features are assigned by a mixed-radix
    decomposition of the row index, which is injective for every row the bank
    holds and therefore guarantees a distinct alpha mask per row.
    """
    if not 0 <= index < SPREAD_CAPACITY:
        raise ValueError(
            f"field bank row {index} exceeds the silhouette spread"
        )
    value = index
    classes = {}
    for key, radix in zip(SPREAD_KEYS, SPREAD_RADICES):
        classes[key] = value % radix
        value //= radix
    return classes


def physique(
    identity: str, silhouette: str, base: int, index: int
) -> dict[str, int]:
    """Height/build/hem classes plus the silhouette spread for one row."""
    salt = 0
    for character in identity:
        salt = (salt * 131 + ord(character)) & 0xFFFFFFFF
    height = {
        "small": -3,
        "stooped": -2,
        "slender": 0,
        "round": 0,
        "broad": 1,
        "tall": 2,
        "armored": 1,
        "hooded": 0,
        "robed": 0,
        "apron": 0,
    }.get(silhouette, 0)
    width = {
        "small": -1,
        "slender": -1,
        "round": 2,
        "broad": 2,
        "armored": 2,
        "tall": 0,
        "stooped": 1,
    }.get(silhouette, 0)
    form = {
        "height": height,
        "width": width,
        "hair": (salt >> 6) % 6,
        "hem": 2 if silhouette in ("robed", "hooded") else (
            1 if silhouette == "apron" else (salt >> 11) % 2
        ),
        "shoulder": (salt >> 14) % 3,
        "base": base % 4,
    }
    form.update(spread(index))
    return form


def cropped_cell_content(image, box) -> bytes:
    """Return one cell's pixels cropped to its alpha bounding box.

    Cropping is what makes the spec 7.4 cross-sheet lint meaningful: two
    sheets with different cell sizes are trivially different as raw cells, but
    a battle cell built by re-pasting a field cell would still compare equal
    once both are reduced to their drawn content.
    """
    cell = image.crop(box)
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        return b""
    content = cell.crop(bounds)
    return (
        f"{content.width}x{content.height}:".encode("ascii")
        + content.tobytes()
    )
