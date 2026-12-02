#!/usr/bin/env python3
"""Derive Kilix Fantasy sprites from the authored Kilix Land fantasy cast.

The Kilix Land cast sheets are authored, high-resolution painted work (222x222
character cells, 444x444 portrait cells, 384x192 enemy cells).  This tool emits
TWO different products from them, because the project ships two presentation
profiles side by side while the painted pivot is in progress.

1. The PAINTED profile, governed by section 7 of
   `PAINTED_PRESENTATION_PARITY.md`.  Painted masters are presented at the
   scale they were painted for -- 92x92 actors and a 136x68 ordinary enemy on
   a 480x270 canvas, exactly as `kilix-land/src/render.c` already draws this
   cast.  Section 7.5 requires the 16-bit-era simplification to be relaxed here:
   no palette crushing, no stamped outline, authored alpha preserved.  What is
   kept is the part that makes a sheet usable: content-bounded cropping, the
   mass-preserving two-stage Lanczos+BOX reduction, a per-character fixed
   scale pinned to the idle pose, the densest-window horizontal anchor so an
   attack frame's effect arc cannot shrink the body, and a stable bottom foot
   anchor.  Section 7.3 lets such a record reach `candidate`; nothing in this
   tool can reach `approved`, which only a human review grants.

2. The LEGACY small-cell profile, which still fills every row the authored
   cast does not cover: eight more permanent members, the guests, the reusable
   NPC bank, the named speakers, 113 procedural enemy identities and 23
   procedural portrait columns.  Those sheets keep the aggressive reduction
   below (palette consolidation, binary alpha, stamped outline) because they
   are drawn at 16x24, 24x32 and 40x40 where a soft painted contour would turn
   to mud.  They remain `scaffold`.

Nothing here writes an `approved` state, a human_approved flag, or a render
golden checksum.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import sys
from dataclasses import dataclass

try:
    from PIL import Image
except ImportError:  # pragma: no cover - environment guard
    sys.exit("Pillow is required: python3 -m pip install Pillow")

from validate_native_graphics import derive_visual_approval
from native_enemy_catalog import (
    BOSS_VISUAL_START as ENEMY_BOSS_VISUAL_START,
    CELL_HEIGHT as ENEMY_CELL_HEIGHT,
    CELL_WIDTH as ENEMY_CELL_WIDTH,
    PAINTED_CELL_HEIGHT as PAINTED_ENEMY_CELL_HEIGHT,
    PAINTED_CELL_WIDTH as PAINTED_ENEMY_CELL_WIDTH,
    PAINTED_IDENTITIES as PAINTED_ENEMY_IDENTITIES,
    PAINTED_ORDINARY_BOX as PAINTED_ENEMY_ORDINARY_BOX,
    PAINTED_SETPIECE_BOX as PAINTED_ENEMY_SETPIECE_BOX,
    POSE_COUNT as ENEMY_POSE_COUNT,
    VISUAL_IDENTITY_COUNT as ENEMY_IDENTITY_TOTAL,
    load_documents as load_enemy_documents,
    pose_cell as enemy_pose_cell,
    visual_labels as enemy_visual_labels,
)
from native_character_catalog import (
    BATTLE_CELL_HEIGHT,
    BATTLE_CELL_WIDTH,
    BATTLE_POSE_LABELS,
    FIELD_CELL_HEIGHT,
    FIELD_CELL_WIDTH,
    FIELD_POSE_LABELS,
    PAINTED_ANCHOR_X,
    PAINTED_ANCHOR_Y,
    PAINTED_CELL_HEIGHT,
    PAINTED_CELL_WIDTH,
    PAINTED_ROW_LABELS,
)

ROOT = pathlib.Path(__file__).resolve().parents[1]

# The authored cast sheets live in the sibling Kilix Land project.  Both games
# are the same owner's original work, so reusing the cast is intended; the
# sheets this repository actually reads are the byte-identical copies already
# vendored under assets/graphics/source/, which is what keeps
# tools/validate_release_clean.py able to resolve every shipped pixel to an
# in-tree origin.  KILIX_LAND_ROOT overrides the cross-check location; the
# default is resolved relative to this checkout so no private absolute path is
# baked into public source.
LAND_PROJECT = "kilix-land"
LAND_CASTS = "assets/graphics/casts"
LAND_ROOT = pathlib.Path(
    os.environ.get("KILIX_LAND_ROOT", ROOT.parent / LAND_PROJECT / LAND_CASTS)
)


@dataclass(frozen=True)
class AuthoredSheet:
    """One authored Kilix Land sheet and its in-repository vendored copy."""

    origin_name: str
    vendored: pathlib.Path
    byte_identical: bool

    @property
    def origin_path(self) -> str:
        """Origin path relative to the Kilix Land project root."""
        return f"{LAND_CASTS}/{self.origin_name}"

    @property
    def origin_file(self) -> pathlib.Path:
        return LAND_ROOT / self.origin_name

    def sha256(self) -> str:
        return hashlib.sha256(self.vendored.read_bytes()).hexdigest()

    def open(self) -> Image.Image:
        return Image.open(self.vendored).convert("RGBA")


SOURCE_DIR = ROOT / "assets/graphics/source"
CHARACTERS = AuthoredSheet(
    "fantasy-characters.png",
    SOURCE_DIR / "characters-transparent-source.png",
    True,
)
PORTRAITS = AuthoredSheet(
    "fantasy-portraits.png",
    SOURCE_DIR / "portraits-transparent-source.png",
    True,
)
ENEMIES = AuthoredSheet(
    "fantasy-enemies.png",
    SOURCE_DIR / "enemies-cast-source.png",
    True,
)
AUTHORED_SHEETS = (CHARACTERS, PORTRAITS, ENEMIES)

# Kilix Land fantasy-characters.png: 8 columns x 4 rows of 222x222 cells.
LAND_CHARACTER_CELL = 222
LAND_CHARACTER_COLUMNS = 8
LAND_CHARACTER_ROWS = 4

# Source pose semantics, read off the authored sheet.
SRC_IDLE_DOWN = 0
SRC_WALK_DOWN_A = 1
SRC_WALK_DOWN_B = 2
SRC_IDLE_UP = 3
SRC_WALK_UP = 4
SRC_SIDE = 5
SRC_ATTACK = 6
SRC_HURT = 7

# Row order on the Kilix Land character sheet.
LAND_CHARACTER_ROW_ORDER = ("arden", "mira", "sol", "tamsin")
# Row order on the Kilix Land portrait sheet (differs from the character sheet).
LAND_PORTRAIT_COLUMN_ORDER = ("arden", "sol", "mira", "tamsin")

# Kilix Land fantasy-portraits.png: 4 columns x 2 rows of 444x444 cells.
LAND_PORTRAIT_CELL = 444
LAND_PORTRAIT_COLUMNS = 4
LAND_PORTRAIT_ROWS = 2
SRC_PORTRAIT_NEUTRAL = 0
SRC_PORTRAIT_ACTION = 1

# Kilix Land fantasy-enemies.png: 3 columns x 9 rows of 384x192 cells.  Every
# authored pose is drawn in the same frame -- horizontal centre x=192, ground
# line y=185 -- so one crop window per creature keeps all three poses
# registered against each other without any per-pose alignment guesswork.
LAND_ENEMY_CELL_WIDTH = 384
LAND_ENEMY_CELL_HEIGHT = 192
LAND_ENEMY_COLUMNS = 3
LAND_ENEMY_ROWS = 9
SRC_ENEMY_IDLE = 0
SRC_ENEMY_ATTACK = 1
SRC_ENEMY_DEFEATED = 2
# What each authored enemy row actually depicts, read off the sheet.
LAND_ENEMY_ROW_ORDER = (
    "helm-and-shell-guard",
    "crescent-wing-moth",
    "mossbacked-wolf",
    "shard-and-smoke-drift",
    "crystal-block-golem",
    "rooted-eye-ring",
    "crystal-leaf-coil",
    "ember-cored-heart",
    "crowned-wyrm-head",
)

# Native targets.  Field frames follow contract section 8.6, battle frames use
# the section 9.4 24x32 allowance the reviewer selected.  Both are read from
# the declared pose catalogue so the importer can never disagree with the
# grid the runtime and the validators expect.
FIELD_WIDTH, FIELD_HEIGHT = FIELD_CELL_WIDTH, FIELD_CELL_HEIGHT
BATTLE_WIDTH, BATTLE_HEIGHT = BATTLE_CELL_WIDTH, BATTLE_CELL_HEIGHT

# Section 6.1 colour budgets, including transparency.
FIELD_COLOR_BUDGET = 16
BATTLE_COLOR_BUDGET = 16
PORTRAIT_COLOR_BUDGET = 32
# Section 9.5 lets an enemy run from roughly 16x16 up to the full 96x112 cell.
# The two budgets are the ones tools/validate_native_graphics.py enforces on
# the enemy atlas: an ordinary record gets 24 colours, a boss composite 48.
ENEMY_COLOR_BUDGET = 24
BOSS_COLOR_BUDGET = 48
# One free pixel on each side of the enemy cell so the silhouette outline is
# never clipped against the cell wall.
ENEMY_CELL_MARGIN = 1
# What one enemy's RESTING silhouette is allowed to occupy.  The 96x112 cell
# is the storage ceiling, not the staging size: src/render.c spaces the enemy
# line 36px apart inside a 148px band, so a creature drawn out to the cell
# wall buries the two behind it.  The idle pose is fitted to this box and the
# attack pose keeps the same scale, which lets a slash or a breath run wider
# than the body without shrinking it.
ORDINARY_ENEMY_BOX = (60, 50)
# A boss holds the stage alone at the front of its formation, so it is fitted
# to the cell instead: spec 9.5 tops out at the full 96x112.
BOSS_ENEMY_BOX = (94, 76)
# The portrait grid is 40x40 with a one-pixel floor, matching the bust framing
# tools/repack_ui_atlases.py already uses for the other 23 identities.
PORTRAIT_CELL = 40
PORTRAIT_CONTENT = 38
PORTRAIT_BOTTOM_MARGIN = 1

ALPHA_THRESHOLD = 128


def content_crop(cell: Image.Image) -> Image.Image:
    """Trim a source cell to its opaque content."""
    bounds = cell.getbbox()
    return cell.crop(bounds) if bounds else cell


def alpha_columns(cell: Image.Image, weight) -> list[float]:
    """Per-column opacity mass, weighted by a caller-supplied row profile."""
    alpha = cell.split()[3].load()
    width, height = cell.size
    rows = [weight(y, height) for y in range(height)]
    return [
        sum(rows[y] for y in range(height) if alpha[x, y])
        for x in range(width)
    ]


def _best_window(columns: list[float], width: int, window: int) -> int:
    running = sum(columns[:window])
    best_value, best_x = running, 0
    for x in range(1, width - window + 1):
        running += columns[x + window - 1] - columns[x - 1]
        if running > best_value:
            best_value, best_x = running, x
    return best_x


def _standing_weight(y: int, height: int) -> float:
    """Row weight that favours the legs and hem over anything airborne."""
    return ((y + 1) / height) ** 2


def _airborne_weight(y: int, height: int) -> float:
    """Row weight that favours a raised slash arc, orb, or thrown line."""
    return 1.0 - (y / height)


def densest_window(cell: Image.Image, window: int, mode: str = "body") -> int:
    """Return the x offset of the `window`-wide band the frame is anchored on.

    An attack frame's slash arc or a thrown rope widens the bounding box far
    beyond the figure.  Centring on the bounding box would shrink and offset the
    character; centring on the densest band keeps the body where the previous
    pose left it, which is what section 8.6's "stable foot, hand, weapon and
    effect anchor" requires for a usable walk cycle.

    Raw opacity is not enough: Tamsin's authored attack frame is a thrown line
    and hook with no body in it at all, and an unweighted window happily framed
    the rope and dropped the character.  The `body` mode therefore weights each
    row by the square of its depth, so the band that carries the standing legs
    always outvotes anything hanging in the air.  The `effect` mode keeps that
    body anchor but slides half-way towards the airborne mass, which is how a
    cast-release frame shows the leading half of the figure *and* the effect.
    """
    width = cell.size[0]
    if window >= width:
        return 0
    body = _best_window(
        alpha_columns(cell, _standing_weight), width, window
    )
    if mode != "effect":
        return body
    airborne = _best_window(
        alpha_columns(cell, _airborne_weight), width, window
    )
    return max(0, min(width - window, body + (airborne - body) // 2))


def reduce_to_grid(cell: Image.Image, width: int, height: int,
                   reference: int | None = None,
                   axis: str = "height",
                   window: str = "body") -> Image.Image:
    """Two-stage, mass-preserving reduction onto the native grid.

    A single Lanczos step to a tiny target loses small features such as a shield
    boss or a hat brim.  Reducing to an intermediate multiple with Lanczos and
    then box-averaging keeps the mass of those features, which is what survives
    legibly at 16x24.

    `reference` pins the scale to one pose for the whole character, so every
    frame of a walk cycle renders the figure at an identical size.  Without it
    each pose would be fitted independently and the character would visibly
    pulse between frames.  `axis` selects which cell dimension that reference
    fills: a standing pose fills the height, while the fallen KO pose is laid
    on its side and has to fill the width instead.
    """
    source = content_crop(cell)
    if source.width == 0 or source.height == 0:
        return Image.new("RGBA", (width, height), (0, 0, 0, 0))

    # Leave one row of headroom so an outline pixel above the head is not clipped.
    span = (height if axis == "height" else width) - 1
    basis = reference if reference else (
        source.height if axis == "height" else source.width
    )
    scale = span / basis
    fitted_w = max(1, round(source.width * scale))
    fitted_h = max(1, round(source.height * scale))

    intermediate = source.resize(
        (max(1, fitted_w * 4), max(1, fitted_h * 4)), Image.LANCZOS
    )
    reduced = intermediate.resize((fitted_w, fitted_h), Image.BOX)

    # Horizontally, keep the body rather than the effect; vertically, stand the
    # sprite on the cell floor so every pose shares one foot line.
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    if fitted_h > height:
        reduced = reduced.crop((0, fitted_h - height, fitted_w, fitted_h))
        fitted_h = height
    if fitted_w > width:
        crop_x = densest_window(reduced, width, window)
        reduced = reduced.crop((crop_x, 0, crop_x + width, fitted_h))
        fitted_w = width
    canvas.alpha_composite(
        reduced, ((width - fitted_w) // 2, height - fitted_h)
    )
    return canvas


def sway(cell: Image.Image, offset: int, plant: int) -> Image.Image:
    """Lean the body over a planted foot line.

    The authored sheet carries a single side pose, so a left/right walk cycle
    has no second and third authored frame to reduce.  The section 8.6 foot
    anchor forbids the usual one-pixel bob (every native cell must still stand
    on the cell floor), so the derived frames instead shift everything above
    the ankles by one pixel while the feet stay exactly where they were.  The
    shift happens before the outline is drawn, so the silhouette line is
    recomputed around the leaning body rather than torn in half.  When there is
    no free column to lean into the frame is left alone rather than clipped.
    """
    if offset == 0:
        return cell
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        return cell
    room = cell.width - bounds[2] if offset > 0 else bounds[0]
    step = min(abs(offset), room)
    if step == 0:
        return cell
    step = step if offset > 0 else -step
    out = Image.new("RGBA", cell.size, (0, 0, 0, 0))
    split = cell.height - plant
    out.paste(cell.crop((0, 0, cell.width, split)), (step, 0))
    out.paste(
        cell.crop((0, split, cell.width, cell.height)), (0, split)
    )
    return out


def plant_on_foot_line(cell: Image.Image) -> Image.Image:
    """Drop the frame until its lowest opaque pixel is the cell floor.

    Section 8.6 anchors every field and battle cell on the same bottom-centre
    foot line, and tools/validate_native_graphics.py enforces it exactly.  The
    alpha hardening step can erase a soft bottom row, so the final position is
    measured rather than assumed.
    """
    bounds = cell.getchannel("A").getbbox()
    if bounds is None or bounds[3] == cell.height:
        return cell
    out = Image.new("RGBA", cell.size, (0, 0, 0, 0))
    out.paste(cell, (0, cell.height - bounds[3]))
    return out


def harden_alpha(cell: Image.Image) -> Image.Image:
    """Binary alpha, per contract section 5.4."""
    alpha = cell.split()[3].point(lambda v: 255 if v >= ALPHA_THRESHOLD else 0)
    out = cell.copy()
    out.putalpha(alpha)
    return out


def despeckle(cell: Image.Image) -> Image.Image:
    """Drop opaque pixels with no orthogonal opaque neighbour.

    Section 7.3 requires "isolated noise and accidental single pixels removed";
    a large reduction always produces a few.
    """
    pixels = cell.load()
    width, height = cell.size
    doomed = []
    for y in range(height):
        for x in range(width):
            if pixels[x, y][3] == 0:
                continue
            neighbours = 0
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < width and 0 <= ny < height and pixels[nx, ny][3]:
                    neighbours += 1
            if neighbours == 0:
                doomed.append((x, y))
    for x, y in doomed:
        pixels[x, y] = (0, 0, 0, 0)
    return cell


def opaque_palette(cell: Image.Image, alpha: Image.Image,
                   slots: int) -> Image.Image | None:
    """A `slots`-entry palette cut from the cell's OPAQUE pixels only.

    Quantising the whole cell works for a 16x24 actor because almost every
    pixel is body.  A 96x112 enemy cell is mostly empty, and the transparent
    field flattens to one colour that then carries the majority of the
    histogram: a straight median cut spends most of a 24-colour budget
    describing the void and posterises the creature.  Cutting the ramp from
    the opaque pixels alone and then mapping the cell through that fixed
    palette spends every slot on the authored art.
    """
    body = [
        pixel[:3]
        for pixel, mask in zip(cell.getdata(), alpha.getdata())
        if mask
    ]
    if not body:
        return None
    strip = Image.new("RGB", (len(body), 1))
    strip.putdata(body)
    cut = strip.quantize(
        colors=slots, method=Image.MEDIANCUT, dither=Image.NONE
    )
    entries = cut.getpalette()[: slots * 3]
    # Pillow always emits a 256-entry palette; leaving the tail at black would
    # let a dark body pixel snap to an unused slot and smuggle in an extra
    # colour, so every spare entry repeats the first real one.
    palette = Image.new("P", (1, 1))
    palette.putpalette(entries + entries[:3] * (256 - slots))
    return palette


def consolidate_ramps(cell: Image.Image, budget: int,
                      opaque_only: bool = False) -> Image.Image:
    """Quantise opaque pixels to the colour budget without bleeding alpha."""
    alpha = cell.split()[3]
    # Reserve one slot for transparency, matching the section 6.1 wording
    # ("colors, including transparency").
    slots = max(2, budget - 1)
    if opaque_only:
        palette = opaque_palette(cell, alpha, slots)
        if palette is None:
            return cell
        seed = tuple(palette.getpalette()[:3])
        flat = Image.new("RGB", cell.size, seed)
        flat.paste(cell.convert("RGB"), mask=alpha)
        quantised = flat.quantize(
            palette=palette, dither=Image.NONE
        ).convert("RGB")
    else:
        flat = Image.new("RGB", cell.size, (0, 0, 0))
        flat.paste(cell.convert("RGB"), mask=alpha)
        quantised = flat.quantize(
            colors=slots, method=Image.MEDIANCUT, dither=Image.NONE
        ).convert("RGB")
    out = quantised.convert("RGBA")
    out.putalpha(alpha)
    return out


def outline(cell: Image.Image, tint: float = 0.34) -> Image.Image:
    """Add the one-pixel dark silhouette outline the classic profile relies on.

    Section 8.6 calls for "one-pixel outline is typical"; at 16x24 it is what
    keeps an actor readable over every legal tile (section 6.2).  The outline is
    a SINGLE tone derived from the sprite's own darks rather than a per-pixel
    tint: a tinted outline would add one palette entry per body colour and blow
    the section 6.1 budget for what is visually one line.
    """
    pixels = cell.load()
    width, height = cell.size
    body = [pixels[x, y] for y in range(height) for x in range(width)
            if pixels[x, y][3]]
    if not body:
        return cell
    darkest = min(body, key=lambda c: c[0] + c[1] + c[2])
    ink = (
        int(darkest[0] * tint),
        int(darkest[1] * tint),
        int(darkest[2] * tint),
        255,
    )
    additions = set()
    for y in range(height):
        for x in range(width):
            if pixels[x, y][3] == 0:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < width and 0 <= ny < height and pixels[nx, ny][3] == 0:
                    additions.add((nx, ny))
    for x, y in additions:
        pixels[x, y] = ink
    return cell


def native_sprite(cell: Image.Image, width: int, height: int, budget: int,
                  add_outline: bool = True,
                  reference_height: int | None = None,
                  axis: str = "height",
                  window: str = "body",
                  lean: int = 0) -> Image.Image:
    """Run the full section 7.3 reduction checklist over one authored cell."""
    out = reduce_to_grid(cell, width, height, reference_height, axis, window)
    out = sway(out, lean, max(3, height // 7))
    out = harden_alpha(out)
    out = despeckle(out)
    # Quantise the body one slot below budget so the outline tone, added next,
    # still leaves room for transparency inside the section 6.1 ceiling.
    out = consolidate_ramps(out, budget - 1 if add_outline else budget)
    if add_outline:
        out = outline(out)
    out = harden_alpha(out)
    # Final consolidation: the outline tone may coincide with an existing dark,
    # and a second pass guarantees the emitted cell is inside budget.
    out = harden_alpha(consolidate_ramps(out, budget))
    return plant_on_foot_line(out)


def load_character_cell(sheet: Image.Image, row: int, column: int) -> Image.Image:
    left = column * LAND_CHARACTER_CELL
    top = row * LAND_CHARACTER_CELL
    return sheet.crop(
        (left, top, left + LAND_CHARACTER_CELL, top + LAND_CHARACTER_CELL)
    )


def has_standing_body(cell: Image.Image, reference: int) -> bool:
    """True when the cell contains a figure and not only an effect.

    Tamsin's authored attack column is the thrown line and hook alone: the
    body that throws it is the side pose in the previous column.  The test is
    made against the row's own idle height rather than against the frame's
    bounding box, because a hook loop is tall relative to a rope and would
    otherwise pass for a torso.
    """
    alpha = cell.split()[3]
    bounds = alpha.getbbox()
    if bounds is None:
        return False
    content = alpha.crop(bounds)
    pixels = content.load()
    tallest = max(
        sum(1 for y in range(content.height) if pixels[x, y])
        for x in range(content.width)
    )
    return tallest >= 0.5 * reference


def authored_source_cell(
    sheet: Image.Image, row: int, column: int, reference: int
) -> Image.Image:
    """The authored cell for one pose, widened when its body sits next door."""
    cell = load_character_cell(sheet, row, column)
    if column == 0 or has_standing_body(cell, reference):
        return cell
    left = (column - 1) * LAND_CHARACTER_CELL
    top = row * LAND_CHARACTER_CELL
    return sheet.crop(
        (
            left,
            top,
            left + 2 * LAND_CHARACTER_CELL,
            top + LAND_CHARACTER_CELL,
        )
    )


def character_reference_height(sheet: Image.Image, row: int) -> int:
    """Height of the row's idle pose, used to pin every pose to one scale."""
    idle = content_crop(load_character_cell(sheet, row, SRC_IDLE_DOWN))
    return max(1, idle.height)


@dataclass(frozen=True)
class PoseMap:
    """How one native pose column is built from the authored sheet."""

    label: str
    source: int
    mirror: bool = False
    lean: int = 0
    figure: float = 1.0
    window: str = "body"
    fallen: bool = False
    authored: bool = True
    note: str = ""


# Spec 8.6 field vocabulary, in assets/graphics/manifest.json column order.
# Eight authored source poses have to cover twenty-four columns, so every
# column that is not a straight reduction of an authored pose records what it
# was derived from.
FIELD_POSE_MAP = (
    PoseMap("idle-down", SRC_IDLE_DOWN),
    PoseMap("idle-left", SRC_SIDE, mirror=True,
            note="authored side pose mirrored for the opposite facing"),
    PoseMap("idle-right", SRC_SIDE),
    PoseMap("idle-up", SRC_IDLE_UP),
    PoseMap("walk-down-a", SRC_WALK_DOWN_A),
    PoseMap("walk-down-b", SRC_IDLE_DOWN, authored=False,
            note="passing frame: the authored idle stands between the two "
                 "authored down steps"),
    PoseMap("walk-down-c", SRC_WALK_DOWN_B),
    PoseMap("walk-left-a", SRC_SIDE, mirror=True, lean=-1, authored=False,
            note="mirrored side pose leaning into the step"),
    PoseMap("walk-left-b", SRC_SIDE, mirror=True,
            note="authored side pose mirrored for the opposite facing"),
    PoseMap("walk-left-c", SRC_SIDE, mirror=True, lean=1, authored=False,
            note="mirrored side pose leaning out of the step"),
    PoseMap("walk-right-a", SRC_SIDE, lean=1, authored=False,
            note="authored side pose leaning into the step"),
    PoseMap("walk-right-b", SRC_SIDE),
    PoseMap("walk-right-c", SRC_SIDE, lean=-1, authored=False,
            note="authored side pose leaning out of the step"),
    PoseMap("walk-up-a", SRC_WALK_UP),
    PoseMap("walk-up-b", SRC_IDLE_UP, authored=False,
            note="passing frame: the authored back idle"),
    PoseMap("walk-up-c", SRC_WALK_UP, mirror=True, authored=False,
            note="authored back step mirrored for the opposite leg"),
    PoseMap("turn-attention", SRC_IDLE_UP, mirror=True, authored=False,
            note="authored back idle mirrored into a turn away"),
    PoseMap("talk-gesture", SRC_IDLE_DOWN, mirror=True, authored=False,
            note="authored front idle mirrored; no authored talk pose exists"),
    PoseMap("surprise", SRC_HURT),
    PoseMap("kneel-hurt", SRC_HURT, figure=0.84, authored=False,
            note="authored hurt pose reduced to a lowered stance"),
    PoseMap("celebrate", SRC_HURT, mirror=True, authored=False,
            note="authored raised-arm surprise mirrored into a celebration"),
    PoseMap("signature-work", SRC_ATTACK, window="effect",
            note="authored signature action, framed to keep its effect"),
    PoseMap("sit-rest", SRC_IDLE_DOWN, figure=0.74, authored=False,
            note="authored front idle reduced to a seated height"),
    PoseMap("carry-haul", SRC_WALK_DOWN_A, mirror=True, authored=False,
            note="authored front step mirrored; no authored carry pose exists"),
)

# Spec 9.4 battle vocabulary.  Party actors face left on stage and the runtime
# mirrors the cell, so every standing battle frame is stored facing right --
# which is the facing of the authored side and attack poses.
BATTLE_POSE_MAP = (
    PoseMap("idle-a", SRC_SIDE),
    PoseMap("idle-b-ready", SRC_SIDE, lean=1, authored=False,
            note="authored side pose with a one-pixel ready lean"),
    PoseMap("step-lunge", SRC_SIDE, lean=2, authored=False,
            note="authored side pose leaning two pixels into the lunge"),
    PoseMap("attack-contact", SRC_ATTACK),
    PoseMap("cast-anticipation", SRC_IDLE_DOWN,
            note="authored front idle, squared up to gather"),
    PoseMap("cast-release", SRC_ATTACK, window="effect",
            note="authored attack framed on its released effect"),
    PoseMap("hit-recoil", SRC_HURT),
    PoseMap("critical-low-hp", SRC_SIDE, figure=0.86, lean=-1,
            authored=False,
            note="authored side pose reduced to a failing stance"),
    # The authored side pose hides Arden's round shield behind his body, so
    # the guard frame is built from the front idle, which is the pose that
    # actually shows each member's spec 8.7 signature prop.
    PoseMap("defend-brace", SRC_IDLE_DOWN, figure=0.92, lean=-1,
            authored=False,
            note="authored front idle crouched behind the signature prop"),
    PoseMap("ko", SRC_HURT, fallen=True, authored=False,
            note="authored hurt pose laid on the ground line"),
    PoseMap("victory", SRC_HURT, mirror=True, authored=False,
            note="authored raised-arm surprise mirrored into a victory"),
    PoseMap("signature-command", SRC_ATTACK, window="effect", lean=1,
            authored=False,
            note="authored signature action committed one pixel forward"),
)

assert tuple(pose.label for pose in FIELD_POSE_MAP) == FIELD_POSE_LABELS
assert tuple(pose.label for pose in BATTLE_POSE_MAP) == BATTLE_POSE_LABELS


def derive_pose(sheet: Image.Image, row: int, pose: PoseMap,
                width: int, height: int, budget: int,
                reference: int) -> Image.Image:
    """Reduce one authored source pose onto one native pose column."""
    cell = authored_source_cell(sheet, row, pose.source, reference)
    if pose.mirror:
        cell = mirrored(cell)
    if pose.fallen:
        # A KO actor lies on the ground line, so the figure is turned onto its
        # side and then fitted to the cell width instead of its height.
        cell = cell.transpose(Image.ROTATE_90)
        return native_sprite(
            cell, width, height, budget,
            reference_height=reference, axis="width", window=pose.window,
        )
    return native_sprite(
        cell, width, height, budget,
        reference_height=max(1, round(reference / pose.figure)),
        window=pose.window, lean=pose.lean,
    )


def mirrored(cell: Image.Image) -> Image.Image:
    return cell.transpose(Image.FLIP_LEFT_RIGHT)


SHEET_KINDS = {
    "field": (
        FIELD_POSE_MAP, FIELD_WIDTH, FIELD_HEIGHT, FIELD_COLOR_BUDGET,
    ),
    "battle": (
        BATTLE_POSE_MAP, BATTLE_WIDTH, BATTLE_HEIGHT, BATTLE_COLOR_BUDGET,
    ),
}


def derive_party_rows(kind: str) -> list[list[Image.Image]]:
    """Every native cell of the four party rows for one sheet kind."""
    poses, width, height, budget = SHEET_KINDS[kind]
    with CHARACTERS.open() as sheet:
        expected = (
            LAND_CHARACTER_CELL * LAND_CHARACTER_COLUMNS,
            LAND_CHARACTER_CELL * LAND_CHARACTER_ROWS,
        )
        if sheet.size != expected:
            sys.exit(
                f"{CHARACTERS.vendored} is {sheet.width}x{sheet.height}; "
                f"the authored cast sheet is {expected[0]}x{expected[1]}"
            )
        rows = []
        for row in range(LAND_CHARACTER_ROWS):
            reference = character_reference_height(sheet, row)
            rows.append([
                derive_pose(sheet, row, pose, width, height, budget, reference)
                for pose in poses
            ])
    return rows


def check_derived_cell(kind: str, name: str, pose: PoseMap,
                       cell: Image.Image) -> int:
    """Enforce the contract invariants the runtime and validators rely on."""
    _poses, width, height, budget = SHEET_KINDS[kind]
    if cell.size != (width, height):
        raise ValueError(
            f"{kind} {name} {pose.label} is {cell.width}x{cell.height}"
        )
    colors = set(cell.getdata())
    alpha = {color[3] for color in colors}
    if alpha - {0, 255}:
        raise ValueError(f"{kind} {name} {pose.label} has soft alpha")
    if len(colors) > budget:
        raise ValueError(
            f"{kind} {name} {pose.label} uses {len(colors)} colors; "
            f"the spec 6.1 budget is {budget}"
        )
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError(f"{kind} {name} {pose.label} is empty")
    if bounds[3] != height:
        raise ValueError(
            f"{kind} {name} {pose.label} floats above the foot line"
        )
    return len(colors)


def overlay_party_rows(atlas: Image.Image, kind: str) -> list[str]:
    """Replace the four party rows of a repacked atlas with the import.

    tools/repack_character_atlases.py still owns every other row of both
    sheets -- the eight remaining permanent members, the guests, the NPC banks
    -- so this is an overlay rather than a second sheet writer.  Keeping both
    paths in one place is what lets `make test-graphics` verify the shipped
    atlases byte for byte after the import.
    """
    _poses, width, height, _budget = SHEET_KINDS[kind]
    report = []
    for row, cells in enumerate(derive_party_rows(kind)):
        name = LAND_CHARACTER_ROW_ORDER[row]
        poses = SHEET_KINDS[kind][0]
        for column, cell in enumerate(cells):
            colors = check_derived_cell(kind, name, poses[column], cell)
            box = (column * width, row * height,
                   (column + 1) * width, (row + 1) * height)
            atlas.paste(cell, box)
            report.append(
                f"atlas={kind} cell={column},{row} identity={name} "
                f"pose={poses[column].label} colors={colors} "
                f"source=kilix-land-column-{poses[column].source} "
                f"{'authored' if poses[column].authored else 'derived'}"
            )
    return report


@dataclass(frozen=True)
class EnemyImport:
    """One enemy visual identity built from one authored creature."""

    identity: int
    label: str
    family: int
    box: tuple[int, int] | None = None
    frame: tuple[int, int, int, int] | None = None
    note: str = ""

    @property
    def boss(self) -> bool:
        return self.identity >= ENEMY_BOSS_VISUAL_START

    @property
    def budget(self) -> int:
        return BOSS_COLOR_BUDGET if self.boss else ENEMY_COLOR_BUDGET

    @property
    def resting_box(self) -> tuple[int, int]:
        if self.box is not None:
            return self.box
        return BOSS_ENEMY_BOX if self.boss else ORDINARY_ENEMY_BOX

    @property
    def creature(self) -> str:
        return LAND_ENEMY_ROW_ORDER[self.family]


# The nine authored creatures, placed on the enemy identities the Phase V1
# proving slice actually shows.  G-V1-05 (encounter 58) fields records 35, 36
# and 37; G-V1-06 (encounter 7) fields the boss composite for encounter 7 in
# slot 0 and records 7 and 8 as its other two targets, so those six identities
# come first.  The rest go to the highest-traffic records in the encounter
# table, which is where an authored creature is seen most often.  Every other
# identity in the atlas stays procedural.
ENEMY_IMPORTS = (
    # -- G-V1-06, the Crowned Wyrm --------------------------------------
    # The set-piece composite is the authored wyrm at the largest scale the
    # 96x112 cell holds.  Its three targets are separate identities, and the
    # authored sheet has exactly one wyrm cell, so the crown segment is that
    # same authored head at part scale while the core and the tail borrow the
    # two authored creatures whose forms and palettes already belong to it:
    # the ember-cored heart and the crystalline coil.  Carving the one wyrm
    # cell into three sub-crops was tried first and produced rectangles of
    # spine texture with dead-straight cut edges, which is worse than
    # procedural scaffold, not better.
    EnemyImport(
        101, "boss-01-encounter-007-wyrm-tail-wyrm-core-wyrm-crown", 8,
        frame=(91, 26, 293, 185),
        note="the whole authored wyrm at boss scale, framed on the idle "
             "silhouette so the breath of the attack pose reaches the cell "
             "wall instead of shrinking the head",
    ),
    EnemyImport(
        8, "enemy-008-wyrm-crown", 8, box=(56, 44),
        note="the authored wyrm head at target scale beside the composite",
    ),
    EnemyImport(
        7, "enemy-007-wyrm-core", 7, box=(52, 40),
        note="the authored ember-cored heart as the wyrm's exposed core, "
             "staged smaller than the Basalt Choir that shares the creature",
    ),
    EnemyImport(
        6, "enemy-006-wyrm-tail", 6, box=(50, 34),
        note="the authored crystalline coil as the wyrm's trailing segment",
    ),
    # -- G-V1-05, the ordinary battle -----------------------------------
    EnemyImport(35, "enemy-035-margin-jackal", 2),
    EnemyImport(36, "enemy-036-rainthread-moth", 1),
    EnemyImport(37, "enemy-037-cairnback-tortoise", 0),
    # -- the remaining authored creatures, on high-traffic records ------
    EnemyImport(38, "enemy-038-rootglass-lurker", 5),
    EnemyImport(39, "enemy-039-prism-burrower", 6),
    EnemyImport(46, "enemy-046-crater-ashkite", 3),
    EnemyImport(47, "enemy-047-crown-shardling", 4),
    EnemyImport(48, "enemy-048-basalt-choir", 7),
)


def land_enemy_cell(sheet: Image.Image, family: int,
                    pose: int) -> Image.Image:
    left = pose * LAND_ENEMY_CELL_WIDTH
    top = family * LAND_ENEMY_CELL_HEIGHT
    return sheet.crop(
        (
            left,
            top,
            left + LAND_ENEMY_CELL_WIDTH,
            top + LAND_ENEMY_CELL_HEIGHT,
        )
    )


def land_enemy_frame(sheet: Image.Image,
                     family: int) -> tuple[int, int, int, int]:
    """The window that holds every pose of one authored creature.

    All three authored poses are drawn in the same 384x192 frame, centred on
    x=192 and standing on y=185, so the union of their bounding boxes is a
    single crop window that keeps the body registered across the idle, attack
    and defeated cells.  Framing each pose on its own bounding box instead
    would shrink the idle to match an outstretched attack and slide the
    creature sideways between frames.
    """
    boxes = [
        land_enemy_cell(sheet, family, pose).getbbox()
        for pose in range(ENEMY_POSE_COUNT)
    ]
    if any(box is None for box in boxes):
        sys.exit(f"authored enemy row {family} has an empty pose")
    return (
        min(box[0] for box in boxes),
        min(box[1] for box in boxes),
        max(box[2] for box in boxes),
        max(box[3] for box in boxes),
    )


def reduce_region(window: Image.Image, width: int,
                  height: int) -> Image.Image:
    """The same two-stage mass-preserving reduction, at an explicit size."""
    intermediate = window.resize(
        (max(1, width * 4), max(1, height * 4)), Image.LANCZOS
    )
    return intermediate.resize((width, height), Image.BOX)


def enemy_native_size(frame: tuple[int, int, int, int],
                      idle: tuple[int, int],
                      box: tuple[int, int]) -> tuple[int, int]:
    """Fit one authored creature's frame inside the 96x112 enemy cell.

    Section 9.5 lets an enemy occupy anything from roughly 16x16 to the whole
    cell, so the frame is scaled by a single factor rather than squashed to a
    uniform size: each creature keeps the proportions it was drawn with.  The
    factor is chosen from the RESTING silhouette against the staging box, so
    a creature whose authored attack throws a long effect keeps a body the
    same size as one whose attack barely moves.  The cell is still the hard
    ceiling: whatever the box asks for, the frame has to fit the atlas cell.
    """
    span_x = ENEMY_CELL_WIDTH - 2 * ENEMY_CELL_MARGIN
    span_y = ENEMY_CELL_HEIGHT - 2 * ENEMY_CELL_MARGIN
    frame_w = frame[2] - frame[0]
    frame_h = frame[3] - frame[1]
    scale = min(
        span_x / frame_w,
        span_y / frame_h,
        box[0] / max(1, idle[0]),
        box[1] / max(1, idle[1]),
    )
    return max(1, round(frame_w * scale)), max(1, round(frame_h * scale))


def finish_enemy_cell(cell: Image.Image, budget: int) -> Image.Image:
    """Run the section 7.3 checklist over one composed enemy cell."""
    out = harden_alpha(cell)
    out = despeckle(out)
    out = consolidate_ramps(out, budget - 1, opaque_only=True)
    out = outline(out)
    out = harden_alpha(out)
    out = harden_alpha(consolidate_ramps(out, budget, opaque_only=True))
    # Spec 9.3 stages the enemy line to the left of the party and
    # src/render.c draws it through draw_image_mirrored, so an atlas cell is
    # seen flipped.  Storing the authored creature mirrored is what makes it
    # face the party on screen instead of away from it.
    return mirrored(out)


def derive_enemy_identity(sheet: Image.Image,
                          spec: EnemyImport) -> list[Image.Image]:
    """Every native pose of one authored creature."""
    frame = spec.frame or land_enemy_frame(sheet, spec.family)
    idle = land_enemy_cell(sheet, spec.family, SRC_ENEMY_IDLE).getbbox()
    resting = (
        max(1, min(idle[2], frame[2]) - max(idle[0], frame[0])),
        max(1, min(idle[3], frame[3]) - max(idle[1], frame[1])),
    )
    width, height = enemy_native_size(frame, resting, spec.resting_box)
    cells = []
    for pose in range(ENEMY_POSE_COUNT):
        window = land_enemy_cell(sheet, spec.family, pose).crop(frame)
        canvas = Image.new(
            "RGBA", (ENEMY_CELL_WIDTH, ENEMY_CELL_HEIGHT), (0, 0, 0, 0)
        )
        canvas.alpha_composite(
            reduce_region(window, width, height),
            (
                (ENEMY_CELL_WIDTH - width) // 2,
                ENEMY_CELL_HEIGHT - height,
            ),
        )
        cells.append(finish_enemy_cell(canvas, spec.budget))
    return cells


def check_enemy_cell(spec: EnemyImport, pose: int,
                     cell: Image.Image) -> tuple[int, tuple[int, ...]]:
    """Enforce the invariants the enemy atlas validators rely on."""
    if cell.size != (ENEMY_CELL_WIDTH, ENEMY_CELL_HEIGHT):
        raise ValueError(f"{spec.label} pose {pose} is the wrong size")
    colors = set(cell.getdata())
    if {color[3] for color in colors} - {0, 255}:
        raise ValueError(f"{spec.label} pose {pose} has soft alpha")
    if len(colors) > spec.budget:
        raise ValueError(
            f"{spec.label} pose {pose} uses {len(colors)} colors; "
            f"the budget is {spec.budget}"
        )
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError(f"{spec.label} pose {pose} is empty")
    return len(colors), bounds


def enemy_identity_labels() -> tuple[str, ...]:
    return enemy_visual_labels(*load_enemy_documents())


def overlay_enemy_identities(atlas: Image.Image) -> list[str]:
    """Replace the imported identities of a repacked enemy atlas.

    tools/repack_enemy_atlas.py still draws the other 113 visual identities,
    so this is an overlay for exactly the identities in ENEMY_IMPORTS.  Doing
    it inside that tool's build is what keeps `make test-graphics` able to
    verify the shipped atlas byte for byte.
    """
    labels = enemy_identity_labels()
    report = []
    # Two identities may legitimately share an authored creature at different
    # staging sizes, but the enemy atlas validators require every idle
    # silhouette in the catalogue to be unique.  Collisions are caught here so
    # the failure names the two identities instead of surfacing as a bare
    # "duplicate silhouettes" from the whole 125-identity sweep.
    silhouettes: dict[bytes, str] = {}
    with ENEMIES.open() as sheet:
        expected = (
            LAND_ENEMY_CELL_WIDTH * LAND_ENEMY_COLUMNS,
            LAND_ENEMY_CELL_HEIGHT * LAND_ENEMY_ROWS,
        )
        if sheet.size != expected:
            sys.exit(
                f"{ENEMIES.vendored} is {sheet.width}x{sheet.height}; "
                f"the authored enemy sheet is {expected[0]}x{expected[1]}"
            )
        for spec in ENEMY_IMPORTS:
            if labels[spec.identity] != spec.label:
                sys.exit(
                    f"enemy identity {spec.identity} is "
                    f"{labels[spec.identity]!r}, not {spec.label!r}"
                )
            for pose, cell in enumerate(derive_enemy_identity(sheet, spec)):
                colors, bounds = check_enemy_cell(spec, pose, cell)
                if pose == SRC_ENEMY_IDLE:
                    mask = bytes(cell.getchannel("A").getdata())
                    if mask in silhouettes:
                        sys.exit(
                            f"{spec.label} has the same idle silhouette as "
                            f"{silhouettes[mask]}; give one of them a "
                            f"different staging box"
                        )
                    silhouettes[mask] = spec.label
                column, row = enemy_pose_cell(spec.identity, pose)
                atlas.paste(
                    cell,
                    (
                        column * ENEMY_CELL_WIDTH,
                        row * ENEMY_CELL_HEIGHT,
                        (column + 1) * ENEMY_CELL_WIDTH,
                        (row + 1) * ENEMY_CELL_HEIGHT,
                    ),
                )
                report.append(
                    f"atlas=enemies identity={spec.identity} "
                    f"label={spec.label} creature={spec.creature} "
                    f"pose={pose} colors={colors} "
                    f"content={bounds[2] - bounds[0]}x"
                    f"{bounds[3] - bounds[1]}"
                )
    return report


@dataclass(frozen=True)
class PortraitMap:
    """How one native portrait expression is built from the authored sheet."""

    label: str
    source: int
    inset: float = 0.0
    shade: float = 1.0
    authored: bool = True
    note: str = ""


# assets/graphics/manifest.json portraits row order.  The authored sheet has
# two portraits per identity, so two of the four expressions are re-framings
# of one: `inset` crops into the authored bust, which reads as a closer
# camera, and `shade` steps the whole bust down in value.
PORTRAIT_EXPRESSION_MAP = (
    PortraitMap("neutral", SRC_PORTRAIT_NEUTRAL),
    PortraitMap(
        "concern", SRC_PORTRAIT_NEUTRAL, inset=0.16, authored=False,
        note="no authored concern portrait exists; the authored neutral bust "
             "framed one step closer",
    ),
    PortraitMap("resolve", SRC_PORTRAIT_ACTION),
    PortraitMap(
        "injured", SRC_PORTRAIT_ACTION, inset=0.16, shade=0.68,
        authored=False,
        note="no authored injured portrait exists; the authored action bust "
             "framed closer and stepped down in value",
    ),
)


def land_portrait_cell(sheet: Image.Image, column: int,
                       row: int) -> Image.Image:
    left = column * LAND_PORTRAIT_CELL
    top = row * LAND_PORTRAIT_CELL
    return sheet.crop(
        (
            left,
            top,
            left + LAND_PORTRAIT_CELL,
            top + LAND_PORTRAIT_CELL,
        )
    )


def shaded(cell: Image.Image, factor: float) -> Image.Image:
    """Step a bust down in value without touching its alpha."""
    if factor >= 1.0:
        return cell
    pixels = cell.load()
    for y in range(cell.height):
        for x in range(cell.width):
            red, green, blue, alpha = pixels[x, y]
            if not alpha:
                continue
            pixels[x, y] = (
                int(red * factor),
                int(green * factor),
                int(blue * factor),
                alpha,
            )
    return cell


def derive_portrait_cell(sheet: Image.Image, identity: str,
                         expression: PortraitMap) -> Image.Image:
    """Reduce one authored 444x444 bust onto one native 40x40 portrait cell."""
    column = LAND_PORTRAIT_COLUMN_ORDER.index(identity)
    source = content_crop(land_portrait_cell(sheet, column, expression.source))
    if expression.inset:
        margin_x = round(source.width * expression.inset)
        margin_y = round(source.height * expression.inset)
        source = source.crop(
            (margin_x, 0, source.width - margin_x, source.height - margin_y)
        )
    scale = min(
        PORTRAIT_CONTENT / source.width, PORTRAIT_CONTENT / source.height
    )
    width = max(1, round(source.width * scale))
    height = max(1, round(source.height * scale))
    reduced = reduce_region(source, width, height)
    canvas = Image.new("RGBA", (PORTRAIT_CELL, PORTRAIT_CELL), (0, 0, 0, 0))
    canvas.alpha_composite(
        reduced,
        (
            (PORTRAIT_CELL - width) // 2,
            PORTRAIT_CELL - PORTRAIT_BOTTOM_MARGIN - height,
        ),
    )
    out = harden_alpha(shaded(canvas, expression.shade))
    out = despeckle(out)
    # A bust fills its frame, so there is no silhouette outline to add: the
    # authored art already carries its own, and a second ring would only eat
    # the 40x40 border the window needs.
    return harden_alpha(
        consolidate_ramps(out, PORTRAIT_COLOR_BUDGET, opaque_only=True)
    )


def check_portrait_cell(identity: str, expression: PortraitMap,
                        cell: Image.Image) -> int:
    if cell.size != (PORTRAIT_CELL, PORTRAIT_CELL):
        raise ValueError(f"portrait {identity} {expression.label} is misshapen")
    colors = set(cell.getdata())
    if {color[3] for color in colors} - {0, 255}:
        raise ValueError(f"portrait {identity} {expression.label} soft alpha")
    if len(colors) > PORTRAIT_COLOR_BUDGET:
        raise ValueError(
            f"portrait {identity} {expression.label} uses {len(colors)} "
            f"colors; the spec 6.1 budget is {PORTRAIT_COLOR_BUDGET}"
        )
    if cell.getchannel("A").getbbox() is None:
        raise ValueError(f"portrait {identity} {expression.label} is empty")
    return len(colors)


def overlay_party_portraits(atlas: Image.Image) -> list[str]:
    """Replace the four party columns of the repacked portrait atlas."""
    report = []
    with PORTRAITS.open() as sheet:
        expected = (
            LAND_PORTRAIT_CELL * LAND_PORTRAIT_COLUMNS,
            LAND_PORTRAIT_CELL * LAND_PORTRAIT_ROWS,
        )
        if sheet.size != expected:
            sys.exit(
                f"{PORTRAITS.vendored} is {sheet.width}x{sheet.height}; "
                f"the authored portrait sheet is "
                f"{expected[0]}x{expected[1]}"
            )
        for column, identity in enumerate(LAND_CHARACTER_ROW_ORDER):
            for row, expression in enumerate(PORTRAIT_EXPRESSION_MAP):
                cell = derive_portrait_cell(sheet, identity, expression)
                colors = check_portrait_cell(identity, expression, cell)
                atlas.paste(
                    cell,
                    (
                        column * PORTRAIT_CELL,
                        row * PORTRAIT_CELL,
                        (column + 1) * PORTRAIT_CELL,
                        (row + 1) * PORTRAIT_CELL,
                    ),
                )
                report.append(
                    f"atlas=portraits cell={column},{row} "
                    f"identity={identity} expression={expression.label} "
                    f"colors={colors} "
                    f"source=kilix-land-row-{expression.source} "
                    f"{'authored' if expression.authored else 'derived'}"
                )
    return report


# ===========================================================================
# Painted profile -- PAINTED_PRESENTATION_PARITY.md section 7
# ===========================================================================
#
# Everything above this line belongs to the legacy small-cell sheets.  Nothing
# below crushes a palette, hardens an alpha channel or stamps an outline.

PAINTED_ATLAS_DIR = ROOT / "assets/graphics/atlases"
PAINTED_PARTY_FIELD = PAINTED_ATLAS_DIR / "party-field-painted.png"
PAINTED_PARTY_BATTLE = PAINTED_ATLAS_DIR / "party-battle-painted.png"
PAINTED_ENEMIES = PAINTED_ATLAS_DIR / "enemies-painted.png"
PAINTED_PORTRAITS = PAINTED_ATLAS_DIR / "portraits-painted.png"

# Section 7.5: "only clamp near-zero alpha to zero to avoid a dirty halo".
# Everything at or above the floor keeps the exact authored coverage value.
PAINTED_ALPHA_FLOOR = 8
# How many of the 92 rows the RESTING figure occupies.  The field and battle
# sheets deliberately differ: a field actor shares its cell with 30px tiles and
# overhead occlusion and is staged with headroom, while a battle actor owns the
# 180px battlefield band and is staged to read at maximum size.  The two fills
# are also what keeps section 7.7's "reusing field poses as a complete battle
# sheet" mechanically detectable -- no battle cell can ever be byte-identical
# to a field cell, so tools/validate_native_graphics.py can keep enforcing it.
PAINTED_FIELD_IDLE_FILL = 82
PAINTED_BATTLE_IDLE_FILL = 88
# The portrait bust is drawn to the section 5.2 96x96 portrait cell.
PAINTED_PORTRAIT_CELL = 96
PAINTED_PORTRAIT_CONTENT = 92
PAINTED_PORTRAIT_BOTTOM_MARGIN = 1


@dataclass(frozen=True)
class PaintedPose:
    """One column of a painted 92x92 party sheet.

    `figure` scales the whole body against the sheet's resting fill, and
    `shift` slides the finished cell horizontally.  Neither cuts the artwork:
    the retired `sway` helper split the cell at the ankles and slid the top
    half, which is invisible at 16x24 but would tear a painted shin in half at
    92x92.  A painted derived frame is therefore a weight change plus a whole
    body translation, which is a drawing decision rather than a splice.
    """

    label: str
    source: int
    mirror: bool = False
    figure: float = 1.0
    shift: int = 0
    window: str = "body"
    fallen: bool = False
    authored: bool = True
    note: str = ""


# Section 8.6 field vocabulary at painted scale.  Eight authored source poses
# cover twenty-four columns; every column that is not a straight reduction of
# an authored pose says what it was derived from.
PAINTED_FIELD_POSES = (
    PaintedPose("idle-down", SRC_IDLE_DOWN),
    PaintedPose("idle-left", SRC_SIDE, mirror=True,
                note="authored side pose mirrored for the opposite facing"),
    PaintedPose("idle-right", SRC_SIDE),
    PaintedPose("idle-up", SRC_IDLE_UP),
    PaintedPose("walk-down-a", SRC_WALK_DOWN_A),
    PaintedPose("walk-down-b", SRC_IDLE_DOWN, authored=False,
                note="passing frame: the authored idle stands between the "
                     "two authored down steps"),
    PaintedPose("walk-down-c", SRC_WALK_DOWN_B),
    PaintedPose("walk-left-a", SRC_SIDE, mirror=True, figure=0.99, shift=3,
                authored=False,
                note="derived side step: the sheet carries ONE authored side "
                     "pose, so the left cycle is that pose mirrored with a "
                     "weight shift and a body translation, not an authored "
                     "walk"),
    PaintedPose("walk-left-b", SRC_SIDE, mirror=True,
                note="authored side pose mirrored for the opposite facing"),
    PaintedPose("walk-left-c", SRC_SIDE, mirror=True, figure=0.99, shift=-3,
                authored=False,
                note="derived side step, the opposite half of the weight "
                     "shift"),
    PaintedPose("walk-right-a", SRC_SIDE, figure=0.99, shift=-3,
                authored=False,
                note="derived side step from the single authored side pose"),
    PaintedPose("walk-right-b", SRC_SIDE),
    PaintedPose("walk-right-c", SRC_SIDE, figure=0.99, shift=3,
                authored=False,
                note="derived side step, the opposite half of the weight "
                     "shift"),
    PaintedPose("walk-up-a", SRC_WALK_UP),
    PaintedPose("walk-up-b", SRC_IDLE_UP, authored=False,
                note="passing frame: the authored back idle"),
    PaintedPose("walk-up-c", SRC_WALK_UP, mirror=True, authored=False,
                note="authored back step mirrored for the opposite leg"),
    PaintedPose("turn-attention", SRC_IDLE_UP, mirror=True, authored=False,
                note="authored back idle mirrored into a turn away"),
    PaintedPose("talk-gesture", SRC_IDLE_DOWN, mirror=True, authored=False,
                note="authored front idle mirrored; no authored talk pose "
                     "exists"),
    PaintedPose("surprise", SRC_HURT),
    PaintedPose("kneel-hurt", SRC_HURT, figure=0.82, authored=False,
                note="authored hurt pose taken down to a lowered stance"),
    PaintedPose("celebrate", SRC_HURT, mirror=True, authored=False,
                note="authored raised-arm surprise mirrored into a "
                     "celebration"),
    PaintedPose("signature-work", SRC_ATTACK, window="effect",
                note="authored signature action, framed to keep its effect"),
    PaintedPose("sit-rest", SRC_IDLE_DOWN, figure=0.72, authored=False,
                note="authored front idle taken down to a seated height"),
    PaintedPose("carry-haul", SRC_WALK_DOWN_A, mirror=True, authored=False,
                note="authored front step mirrored; no authored carry pose "
                     "exists"),
)

# Section 9.4 battle vocabulary at painted scale.  Party actors face left on
# stage and the runtime mirrors the cell, so every standing frame is stored
# facing right, which is the facing of the authored side and attack poses.
# Section 15.2 is honest that only two of these twelve poses -- the contact
# and the recoil -- are genuinely authored for battle; the rest are staged
# from the authored field vocabulary and are marked derived here.
PAINTED_BATTLE_POSES = (
    PaintedPose("idle-a", SRC_SIDE),
    PaintedPose("idle-b-ready", SRC_SIDE, figure=0.98, shift=2,
                authored=False,
                note="authored side pose breathing into the ready stance"),
    PaintedPose("step-lunge", SRC_SIDE, figure=0.99, shift=7, authored=False,
                note="authored side pose carried forward into the lunge"),
    PaintedPose("attack-contact", SRC_ATTACK),
    PaintedPose("cast-anticipation", SRC_IDLE_DOWN,
                note="authored front idle, squared up to gather"),
    PaintedPose("cast-release", SRC_ATTACK, window="effect",
                note="authored attack framed on its released effect"),
    PaintedPose("hit-recoil", SRC_HURT),
    PaintedPose("critical-low-hp", SRC_SIDE, figure=0.86, shift=-4,
                authored=False,
                note="authored side pose taken down to a failing stance"),
    # The authored side pose hides Arden's round shield behind his body, so
    # the guard frame is built from the front idle, which is the pose that
    # actually shows each member's section 8.7 signature prop.
    PaintedPose("defend-brace", SRC_IDLE_DOWN, figure=0.91, shift=-3,
                authored=False,
                note="authored front idle set behind the signature prop"),
    PaintedPose("ko", SRC_HURT, fallen=True, authored=False,
                note="authored hurt pose laid on the ground line"),
    PaintedPose("victory", SRC_HURT, mirror=True, authored=False,
                note="authored raised-arm surprise mirrored into a victory"),
    PaintedPose("signature-command", SRC_ATTACK, window="effect", shift=5,
                authored=False,
                note="authored signature action committed forward"),
)

assert tuple(pose.label for pose in PAINTED_FIELD_POSES) == FIELD_POSE_LABELS
assert tuple(pose.label for pose in PAINTED_BATTLE_POSES) == BATTLE_POSE_LABELS


def painted_alpha(cell: Image.Image) -> Image.Image:
    """Clamp near-zero alpha to zero and keep every other authored value.

    Section 7.5 replaces the retired `harden_alpha` with this: the painted
    contour is the art, so only the dirty sub-visible fringe a resample leaves
    behind is removed.
    """
    alpha = cell.split()[3].point(
        lambda value: 0 if value < PAINTED_ALPHA_FLOOR else value
    )
    out = cell.copy()
    out.putalpha(alpha)
    return out


def painted_translate(cell: Image.Image, shift: int) -> Image.Image:
    """Slide a finished painted cell sideways without clipping its body."""
    if shift == 0:
        return cell
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        return cell
    room = cell.width - bounds[2] if shift > 0 else bounds[0]
    step = min(abs(shift), room)
    if step == 0:
        return cell
    out = Image.new("RGBA", cell.size, (0, 0, 0, 0))
    out.paste(cell, (step if shift > 0 else -step, 0))
    return out


# A fragment that touches the vertical wall of an authored cell and carries
# less than this share of the figure's own mass is bleed from the pose drawn
# next door, not part of this pose.
PAINTED_BLEED_SHARE = 0.03


def painted_trim_bleed(cell: Image.Image) -> Image.Image:
    """Drop the neighbouring pose's overhang from one authored cell.

    Several poses on the authored sheet run wider than their own 222px cell --
    Mira's staff and scarf, Tamsin's line, the attack arcs -- so a strict grid
    crop catches a sliver of the pose drawn beside it.  At 16x24 that sliver
    reduced to nothing; at 92x92 it survives as a small object floating beside
    the character.  This is the section 7.5 "optional pass on genuine
    transport artefacts": it only removes connected regions that BOTH touch a
    vertical cell wall AND are negligible against the figure, so a painted
    specular dot or a legitimate effect arc is never eaten.
    """
    alpha = cell.getchannel("A")
    width, height = cell.size
    mask = alpha.load()
    labels = [[-1] * width for _ in range(height)]
    components: list[tuple[int, bool]] = []
    for start_y in range(height):
        for start_x in range(width):
            if not mask[start_x, start_y] or labels[start_y][start_x] >= 0:
                continue
            index = len(components)
            stack = [(start_x, start_y)]
            labels[start_y][start_x] = index
            area = 0
            touches_wall = False
            while stack:
                x, y = stack.pop()
                area += 1
                if x == 0 or x == width - 1:
                    touches_wall = True
                for dx in (-1, 0, 1):
                    for dy in (-1, 0, 1):
                        nx, ny = x + dx, y + dy
                        if (
                            0 <= nx < width and 0 <= ny < height
                            and mask[nx, ny]
                            and labels[ny][nx] < 0
                        ):
                            labels[ny][nx] = index
                            stack.append((nx, ny))
            components.append((area, touches_wall))
    if not components:
        return cell
    largest = max(area for area, _wall in components)
    doomed = {
        index
        for index, (area, wall) in enumerate(components)
        if wall and area < largest * PAINTED_BLEED_SHARE
    }
    if not doomed:
        return cell
    out = cell.copy()
    pixels = out.load()
    for y in range(height):
        row = labels[y]
        for x in range(width):
            if row[x] in doomed:
                pixels[x, y] = (0, 0, 0, 0)
    return out


def painted_source(sheet: Image.Image, row: int, pose: PaintedPose,
                   reference: int) -> Image.Image:
    """The authored source cell for one painted pose, already oriented."""
    cell = painted_trim_bleed(
        painted_alpha(authored_source_cell(sheet, row, pose.source, reference))
    )
    if pose.mirror:
        cell = mirrored(cell)
    if pose.fallen:
        # A downed actor lies along the ground line.
        cell = cell.transpose(Image.ROTATE_90)
    return content_crop(painted_alpha(cell))


def painted_row_scale(sheet: Image.Image, row: int,
                      poses: tuple[PaintedPose, ...], fill: int) -> float:
    """One scale for every pose of one character, pinned to the idle pose.

    Section 7.5 keeps the retired tool's per-character fixed scale: without it
    each pose is fitted independently and the character visibly pulses between
    frames.  The scale is chosen so the idle figure occupies `fill` of the 92
    rows, then reduced -- never raised -- if that would push any other pose in
    the family outside the cell.  A raised arm or a levelled weapon therefore
    costs the whole row a little height instead of being cropped off.
    """
    reference = character_reference_height(sheet, row)
    scale = fill / reference
    for pose in poses:
        source = painted_source(sheet, row, pose, reference)
        if source.height == 0 or source.width == 0:
            continue
        scale = min(scale, PAINTED_CELL_HEIGHT / (source.height * pose.figure))
        if pose.fallen:
            scale = min(
                scale, PAINTED_CELL_WIDTH / (source.width * pose.figure)
            )
    return scale


def painted_party_cell(sheet: Image.Image, row: int, pose: PaintedPose,
                       scale: float, reference: int) -> Image.Image:
    """Reduce one authored pose onto one painted 92x92 cell."""
    source = painted_source(sheet, row, pose, reference)
    if source.width == 0 or source.height == 0:
        raise ValueError(f"authored row {row} pose {pose.label} is empty")
    factor = scale * pose.figure
    width = max(1, round(source.width * factor))
    height = max(1, round(source.height * factor))
    reduced = reduce_region(source, width, height)
    if height > PAINTED_CELL_HEIGHT:
        reduced = reduced.crop(
            (0, height - PAINTED_CELL_HEIGHT, width, height)
        )
        height = PAINTED_CELL_HEIGHT
    if width > PAINTED_CELL_WIDTH:
        # Section 7.5 keeps the densest-window anchor: an attack frame's
        # effect arc must not shrink or slide the body it belongs to.
        left = densest_window(reduced, PAINTED_CELL_WIDTH, pose.window)
        reduced = reduced.crop((left, 0, left + PAINTED_CELL_WIDTH, height))
        width = PAINTED_CELL_WIDTH
    canvas = Image.new(
        "RGBA", (PAINTED_CELL_WIDTH, PAINTED_CELL_HEIGHT), (0, 0, 0, 0)
    )
    canvas.alpha_composite(
        reduced,
        ((PAINTED_CELL_WIDTH - width) // 2, PAINTED_CELL_HEIGHT - height),
    )
    canvas = painted_translate(painted_alpha(canvas), pose.shift)
    return plant_on_foot_line(canvas)


PAINTED_SHEETS = {
    "party-field-painted": (PAINTED_FIELD_POSES, PAINTED_FIELD_IDLE_FILL),
    "party-battle-painted": (PAINTED_BATTLE_POSES, PAINTED_BATTLE_IDLE_FILL),
}


def build_painted_party_sheet(atlas_id: str) -> tuple[Image.Image, list[str]]:
    """The complete painted sheet for the four authored identities."""
    poses, fill = PAINTED_SHEETS[atlas_id]
    atlas = Image.new(
        "RGBA",
        (
            PAINTED_CELL_WIDTH * len(poses),
            PAINTED_CELL_HEIGHT * len(PAINTED_ROW_LABELS),
        ),
        (0, 0, 0, 0),
    )
    report: list[str] = []
    with CHARACTERS.open() as sheet:
        expected = (
            LAND_CHARACTER_CELL * LAND_CHARACTER_COLUMNS,
            LAND_CHARACTER_CELL * LAND_CHARACTER_ROWS,
        )
        if sheet.size != expected:
            sys.exit(
                f"{CHARACTERS.vendored} is {sheet.width}x{sheet.height}; "
                f"the authored cast sheet is {expected[0]}x{expected[1]}"
            )
        for row, name in enumerate(PAINTED_ROW_LABELS):
            if LAND_CHARACTER_ROW_ORDER[row] != name:
                sys.exit("painted row order differs from the authored sheet")
            reference = character_reference_height(sheet, row)
            scale = painted_row_scale(sheet, row, poses, fill)
            for column, pose in enumerate(poses):
                cell = painted_party_cell(sheet, row, pose, scale, reference)
                check_painted_cell(atlas_id, name, pose.label, cell)
                atlas.paste(
                    cell,
                    (
                        column * PAINTED_CELL_WIDTH,
                        row * PAINTED_CELL_HEIGHT,
                    ),
                )
                report.append(
                    f"atlas={atlas_id} cell={column},{row} identity={name} "
                    f"pose={pose.label} scale={scale:.4f} "
                    f"source=kilix-land-column-{pose.source} "
                    f"{'authored' if pose.authored else 'derived'}"
                )
    return atlas, report


def check_painted_cell(atlas_id: str, name: str, label: str,
                       cell: Image.Image) -> None:
    """The invariants a painted party cell has to satisfy.

    There is deliberately NO colour ceiling and NO binary-alpha rule here:
    section 6 withdraws both for painted records.  What is still enforced is
    the part that is about honesty rather than hardware -- the cell is the
    declared size, it is not empty, it carries genuinely opaque body pixels
    rather than being a haze (section 5.5), and it stands on the foot line.
    """
    if cell.size != (PAINTED_CELL_WIDTH, PAINTED_CELL_HEIGHT):
        raise ValueError(
            f"{atlas_id} {name} {label} is {cell.width}x{cell.height}"
        )
    bounds = cell.getchannel("A").getbbox()
    if bounds is None:
        raise ValueError(f"{atlas_id} {name} {label} is empty")
    if bounds[3] != PAINTED_CELL_HEIGHT:
        raise ValueError(
            f"{atlas_id} {name} {label} floats above the foot line"
        )
    alpha = cell.getchannel("A").getdata()
    if not any(value == 255 for value in alpha):
        raise ValueError(
            f"{atlas_id} {name} {label} has no fully opaque pixel"
        )


def painted_enemy_specs() -> tuple[EnemyImport, ...]:
    """The imported creatures in painted-atlas row order."""
    by_identity = {spec.identity: spec for spec in ENEMY_IMPORTS}
    if tuple(sorted(by_identity)) != PAINTED_ENEMY_IDENTITIES:
        sys.exit(
            "the painted enemy identity table and ENEMY_IMPORTS disagree: "
            f"{tuple(sorted(by_identity))} != {PAINTED_ENEMY_IDENTITIES}"
        )
    return tuple(by_identity[key] for key in PAINTED_ENEMY_IDENTITIES)


# Three identities share an authored creature with another identity, so they
# are staged at a declared fraction of the ordinary display box instead: the
# Crowned Wyrm's crown, core and trailing segment are the same three creatures
# that also stand on their own elsewhere in the encounter table, and a battle
# line that shows the same silhouette at the same size twice is a defect.  The
# fractions carry over the relative staging the legacy sheet already declared.
PAINTED_ENEMY_STAGE = {8: 0.88, 7: 0.80, 6: 0.68}


def painted_enemy_box(spec: EnemyImport) -> tuple[int, int]:
    """The display box one creature's RESTING silhouette is fitted to."""
    if spec.boss:
        return PAINTED_ENEMY_SETPIECE_BOX
    stage = PAINTED_ENEMY_STAGE.get(spec.identity, 1.0)
    return (
        max(1, round(PAINTED_ENEMY_ORDINARY_BOX[0] * stage)),
        max(1, round(PAINTED_ENEMY_ORDINARY_BOX[1] * stage)),
    )


def painted_enemy_cells(sheet: Image.Image,
                        spec: EnemyImport) -> list[Image.Image]:
    """Every painted pose of one authored creature, mirrored to face right.

    All three authored poses share one 384x192 frame, so one crop window and
    one scale keep the idle, attack and defeated cells registered against each
    other.  The scale is taken from the IDLE silhouette against the display
    box, which is what lets an attack pose throw an effect wider than the body
    without shrinking the creature.
    """
    frame = spec.frame or land_enemy_frame(sheet, spec.family)
    idle = land_enemy_cell(sheet, spec.family, SRC_ENEMY_IDLE).getbbox()
    resting = (
        max(1, min(idle[2], frame[2]) - max(idle[0], frame[0])),
        max(1, min(idle[3], frame[3]) - max(idle[1], frame[1])),
    )
    box = painted_enemy_box(spec)
    frame_w = frame[2] - frame[0]
    frame_h = frame[3] - frame[1]
    scale = min(
        box[0] / resting[0],
        box[1] / resting[1],
        PAINTED_ENEMY_CELL_WIDTH / frame_w,
        PAINTED_ENEMY_CELL_HEIGHT / frame_h,
    )
    width = max(1, round(frame_w * scale))
    height = max(1, round(frame_h * scale))
    cells = []
    for pose in range(ENEMY_POSE_COUNT):
        window = painted_alpha(
            land_enemy_cell(sheet, spec.family, pose).crop(frame)
        )
        canvas = Image.new(
            "RGBA",
            (PAINTED_ENEMY_CELL_WIDTH, PAINTED_ENEMY_CELL_HEIGHT),
            (0, 0, 0, 0),
        )
        canvas.alpha_composite(
            reduce_region(window, width, height),
            (
                (PAINTED_ENEMY_CELL_WIDTH - width) // 2,
                PAINTED_ENEMY_CELL_HEIGHT - height,
            ),
        )
        # Section 9.3 stages the enemy line left of the party and the runtime
        # draws it mirrored, so the authored creature is stored flipped in
        # order to face the party on screen instead of away from it.
        cells.append(mirrored(painted_alpha(canvas)))
    return cells


def build_painted_enemy_sheet() -> tuple[Image.Image, list[str]]:
    """The painted bestiary sheet: one row per imported visual identity."""
    specs = painted_enemy_specs()
    atlas = Image.new(
        "RGBA",
        (
            PAINTED_ENEMY_CELL_WIDTH * ENEMY_POSE_COUNT,
            PAINTED_ENEMY_CELL_HEIGHT * len(specs),
        ),
        (0, 0, 0, 0),
    )
    report: list[str] = []
    labels = enemy_identity_labels()
    with ENEMIES.open() as sheet:
        expected = (
            LAND_ENEMY_CELL_WIDTH * LAND_ENEMY_COLUMNS,
            LAND_ENEMY_CELL_HEIGHT * LAND_ENEMY_ROWS,
        )
        if sheet.size != expected:
            sys.exit(
                f"{ENEMIES.vendored} is {sheet.width}x{sheet.height}; "
                f"the authored enemy sheet is {expected[0]}x{expected[1]}"
            )
        for row, spec in enumerate(specs):
            if labels[spec.identity] != spec.label:
                sys.exit(
                    f"enemy identity {spec.identity} is "
                    f"{labels[spec.identity]!r}, not {spec.label!r}"
                )
            for pose, cell in enumerate(painted_enemy_cells(sheet, spec)):
                bounds = cell.getchannel("A").getbbox()
                if bounds is None:
                    raise ValueError(f"{spec.label} pose {pose} is empty")
                atlas.paste(
                    cell,
                    (
                        pose * PAINTED_ENEMY_CELL_WIDTH,
                        row * PAINTED_ENEMY_CELL_HEIGHT,
                    ),
                )
                report.append(
                    f"atlas=enemies-painted row={row} "
                    f"identity={spec.identity} label={spec.label} "
                    f"creature={spec.creature} pose={pose} "
                    f"content={bounds[2] - bounds[0]}x{bounds[3] - bounds[1]}"
                )
    return atlas, report


def painted_portrait_cell(sheet: Image.Image, identity: str,
                          expression: PortraitMap) -> Image.Image:
    """Reduce one authored 444x444 bust onto one painted 96x96 cell."""
    column = LAND_PORTRAIT_COLUMN_ORDER.index(identity)
    source = content_crop(
        painted_alpha(land_portrait_cell(sheet, column, expression.source))
    )
    if expression.inset:
        margin_x = round(source.width * expression.inset)
        margin_y = round(source.height * expression.inset)
        source = source.crop(
            (margin_x, 0, source.width - margin_x, source.height - margin_y)
        )
    scale = min(
        PAINTED_PORTRAIT_CONTENT / source.width,
        PAINTED_PORTRAIT_CONTENT / source.height,
    )
    width = max(1, round(source.width * scale))
    height = max(1, round(source.height * scale))
    reduced = reduce_region(source, width, height)
    canvas = Image.new(
        "RGBA", (PAINTED_PORTRAIT_CELL, PAINTED_PORTRAIT_CELL), (0, 0, 0, 0)
    )
    canvas.alpha_composite(
        reduced,
        (
            (PAINTED_PORTRAIT_CELL - width) // 2,
            PAINTED_PORTRAIT_CELL - PAINTED_PORTRAIT_BOTTOM_MARGIN - height,
        ),
    )
    return painted_alpha(shaded(canvas, expression.shade))


def build_painted_portrait_sheet() -> tuple[Image.Image, list[str]]:
    """Four authored identities across the four declared expressions."""
    atlas = Image.new(
        "RGBA",
        (
            PAINTED_PORTRAIT_CELL * len(PAINTED_ROW_LABELS),
            PAINTED_PORTRAIT_CELL * len(PORTRAIT_EXPRESSION_MAP),
        ),
        (0, 0, 0, 0),
    )
    report: list[str] = []
    with PORTRAITS.open() as sheet:
        expected = (
            LAND_PORTRAIT_CELL * LAND_PORTRAIT_COLUMNS,
            LAND_PORTRAIT_CELL * LAND_PORTRAIT_ROWS,
        )
        if sheet.size != expected:
            sys.exit(
                f"{PORTRAITS.vendored} is {sheet.width}x{sheet.height}; "
                f"the authored portrait sheet is "
                f"{expected[0]}x{expected[1]}"
            )
        for column, identity in enumerate(PAINTED_ROW_LABELS):
            for row, expression in enumerate(PORTRAIT_EXPRESSION_MAP):
                cell = painted_portrait_cell(sheet, identity, expression)
                if cell.getchannel("A").getbbox() is None:
                    raise ValueError(f"portrait {identity} is empty")
                atlas.paste(
                    cell,
                    (
                        column * PAINTED_PORTRAIT_CELL,
                        row * PAINTED_PORTRAIT_CELL,
                    ),
                )
                report.append(
                    f"atlas=portraits-painted cell={column},{row} "
                    f"identity={identity} expression={expression.label} "
                    f"source=kilix-land-row-{expression.source} "
                    f"{'authored' if expression.authored else 'derived'}"
                )
    return atlas, report


PAINTED_HONESTY = (
    "PAINTED_PRESENTATION_PARITY.md section 7.3: this is a deterministic "
    "reduction of the owner's own authored painted masters, presented at the "
    "scale they were painted for, with no palette crushing, no stamped "
    "outline and the authored alpha preserved. That is what lets it be "
    "recorded as a candidate. It is NOT approved: only a human visual review "
    "under section 20 can approve it, and no checksum of it may be frozen "
    "into content/render-goldens.json before that review."
)


def painted_party_derivation(atlas_id: str) -> dict:
    poses = PAINTED_SHEETS[atlas_id][0]
    return {
        "tool": "tools/import_kilix_land_cast.py",
        "method": "authored-painted-master",
        "origin_project": LAND_PROJECT,
        "origin_path": CHARACTERS.origin_path,
        "origin_sha256": CHARACTERS.sha256(),
        "vendored_source":
            CHARACTERS.vendored.relative_to(ROOT).as_posix(),
        "display_scale": f"{PAINTED_CELL_WIDTH}x{PAINTED_CELL_HEIGHT}",
        "foot_anchor": [PAINTED_ANCHOR_X, PAINTED_ANCHOR_Y],
        "filter": "two-stage Lanczos then BOX, per-row scale pinned to the "
                  "authored idle pose",
        "palette_crushed": False,
        "outline_stamped": False,
        "authored_alpha_preserved": True,
        "rows": list(PAINTED_ROW_LABELS),
        "authored_columns": [
            pose.label for pose in poses if pose.authored
        ],
        "derived_columns": {
            pose.label: pose.note for pose in poses if not pose.authored
        },
        "uncovered_rows": (
            "the authored Kilix Land cast contains only these four "
            "identities; every other roster row, reusable NPC and named "
            "speaker is still small procedural scaffold on the legacy "
            "characters/party-battle sheets, and the runtime falls back to "
            "them"
        ),
        "honesty": PAINTED_HONESTY,
    }


def painted_enemy_derivation() -> dict:
    specs = painted_enemy_specs()
    return {
        "tool": "tools/import_kilix_land_cast.py",
        "method": "authored-painted-master",
        "origin_project": LAND_PROJECT,
        "origin_path": ENEMIES.origin_path,
        "origin_sha256": ENEMIES.sha256(),
        "vendored_source": ENEMIES.vendored.relative_to(ROOT).as_posix(),
        "display_scale": (
            f"{PAINTED_ENEMY_ORDINARY_BOX[0]}x"
            f"{PAINTED_ENEMY_ORDINARY_BOX[1]} ordinary, "
            f"{PAINTED_ENEMY_SETPIECE_BOX[0]}x"
            f"{PAINTED_ENEMY_SETPIECE_BOX[1]} set piece, stored in a "
            f"{PAINTED_ENEMY_CELL_WIDTH}x{PAINTED_ENEMY_CELL_HEIGHT} cell "
            "the runtime trims to content"
        ),
        "palette_crushed": False,
        "outline_stamped": False,
        "authored_alpha_preserved": True,
        "authored_creatures": list(LAND_ENEMY_ROW_ORDER),
        "authored_identities": [
            {
                "row": row,
                "identity": spec.identity,
                "label": spec.label,
                "creature": spec.creature,
                "note": spec.note,
            }
            for row, spec in enumerate(specs)
        ],
        "procedural_identities": (
            f"the other {ENEMY_IDENTITY_TOTAL - len(specs)} visual identities "
            "have no authored painted master and are still the small "
            "procedural scaffold on the legacy enemies atlas, which the "
            "runtime falls back to; the 100-row enemy catalog audit in "
            "src/game.c is unaffected because no catalog row was removed"
        ),
        "honesty": PAINTED_HONESTY,
    }


def painted_portrait_derivation() -> dict:
    return {
        "tool": "tools/import_kilix_land_cast.py",
        "method": "authored-painted-master",
        "origin_project": LAND_PROJECT,
        "origin_path": PORTRAITS.origin_path,
        "origin_sha256": PORTRAITS.sha256(),
        "vendored_source": PORTRAITS.vendored.relative_to(ROOT).as_posix(),
        "display_scale": (
            f"{PAINTED_PORTRAIT_CELL}x{PAINTED_PORTRAIT_CELL}"
        ),
        "palette_crushed": False,
        "outline_stamped": False,
        "authored_alpha_preserved": True,
        "identities": list(PAINTED_ROW_LABELS),
        "authored_expressions": [
            expression.label
            for expression in PORTRAIT_EXPRESSION_MAP
            if expression.authored
        ],
        "derived_expressions": {
            expression.label: expression.note
            for expression in PORTRAIT_EXPRESSION_MAP
            if not expression.authored
        },
        "procedural_identities": (
            "the other 23 portrait identities have no authored painted "
            "master and remain on the legacy 40x40 portraits atlas"
        ),
        "honesty": PAINTED_HONESTY,
    }


@dataclass(frozen=True)
class PaintedAtlas:
    """One painted runtime atlas and everything its manifest record needs."""

    atlas_id: str
    output: pathlib.Path
    build: object
    source: AuthoredSheet
    derivation: object
    row_labels: tuple[str, ...]
    column_labels: tuple[str, ...]
    cell_width: int
    cell_height: int
    anchor_x: int
    anchor_y: int
    brief: str


PAINTED_ATLASES = (
    PaintedAtlas(
        "party-field-painted",
        PAINTED_PARTY_FIELD,
        lambda: build_painted_party_sheet("party-field-painted"),
        CHARACTERS,
        lambda: painted_party_derivation("party-field-painted"),
        PAINTED_ROW_LABELS,
        FIELD_POSE_LABELS,
        PAINTED_CELL_WIDTH,
        PAINTED_CELL_HEIGHT,
        PAINTED_ANCHOR_X,
        PAINTED_ANCHOR_Y,
        "Painted 92x92 field sheet for the four authored Kilix Land "
        "identities, carrying the section 8.6 pose vocabulary on the "
        "section 5.2 bottom-centre foot anchor. Painted masters at their "
        "authored display scale: no palette ceiling, no stamped outline, "
        "authored alpha preserved. Candidate, not approved.",
    ),
    PaintedAtlas(
        "party-battle-painted",
        PAINTED_PARTY_BATTLE,
        lambda: build_painted_party_sheet("party-battle-painted"),
        CHARACTERS,
        lambda: painted_party_derivation("party-battle-painted"),
        PAINTED_ROW_LABELS,
        BATTLE_POSE_LABELS,
        PAINTED_CELL_WIDTH,
        PAINTED_CELL_HEIGHT,
        PAINTED_ANCHOR_X,
        PAINTED_ANCHOR_Y,
        "Painted 92x92 battle sheet for the four authored Kilix Land "
        "identities, staged for the 180px battlefield band and authored "
        "separately from the field sheet per section 7.7. Only the contact "
        "and recoil poses are genuinely authored for battle; the rest are "
        "staged from the authored field vocabulary and recorded as derived. "
        "Candidate, not approved.",
    ),
    PaintedAtlas(
        "enemies-painted",
        PAINTED_ENEMIES,
        build_painted_enemy_sheet,
        ENEMIES,
        painted_enemy_derivation,
        tuple(
            f"identity-{identity:03d}"
            for identity in PAINTED_ENEMY_IDENTITIES
        ),
        ("idle", "attack", "defeated"),
        PAINTED_ENEMY_CELL_WIDTH,
        PAINTED_ENEMY_CELL_HEIGHT,
        PAINTED_ENEMY_CELL_WIDTH // 2,
        PAINTED_ENEMY_CELL_HEIGHT - 1,
        "Painted bestiary sheet: the nine authored Kilix Land creatures "
        "staged onto the twelve visual identities the proving slice and the "
        "highest-traffic encounters actually field, at the section 5.2 "
        "136x68 ordinary display size and up to 204x102 for the set piece. "
        "Every other enemy identity stays procedural scaffold. Candidate, "
        "not approved.",
    ),
    PaintedAtlas(
        "portraits-painted",
        PAINTED_PORTRAITS,
        build_painted_portrait_sheet,
        PORTRAITS,
        painted_portrait_derivation,
        ("neutral", "concern", "resolve", "injured"),
        PAINTED_ROW_LABELS,
        PAINTED_PORTRAIT_CELL,
        PAINTED_PORTRAIT_CELL,
        PAINTED_PORTRAIT_CELL // 2,
        PAINTED_PORTRAIT_CELL - 1,
        "Painted 96x96 portrait busts for the four authored Kilix Land "
        "identities. Two expressions are authored (neutral, resolve); the "
        "other two are declared re-framings of the same painted masters. "
        "Candidate, not approved.",
    ),
)


def build_painted_atlases(selected: list[str] | None = None
                          ) -> list[tuple[PaintedAtlas, Image.Image, bytes,
                                          list[str]]]:
    """Every painted atlas, deterministically, without writing anything."""
    import repack_enemy_atlas

    outputs = []
    for spec in PAINTED_ATLASES:
        if selected and spec.atlas_id not in selected:
            continue
        atlas, report = spec.build()
        expected = (
            spec.cell_width * len(spec.column_labels),
            spec.cell_height * len(spec.row_labels),
        )
        if atlas.size != expected:
            raise ValueError(
                f"{spec.atlas_id} is {atlas.size}, expected {expected}"
            )
        outputs.append(
            (spec, atlas, repack_enemy_atlas.png_bytes(atlas), report)
        )
    return outputs


def painted_manifest_record(spec: PaintedAtlas, digest: str) -> dict:
    """The complete manifest record for one painted atlas."""
    columns = len(spec.column_labels)
    rows = len(spec.row_labels)
    return {
        "id": spec.atlas_id,
        "path": spec.output.relative_to(ROOT).as_posix(),
        "source": spec.source.vendored.relative_to(ROOT).as_posix(),
        "sha256": digest,
        "alpha_required": True,
        "grid": {
            "columns": columns,
            "rows": rows,
            "width": columns * spec.cell_width,
            "height": rows * spec.cell_height,
            "cell_width": spec.cell_width,
            "cell_height": spec.cell_height,
        },
        "row_labels": list(spec.row_labels),
        "column_labels": list(spec.column_labels),
        "native": {
            "width": spec.cell_width,
            "height": spec.cell_height,
            "anchor_x": spec.anchor_x,
            "anchor_y": spec.anchor_y,
            # Section 6 withdraws the per-asset colour ceiling for painted
            # records and section 5.5 withdraws binary alpha, so the record
            # declares both as inapplicable rather than inventing a number.
            "binary_alpha": False,
        },
        "prompt_brief": spec.brief,
        # Section 7.2/7.3: a painted master used at its authored display scale
        # may be recorded as a candidate.  `approved` stays unreachable here.
        "approval": {
            "state": "candidate",
            "authoring": "authored-painted-master",
            "profile": "default",
            "runtime_loaded": True,
            "review": None,
        },
        "derivation": spec.derivation(),
    }


def derivation_record(kind: str, atlas_id: str) -> dict:
    """The lineage block written into the graphics manifest atlas record."""
    poses = SHEET_KINDS[kind][0]
    return {
        "tool": "tools/import_kilix_land_cast.py",
        "method": "authored-source-reduction",
        "origin_project": LAND_PROJECT,
        "origin_path": CHARACTERS.origin_path,
        "origin_sha256": CHARACTERS.sha256(),
        "vendored_source":
            CHARACTERS.vendored.relative_to(ROOT).as_posix(),
        "rows": list(LAND_CHARACTER_ROW_ORDER),
        "authored_columns": [
            pose.label for pose in poses if pose.authored
        ],
        "derived_columns": {
            pose.label: pose.note for pose in poses if not pose.authored
        },
        "honesty": (
            "Spec 7.3: a reduction of authored high-resolution art is not "
            "native pixel art, and spec 7.4 names shipping one as a "
            "prohibited shortcut. The four party rows of "
            f"{atlas_id} carry the authored Kilix Land identity onto the "
            "native grid; they remain scaffold until a human redraws them."
        ),
    }


HONESTY = (
    "Spec 7.3: a reduction of authored high-resolution art is not native "
    "pixel art, and spec 7.4 names shipping one as a prohibited shortcut. "
    "These cells carry the authored Kilix Land identity onto the native "
    "grid; they remain scaffold until a human redraws them."
)


def enemy_derivation_record() -> dict:
    """The lineage block written into the enemy atlas manifest record."""
    return {
        "tool": "tools/import_kilix_land_cast.py",
        "method": "authored-source-reduction",
        "origin_project": LAND_PROJECT,
        "origin_path": ENEMIES.origin_path,
        "origin_sha256": ENEMIES.sha256(),
        "vendored_source": ENEMIES.vendored.relative_to(ROOT).as_posix(),
        "authored_creatures": list(LAND_ENEMY_ROW_ORDER),
        "authored_identities": [
            {
                "identity": spec.identity,
                "label": spec.label,
                "creature": spec.creature,
                "note": spec.note,
            }
            for spec in ENEMY_IMPORTS
        ],
        "procedural_identities": (
            f"the other {ENEMY_IDENTITY_TOTAL - len(ENEMY_IMPORTS)} visual "
            "identities are still drawn by tools/repack_enemy_atlas.py"
        ),
        "honesty": HONESTY,
    }


def portrait_derivation_record() -> dict:
    """The lineage block written into the portrait atlas manifest record."""
    return {
        "tool": "tools/import_kilix_land_cast.py",
        "method": "authored-source-reduction",
        "origin_project": LAND_PROJECT,
        "origin_path": PORTRAITS.origin_path,
        "origin_sha256": PORTRAITS.sha256(),
        "vendored_source": PORTRAITS.vendored.relative_to(ROOT).as_posix(),
        "identities": list(LAND_CHARACTER_ROW_ORDER),
        "authored_expressions": [
            expression.label
            for expression in PORTRAIT_EXPRESSION_MAP
            if expression.authored
        ],
        "derived_expressions": {
            expression.label: expression.note
            for expression in PORTRAIT_EXPRESSION_MAP
            if not expression.authored
        },
        "procedural_identities": (
            "the other 23 portrait columns are still drawn by "
            "tools/repack_ui_atlases.py"
        ),
        "honesty": HONESTY,
    }


def derivation_records(atlas_id: str) -> dict:
    if atlas_id == "enemies":
        return enemy_derivation_record()
    if atlas_id == "portraits":
        return portrait_derivation_record()
    kind = "field" if atlas_id == "characters" else "battle"
    return derivation_record(kind, atlas_id)


PROCEDURAL_CLAIM = "Procedural scaffold, not authored art."
IMPORT_CLAIM = (
    "Rows 4 and up are procedural scaffold. The Arden, Mira, Sol and Tamsin "
    "rows are a deterministic spec 7.3 reduction of the owner's authored "
    "Kilix Land fantasy cast: authored identity on the native grid, still not "
    "native pixel art and still scaffold until a human redraws it."
)
ENEMY_CLAIM = (
    "Twelve of these visual identities -- the ordinary battle and the "
    "Crowned Wyrm set piece the Phase V1 proving slice shows, plus the "
    "highest-traffic records of the encounter table -- are a deterministic "
    "spec 7.3 reduction of the owner's authored Kilix Land fantasy "
    "bestiary; the rest are procedural scaffold. Neither is native pixel "
    "art yet."
)
PORTRAIT_CLAIM = (
    "The Arden, Mira, Sol and Tamsin columns are a deterministic spec 7.3 "
    "reduction of the owner's authored Kilix Land portrait sheet; the other "
    "23 columns are procedural scaffold. Neither is native pixel art yet."
)
ATLAS_CLAIMS = {"enemies": ENEMY_CLAIM, "portraits": PORTRAIT_CLAIM}


def brief(atlas_id: str, previous: str) -> str:
    """Replace the sheet's blanket procedural claim with what is now true."""
    claim = ATLAS_CLAIMS.get(atlas_id, IMPORT_CLAIM)
    if PROCEDURAL_CLAIM in previous:
        return previous.replace(PROCEDURAL_CLAIM, claim)
    if claim in previous:
        return previous
    return f"{previous.rstrip()} {claim}"


def source_lineage(sheet: AuthoredSheet) -> dict:
    """The cross-project origin recorded against the vendored source file."""
    return {
        "origin_project": LAND_PROJECT,
        "origin_path": sheet.origin_path,
        "origin_sha256": sheet.sha256(),
        "relationship": "byte-identical-import",
        "note": (
            "Original work by the same owner, vendored into this repository "
            "so every shipped pixel resolves to an in-tree origin."
        ),
    }


# Which vendored cast sheet is the cross-project origin of which shipped
# atlas.  tools/validate_release_clean.py walks these edges, so an atlas the
# import writes into has to be reachable from the sheet it was cut from.
SOURCE_EDGES = (
    (CHARACTERS, (
        "assets/graphics/atlases/characters.png",
        "assets/graphics/atlases/party-battle.png",
        "assets/graphics/atlases/party-field-painted.png",
        "assets/graphics/atlases/party-battle-painted.png",
    )),
    (PORTRAITS, (
        "assets/graphics/atlases/portraits.png",
        "assets/graphics/atlases/portraits-painted.png",
    )),
    (ENEMIES, (
        "assets/graphics/atlases/enemies.png",
        "assets/graphics/atlases/enemies-painted.png",
    )),
)


def update_source_manifest(sources: dict) -> list[str]:
    """Record every vendored cast sheet and its Kilix Land origin."""
    records = {record["path"]: record for record in sources["assets"]}
    touched = []
    for sheet, targets in SOURCE_EDGES:
        path = sheet.vendored.relative_to(ROOT).as_posix()
        record = records.get(path)
        if record is None:
            record = {"path": path, "sha256": "", "used_by": []}
            sources["assets"].append(record)
        record["sha256"] = sheet.sha256()
        for target in targets:
            if (ROOT / target).is_file() and target not in record["used_by"]:
                record["used_by"].append(target)
        record["lineage"] = source_lineage(sheet)
        touched.append(path)
    return touched


def update_manifests(atlases: dict[str, tuple[str | None, str]]) -> list[str]:
    """Record the new checksums, grids, approval and lineage."""
    manifest_path = ROOT / "assets/graphics/manifest.json"
    sources_path = ROOT / "assets/graphics/source-manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    sources = json.loads(sources_path.read_text(encoding="utf-8"))
    written = []
    for record in manifest["atlases"]:
        if record["id"] not in atlases:
            continue
        kind, digest = atlases[record["id"]]
        record["sha256"] = digest
        if kind is not None:
            # The two character sheets are wholly owned by the pose catalogue
            # this tool shares with the runtime, so their grid and native
            # block are rewritten from it.  The enemy and portrait atlases
            # keep the grids their own catalogues declare: this import only
            # replaces some of their cells.
            poses, width, height, budget = SHEET_KINDS[kind]
            rows = record["grid"]["rows"]
            record["grid"] = {
                "columns": len(poses),
                "rows": rows,
                "width": len(poses) * width,
                "height": rows * height,
                "cell_width": width,
                "cell_height": height,
            }
            record["native"] = {
                "width": width,
                "height": height,
                "anchor_x": width // 2,
                "anchor_y": height - 1,
                "palette_colors": budget,
                "binary_alpha": True,
            }
        record["derivation"] = derivation_records(record["id"])
        record["prompt_brief"] = brief(record["id"], record["prompt_brief"])
        # Spec 7.1/7.3: this is better than procedural scaffold and still not
        # a candidate, so the state stays 'scaffold' and the authoring method
        # says exactly what produced the pixels.
        record["approval"] = {
            "state": "scaffold",
            "authoring": "authored-source-reduction",
            "profile": "default",
            "runtime_loaded": True,
            "review": None,
        }
        written.append(record["id"])
    manifest["visual_approval"] = derive_visual_approval(
        manifest["atlases"] + manifest["bitmaps"]
    )
    update_source_manifest(sources)
    manifest_path.write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    sources_path.write_text(
        json.dumps(sources, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    return written


def update_painted_manifest(digests: dict[str, str]) -> list[str]:
    """Insert or refresh the painted atlas records and their lineage."""
    manifest_path = ROOT / "assets/graphics/manifest.json"
    sources_path = ROOT / "assets/graphics/source-manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    sources = json.loads(sources_path.read_text(encoding="utf-8"))
    index = {
        record["id"]: position
        for position, record in enumerate(manifest["atlases"])
    }
    written = []
    for spec in PAINTED_ATLASES:
        if spec.atlas_id not in digests:
            continue
        record = painted_manifest_record(spec, digests[spec.atlas_id])
        if spec.atlas_id in index:
            manifest["atlases"][index[spec.atlas_id]] = record
        else:
            manifest["atlases"].append(record)
        written.append(spec.atlas_id)
    manifest["visual_approval"] = derive_visual_approval(
        manifest["atlases"] + manifest["bitmaps"]
    )
    update_source_manifest(sources)
    manifest_path.write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    sources_path.write_text(
        json.dumps(sources, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    return written


def write_painted(selected: list[str] | None = None) -> int:
    """Rebuild every painted atlas and record it in the manifests."""
    digests: dict[str, str] = {}
    for spec, atlas, encoded, _report in build_painted_atlases(selected):
        spec.output.write_bytes(encoded)
        digests[spec.atlas_id] = hashlib.sha256(encoded).hexdigest()
        print(
            f"WROTE {spec.output.relative_to(ROOT)} "
            f"{atlas.width}x{atlas.height} "
            f"cell={spec.cell_width}x{spec.cell_height}"
        )
    written = update_painted_manifest(digests)
    field_authored = sum(1 for p in PAINTED_FIELD_POSES if p.authored)
    battle_authored = sum(1 for p in PAINTED_BATTLE_POSES if p.authored)
    print(
        "WROTE painted-cast atlases=" + ",".join(written)
        + f" identities={','.join(PAINTED_ROW_LABELS)}"
        f" actor-cell={PAINTED_CELL_WIDTH}x{PAINTED_CELL_HEIGHT}"
        f" field-authored={field_authored}/{len(PAINTED_FIELD_POSES)}"
        f" battle-authored={battle_authored}/{len(PAINTED_BATTLE_POSES)}"
        f" enemy-identities={len(PAINTED_ENEMY_IDENTITIES)}"
        f"/{ENEMY_IDENTITY_TOTAL}"
        " palette-crushed=no outline-stamped=no authored-alpha=preserved"
        " state=candidate authoring=authored-painted-master"
        " approved=no golden-frozen=no"
    )
    return 0


def check_painted(selected: list[str] | None = None) -> int:
    """Fail unless the shipped painted atlases match a fresh derivation."""
    failures = []
    outputs = build_painted_atlases(selected)
    for spec, _atlas, encoded, _report in outputs:
        if not spec.output.is_file():
            failures.append(f"missing {spec.output.relative_to(ROOT)}")
            continue
        if spec.output.read_bytes() != encoded:
            failures.append(
                f"stale {spec.output.relative_to(ROOT)}"
            )
    if failures:
        print("FAIL painted-cast " + " ".join(failures))
        return 1
    print(
        f"PASS painted-cast atlases={len(outputs)} "
        f"identities={len(PAINTED_ROW_LABELS)} "
        f"actor-cell={PAINTED_CELL_WIDTH}x{PAINTED_CELL_HEIGHT} "
        f"enemy-identities={len(PAINTED_ENEMY_IDENTITIES)} deterministic=yes"
    )
    return 0


def build_painted_preview(destination: pathlib.Path, scale: int) -> dict:
    """A reviewer-facing contact sheet of every painted cell at 1x and 2x."""
    outputs = build_painted_atlases()
    pad = 10
    width = max(atlas.width for _spec, atlas, _bytes, _report in outputs)
    height = sum(
        atlas.height + pad for _spec, atlas, _bytes, _report in outputs
    )
    canvas = Image.new("RGBA", (width + pad * 2, height + pad),
                       (26, 28, 36, 255))
    top = pad
    report: dict = {}
    for spec, atlas, _bytes, lines in outputs:
        canvas.alpha_composite(atlas, (pad, top))
        top += atlas.height + pad
        report[spec.atlas_id] = {
            "size": [atlas.width, atlas.height],
            "cell": [spec.cell_width, spec.cell_height],
            "cells": len(lines),
        }
    if scale > 1:
        canvas = canvas.resize(
            (canvas.width * scale, canvas.height * scale), Image.NEAREST
        )
    canvas.save(destination)
    return report


def verify_origin() -> list[str]:
    """Verify pinned in-tree masters; report later changes in a sibling repo."""
    sources = json.loads((ROOT / "assets/graphics/source-manifest.json")
                         .read_text(encoding="utf-8"))
    pinned = {record["path"]: record["sha256"]
              for record in sources["assets"]}
    notes = []
    for sheet in AUTHORED_SHEETS:
        if not sheet.vendored.is_file():
            sys.exit(f"missing vendored cast source: {sheet.vendored}")
        path = sheet.vendored.relative_to(ROOT).as_posix()
        if pinned.get(path) != sheet.sha256():
            sys.exit(f"vendored cast source differs from its pinned checksum: {path}")
        if not sheet.origin_file.is_file():
            notes.append(f"origin-absent {sheet.origin_path}")
            continue
        digest = hashlib.sha256(
            sheet.origin_file.read_bytes()
        ).hexdigest()
        if sheet.byte_identical and digest != sheet.sha256():
            notes.append(f"origin-changed pinned-copy-verified {sheet.origin_path}")
            continue
        notes.append(
            f"origin-verified {sheet.origin_path}"
            if sheet.byte_identical else
            f"origin-present {sheet.origin_path}"
        )
    return notes


def build_preview(destination: pathlib.Path, scale: int = 6) -> dict:
    """Render a reviewer-facing contact sheet of the derived native sprites."""
    pad = 8
    columns = max(len(FIELD_POSE_MAP), len(BATTLE_POSE_MAP))
    col_w = BATTLE_WIDTH * scale + pad
    row_h = (FIELD_HEIGHT + BATTLE_HEIGHT) * scale + pad * 2
    canvas = Image.new(
        "RGBA",
        (pad + col_w * columns, pad + row_h * LAND_CHARACTER_ROWS),
        (22, 24, 32, 255),
    )
    report: dict = {"characters": {}}
    sheets = {kind: derive_party_rows(kind) for kind in SHEET_KINDS}
    for row, name in enumerate(LAND_CHARACTER_ROW_ORDER):
        entry: dict = {}
        top = pad + row * row_h
        for kind, offset, cell_w, cell_h in (
            ("battle", 0, BATTLE_WIDTH, BATTLE_HEIGHT),
            ("field", BATTLE_HEIGHT * scale + pad, FIELD_WIDTH, FIELD_HEIGHT),
        ):
            counts = []
            for column, cell in enumerate(sheets[kind][row]):
                counts.append(len(set(cell.getdata())))
                canvas.alpha_composite(
                    cell.resize(
                        (cell_w * scale, cell_h * scale), Image.NEAREST
                    ),
                    (pad + column * col_w, top + offset),
                )
            entry[kind] = counts
        report["characters"][name] = entry
    canvas.save(destination)
    return report


def build_enemy_preview(destination: pathlib.Path, scale: int) -> dict:
    """Render a reviewer-facing contact sheet of the derived creatures."""
    pad = 6
    col_w = ENEMY_CELL_WIDTH * scale + pad
    row_h = ENEMY_CELL_HEIGHT * scale + pad
    canvas = Image.new(
        "RGBA",
        (pad + col_w * ENEMY_POSE_COUNT, pad + row_h * len(ENEMY_IMPORTS)),
        (22, 24, 32, 255),
    )
    report: dict = {}
    with ENEMIES.open() as sheet:
        for row, spec in enumerate(ENEMY_IMPORTS):
            counts = []
            for pose, cell in enumerate(derive_enemy_identity(sheet, spec)):
                colors, bounds = check_enemy_cell(spec, pose, cell)
                counts.append(colors)
                canvas.alpha_composite(
                    cell.resize(
                        (
                            ENEMY_CELL_WIDTH * scale,
                            ENEMY_CELL_HEIGHT * scale,
                        ),
                        Image.NEAREST,
                    ),
                    (pad + pose * col_w, pad + row * row_h),
                )
            report[spec.label] = {
                "creature": spec.creature,
                "colors": counts,
                "idle": [bounds[2] - bounds[0], bounds[3] - bounds[1]],
            }
    canvas.save(destination)
    return report


def build_portrait_preview(destination: pathlib.Path, scale: int) -> dict:
    """Render a reviewer-facing contact sheet of the derived portraits."""
    atlas = Image.new(
        "RGBA",
        (
            PORTRAIT_CELL * len(LAND_CHARACTER_ROW_ORDER),
            PORTRAIT_CELL * len(PORTRAIT_EXPRESSION_MAP),
        ),
        (0, 0, 0, 0),
    )
    lines = overlay_party_portraits(atlas)
    canvas = Image.new("RGBA", atlas.size, (22, 24, 32, 255))
    canvas.alpha_composite(atlas)
    canvas.resize(
        (atlas.width * scale, atlas.height * scale), Image.NEAREST
    ).save(destination)
    return {"cells": lines}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview", type=pathlib.Path,
                        help="write a reviewer contact sheet and exit")
    parser.add_argument("--preview-enemies", type=pathlib.Path,
                        help="write an enemy contact sheet and exit")
    parser.add_argument("--preview-portraits", type=pathlib.Path,
                        help="write a portrait contact sheet and exit")
    parser.add_argument("--scale", type=int, default=6,
                        help="preview magnification (default 6)")
    parser.add_argument("--write", action="store_true",
                        help="write the runtime atlases and manifest records")
    parser.add_argument("--preview-painted", type=pathlib.Path,
                        help="write a painted-profile contact sheet and exit")
    parser.add_argument("--write-painted", action="store_true",
                        help="write the painted atlases and manifest records")
    parser.add_argument("--check-painted", action="store_true",
                        help="verify the shipped painted atlases are a fresh "
                             "deterministic derivation of the masters")
    parser.add_argument("--painted-atlas", action="append",
                        choices=[spec.atlas_id for spec in PAINTED_ATLASES],
                        help="limit painted write/check to this atlas; repeatable")
    args = parser.parse_args()

    notes = verify_origin()

    if args.check_painted:
        print(" ".join(notes))
        return check_painted(args.painted_atlas)

    if args.write_painted:
        print(" ".join(notes))
        return write_painted(args.painted_atlas)

    if args.preview_painted:
        report = build_painted_preview(args.preview_painted, args.scale)
        print(
            f"PREVIEW painted-cast atlases={len(report)} "
            f"-> {args.preview_painted}"
        )
        print(json.dumps(report, indent=1))
        return 0

    if args.preview_enemies:
        report = build_enemy_preview(args.preview_enemies, max(1, args.scale // 3))
        print(
            f"PREVIEW kilix-land-bestiary identities={len(report)} "
            f"creatures={len(LAND_ENEMY_ROW_ORDER)} "
            f"cell={ENEMY_CELL_WIDTH}x{ENEMY_CELL_HEIGHT} "
            f"budget={ENEMY_COLOR_BUDGET}/{BOSS_COLOR_BUDGET} "
            f"-> {args.preview_enemies}"
        )
        print(json.dumps(report, indent=1))
        return 0

    if args.preview_portraits:
        report = build_portrait_preview(args.preview_portraits, args.scale)
        print(
            f"PREVIEW kilix-land-portraits "
            f"identities={len(LAND_CHARACTER_ROW_ORDER)} "
            f"cell={PORTRAIT_CELL}x{PORTRAIT_CELL} "
            f"budget={PORTRAIT_COLOR_BUDGET} -> {args.preview_portraits}"
        )
        print(json.dumps(report, indent=1))
        return 0

    if args.preview:
        report = build_preview(args.preview, args.scale)
        budgets = [
            count
            for entry in report["characters"].values()
            for counts in entry.values()
            for count in counts
        ]
        print(
            f"PREVIEW kilix-land-cast characters={len(report['characters'])} "
            f"field={FIELD_WIDTH}x{FIELD_HEIGHT} "
            f"battle={BATTLE_WIDTH}x{BATTLE_HEIGHT} "
            f"max-colors={max(budgets)} budget={FIELD_COLOR_BUDGET} "
            f"-> {args.preview}"
        )
        print(json.dumps(report, indent=1))
        return 0

    if args.write:
        # Each repack tool owns every cell this import does not replace and
        # already calls the matching overlay, so building through them is
        # what keeps the shipped atlases byte-identical to what
        # `make test-graphics` expects.
        import repack_character_atlases
        import repack_enemy_atlas
        import repack_ui_atlases

        digests: dict[str, tuple[str | None, str]] = {}
        for spec, atlas, encoded, _report in (
            repack_character_atlases.build_outputs()
        ):
            spec.output.write_bytes(encoded)
            digests[spec.output.stem] = (
                spec.name, hashlib.sha256(encoded).hexdigest()
            )
            print(
                f"WROTE {spec.output.relative_to(ROOT)} "
                f"{atlas.width}x{atlas.height}"
            )
        for spec, atlas, encoded, _report in repack_ui_atlases.build_outputs():
            spec.output.write_bytes(encoded)
            digests[spec.output.stem] = (
                None, hashlib.sha256(encoded).hexdigest()
            )
            print(
                f"WROTE {spec.output.relative_to(ROOT)} "
                f"{atlas.width}x{atlas.height}"
            )
        enemies, _labels, _families = repack_enemy_atlas.build_atlas()
        repack_enemy_atlas.validate_pixels(enemies, _labels, _families)
        encoded = repack_enemy_atlas.png_bytes(enemies)
        repack_enemy_atlas.OUTPUT.write_bytes(encoded)
        digests["enemies"] = (None, hashlib.sha256(encoded).hexdigest())
        print(
            f"WROTE {repack_enemy_atlas.OUTPUT.relative_to(ROOT)} "
            f"{enemies.width}x{enemies.height}"
        )
        written = update_manifests({
            "characters": digests["characters"],
            "party-battle": digests["party-battle"],
            "enemies": digests["enemies"],
            "portraits": digests["portraits"],
        })
        derived = [
            pose.label for pose in FIELD_POSE_MAP if not pose.authored
        ]
        print(" ".join(notes))
        print(
            "WROTE kilix-land-cast rows="
            + ",".join(LAND_CHARACTER_ROW_ORDER)
            + f" atlases={','.join(written)}"
            f" field-authored={len(FIELD_POSE_MAP) - len(derived)}"
            f"/{len(FIELD_POSE_MAP)}"
            f" battle-authored="
            f"{sum(1 for p in BATTLE_POSE_MAP if p.authored)}"
            f"/{len(BATTLE_POSE_MAP)}"
            f" enemy-identities={len(ENEMY_IMPORTS)}"
            f"/{ENEMY_IDENTITY_TOTAL}"
            f" portrait-identities={len(LAND_CHARACTER_ROW_ORDER)}"
            " state=scaffold authoring=authored-source-reduction"
        )
        return 0

    parser.print_help()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
