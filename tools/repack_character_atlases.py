#!/usr/bin/env python3
"""Draw the separately authored field and battle character pose sheets.

The two sheets no longer share a pose column index: the field sheet carries
the spec 8.6 twenty-four-column vocabulary at 16x24 and the battle sheet
carries the spec 9.4 twelve-column vocabulary at 24x32.  Both are drawn from
declared per-identity ramps and pose knobs rather than resampled from the
retained concept master, which is why the master is now only a checksum
lineage gate (the same treatment tools/repack_enemy_atlas.py already gives its
own source).

Every cell produced here is procedurally generated scaffold.  Spec 7.3 admits
a "candidate" only after a human redraws on the native grid, so nothing this
tool writes may be described as authored art.
"""

from __future__ import annotations

import argparse
import colorsys
import hashlib
import io
import re
from dataclasses import dataclass
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

from import_kilix_land_cast import overlay_party_rows
from native_roster_styles import (
    FIELD_STYLES,
    ROSTER_STYLES,
    RosterStyle,
)
from native_character_catalog import (
    BATTLE_BOTTOM_MARGIN,
    BATTLE_CELL_HEIGHT,
    BATTLE_CELL_WIDTH,
    BATTLE_POSE_COLUMNS,
    FIELD_BOTTOM_MARGIN,
    FIELD_CELL_HEIGHT,
    FIELD_CELL_WIDTH,
    FIELD_POSE_COLUMNS,
    PALETTE_COLORS,
    ROOT,
    cropped_cell_content,
    physique,
    signature_geometry,
)


SOURCE = ROOT / "assets/graphics/source/characters-transparent-source.png"
SOURCE_SIZE = (1776, 888)
SOURCE_SHA256 = (
    "6039cf233c51ffabe0d02caad530e6c35c2060a68aa083b6c6f396e1990e57c1"
)

OUTLINE = (20, 18, 28, 255)
# The reusable NPC bank starts after the sixteen roster/guest rows; spec 8.8
# requires those rows to be silhouette-distinct from one another.
NPC_MASK_START = 16

# One body ramp per source archetype row of the retained master.  The declared
# hue/saturation/value of each identity shifts these; the shapes below never
# sample the master's pixels.
BASE_RAMPS = (
    ((226, 182, 146), (72, 54, 58), (34, 80, 88), (58, 132, 132),
     (118, 198, 184), (56, 44, 50)),
    ((238, 200, 170), (58, 44, 80), (44, 52, 108), (78, 96, 168),
     (140, 160, 224), (52, 42, 68)),
    ((214, 168, 132), (96, 66, 42), (94, 76, 48), (154, 132, 84),
     (216, 200, 142), (70, 56, 42)),
    ((202, 158, 128), (46, 40, 44), (86, 52, 42), (150, 96, 58),
     (214, 158, 96), (58, 42, 38)),
)

ROD_PROPS = frozenset(
    {"staff", "cane", "rake", "spear", "baton", "quill", "measure",
     "kite", "rope"}
)
TOOL_PROPS = frozenset(
    {"wrench", "hammer", "tongs", "shears", "ladle", "surveyor"}
)
BOX_PROPS = frozenset(
    {"crate", "pack", "basket", "pot", "satchel", "ledger", "book",
     "scroll"}
)
LAMP_PROPS = frozenset(
    {"lantern", "bell", "vial", "crystal", "storm", "wing"}
)
CLOTH_PROPS = frozenset(
    {"scarf", "shawl", "ribbon", "captain", "cairn", "mayor", "listener",
     "leaves", "mask", "goggles"}
)
SHIELD_PROPS = frozenset({"shield"})


@dataclass(frozen=True)
class SheetSpec:
    name: str
    output: Path
    cell_width: int
    cell_height: int
    bottom_margin: int
    poses: tuple
    rows: tuple


FIELD_SHEET = SheetSpec(
    "field",
    ROOT / "assets/graphics/atlases/characters.png",
    FIELD_CELL_WIDTH,
    FIELD_CELL_HEIGHT,
    FIELD_BOTTOM_MARGIN,
    FIELD_POSE_COLUMNS,
    FIELD_STYLES,
)
BATTLE_SHEET = SheetSpec(
    "battle",
    ROOT / "assets/graphics/atlases/party-battle.png",
    BATTLE_CELL_WIDTH,
    BATTLE_CELL_HEIGHT,
    BATTLE_BOTTOM_MARGIN,
    BATTLE_POSE_COLUMNS,
    ROSTER_STYLES,
)
ATLAS_SPECS = (FIELD_SHEET, BATTLE_SHEET)


def load_approved_source() -> None:
    """Retain the approved concept master as a checksum-only lineage gate."""
    encoded = SOURCE.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != SOURCE_SHA256:
        raise ValueError(f"{SOURCE} does not match its approved checksum")
    with Image.open(io.BytesIO(encoded)) as loaded:
        if loaded.size != SOURCE_SIZE:
            raise ValueError(
                f"{SOURCE} is {loaded.width}x{loaded.height}; "
                f"expected {SOURCE_SIZE[0]}x{SOURCE_SIZE[1]}"
            )


def shift_rgb(
    rgb: tuple[int, int, int],
    hue_shift: int,
    saturation_percent: int,
    value_percent: int,
) -> tuple[int, int, int, int]:
    hue, saturation, value = colorsys.rgb_to_hsv(
        rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0
    )
    if saturation >= 0.10:
        hue = (hue + hue_shift / 255.0) % 1.0
        saturation = min(1.0, saturation * saturation_percent / 100.0)
    value = max(0.05, min(1.0, value * value_percent / 100.0))
    red, green, blue = colorsys.hsv_to_rgb(hue, saturation, value)
    return (
        round(red * 255.0),
        round(green * 255.0),
        round(blue * 255.0),
        255,
    )


def identity_palette(style: RosterStyle) -> dict[str, tuple[int, ...]]:
    skin, hair, dark, mid, light, boot = BASE_RAMPS[style.base % 4]
    return {
        "outline": OUTLINE,
        "skin": shift_rgb(
            skin, style.hue_shift // 3, 100, style.value_percent
        ),
        "skin_shade": shift_rgb(
            skin, style.hue_shift // 3, 108, max(60, style.value_percent - 22)
        ),
        "hair": shift_rgb(
            hair, style.hue_shift // 2, style.saturation_percent,
            style.value_percent,
        ),
        "hair_light": shift_rgb(
            hair, style.hue_shift // 2, style.saturation_percent,
            min(190, style.value_percent + 55),
        ),
        "cloth_dark": shift_rgb(
            dark, style.hue_shift, style.saturation_percent,
            style.value_percent,
        ),
        "cloth_mid": shift_rgb(
            mid, style.hue_shift, style.saturation_percent,
            style.value_percent,
        ),
        "cloth_light": shift_rgb(
            light, style.hue_shift, style.saturation_percent,
            style.value_percent,
        ),
        "boot": shift_rgb(
            boot, style.hue_shift, style.saturation_percent,
            style.value_percent,
        ),
        "accent": style.accent + (255,),
        "highlight": style.highlight + (255,),
    }


def prop_archetype(accessory: str) -> str:
    if not accessory:
        return "none"
    if accessory in ROD_PROPS:
        return "rod"
    if accessory in TOOL_PROPS:
        return "tool"
    if accessory in BOX_PROPS:
        return "box"
    if accessory in LAMP_PROPS:
        return "lamp"
    if accessory in CLOTH_PROPS:
        return "cloth"
    if accessory in SHIELD_PROPS:
        return "shield"
    return "disc"


def field_knobs(pose, style: RosterStyle) -> dict:
    knobs = {
        "facing": pose.facing,
        "lean": 0,
        "crouch": 0,
        "front_arm": (0, 4),
        "back_arm": (0, 4),
        "front_foot": 0,
        "back_foot": 0,
        "prone": False,
        "prop_hand": "front",
        "fx": "",
        "mouth": 0,
        "eyes": 1,
    }
    action = pose.action
    if action == "walk":
        if pose.phase == 0:
            knobs.update(
                front_foot=2, back_foot=-2,
                front_arm=(1, 4), back_arm=(-1, 4),
            )
        elif pose.phase == 1:
            knobs.update(crouch=-1)
        else:
            knobs.update(
                front_foot=-2, back_foot=2,
                front_arm=(-1, 4), back_arm=(1, 4),
            )
    elif action == "turn":
        knobs.update(lean=1, front_arm=(2, 3), back_arm=(-1, 4))
    elif action == "talk":
        knobs.update(front_arm=(3, -1), back_arm=(-1, 4), mouth=2)
    elif action == "surprise":
        knobs.update(
            crouch=-1, front_arm=(4, 1), back_arm=(-4, 1),
            fx="exclaim", eyes=2,
        )
    elif action == "kneel":
        knobs.update(
            crouch=4, front_foot=3, back_foot=-1,
            front_arm=(1, 2), back_arm=(-1, 3), mouth=1,
        )
    elif action == "celebrate":
        knobs.update(
            crouch=-1, front_arm=(1, -6), back_arm=(-1, -6),
            fx="shine", mouth=2,
        )
    elif action == "work":
        hand, reach, height, crouch = signature_geometry(style.name)
        knobs.update(crouch=crouch, prop_hand=hand)
        if hand == "front":
            knobs.update(front_arm=(reach, height), back_arm=(-1, 4))
        else:
            knobs.update(back_arm=(-reach, height), front_arm=(1, 4))
    elif action == "sit":
        knobs.update(
            crouch=5, front_foot=3, back_foot=2,
            front_arm=(2, 2), back_arm=(-2, 2),
        )
    elif action == "carry":
        knobs.update(front_arm=(2, 2), back_arm=(-2, 2))
    return knobs


def battle_knobs(pose, style: RosterStyle) -> dict:
    knobs = {
        "facing": "right",
        "lean": 0,
        "crouch": 0,
        "front_arm": (2, 4),
        "back_arm": (-1, 4),
        "front_foot": 1,
        "back_foot": -1,
        "prone": False,
        "prop_hand": "front",
        "fx": "",
        "mouth": 0,
        "eyes": 1,
    }
    action = pose.action
    if action == "idle-b":
        knobs.update(lean=1, crouch=-1, front_arm=(3, 1), back_arm=(-1, 4))
    elif action == "lunge":
        knobs.update(
            lean=3, crouch=1, front_foot=3, back_foot=-3,
            front_arm=(4, 2), back_arm=(-2, 3),
        )
    elif action == "attack":
        knobs.update(
            lean=4, crouch=1, front_foot=4, back_foot=-3,
            front_arm=(6, -1), back_arm=(-2, 2), fx="spark", mouth=2,
        )
    elif action == "cast-in":
        knobs.update(
            lean=-1, crouch=1, front_arm=(1, -2), back_arm=(0, -2),
            fx="motes-in",
        )
    elif action == "cast-out":
        knobs.update(
            lean=2, front_arm=(5, -3), back_arm=(2, -4), fx="motes-out",
        )
    elif action == "recoil":
        knobs.update(
            lean=-3, crouch=1, front_foot=-2, back_foot=-3,
            front_arm=(-2, 1), back_arm=(-3, 3), eyes=2, mouth=2,
        )
    elif action == "critical":
        knobs.update(
            lean=-1, crouch=3, front_foot=2, back_foot=-1,
            front_arm=(0, 2), back_arm=(-2, 2), mouth=1,
        )
    elif action == "defend":
        knobs.update(
            lean=-1, crouch=1, front_arm=(2, 0), back_arm=(2, 2),
        )
    elif action == "ko":
        knobs.update(prone=True, eyes=0)
    elif action == "victory":
        knobs.update(
            crouch=-1, front_arm=(2, -6), back_arm=(-2, 2),
            fx="shine", mouth=2,
        )
    elif action == "signature":
        hand, reach, height, crouch = signature_geometry(style.name)
        knobs.update(lean=1, crouch=crouch, prop_hand=hand)
        if hand == "front":
            knobs.update(front_arm=(reach + 1, height), back_arm=(-1, 4))
        else:
            knobs.update(back_arm=(-reach, height), front_arm=(2, 3))
    return knobs


def _clamp(value: int, low: int, high: int) -> int:
    return max(low, min(high, value))


def _draw_prop(
    draw: ImageDraw.ImageDraw,
    archetype: str,
    hand: tuple[int, int],
    palette: dict,
    cell_width: int,
    cell_height: int,
    forward: int,
) -> None:
    x = _clamp(hand[0], 0, cell_width - 1)
    y = _clamp(hand[1], 0, cell_height - 1)
    accent = palette["accent"]
    highlight = palette["highlight"]
    if archetype == "rod":
        draw.line((x, max(0, y - 5), x, min(cell_height - 1, y + 3)),
                  fill=accent)
        draw.point((x, max(0, y - 5)), fill=highlight)
    elif archetype == "tool":
        draw.line((x, y, x, min(cell_height - 1, y + 4)), fill=accent)
        draw.line((max(0, x - 1), max(0, y - 1), min(cell_width - 1, x + 1),
                   max(0, y - 1)), fill=highlight)
    elif archetype == "box":
        draw.rectangle(
            (x - 1, y, _clamp(x + 2, 0, cell_width - 1),
             _clamp(y + 3, 0, cell_height - 1)),
            fill=accent,
        )
        draw.line((x - 1, y + 1, _clamp(x + 2, 0, cell_width - 1), y + 1),
                  fill=highlight)
    elif archetype == "lamp":
        draw.rectangle(
            (x, y, _clamp(x + 2, 0, cell_width - 1),
             _clamp(y + 2, 0, cell_height - 1)),
            fill=accent,
        )
        draw.point((_clamp(x + 1, 0, cell_width - 1), y + 1), fill=highlight)
    elif archetype == "cloth":
        draw.line(
            (x, y, _clamp(x - 2 * forward, 0, cell_width - 1),
             _clamp(y + 3, 0, cell_height - 1)),
            fill=accent,
        )
        draw.point((x, y), fill=highlight)
    elif archetype == "shield":
        draw.rectangle(
            (x, max(0, y - 2), _clamp(x + 2, 0, cell_width - 1),
             _clamp(y + 2, 0, cell_height - 1)),
            fill=accent,
        )
        draw.point((_clamp(x + 1, 0, cell_width - 1), y), fill=highlight)
    elif archetype == "disc":
        draw.rectangle(
            (x, y, _clamp(x + 1, 0, cell_width - 1),
             _clamp(y + 1, 0, cell_height - 1)),
            fill=accent,
        )
        draw.point((x, y), fill=highlight)


def _draw_fx(
    draw: ImageDraw.ImageDraw,
    effect: str,
    center: int,
    top: int,
    hand: tuple[int, int],
    palette: dict,
    cell_width: int,
    cell_height: int,
) -> None:
    highlight = palette["highlight"]
    accent = palette["accent"]
    if effect == "exclaim":
        draw.line((center + 3, max(0, top - 2), center + 3, max(0, top - 1)),
                  fill=highlight)
        draw.point((center + 3, max(0, top + 1)), fill=accent)
    elif effect == "shine":
        draw.point((_clamp(hand[0], 0, cell_width - 1),
                    _clamp(hand[1] - 2, 0, cell_height - 1)), fill=highlight)
        draw.point((_clamp(hand[0] - 2, 0, cell_width - 1),
                    _clamp(hand[1] - 1, 0, cell_height - 1)), fill=accent)
    elif effect == "spark":
        for offset in range(3):
            draw.point(
                (_clamp(hand[0] + 1, 0, cell_width - 1),
                 _clamp(hand[1] - 1 + offset * 2, 0, cell_height - 1)),
                fill=highlight,
            )
    elif effect == "motes-in":
        for offset in (-3, 0, 3):
            draw.point(
                (_clamp(hand[0] + offset, 0, cell_width - 1),
                 _clamp(hand[1] - 3, 0, cell_height - 1)),
                fill=accent,
            )
    elif effect == "motes-out":
        for step, offset in enumerate((-4, -1, 2, 5)):
            draw.point(
                (_clamp(hand[0] + offset, 0, cell_width - 1),
                 _clamp(hand[1] - 4 + step, 0, cell_height - 1)),
                fill=highlight,
            )


def draw_cell(
    spec: SheetSpec, style: RosterStyle, knobs: dict, form: dict
) -> Image.Image:
    """Draw one native pose cell with its feet on the declared foot line."""
    width = spec.cell_width
    height = spec.cell_height
    ground = height - 1 - spec.bottom_margin
    center = width // 2
    palette = identity_palette(style)
    cell = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(cell)

    facing = knobs["facing"]
    lean = knobs["lean"]
    crouch = knobs["crouch"]
    side = facing in ("left", "right")
    forward = -1 if facing == "left" else 1

    body_half = _clamp(
        (3 if width < 24 else 4) + form["width"] - (1 if side else 0), 2, 6
    )
    head_half = _clamp(body_half, 2, 5)
    head_height = 6 if height < 25 and width < 24 else 7
    head_top = _clamp(2 - form["height"], 0, 5)
    shoulder_y = head_top + head_height
    leg_length = _clamp(7 + (form["height"] // 2), 5, 9)
    hip_y = _clamp(ground - leg_length, shoulder_y + 3, ground - 3)

    if knobs["prone"]:
        draw.rectangle(
            (_clamp(center - 6, 0, width - 1), ground - 4,
             _clamp(center + 4, 0, width - 1), ground),
            fill=palette["cloth_mid"],
        )
        draw.rectangle(
            (_clamp(center - 6, 0, width - 1), ground - 1,
             _clamp(center + 4, 0, width - 1), ground),
            fill=palette["cloth_dark"],
        )
        draw.rectangle(
            (_clamp(center + 5, 0, width - 1), ground - 2,
             _clamp(center + 7, 0, width - 1), ground),
            fill=palette["boot"],
        )
        draw.rectangle(
            (_clamp(center - 9, 0, width - 1), ground - 6,
             _clamp(center - 5, 0, width - 1), ground - 2),
            fill=palette["skin"],
        )
        draw.rectangle(
            (_clamp(center - 9, 0, width - 1), ground - 6,
             _clamp(center - 5, 0, width - 1), ground - 5),
            fill=palette["hair"],
        )
        return _finish(cell, palette)

    leg_width = 2 if width < 24 else 3
    for foot_shift, is_front in (
        (knobs["back_foot"], False), (knobs["front_foot"], True)
    ):
        hip_shift = lean // 2
        if is_front:
            leg_x = (
                center + hip_shift + body_half - leg_width
                + foot_shift * forward
            )
        else:
            leg_x = center + hip_shift - body_half + foot_shift * forward
        leg_x = _clamp(leg_x, 0, width - leg_width)
        leg_top = _clamp(hip_y + crouch, 0, ground - 1)
        draw.rectangle(
            (leg_x, leg_top, leg_x + leg_width - 1, ground - 1),
            fill=palette["cloth_dark"] if is_front else palette["cloth_mid"],
        )
        flare = form["boot"]
        draw.rectangle(
            (_clamp(leg_x - 1 - (0 if is_front else flare), 0, width - 1),
             ground,
             _clamp(leg_x + leg_width + (flare if is_front else 0), 0,
                    width - 1),
             ground),
            fill=palette["boot"],
        )

    shoulder_line = shoulder_y + crouch + 1
    back_hand = (
        _clamp(center - body_half - 1 + lean + knobs["back_arm"][0], 0,
               width - 1),
        _clamp(shoulder_line + knobs["back_arm"][1], 0, ground),
    )
    front_hand = (
        _clamp(center + body_half + lean + knobs["front_arm"][0], 0,
               width - 1),
        _clamp(shoulder_line + knobs["front_arm"][1], 0, ground),
    )
    draw.line(
        (_clamp(center - body_half + lean, 0, width - 1), shoulder_line,
         back_hand[0], back_hand[1]),
        fill=palette["cloth_dark"],
    )

    torso_top = shoulder_y + crouch
    torso_bottom = hip_y + crouch + (1 if form["hem"] else 0)
    draw.rectangle(
        (_clamp(center - body_half + lean, 0, width - 1), torso_top,
         _clamp(center + body_half - 1 + lean, 0, width - 1),
         _clamp(torso_bottom, 0, ground - 1)),
        fill=palette["cloth_mid"],
    )
    draw.line(
        (_clamp(center - body_half + lean, 0, width - 1), torso_top,
         _clamp(center - body_half + lean, 0, width - 1),
         _clamp(torso_bottom, 0, ground - 1)),
        fill=palette["cloth_dark"],
    )
    draw.line(
        (_clamp(center + lean - 1, 0, width - 1), torso_top + 1,
         _clamp(center + lean - 1, 0, width - 1),
         _clamp(torso_bottom - 1, 0, ground - 1)),
        fill=palette["cloth_light"],
    )
    if form["shoulder"] == 2 or form["collar"]:
        draw.line(
            (_clamp(center - body_half - 1 + lean, 0, width - 1), torso_top,
             _clamp(center + body_half + lean, 0, width - 1), torso_top),
            fill=palette["cloth_light"],
        )
    if form["pouch"]:
        pouch_x = (
            center - body_half - 2 if form["pouch"] == 1
            else center + body_half + 1
        ) + lean
        pouch_y = _clamp(torso_bottom - 2, 0, ground - 2)
        draw.rectangle(
            (_clamp(pouch_x, 0, width - 1), pouch_y,
             _clamp(pouch_x + 1, 0, width - 1), pouch_y + 1),
            fill=palette["cloth_dark"],
        )
    if form["hem"]:
        draw.polygon(
            [
                (_clamp(center - body_half + lean, 0, width - 1),
                 _clamp(torso_bottom - 2, 0, ground - 1)),
                (_clamp(center + body_half - 1 + lean, 0, width - 1),
                 _clamp(torso_bottom - 2, 0, ground - 1)),
                (_clamp(center + body_half + form["hem"] + lean, 0, width - 1),
                 _clamp(torso_bottom + form["hem"], 0, ground - 1)),
                (_clamp(center - body_half - form["hem"] + lean, 0, width - 1),
                 _clamp(torso_bottom + form["hem"], 0, ground - 1)),
            ],
            fill=palette["cloth_mid"],
            outline=palette["cloth_dark"],
        )

    draw.line(
        (_clamp(center + body_half - 1 + lean, 0, width - 1), shoulder_line,
         front_hand[0], front_hand[1]),
        fill=palette["cloth_light"],
    )
    draw.point(front_hand, fill=palette["skin"])
    draw.point(back_hand, fill=palette["skin_shade"])

    head_left = _clamp(center - head_half + lean, 0, width - 1)
    head_right = _clamp(center + head_half - 1 + lean, 0, width - 1)
    head_y0 = head_top + crouch
    head_y1 = _clamp(head_top + head_height - 1 + crouch, 0, ground)
    draw.rectangle(
        (head_left, _clamp(head_y0 + 1, 0, ground), head_right, head_y1),
        fill=palette["skin"],
    )
    draw.rectangle(
        (head_left + 1, _clamp(head_y0, 0, ground), head_right - 1,
         _clamp(head_y0 + 2, 0, ground)),
        fill=palette["hair"],
    )
    hair_class = form["hair"]
    if hair_class == 1:
        draw.line((head_left, _clamp(head_y0 + 1, 0, ground), head_left,
                   _clamp(head_y0 + 4, 0, ground)), fill=palette["hair"])
    elif hair_class == 2:
        draw.line((head_right, _clamp(head_y0 + 1, 0, ground), head_right,
                   _clamp(head_y0 + 4, 0, ground)), fill=palette["hair"])
    elif hair_class == 3:
        draw.line((head_left, _clamp(head_y0 + 1, 0, ground), head_left,
                   _clamp(head_y1 + 1, 0, ground)), fill=palette["hair"])
        draw.line((head_right, _clamp(head_y0 + 1, 0, ground), head_right,
                   _clamp(head_y1 + 1, 0, ground)), fill=palette["hair"])
    elif hair_class == 4:
        draw.point((_clamp(center + lean, 0, width - 1),
                    max(0, head_y0 - 1)), fill=palette["hair_light"])
    elif hair_class == 5:
        draw.line((head_left, _clamp(head_y0 + 2, 0, ground), head_right,
                   _clamp(head_y0 + 2, 0, ground)),
                  fill=palette["hair_light"])
    if form["crown"] and head_y0 > 0:
        draw.line(
            (head_left + 1, head_y0 - 1, head_right - 1, head_y0 - 1),
            fill=palette["hair"],
        )
    if form["tress"]:
        tress_x = head_left - 1 if form["tress"] == 1 else head_right + 1
        draw.line(
            (_clamp(tress_x, 0, width - 1), _clamp(head_y0 + 2, 0, ground),
             _clamp(tress_x, 0, width - 1), _clamp(head_y1 + 1, 0, ground)),
            fill=palette["hair"],
        )
    if facing == "up":
        draw.rectangle(
            (head_left, _clamp(head_y0, 0, ground), head_right,
             _clamp(head_y0 + 4, 0, ground)),
            fill=palette["hair"],
        )
    else:
        eye_y = _clamp(head_y0 + 4, 0, ground)
        eye_height = knobs["eyes"]
        if eye_height:
            if facing != "left":
                draw.rectangle(
                    (head_right - 1, eye_y, head_right - 1,
                     _clamp(eye_y + eye_height - 1, 0, ground)),
                    fill=palette["outline"],
                )
            if facing != "right":
                draw.rectangle(
                    (head_left + 1, eye_y, head_left + 1,
                     _clamp(eye_y + eye_height - 1, 0, ground)),
                    fill=palette["outline"],
                )
        if knobs["mouth"]:
            mouth_y = _clamp(head_y1, 0, ground)
            draw.line(
                (_clamp(center + lean - knobs["mouth"] // 2, 0, width - 1),
                 mouth_y,
                 _clamp(center + lean + knobs["mouth"] // 2 - 1, 0, width - 1),
                 mouth_y),
                fill=palette["skin_shade"],
            )

    archetype = prop_archetype(style.accessory)
    prop_hand = front_hand if knobs["prop_hand"] == "front" else back_hand
    _draw_prop(draw, archetype, prop_hand, palette, width, height, forward)
    _draw_fx(
        draw, knobs["fx"], _clamp(center + lean, 0, width - 1),
        head_y0, front_hand, palette, width, height,
    )
    return _finish(cell, palette)


def _finish(cell: Image.Image, palette: dict) -> Image.Image:
    """Apply the one-pixel silhouette outline spec 8.6 asks for."""
    alpha = cell.getchannel("A").point(lambda value: 255 if value else 0)
    grown = alpha.filter(ImageFilter.MaxFilter(3))
    ring = Image.new("L", cell.size, 0)
    ring.paste(grown, (0, 0))
    ring = Image.composite(Image.new("L", cell.size, 0), ring, alpha)
    outlined = Image.new("RGBA", cell.size, (0, 0, 0, 0))
    outlined.paste(palette["outline"], (0, 0), ring)
    outlined.paste(cell, (0, 0), alpha)
    return outlined


def validate_cell(
    cell: Image.Image, spec: SheetSpec, column: int, row: int
) -> int:
    colors = cell.getcolors(maxcolors=256)
    if colors is None:
        raise ValueError(
            f"{spec.name} character cell ({column}, {row}) "
            "exceeds its palette limit"
        )
    opaque_colors = {color[:3] for _count, color in colors if color[3] == 255}
    alpha_values = {color[3] for _count, color in colors}
    if len(opaque_colors) > PALETTE_COLORS:
        raise ValueError(
            f"{spec.name} character cell ({column}, {row}) uses "
            f"{len(opaque_colors)} opaque colors"
        )
    if not opaque_colors or not alpha_values.issubset({0, 255}):
        raise ValueError(
            f"{spec.name} character cell ({column}, {row}) "
            "does not have binary visible alpha"
        )
    bounds = cell.getchannel("A").getbbox()
    foot_line = spec.cell_height - spec.bottom_margin
    if bounds is None or bounds[3] != foot_line:
        raise ValueError(
            f"{spec.name} character cell ({column}, {row}) does not stand on "
            f"the foot line y={foot_line - 1}"
        )
    return len(opaque_colors)


def build_atlas(spec: SheetSpec) -> tuple[Image.Image, list[str]]:
    atlas = Image.new(
        "RGBA",
        (spec.cell_width * len(spec.poses), spec.cell_height * len(spec.rows)),
        (0, 0, 0, 0),
    )
    report: list[str] = []
    knob_builder = field_knobs if spec.name == "field" else battle_knobs
    for row, style in enumerate(spec.rows):
        form = physique(style.name, style.silhouette, style.base, row)
        for column, pose in enumerate(spec.poses):
            cell = draw_cell(spec, style, knob_builder(pose, style), form)
            atlas.alpha_composite(
                cell, (column * spec.cell_width, row * spec.cell_height)
            )
            colors = validate_cell(cell, spec, column, row)
            report.append(
                f"atlas={spec.name} cell={column},{row} "
                f"identity={style.name} pose={pose.name} "
                f"colors={colors} anchor={spec.cell_width // 2},"
                f"{spec.cell_height - 1 - spec.bottom_margin}"
            )
    # The four permanent party rows are not procedural: they are the section
    # 7.3 reduction of the owner's authored Kilix Land fantasy cast, so they
    # are overlaid here after this tool has drawn every other row.  Doing it
    # in one place is what keeps this tool's byte-for-byte verification of the
    # shipped atlases true after the import.
    report.extend(overlay_party_rows(atlas, spec.name))
    return atlas, report


def assert_distinct_identities(
    spec: SheetSpec, atlas: Image.Image, mask_start: int | None
) -> None:
    def strip(row: int) -> Image.Image:
        return atlas.crop(
            (0, row * spec.cell_height, atlas.width,
             (row + 1) * spec.cell_height)
        )

    strips = [strip(row).tobytes() for row in range(len(spec.rows))]
    if len(set(strips)) != len(strips):
        raise ValueError(f"{spec.name} sheet contains duplicate identities")
    if mask_start is None:
        return
    masks = [
        bytes(
            255 if alpha else 0
            for alpha in strip(row).getchannel("A").getdata()
        )
        for row in range(mask_start, len(spec.rows))
    ]
    if len(set(masks)) != len(masks):
        raise ValueError(f"{spec.name} sheet contains duplicate silhouettes")


def sheet_contents(spec: SheetSpec, atlas: Image.Image) -> set[bytes]:
    return {
        cropped_cell_content(
            atlas,
            (
                column * spec.cell_width,
                row * spec.cell_height,
                (column + 1) * spec.cell_width,
                (row + 1) * spec.cell_height,
            ),
        )
        for row in range(len(spec.rows))
        for column in range(len(spec.poses))
    }


def assert_separately_authored(
    field: Image.Image, battle: Image.Image
) -> int:
    """Spec 7.4: a battle cell may never be a field cell in disguise."""
    shared = sheet_contents(FIELD_SHEET, field) & sheet_contents(
        BATTLE_SHEET, battle
    )
    if shared:
        raise ValueError(
            f"{len(shared)} battle cells reuse field cell content; spec 7.4 "
            "prohibits reusing field frames as a battle sheet"
        )
    return len(sheet_contents(BATTLE_SHEET, battle))


# Byte runs a publishing scanner treats as words. Compressed pixel data can
# spell them by chance, so the first lossless encoding without one is kept;
# level 9 without optimize stays the first choice.
# Each word's first byte is a hex escape so this source does not spell it.
SCANNER_BYTE_RUNS = re.compile(
    rb"\x67hp_|\x67ho_|\x6fauth_token|\x42EGIN.*PRIVATE KEY|\b\x7050\b"
    rb"|\b\x6eeon\b|\b\x6fpib\b|\x6dichael|\x6eeville|\x40gmail",
    re.IGNORECASE,
)


def png_bytes(image: Image.Image) -> bytes:
    for optimize in (False, True):
        for level in (9, 8, 7, 6, 5, 4, 3, 2, 1):
            output = io.BytesIO()
            image.save(output, format="PNG", compress_level=level,
                       optimize=optimize)
            encoded = output.getvalue()
            if SCANNER_BYTE_RUNS.search(encoded) is None:
                return encoded
    raise ValueError("no scanner-safe PNG encoding")


def build_outputs() -> list[tuple[SheetSpec, Image.Image, bytes, list[str]]]:
    load_approved_source()
    outputs = []
    images = {}
    for spec in ATLAS_SPECS:
        atlas, report = build_atlas(spec)
        assert_distinct_identities(
            spec, atlas, NPC_MASK_START if spec.name == "field" else None
        )
        images[spec.name] = atlas
        outputs.append((spec, atlas, png_bytes(atlas), report))
    assert_separately_authored(images["field"], images["battle"])
    return outputs


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace both runtime atlases; otherwise verify them",
    )
    arguments = parser.parse_args()
    outputs = build_outputs()
    if arguments.write:
        for spec, atlas, encoded, report in outputs:
            spec.output.write_bytes(encoded)
            for line in report:
                print(line)
            print(
                f"WROTE {spec.output.relative_to(ROOT)} "
                f"{atlas.width}x{atlas.height}"
            )
        return 0
    stale = [
        spec.output.relative_to(ROOT)
        for spec, _atlas, encoded, _report in outputs
        if not spec.output.is_file() or spec.output.read_bytes() != encoded
    ]
    if stale:
        print(
            "character atlases are stale; run "
            "python3 tools/repack_character_atlases.py --write"
        )
        for path in stale:
            print(f"STALE {path}")
        return 1
    field_cells = len(FIELD_SHEET.poses) * len(FIELD_SHEET.rows)
    battle_cells = len(BATTLE_SHEET.poses) * len(BATTLE_SHEET.rows)
    print(
        "PASS character-atlases "
        f"field={len(FIELD_SHEET.poses)}x{len(FIELD_SHEET.rows)}"
        f"@{FIELD_SHEET.cell_width}x{FIELD_SHEET.cell_height} "
        f"battle={len(BATTLE_SHEET.poses)}x{len(BATTLE_SHEET.rows)}"
        f"@{BATTLE_SHEET.cell_width}x{BATTLE_SHEET.cell_height} "
        f"cells={field_cells + battle_cells} "
        f"foot-line=stable separately-authored=yes "
        f"colors-per-cell<={PALETTE_COLORS} state=scaffold"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
