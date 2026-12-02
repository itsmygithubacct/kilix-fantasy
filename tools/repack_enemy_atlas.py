#!/usr/bin/env python3
"""Build the original native enemy and boss presentation atlas."""

from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path

from PIL import Image, ImageDraw

from import_kilix_land_cast import overlay_enemy_identities
from native_enemy_catalog import (
    BOSS_VISUAL_COUNT,
    BOSS_VISUAL_START,
    CELL_HEIGHT,
    CELL_WIDTH,
    ENEMY_FAMILY_COUNT,
    ENEMY_RECORD_COUNT,
    FALLBACK_VISUAL,
    GRID_COLUMNS,
    GRID_ROWS,
    POSE_COUNT,
    ROOT,
    VISUAL_IDENTITY_COUNT,
    family_rows,
    load_documents,
    pose_cell,
    validate_campaign_sprite_rows,
    visual_labels,
)


SOURCE = ROOT / "assets/graphics/source/enemies-transparent-source.png"
OUTPUT = ROOT / "assets/graphics/atlases/enemies.png"
SOURCE_SIZE = (1023, 1539)
SOURCE_SHA256 = (
    "a1be2e9352c1ee2407959e96b4dbb60543d944801a5f056e7cb08c5b0eb8d8a4"
)

POSE_LABELS = ("idle", "action", "hurt-or-defeated")
OUTLINE = (18, 17, 28, 255)
PALE = (238, 232, 196, 255)
PALE_DARK = (151, 145, 126, 255)

PALETTES = (
    ((76, 155, 104, 255), (134, 202, 124, 255), (224, 208, 122, 255)),
    ((64, 121, 164, 255), (91, 183, 204, 255), (197, 235, 220, 255)),
    ((127, 74, 118, 255), (196, 103, 143, 255), (242, 181, 154, 255)),
    ((137, 93, 56, 255), (195, 144, 72, 255), (240, 206, 126, 255)),
    ((72, 88, 128, 255), (111, 139, 176, 255), (193, 215, 220, 255)),
    ((120, 57, 48, 255), (194, 83, 55, 255), (242, 164, 92, 255)),
    ((65, 111, 90, 255), (79, 164, 139, 255), (174, 221, 161, 255)),
    ((91, 68, 132, 255), (147, 102, 183, 255), (213, 174, 226, 255)),
    ((112, 104, 72, 255), (170, 156, 92, 255), (229, 217, 142, 255)),
)


class LegacyEnemyDraw(ImageDraw.ImageDraw):
    """Order the old scaffold's ten inverted rectangles explicitly.

    Recent Pillow versions reject them. Ordering retains the original arm
    and body shapes without dropping short or narrow silhouettes.
    """

    def rectangle(self, xy, fill=None, outline=None, width=1):
        x0, y0, x1, y1 = xy
        bounds = (min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1))
        super().rectangle(bounds, fill=fill, outline=outline, width=width)


def load_approved_source() -> None:
    """Retain and validate the approved concept source in the art lineage."""
    encoded = SOURCE.read_bytes()
    if hashlib.sha256(encoded).hexdigest() != SOURCE_SHA256:
        raise ValueError(f"{SOURCE} does not match its approved checksum")
    with Image.open(io.BytesIO(encoded)) as loaded:
        if loaded.size != SOURCE_SIZE:
            raise ValueError(
                f"{SOURCE} is {loaded.width}x{loaded.height}; "
                f"expected {SOURCE_SIZE[0]}x{SOURCE_SIZE[1]}"
            )


def archetype(name: str, family: int) -> int:
    value = name.casefold()
    # The opening armored jelly keeps the knight silhouette it was drawn with
    # before its rename; "jelly" alone would select the floating-eye group.
    if "knight" in value:
        return 9
    groups = (
        (
            1,
            ("moth", "wing", "crow", "rook", "kite", "ray", "heron"),
        ),
        (
            2,
            (
                "wolf", "hound", "jackal", "doe", "stag", "boar",
                "grazer", "tortoise", "raptor",
            ),
        ),
        (
            3,
            ("wisp", "echo", "shade", "wraith", "choir", "gloss"),
        ),
        (
            4,
            (
                "golem", "husk", "sentinel", "bailiff", "clerk",
                "authority", "warden", "gear", "census", "mechanism",
            ),
        ),
        (5, ("eye", "lantern", "beacon", "jelly", "loom", "seal")),
        (
            7,
            (
                "crab", "beetle", "scarab", "tick", "barnacle",
                "shellback", "clapper",
            ),
        ),
        (
            6,
            (
                "worm", "eel", "newt", "salamander", "coil", "tail",
                "strider", "skater",
            ),
        ),
        (8, ("root", "briar", "spore", "bloom", "orchard", "burrow")),
        (
            9,
            (
                "hand", "knight", "raider", "husk", "margin",
                "needleling", "surveyor",
            ),
        ),
    )
    for selected, words in groups:
        if any(word in value for word in words):
            return selected
    return family % 10


def dimensions(identity: int, boss: bool) -> tuple[int, int]:
    if boss:
        return 66 + identity * 7 % 29, 75 + identity * 11 % 36
    return 22 + identity * 13 % 49, 22 + identity * 17 % 57


def mirrored_polygon(
    points: list[tuple[int, int]], center: int
) -> list[tuple[int, int]]:
    return points + [(center * 2 - x, y) for x, y in reversed(points)]


def draw_ordinary(
    draw: ImageDraw.ImageDraw,
    identity: int,
    name: str,
    family: int,
    pose: int,
) -> None:
    width, height = dimensions(identity, False)
    left = (CELL_WIDTH - width) // 2
    right = left + width - 1
    bottom = CELL_HEIGHT - 2
    top = bottom - height + 1
    center = (left + right) // 2
    shift = 3 if pose == 1 else 0
    base, mid, light = PALETTES[(family + identity) % len(PALETTES)]
    kind = archetype(name, family)
    if pose == 2:
        draw.ellipse(
            (left, bottom - max(7, height // 5), right, bottom),
            fill=OUTLINE,
        )
        draw.rectangle(
            (
                left + 2,
                bottom - max(6, height // 5) + 2,
                right - 2,
                bottom - 2,
            ),
            fill=base,
        )
        for notch in range(2 + identity % 4):
            x = left + 4 + (notch * 11 + identity * 3) % max(5, width - 8)
            draw.line((x, bottom - 5, x + 3, bottom - 1), fill=light)
        return

    if kind == 0:
        draw.ellipse((left, top + 5, right, bottom - 2), fill=OUTLINE)
        draw.ellipse(
            (left + 2, top + 7, right - 2, bottom - 4), fill=base
        )
        draw.polygon(
            (
                (center - 7, top + 8),
                (center, top - 1),
                (center + 4 + identity % 5, top + 8),
            ),
            fill=mid,
        )
        draw.rectangle(
            (center + 2, top + 13, right - 3, top + 16 + shift),
            fill=light,
        )
    elif kind == 1:
        wing_y = top + height // 2 - (3 if pose == 1 else 0)
        draw.polygon(
            (
                (center, wing_y),
                (left, top + 3),
                (left + 4, bottom - 5),
                (center - 2, bottom - 12),
            ),
            fill=OUTLINE,
        )
        draw.polygon(
            (
                (center, wing_y),
                (right, top + 3),
                (right - 4, bottom - 5),
                (center + 2, bottom - 12),
            ),
            fill=OUTLINE,
        )
        draw.polygon(
            (
                (center - 2, wing_y),
                (left + 3, top + 7),
                (left + 7, bottom - 8),
                (center - 3, bottom - 14),
            ),
            fill=mid,
        )
        draw.polygon(
            (
                (center + 2, wing_y),
                (right - 3, top + 7),
                (right - 7, bottom - 8),
                (center + 3, bottom - 14),
            ),
            fill=mid,
        )
        draw.ellipse(
            (center - 4, top + 8, center + 4, bottom - 4), fill=base
        )
    elif kind == 2:
        body_top = top + height // 3
        draw.ellipse((left + 5, body_top, right - 6, bottom - 9), fill=OUTLINE)
        draw.ellipse(
            (left + 7, body_top + 2, right - 8, bottom - 11), fill=base
        )
        head_left = right - 13 + shift
        draw.ellipse(
            (head_left, body_top - 5, right + shift, body_top + 10),
            fill=OUTLINE,
        )
        draw.ellipse(
            (head_left + 2, body_top - 3, right - 2 + shift, body_top + 8),
            fill=mid,
        )
        for leg in (left + 12, center, right - 14):
            draw.rectangle(
                (leg, bottom - 12, leg + 3, bottom), fill=OUTLINE
            )
            draw.rectangle(
                (leg + 1, bottom - 11, leg + 2, bottom - 1), fill=light
            )
        draw.line(
            (left + 7, body_top + 3, left - 1, top + identity % 7),
            fill=OUTLINE,
            width=3,
        )
    elif kind == 3:
        points = [
            (center, top),
            (right - 3, top + height // 2),
            (center + 8, bottom - 2),
            (center, bottom - 9),
            (center - 7, bottom - 2),
            (left + 3, top + height // 2),
        ]
        draw.polygon(points, fill=OUTLINE)
        inner = [(x, y + 3) for x, y in points]
        draw.polygon(inner, fill=base)
        draw.polygon(
            (
                (center, top + 7),
                (center + 8 + shift, top + height // 2),
                (center, bottom - 15),
                (center - 5, top + height // 2),
            ),
            fill=light,
        )
    elif kind == 4:
        block = max(7, min(16, width // 4))
        draw.rectangle(
            (center - block, top, center + block, top + block), fill=OUTLINE
        )
        draw.rectangle(
            (
                center - block + 2,
                top + 2,
                center + block - 2,
                top + block - 2,
            ),
            fill=light,
        )
        draw.rectangle(
            (left + 5, top + block, right - 5, bottom - 9), fill=OUTLINE
        )
        draw.rectangle(
            (
                left + 8,
                top + block + 3,
                right - 8,
                bottom - 12,
            ),
            fill=base,
        )
        arm_y = top + block + 5
        draw.rectangle(
            (left, arm_y, left + 8, bottom - 10 + shift), fill=mid
        )
        draw.rectangle(
            (right - 8, arm_y - shift, right, bottom - 10), fill=mid
        )
        draw.rectangle(
            (left + 9, bottom - 10, center - 3, bottom), fill=OUTLINE
        )
        draw.rectangle(
            (center + 3, bottom - 10, right - 9, bottom), fill=OUTLINE
        )
    elif kind == 5:
        radius_y = max(9, height // 3)
        eye_top = top + (height - radius_y * 2) // 2
        draw.ellipse(
            (left, eye_top, right, eye_top + radius_y * 2), fill=OUTLINE
        )
        draw.ellipse(
            (left + 3, eye_top + 3, right - 3, eye_top + radius_y * 2 - 3),
            fill=mid,
        )
        iris = max(4, width // 7)
        draw.ellipse(
            (
                center - iris + shift,
                eye_top + radius_y - iris,
                center + iris + shift,
                eye_top + radius_y + iris,
            ),
            fill=light,
        )
        draw.rectangle(
            (
                center - 2 + shift,
                eye_top + radius_y - iris + 2,
                center + 2 + shift,
                eye_top + radius_y + iris - 2,
            ),
            fill=OUTLINE,
        )
        for strand in range(3 + identity % 3):
            x = left + 5 + strand * max(5, (width - 10) // 5)
            draw.line((x, eye_top + radius_y * 2 - 2, x - 3, bottom), fill=base, width=2)
    elif kind == 6:
        segments = 4 + identity % 4
        for segment in range(segments):
            span = max(8, width // segments + 4)
            x = left + segment * max(4, (width - span) // max(1, segments - 1))
            y = bottom - 7 - (segment % 2) * (5 + pose * 2)
            draw.ellipse((x, y - span, x + span, y), fill=OUTLINE)
            draw.ellipse(
                (x + 2, y - span + 2, x + span - 2, y - 2),
                fill=(base, mid, light)[segment % 3],
            )
    elif kind == 7:
        shell_top = top + height // 3
        draw.ellipse((left + 7, shell_top, right - 7, bottom - 7), fill=OUTLINE)
        draw.ellipse(
            (left + 10, shell_top + 3, right - 10, bottom - 10), fill=base
        )
        claw_y = shell_top + 3 - (pose * 4)
        draw.ellipse((left, claw_y, left + 14, claw_y + 13), fill=mid)
        draw.ellipse((right - 14, claw_y, right, claw_y + 13), fill=mid)
        for leg in range(4):
            inset = 5 + leg * 4
            draw.line(
                (left + inset, bottom - 9, left + inset - 5, bottom),
                fill=OUTLINE,
                width=2,
            )
            draw.line(
                (right - inset, bottom - 9, right - inset + 5, bottom),
                fill=OUTLINE,
                width=2,
            )
    elif kind == 8:
        draw.rectangle((center - 3, top + 8, center + 3, bottom), fill=OUTLINE)
        draw.rectangle((center - 1, top + 10, center + 1, bottom - 1), fill=base)
        for leaf in range(3 + identity % 4):
            y = top + 8 + leaf * max(5, (height - 14) // 5)
            reach = 8 + (identity + leaf * 3) % max(9, width // 2)
            side = -1 if leaf % 2 == 0 else 1
            draw.polygon(
                (
                    (center, y),
                    (center + side * reach, y - 5 - pose * 2),
                    (center + side * (reach - 3), y + 5),
                ),
                fill=(mid, light)[leaf & 1],
            )
        draw.ellipse((center - 8, top, center + 8, top + 14), fill=mid)
    else:
        robe_top = top + 10
        draw.ellipse((center - 7, top, center + 7, top + 14), fill=OUTLINE)
        draw.ellipse((center - 5, top + 2, center + 5, top + 12), fill=light)
        draw.polygon(
            (
                (center - 9, robe_top),
                (center + 9, robe_top),
                (right - 5, bottom),
                (left + 5, bottom),
            ),
            fill=OUTLINE,
        )
        draw.polygon(
            (
                (center - 6, robe_top + 2),
                (center + 6, robe_top + 2),
                (right - 9, bottom - 3),
                (left + 9, bottom - 3),
            ),
            fill=base,
        )
        arm_y = robe_top + 5
        reach = 6 + pose * 5
        draw.line(
            (center - 5, arm_y, left + 2, arm_y - reach), fill=mid, width=4
        )
        draw.line(
            (center + 5, arm_y, right - 2, arm_y - reach), fill=mid, width=4
        )

    eye_y = min(bottom - 8, top + max(8, height // 3))
    eye_x = min(right - 3, center + 3 + shift)
    draw.rectangle((eye_x, eye_y, eye_x + 1, eye_y + 1), fill=PALE)
    signature_x = left + 2 + (identity * 7) % max(2, width - 4)
    signature_y = top + 2 + (identity * 11) % max(2, height - 5)
    draw.point((signature_x, signature_y), fill=PALE_DARK)
    if identity & 1:
        draw.point((signature_x + 1, signature_y), fill=PALE_DARK)


def draw_boss(
    draw: ImageDraw.ImageDraw,
    identity: int,
    ordinal: int,
    pose: int,
) -> None:
    width, height = dimensions(ordinal, True)
    left = (CELL_WIDTH - width) // 2
    right = left + width - 1
    bottom = CELL_HEIGHT - 2
    top = bottom - height + 1
    center = (left + right) // 2
    base, mid, light = PALETTES[(ordinal * 2 + 3) % len(PALETTES)]
    if pose == 2:
        draw.polygon(
            (
                (left, bottom - 13),
                (left + width // 4, bottom - 24 - ordinal % 9),
                (center, bottom - 12),
                (right - width // 5, bottom - 22),
                (right, bottom - 10),
                (right - 3, bottom),
                (left + 2, bottom),
            ),
            fill=OUTLINE,
        )
        draw.line(
            (left + 5, bottom - 7, right - 5, bottom - 2),
            fill=light,
            width=2,
        )
        for piece in range(3 + ordinal % 4):
            x = left + 8 + piece * max(7, (width - 16) // 5)
            draw.rectangle((x, bottom - 5 - piece % 3, x + 3, bottom - 1), fill=base)
        return

    style = ordinal % 8
    pulse = 4 if pose == 1 else 0
    draw.polygon(
        (
            (center, top),
            (right - 6, top + height // 4),
            (right, bottom - 17),
            (center + width // 5, bottom),
            (center, bottom - 9),
            (center - width // 5, bottom),
            (left, bottom - 17),
            (left + 6, top + height // 4),
        ),
        fill=OUTLINE,
    )
    draw.polygon(
        (
            (center, top + 4),
            (right - 10, top + height // 4 + 2),
            (right - 5, bottom - 19),
            (center + width // 6, bottom - 5),
            (center, bottom - 14),
            (center - width // 6, bottom - 5),
            (left + 5, bottom - 19),
            (left + 10, top + height // 4 + 2),
        ),
        fill=base,
    )
    if style in (0, 4):
        for side in (-1, 1):
            x = center + side * (width // 3)
            draw.rectangle(
                (
                    x - 4,
                    top + 8 - pulse,
                    x + 4,
                    bottom - 13,
                ),
                fill=mid,
            )
            draw.polygon(
                (
                    (x - 8, top + 12 - pulse),
                    (x, top - 5 - pulse),
                    (x + 8, top + 12 - pulse),
                ),
                fill=light,
            )
    elif style in (1, 5):
        for ring in range(3):
            radius_x = width // 5 + ring * 7 + pulse
            radius_y = height // 7 + ring * 5 + pulse
            draw.ellipse(
                (
                    center - radius_x,
                    top + height // 2 - radius_y,
                    center + radius_x,
                    top + height // 2 + radius_y,
                ),
                outline=(light, mid, PALE)[ring],
                width=2,
            )
    elif style in (2, 6):
        for arm in range(4 + ordinal % 3):
            y = top + 15 + arm * max(6, (height - 30) // 6)
            reach = width // 3 + (arm % 2) * 5 + pulse
            side = -1 if arm & 1 else 1
            draw.line(
                (center, y, center + side * reach, y - 8 + arm),
                fill=(mid, light)[arm & 1],
                width=4,
            )
            draw.rectangle(
                (
                    center + side * reach - 3,
                    y - 12 + arm,
                    center + side * reach + 3,
                    y - 5 + arm,
                ),
                fill=PALE,
            )
    else:
        for panel in range(4):
            panel_left = left + 8 + panel * max(8, (width - 20) // 4)
            panel_top = top + 12 + (panel & 1) * 8 - pulse
            draw.rectangle(
                (
                    panel_left,
                    panel_top,
                    min(right - 5, panel_left + 10),
                    bottom - 14,
                ),
                fill=(mid, light)[panel & 1],
            )
            draw.line(
                (
                    panel_left + 2,
                    panel_top + 3,
                    min(right - 7, panel_left + 8),
                    bottom - 17,
                ),
                fill=PALE_DARK,
            )
    core_y = top + height // 2
    core = 8 + ordinal % 7 + pulse
    draw.polygon(
        (
            (center, core_y - core),
            (center + core, core_y),
            (center, core_y + core),
            (center - core, core_y),
        ),
        fill=OUTLINE,
    )
    draw.polygon(
        (
            (center, core_y - core + 3),
            (center + core - 3, core_y),
            (center, core_y + core - 3),
            (center - core + 3, core_y),
        ),
        fill=light,
    )
    for mark in range(1 + ordinal % 5):
        x = left + 5 + (ordinal * 13 + mark * 17) % max(6, width - 10)
        y = top + 5 + (ordinal * 7 + mark * 11) % max(6, height - 15)
        draw.rectangle((x, y, x + mark % 3, y + 1), fill=PALE)


def draw_fallback(draw: ImageDraw.ImageDraw, pose: int) -> None:
    bottom = CELL_HEIGHT - 2
    color = (207, 79, 115, 255)
    draw.rectangle((35, bottom - 30, 61, bottom - 3), fill=OUTLINE)
    draw.rectangle((38, bottom - 27, 58, bottom - 6), fill=color)
    offset = 2 if pose == 1 else 0
    draw.line((42, bottom - 23, 54 + offset, bottom - 11), fill=PALE, width=3)
    draw.line((54 + offset, bottom - 23, 42, bottom - 11), fill=PALE, width=3)
    if pose == 2:
        draw.rectangle((33, bottom - 8, 63, bottom), fill=OUTLINE)


def build_atlas() -> tuple[Image.Image, tuple[str, ...], tuple[int, ...]]:
    load_approved_source()
    campaign, scale = load_documents()
    validate_campaign_sprite_rows(campaign)
    labels = visual_labels(campaign, scale)
    families = family_rows(campaign, scale)
    enemies = campaign["enemies"]
    atlas = Image.new(
        "RGBA",
        (GRID_COLUMNS * CELL_WIDTH, GRID_ROWS * CELL_HEIGHT),
        (0, 0, 0, 0),
    )
    for identity in range(VISUAL_IDENTITY_COUNT):
        for pose in range(POSE_COUNT):
            cell = Image.new(
                "RGBA", (CELL_WIDTH, CELL_HEIGHT), (0, 0, 0, 0)
            )
            draw = LegacyEnemyDraw(cell)
            if identity < ENEMY_RECORD_COUNT:
                draw_ordinary(
                    draw,
                    identity,
                    enemies[identity]["name"],
                    families[identity],
                    pose,
                )
            elif identity < FALLBACK_VISUAL:
                draw_boss(
                    draw, identity, identity - BOSS_VISUAL_START, pose
                )
            else:
                draw_fallback(draw, pose)
            column, row = pose_cell(identity, pose)
            atlas.alpha_composite(
                cell, (column * CELL_WIDTH, row * CELL_HEIGHT)
            )
    # The identities the Phase V1 proving slice actually shows are replaced
    # with a reduction of the owner's authored Kilix Land fantasy bestiary.
    # Doing it here rather than in a second sheet writer is what keeps the
    # shipped atlas verifiable byte for byte by `make test-graphics`.
    overlay_enemy_identities(atlas)
    return atlas, labels, families


def png_bytes(image: Image.Image) -> bytes:
    output = io.BytesIO()
    image.save(output, format="PNG", compress_level=9, optimize=False)
    return output.getvalue()


def validate_pixels(
    atlas: Image.Image, labels: tuple[str, ...], families: tuple[int, ...]
) -> None:
    masks: list[bytes] = []
    for identity, label in enumerate(labels):
        poses = []
        for pose in range(POSE_COUNT):
            column, row = pose_cell(identity, pose)
            cell = atlas.crop(
                (
                    column * CELL_WIDTH,
                    row * CELL_HEIGHT,
                    (column + 1) * CELL_WIDTH,
                    (row + 1) * CELL_HEIGHT,
                )
            )
            colors = set(cell.getdata())
            alpha = {color[3] for color in colors}
            if not any(color[3] == 255 for color in colors):
                raise ValueError(f"enemy visual {label} pose {pose} is empty")
            if alpha - {0, 255}:
                raise ValueError(f"enemy visual {label} has soft alpha")
            limit = 48 if identity >= BOSS_VISUAL_START else 24
            if len(colors) > limit:
                raise ValueError(
                    f"enemy visual {label} uses {len(colors)} colors; "
                    f"limit is {limit}"
                )
            poses.append(cell.tobytes())
        if len(set(poses)) != POSE_COUNT:
            raise ValueError(f"enemy visual {label} has duplicate poses")
        idle_column, idle_row = pose_cell(identity, 0)
        idle = atlas.crop(
            (
                idle_column * CELL_WIDTH,
                idle_row * CELL_HEIGHT,
                (idle_column + 1) * CELL_WIDTH,
                (idle_row + 1) * CELL_HEIGHT,
            )
        )
        masks.append(
            bytes(
                255 if value else 0
                for value in idle.getchannel("A").getdata()
            )
        )
    if len(set(masks)) != len(masks):
        raise ValueError("enemy visual catalog contains duplicate silhouettes")
    family_masks = {
        families.index(family): masks[families.index(family)]
        for family in range(ENEMY_FAMILY_COUNT)
    }
    if len(set(family_masks.values())) != ENEMY_FAMILY_COUNT:
        raise ValueError("enemy families do not have distinct silhouettes")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--write",
        action="store_true",
        help="replace the runtime atlas; otherwise verify it",
    )
    arguments = parser.parse_args()
    atlas, labels, families = build_atlas()
    validate_pixels(atlas, labels, families)
    expected = png_bytes(atlas)
    if arguments.write:
        OUTPUT.write_bytes(expected)
        print(
            f"WROTE {OUTPUT.relative_to(ROOT)} "
            f"{atlas.width}x{atlas.height} "
            f"identities={VISUAL_IDENTITY_COUNT} "
            f"families={ENEMY_FAMILY_COUNT} "
            f"bosses={BOSS_VISUAL_COUNT}"
        )
        return 0
    if not OUTPUT.is_file() or OUTPUT.read_bytes() != expected:
        print(
            "enemy atlas is stale; run "
            "python3 tools/repack_enemy_atlas.py --write"
        )
        return 1
    print(
        f"PASS enemy-atlas identities={VISUAL_IDENTITY_COUNT} "
        f"families={ENEMY_FAMILY_COUNT} bosses={BOSS_VISUAL_COUNT} "
        f"cells={GRID_COLUMNS * GRID_ROWS} "
        f"size={atlas.width}x{atlas.height} binary-alpha=yes"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
