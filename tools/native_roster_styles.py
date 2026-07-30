#!/usr/bin/env python3
"""Deterministic native-pixel identity variants for the complete roster."""

from __future__ import annotations

import colorsys
from dataclasses import dataclass

from PIL import Image, ImageDraw


@dataclass(frozen=True)
class RosterStyle:
    name: str
    base: int
    hue_shift: int
    saturation_percent: int
    value_percent: int
    accent: tuple[int, int, int]
    highlight: tuple[int, int, int]
    accessory: str
    silhouette: str = ""


ROSTER_STYLES = (
    RosterStyle("arden", 0, 0, 100, 100, (70, 190, 166), (220, 239, 224), ""),
    RosterStyle("mira", 1, 0, 100, 100, (89, 116, 222), (244, 112, 113), ""),
    RosterStyle("sol", 2, 0, 100, 100, (224, 214, 160), (109, 175, 132), ""),
    RosterStyle("tamsin", 3, 0, 100, 100, (205, 145, 70), (68, 169, 161), ""),
    RosterStyle("nyra", 0, 18, 112, 96, (217, 82, 105), (255, 205, 112), "scarf"),
    RosterStyle("ilex", 3, -30, 108, 94, (88, 210, 154), (198, 255, 223), "crystal"),
    RosterStyle("oru", 2, 35, 92, 92, (151, 104, 202), (241, 220, 144), "book"),
    RosterStyle("fen", 0, -18, 82, 92, (111, 169, 126), (220, 230, 185), "listener"),
    RosterStyle("kiva", 0, 92, 118, 104, (83, 176, 230), (238, 244, 255), "wing"),
    RosterStyle("rue", 1, -44, 86, 104, (232, 157, 83), (255, 229, 162), "measure"),
    RosterStyle("ione", 2, 72, 88, 98, (198, 113, 192), (245, 222, 194), "leaves"),
    RosterStyle("edda", 3, 16, 92, 88, (196, 74, 68), (238, 192, 91), "captain"),
    RosterStyle("cairn", 1, 112, 70, 116, (102, 239, 211), (226, 255, 244), "cairn"),
    RosterStyle("mayor-pell", 0, 45, 76, 104, (178, 118, 73), (246, 211, 140), "mayor"),
    RosterStyle("neral-quoin", 3, -64, 96, 98, (73, 159, 218), (240, 187, 91), "surveyor"),
    RosterStyle(
        "mira-stormwritten", 1, 28, 126, 118,
        (115, 221, 255), (245, 244, 255), "storm",
    ),
)

ROSTER_LABELS = tuple(style.name for style in ROSTER_STYLES[:15])
_ROSTER_PORTRAIT_SOURCE_COLUMNS = (
    0, 2, 1, 3, 0, 3, 1, 0, 0, 2, 1, 3, 2, 0, 3,
)

REUSABLE_NPC_DEFINITIONS = (
    # Twenty-four civilians: region, age/build, and trade stay readable at
    # native field scale through a distinct base, silhouette, and carried prop.
    ("lumen-child", "ribbon", "small"),
    ("lumen-elder", "cane", "stooped"),
    ("lumen-trader", "basket", "round"),
    ("lumen-glassmender", "wrench", "apron"),
    ("archive-reader", "book", "robed"),
    ("archive-courier", "satchel", "slender"),
    ("bracken-ferrier", "rope", "broad"),
    ("bracken-reedworker", "rake", "apron"),
    ("sable-sailor", "lantern", "broad"),
    ("sable-chandler", "crate", "round"),
    ("meridian-cook", "ladle", "apron"),
    ("meridian-petitioner", "scroll", "slender"),
    ("mosswake-farmer", "basket", "stooped"),
    ("mosswake-herder", "staff", "tall"),
    ("orrery-student", "book", "small"),
    ("orrery-kitewright", "kite", "slender"),
    ("orchard-gardener", "shears", "round"),
    ("orchard-patient", "shawl", "small"),
    ("bellweather-smith", "hammer", "broad"),
    ("bellweather-ringer", "bell", "tall"),
    ("emberstep-potter", "pot", "apron"),
    ("emberstep-carrier", "pack", "broad"),
    ("march-traveler", "satchel", "tall"),
    ("roadside-parent", "shawl", "round"),
    # Eight civic silhouettes.
    ("civic-keeper", "staff", "robed"),
    ("civic-surveyor", "goggles", "slender"),
    ("civic-clerk", "quill", "robed"),
    ("civic-mayoral-aide", "ledger", "round"),
    ("civic-quartermaster", "crate", "broad"),
    ("civic-lockkeeper", "wrench", "stooped"),
    ("civic-medic", "vial", "slender"),
    ("civic-route-witness", "scroll", "tall"),
    # Eight hostile or controlled field silhouettes.
    ("hostile-survey-enforcer", "spear", "armored"),
    ("hostile-controlled-surveyor", "mask", "slender"),
    ("hostile-atlas-warden", "shield", "armored"),
    ("hostile-blank-ink-courier", "pack", "hooded"),
    ("hostile-route-seizer", "baton", "broad"),
    ("hostile-masked-reader", "book", "hooded"),
    ("hostile-press-guard", "hammer", "armored"),
    ("hostile-glass-thrall", "crystal", "tall"),
)

NAMED_NPC_DEFINITIONS = (
    ("keeper-sen", "staff", "robed"),
    ("mallow", "basket", "round"),
    ("steel", "hammer", "broad"),
    ("surveyor-aven", "goggles", "broad"),
    ("lockkeeper-brin", "wrench", "stooped"),
    ("healer-sio", "vial", "robed"),
    ("bellkeeper-vey", "bell", "tall"),
    ("clerk-aris", "quill", "slender"),
    ("rootspeaker-loam", "staff", "hooded"),
    ("reader-nemi", "kite", "robed"),
    ("graftkeeper-iri", "shears", "tall"),
    ("kilnmaster-hesh", "tongs", "broad"),
)

_NPC_ACCENTS = (
    (202, 92, 83), (224, 162, 72), (100, 171, 115), (62, 161, 188),
    (111, 111, 194), (179, 99, 182), (215, 113, 145), (151, 126, 83),
    (77, 180, 157), (196, 126, 65), (103, 148, 211), (185, 91, 94),
)
_NPC_HIGHLIGHTS = (
    (250, 220, 166), (238, 238, 205), (191, 235, 190), (181, 224, 239),
    (211, 203, 248), (239, 196, 231), (250, 205, 215), (231, 211, 172),
)


def _npc_styles(
    definitions: tuple[tuple[str, str, str], ...],
    seed: int,
) -> tuple[RosterStyle, ...]:
    styles = []
    for index, (name, accessory, silhouette) in enumerate(definitions):
        identity = seed + index
        styles.append(
            RosterStyle(
                name=name,
                base=identity % 4,
                hue_shift=((identity * 37 + 19) % 181) - 90,
                saturation_percent=78 + (identity * 11) % 43,
                value_percent=84 + (identity * 7) % 29,
                accent=_NPC_ACCENTS[identity % len(_NPC_ACCENTS)],
                highlight=_NPC_HIGHLIGHTS[
                    (identity * 3) % len(_NPC_HIGHLIGHTS)
                ],
                accessory=accessory,
                silhouette=silhouette,
            )
        )
    return tuple(styles)


REUSABLE_NPC_STYLES = _npc_styles(REUSABLE_NPC_DEFINITIONS, 17)
NAMED_NPC_STYLES = _npc_styles(NAMED_NPC_DEFINITIONS, 71)
REUSABLE_NPC_LABELS = tuple(
    style.name for style in REUSABLE_NPC_STYLES
)
NAMED_NPC_LABELS = tuple(style.name for style in NAMED_NPC_STYLES)
FIELD_STYLES = (
    ROSTER_STYLES + REUSABLE_NPC_STYLES + NAMED_NPC_STYLES
)
FIELD_LABELS = tuple(style.name for style in FIELD_STYLES)
CHARACTER_SOURCE_ROWS = tuple(style.base for style in FIELD_STYLES)
PORTRAIT_STYLES = ROSTER_STYLES[:15] + NAMED_NPC_STYLES
PORTRAIT_LABELS = tuple(style.name for style in PORTRAIT_STYLES)
PORTRAIT_SOURCE_COLUMNS = (
    _ROSTER_PORTRAIT_SOURCE_COLUMNS
    + tuple(style.base for style in NAMED_NPC_STYLES)
)
PORTRAIT_SOURCE_ROWS = (0, 1, 0, 1)


def recolor(image: Image.Image, style: RosterStyle) -> Image.Image:
    if (
        style.hue_shift == 0
        and style.saturation_percent == 100
        and style.value_percent == 100
    ):
        return image.copy()
    result = Image.new("RGBA", image.size, (0, 0, 0, 0))
    source = image.convert("RGBA")
    for y in range(source.height):
        for x in range(source.width):
            red, green, blue, alpha = source.getpixel((x, y))
            if alpha == 0:
                continue
            hue, saturation, value = colorsys.rgb_to_hsv(
                red / 255.0, green / 255.0, blue / 255.0
            )
            if saturation >= 0.16:
                hue = (hue + style.hue_shift / 255.0) % 1.0
                saturation = min(
                    1.0,
                    saturation * style.saturation_percent / 100.0,
                )
            value = min(1.0, value * style.value_percent / 100.0)
            shifted = colorsys.hsv_to_rgb(hue, saturation, value)
            result.putpixel(
                (x, y),
                (
                    round(shifted[0] * 255.0),
                    round(shifted[1] * 255.0),
                    round(shifted[2] * 255.0),
                    alpha,
                ),
            )
    return result


def _sprite_point(
    width: int, height: int, x: int, y: int
) -> tuple[int, int]:
    base_height = 24 if height <= 24 else 32
    return (
        max(0, min(width - 1, round(x * width / 16))),
        max(0, min(height - 1, round(y * height / base_height))),
    )


def decorate_sprite(
    image: Image.Image, style: RosterStyle
) -> Image.Image:
    if not style.accessory and not style.silhouette:
        return image.copy()
    result = image.copy()
    draw = ImageDraw.Draw(result)
    width, height = result.size
    point = lambda x, y: _sprite_point(width, height, x, y)
    accent = style.accent + (255,)
    highlight = style.highlight + (255,)
    bounds = result.getchannel("A").getbbox()
    if bounds is None:
        return result
    left, top, right, bottom = bounds
    center = (left + right - 1) // 2
    scale = 1 if width <= 16 else 2
    if style.silhouette == "small":
        draw.rectangle(
            (max(0, left - scale), top + 8 * scale,
             min(width - 1, right), bottom - 2 * scale),
            outline=accent,
        )
        draw.line(
            (center - 2 * scale, top + 2 * scale,
             center + 2 * scale, top + 2 * scale),
            fill=highlight,
        )
    elif style.silhouette == "stooped":
        draw.line(
            (max(0, left - 2 * scale), top + 7 * scale,
             center, top + 5 * scale),
            fill=accent,
            width=scale,
        )
    elif style.silhouette == "round":
        draw.ellipse(
            (max(0, left - 2 * scale), top + 7 * scale,
             min(width - 1, right + 2 * scale), bottom - 2 * scale),
            outline=accent,
            width=scale,
        )
    elif style.silhouette == "broad":
        draw.line(
            (max(0, left - 2 * scale), top + 7 * scale,
             min(width - 1, right + 2 * scale), top + 7 * scale),
            fill=accent,
            width=2 * scale,
        )
    elif style.silhouette == "tall":
        draw.polygon(
            [
                (center, max(0, top - 3 * scale)),
                (center - 3 * scale, top + 2 * scale),
                (center + 3 * scale, top + 2 * scale),
            ],
            fill=accent,
        )
    elif style.silhouette == "slender":
        draw.line(
            (center, top + 7 * scale, center, bottom - scale),
            fill=highlight,
            width=scale,
        )
    elif style.silhouette == "robed":
        draw.polygon(
            [
                (center, top + 7 * scale),
                (max(0, left - scale), bottom - scale),
                (min(width - 1, right + scale), bottom - scale),
            ],
            outline=accent,
        )
    elif style.silhouette == "armored":
        draw.rectangle(
            (max(0, left - 2 * scale), top + 5 * scale,
             min(width - 1, left + 2 * scale), top + 9 * scale),
            fill=accent,
        )
        draw.rectangle(
            (max(0, right - 3 * scale), top + 5 * scale,
             min(width - 1, right + scale), top + 9 * scale),
            fill=accent,
        )
    elif style.silhouette == "hooded":
        draw.arc(
            (center - 5 * scale, max(0, top - 2 * scale),
             center + 5 * scale, top + 8 * scale),
            180,
            360,
            fill=accent,
            width=2 * scale,
        )
    elif style.silhouette == "apron":
        draw.polygon(
            [point(5, 10), point(11, 10), point(12, 20), point(4, 20)],
            outline=highlight,
        )
    if style.accessory == "scarf":
        draw.line([point(5, 8), point(2, 11), point(1, 14)], fill=accent)
        draw.point(point(2, 12), fill=highlight)
    elif style.accessory == "crystal":
        draw.polygon(
            [point(3, 9), point(1, 6), point(5, 8)], fill=accent
        )
        draw.polygon(
            [point(12, 9), point(14, 6), point(10, 8)], fill=highlight
        )
    elif style.accessory == "book":
        draw.rectangle([point(10, 13), point(14, 18)], fill=accent)
        draw.line([point(12, 13), point(12, 18)], fill=highlight)
    elif style.accessory == "listener":
        draw.arc([point(3, 4), point(12, 11)], 180, 360, fill=accent)
        draw.point(point(3, 9), fill=highlight)
        draw.point(point(12, 9), fill=highlight)
    elif style.accessory == "wing":
        draw.line([point(11, 7), point(15, 10), point(12, 14)], fill=accent)
        draw.line([point(12, 8), point(15, 9)], fill=highlight)
    elif style.accessory == "measure":
        draw.line(
            [(center - 3 * scale, top + 2 * scale),
             (center + 3 * scale, top + 2 * scale)],
            fill=accent,
        )
        draw.line([point(12, 10), point(14, 19)], fill=highlight)
        draw.point(point(13, 13), fill=accent)
        draw.point(point(13, 16), fill=accent)
    elif style.accessory == "leaves":
        draw.polygon(
            [
                (center - 2 * scale, top + 2 * scale),
                (center - 3 * scale, max(0, top - 2 * scale)),
                (center, top + scale),
            ],
            fill=accent,
        )
        draw.polygon(
            [
                (center + scale, top + 2 * scale),
                (center + 3 * scale, max(0, top - scale)),
                (center + 2 * scale, top + 3 * scale),
            ],
            fill=highlight,
        )
    elif style.accessory == "captain":
        draw.line([point(3, 10), point(7, 13)], fill=highlight)
        draw.line([point(12, 10), point(8, 13)], fill=highlight)
        draw.line([point(5, 12), point(11, 19)], fill=accent)
    elif style.accessory == "cairn":
        draw.line(
            (
                center - 2 * scale,
                top + 2 * scale,
                center - 3 * scale,
                max(0, top - 2 * scale),
            ),
            fill=accent,
        )
        draw.line(
            (
                center + 2 * scale,
                top + 2 * scale,
                center + 3 * scale,
                max(0, top - 2 * scale),
            ),
            fill=accent,
        )
        draw.point(
            (max(0, left - scale), max(0, top - scale)),
            fill=highlight,
        )
        draw.point(
            (min(width - 1, right), max(0, top - scale)),
            fill=highlight,
        )
    elif style.accessory == "mayor":
        draw.line([point(4, 11), point(11, 18)], fill=accent)
        draw.ellipse(
            [point(9, 14), point(11, 16)],
            fill=highlight,
        )
    elif style.accessory == "surveyor":
        eye_y = top + 3 * scale
        draw.line(
            (center - 4 * scale, eye_y,
             center + 4 * scale, eye_y),
            fill=highlight,
        )
        draw.rectangle(
            (center - 4 * scale, eye_y - scale,
             center - scale, eye_y + scale),
            fill=accent,
        )
        draw.rectangle(
            (center + scale, eye_y - scale,
             center + 4 * scale, eye_y + scale),
            fill=accent,
        )
        draw.line([point(14, 10), point(14, 21)], fill=highlight)
    elif style.accessory == "storm":
        draw.point(point(2, 4), fill=accent)
        draw.point(point(13, 2), fill=highlight)
        draw.point(point(14, 11), fill=accent)
        draw.line([point(3, 18), point(1, 13), point(4, 10)], fill=highlight)
    elif style.accessory == "ribbon":
        draw.line([point(4, 5), point(1, 8)], fill=accent, width=scale)
        draw.line([point(4, 5), point(7, 8)], fill=highlight, width=scale)
    elif style.accessory == "cane":
        draw.line([point(13, 9), point(14, 21)], fill=highlight, width=scale)
        draw.arc([point(10, 7), point(14, 11)], 190, 350, fill=accent)
    elif style.accessory == "basket":
        draw.rectangle([point(1, 13), point(5, 19)], fill=accent)
        draw.arc([point(1, 10), point(5, 16)], 180, 360, fill=highlight)
    elif style.accessory == "wrench":
        draw.line([point(13, 9), point(10, 20)], fill=highlight, width=scale)
        draw.arc([point(11, 7), point(15, 11)], 30, 330, fill=accent)
    elif style.accessory == "satchel":
        draw.line([point(4, 8), point(12, 18)], fill=highlight, width=scale)
        draw.rectangle([point(10, 16), point(14, 21)], fill=accent)
    elif style.accessory == "rope":
        draw.arc([point(0, 11), point(7, 20)], 0, 360, fill=accent)
        draw.arc([point(2, 13), point(5, 18)], 0, 360, fill=highlight)
    elif style.accessory == "rake":
        draw.line([point(13, 5), point(11, 21)], fill=highlight, width=scale)
        draw.line([point(9, 6), point(15, 6)], fill=accent, width=scale)
    elif style.accessory == "lantern":
        draw.rectangle([point(11, 12), point(15, 18)], fill=accent)
        draw.rectangle([point(12, 13), point(14, 16)], fill=highlight)
    elif style.accessory == "crate":
        draw.rectangle([point(0, 14), point(6, 21)], outline=accent, width=scale)
        draw.line([point(0, 14), point(6, 21)], fill=highlight, width=scale)
    elif style.accessory == "ladle":
        draw.line([point(13, 7), point(11, 19)], fill=highlight, width=scale)
        draw.ellipse([point(9, 18), point(13, 22)], fill=accent)
    elif style.accessory == "scroll":
        draw.rectangle([point(10, 12), point(15, 19)], fill=highlight)
        draw.line([point(10, 13), point(15, 13)], fill=accent)
        draw.line([point(10, 18), point(15, 18)], fill=accent)
    elif style.accessory == "staff":
        draw.line([point(14, 4), point(13, 22)], fill=highlight, width=scale)
        draw.ellipse([point(12, 2), point(15, 6)], fill=accent)
    elif style.accessory == "kite":
        draw.polygon(
            [point(13, 4), point(15, 8), point(13, 12), point(11, 8)],
            fill=accent,
        )
        draw.line([point(13, 12), point(10, 21)], fill=highlight)
    elif style.accessory == "shears":
        draw.line([point(10, 13), point(15, 20)], fill=highlight, width=scale)
        draw.line([point(15, 13), point(10, 20)], fill=accent, width=scale)
    elif style.accessory == "shawl":
        draw.arc([point(2, 7), point(14, 17)], 0, 180, fill=accent, width=scale)
        draw.line([point(3, 11), point(8, 18), point(13, 11)], fill=highlight)
    elif style.accessory == "hammer":
        draw.line([point(12, 8), point(10, 21)], fill=highlight, width=scale)
        draw.rectangle([point(9, 6), point(15, 10)], fill=accent)
    elif style.accessory == "bell":
        draw.polygon(
            [point(11, 13), point(14, 13), point(15, 19), point(10, 19)],
            fill=accent,
        )
        draw.point(point(12, 20), fill=highlight)
    elif style.accessory == "pot":
        draw.ellipse([point(0, 14), point(6, 21)], fill=accent)
        draw.line([point(1, 15), point(5, 15)], fill=highlight)
    elif style.accessory == "pack":
        draw.rectangle([point(0, 8), point(5, 19)], fill=accent)
        draw.line([point(1, 10), point(4, 17)], fill=highlight)
    elif style.accessory == "goggles":
        draw.rectangle([point(3, 5), point(7, 8)], outline=accent, width=scale)
        draw.rectangle([point(9, 5), point(13, 8)], outline=highlight, width=scale)
        draw.line([point(7, 6), point(9, 6)], fill=accent)
    elif style.accessory == "quill":
        draw.line([point(11, 8), point(15, 20)], fill=highlight, width=scale)
        draw.line([point(13, 8), point(15, 8)], fill=accent)
    elif style.accessory == "ledger":
        draw.rectangle([point(9, 12), point(15, 20)], fill=accent)
        draw.line([point(12, 12), point(12, 20)], fill=highlight)
    elif style.accessory == "vial":
        draw.rectangle([point(12, 14), point(15, 20)], fill=accent)
        draw.point(point(13, 16), fill=highlight)
    elif style.accessory == "spear":
        draw.line([point(14, 1), point(11, 22)], fill=highlight, width=scale)
        draw.polygon([point(14, 1), point(11, 5), point(15, 5)], fill=accent)
    elif style.accessory == "mask":
        draw.rectangle([point(4, 4), point(12, 9)], fill=accent)
        draw.point(point(6, 6), fill=highlight)
        draw.point(point(10, 6), fill=highlight)
    elif style.accessory == "shield":
        draw.polygon(
            [point(0, 10), point(6, 10), point(5, 19), point(3, 22), point(1, 19)],
            fill=accent,
        )
        draw.line([point(3, 12), point(3, 19)], fill=highlight)
    elif style.accessory == "baton":
        draw.line([point(13, 7), point(10, 20)], fill=accent, width=2 * scale)
        draw.point(point(13, 7), fill=highlight)
    elif style.accessory == "tongs":
        draw.line([point(10, 10), point(14, 22)], fill=accent, width=scale)
        draw.line([point(15, 10), point(14, 22)], fill=highlight, width=scale)
    return result


def decorate_portrait(
    image: Image.Image, style: RosterStyle
) -> Image.Image:
    if not style.accessory:
        return image.copy()
    result = image.copy()
    draw = ImageDraw.Draw(result)
    accent = style.accent + (255,)
    highlight = style.highlight + (255,)
    if style.accessory == "scarf":
        draw.line([(5, 27), (11, 32), (3, 36)], fill=accent, width=3)
    elif style.accessory == "crystal":
        draw.polygon([(2, 19), (7, 8), (11, 21)], fill=accent)
        draw.polygon([(31, 18), (36, 7), (38, 21)], fill=highlight)
    elif style.accessory == "book":
        draw.rectangle((27, 26, 37, 38), fill=accent)
        draw.line((32, 26, 32, 38), fill=highlight, width=1)
    elif style.accessory == "listener":
        draw.arc((7, 3, 33, 25), 180, 360, fill=accent, width=2)
        draw.ellipse((5, 17, 9, 23), fill=highlight)
        draw.ellipse((31, 17, 35, 23), fill=highlight)
    elif style.accessory == "wing":
        draw.polygon([(29, 8), (39, 13), (31, 18)], fill=accent)
        draw.line((30, 11, 38, 13), fill=highlight, width=2)
    elif style.accessory == "measure":
        draw.line((9, 8, 30, 8), fill=accent, width=2)
        draw.line((34, 15, 36, 35), fill=highlight, width=2)
        for y in (19, 24, 29):
            draw.line((32, y, 36, y), fill=accent)
    elif style.accessory == "leaves":
        draw.polygon([(10, 9), (7, 0), (15, 7)], fill=accent)
        draw.polygon([(25, 8), (32, 1), (29, 11)], fill=highlight)
    elif style.accessory == "captain":
        draw.line((4, 27, 12, 23), fill=highlight, width=3)
        draw.line((35, 27, 28, 23), fill=highlight, width=3)
        draw.line((8, 24, 29, 38), fill=accent, width=3)
    elif style.accessory == "cairn":
        draw.line((11, 9, 8, 0), fill=accent, width=2)
        draw.line((27, 9, 31, 0), fill=accent, width=2)
        draw.point((5, 6), fill=highlight)
        draw.point((34, 5), fill=highlight)
    elif style.accessory == "mayor":
        draw.line((7, 27, 30, 38), fill=accent, width=3)
        draw.ellipse((24, 29, 29, 34), fill=highlight)
    elif style.accessory == "surveyor":
        draw.rectangle((8, 11, 17, 16), outline=accent, width=2)
        draw.rectangle((22, 11, 31, 16), outline=accent, width=2)
        draw.line((17, 13, 22, 13), fill=highlight, width=2)
        draw.line((35, 18, 37, 38), fill=highlight, width=2)
    elif style.accessory == "storm":
        draw.point((4, 4), fill=accent)
        draw.point((34, 2), fill=highlight)
        draw.line((2, 30, 7, 23, 3, 18), fill=highlight, width=2)
        draw.line((34, 20, 38, 14, 35, 9), fill=accent, width=2)
    else:
        # NPC props remain deliberately compact in portraits: their field
        # silhouette carries the full tool, while this signed color tab keeps
        # the same identity readable beside dialogue.
        code = sum(ord(character) for character in style.accessory)
        side = 2 if code % 2 == 0 else 31
        draw.rectangle((side, 27, side + 6, 37), fill=accent)
        draw.line((side + 1, 29, side + 5, 35), fill=highlight, width=2)
    return result


def decorate_portrait_expression(
    image: Image.Image, style: RosterStyle, expression: int
) -> Image.Image:
    """Add native-pixel concern, resolve, and injured expression reads."""
    result = image.copy()
    if expression <= 0:
        return result
    draw = ImageDraw.Draw(result)
    accent = style.accent + (255,)
    highlight = style.highlight + (255,)
    shadow = (45, 35, 52, 255)
    if expression == 1:
        draw.line((12, 13, 17, 15), fill=shadow, width=2)
        draw.line((23, 15, 28, 13), fill=shadow, width=2)
        draw.line((17, 29, 20, 28, 23, 29), fill=highlight, width=1)
    elif expression == 2:
        draw.line((12, 15, 17, 13), fill=shadow, width=2)
        draw.line((23, 13, 28, 15), fill=shadow, width=2)
        draw.line((16, 28, 24, 28), fill=accent, width=2)
    else:
        draw.line((10, 12, 18, 18), fill=highlight, width=2)
        draw.line((11, 12, 19, 18), fill=accent, width=1)
        draw.line((24, 14, 28, 16), fill=shadow, width=2)
        draw.line((17, 30, 23, 31), fill=shadow, width=1)
    return result
