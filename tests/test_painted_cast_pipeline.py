"""Painted alpha and actor anchors must survive runtime packing."""

import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "painted_cast_pipeline", ROOT / "tools/painted_cast_pipeline.py")
PIPELINE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PIPELINE)


class PaintedCastPipelineTests(unittest.TestCase):
    @staticmethod
    def battle_sheet():
        sheet = Image.new("RGBA", (1024, 768))
        draw = ImageDraw.Draw(sheet)
        colors = {}
        for (row, column), name in PIPELINE.BATTLE_GRID.items():
            color = (30 + (row * 4 + column) * 15, 100, 150, 255)
            colors[name] = color
            top = 170 if name == "ko" else 30
            draw.rectangle((column * 256 + 80, row * 256 + top,
                            column * 256 + 140, row * 256 + 209), fill=color)
            if column and name != "ko":
                draw.rectangle((column * 256 - 36, row * 256 + 65,
                                column * 256 + 100, row * 256 + 75), fill=color)
        return sheet, colors

    def test_crossing_weapon_is_complete_and_does_not_contaminate_neighbor(self):
        sheet, colors = self.battle_sheet()
        before = sheet.tobytes()
        cells, cuts = PIPELINE.load_gutter_cells(sheet, PIPELINE.BATTLE_GRID, 3, 4)
        painted = 0
        for name, cell in cells.items():
            visible = [pixel for pixel in cell.getdata() if pixel[3]]
            self.assertEqual(set(visible), {colors[name]}, name)
            painted += len(visible)
        self.assertEqual(painted, sum(pixel[3] != 0 for pixel in sheet.getdata()))
        self.assertLess(cuts["x"][1], 256)
        self.assertEqual(sheet.tobytes(), before)

    def test_weapon_rows_can_use_different_column_gutters(self):
        sheet, colors = self.battle_sheet()
        # The second row needs its first divider farther right than the
        # other rows; no single vertical cut can preserve all three rows.
        draw = ImageDraw.Draw(sheet)
        draw.rectangle((220, 256 + 65, 335, 256 + 75), fill=(0, 0, 0, 0))
        draw.rectangle((100, 256 + 65, 300, 256 + 75),
                       fill=colors["cast-anticipation"])
        cells, cuts = PIPELINE.load_gutter_cells(
            sheet, PIPELINE.BATTLE_GRID, 3, 4, columns_per_row=True)
        self.assertNotEqual(cuts["x_by_row"][0][1], cuts["x_by_row"][1][1])
        painted = 0
        for name, cell in cells.items():
            visible = [pixel for pixel in cell.getdata() if pixel[3]]
            self.assertEqual(set(visible), {colors[name]}, name)
            painted += len(visible)
        self.assertEqual(painted, sum(pixel[3] != 0 for pixel in sheet.getdata()))

    def test_overlapping_poses_are_rejected_instead_of_cut(self):
        sheet, _ = self.battle_sheet()
        ImageDraw.Draw(sheet).rectangle((0, 100, 1023, 105), fill=(90, 80, 70, 255))
        with self.assertRaisesRegex(ValueError, "empty separating gutter"):
            PIPELINE.load_gutter_cells(sheet, PIPELINE.BATTLE_GRID, 3, 4)

    def test_battle_packing_does_not_change_field_grid(self):
        sheet, _ = self.battle_sheet()
        columns = list(PIPELINE.ATLAS_COLUMNS)
        movement_grid = dict(PIPELINE.MOVEMENT_GRID)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "battle.png"
            sheet.save(source)
            report = PIPELINE.process("example-battle", source, None,
                                      root / "out", 0.95, battle=True)
            with Image.open(report["strip"]) as packed:
                self.assertEqual(packed.size, (92 * 12, 92))
            self.assertEqual(report["kind"], "battle")
            self.assertLess(report["source_grid_cuts"]["x_by_row"][0][1], 256)
            self.assertLess(report["cells"]["ko"]["h"],
                            report["cells"]["idle-a"]["h"] / 2)
        self.assertEqual(PIPELINE.ATLAS_COLUMNS, columns)
        self.assertEqual(PIPELINE.MOVEMENT_GRID, movement_grid)

    def test_complete_field_sheet_keeps_direction_order_and_identity_height(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            sheet = Image.new("RGBA", (256 * 4, 256 * 6))
            draw = ImageDraw.Draw(sheet)
            colors = {}
            for (row, column), name in PIPELINE.COMPLETE_FIELD_GRID.items():
                color = (30 + (row * 4 + column) * 7, 100, 150, 255)
                colors[name] = color
                top = 150 if name in ("kneel-hurt", "sit-rest") else 30
                # The last row crosses the nominal divider but has a clear
                # gutter above it. Its paint must remain in that row's poses.
                shift = -50 if row == 5 else 0
                draw.rectangle((column * 256 + 80, row * 256 + top + shift,
                                column * 256 + 140, row * 256 + 209 + shift), fill=color)
            source = root / "complete.png"
            sheet.save(source)
            report = PIPELINE.process("child", source, None, root / "out", 0.95,
                                      field_complete=True, body_max_h=68)
            with Image.open(report["strip"]) as packed:
                self.assertEqual(packed.size, (92 * 24, 92))
                for column, name in enumerate(PIPELINE.ATLAS_COLUMNS):
                    self.assertEqual(packed.getpixel((column * 92 + 46, 80)),
                                     colors[name], name)
            self.assertEqual(report["cells"]["idle-down"]["h"], 68)
            self.assertEqual(report["cells"]["turn-attention"]["h"], 68)
            self.assertEqual(report["cells"]["celebrate"]["h"], 68)
            self.assertLess(report["cells"]["sit-rest"]["h"], 30)
            self.assertEqual(report["body_max_height"], 68)

    def test_field_gestures_preserve_movement_and_seated_body_scale(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            graphics = root / "assets/graphics"
            graphics.mkdir(parents=True)
            atlas = Image.new("RGBA", (92 * 24, 92))
            draw = ImageDraw.Draw(atlas)
            for column in range(24):
                draw.rectangle((column * 92 + 30, 12, column * 92 + 60, 91),
                               fill=(80 + column * 3, 70, 120, 255))
            atlas.save(graphics / "cast.png")
            (graphics / "manifest.json").write_text(json.dumps({"atlases": [{
                "id": "painted-characters", "path": "assets/graphics/cast.png",
                "row_labels": ["example"],
            }]}))
            sheet = Image.new("RGBA", (256, 128))
            draw = ImageDraw.Draw(sheet)
            for (row, column), name in PIPELINE.EXTRA_GRID.items():
                top = 38 if name in ("kneel-hurt", "sit-rest") else 18
                draw.rectangle((column * 64 + 22, row * 64 + top,
                                column * 64 + 41, row * 64 + 58),
                               fill=(150, 95 + column * 20, 60, 255))
            source = root / "extra.png"
            sheet.save(source)
            report = PIPELINE.process_field_extras("example", source, root / "out", 0.95, root=root)
            with Image.open(report["strip"]) as packed:
                self.assertEqual(packed.crop((0, 0, 92 * 16, 92)).tobytes(),
                                 atlas.crop((0, 0, 92 * 16, 92)).tobytes())
            cells = report["cells"]
            self.assertEqual(cells["sit-rest"]["w"], cells["turn-attention"]["w"])
            self.assertLess(cells["sit-rest"]["h"], cells["turn-attention"]["h"] * 0.6)

    def test_opaque_checkerboard_is_rejected_before_keying(self):
        image = Image.new("RGB", (40, 40), (250, 250, 250))
        draw = ImageDraw.Draw(image)
        for y in range(0, 40, 4):
            for x in range(0, 40, 4):
                if (x // 4 + y // 4) % 2:
                    draw.rectangle((x, y, x + 3, y + 3), fill=(200, 200, 200))
        with tempfile.TemporaryDirectory() as temporary:
            source, target = Path(temporary) / "source.png", Path(temporary) / "alpha.png"
            image.save(source)
            with self.assertRaisesRegex(ValueError, "real alpha"):
                PIPELINE.remove_chroma(source, target)
            self.assertFalse(target.exists())

    def test_nearly_opaque_painted_body_passes_without_alpha_rewriting(self):
        image = Image.new("RGBA", (80, 80))
        ImageDraw.Draw(image).rectangle((10, 10, 69, 69), fill=(94, 78, 126, 253))
        before = image.tobytes()
        soundness, solid = PIPELINE.alpha_stats(image)
        self.assertEqual(soundness, 1.0)
        self.assertEqual(solid, 3600)
        self.assertEqual(before, image.tobytes())

    def test_interior_key_damage_fails_the_painted_coverage_gate(self):
        image = Image.new("RGBA", (80, 80))
        draw = ImageDraw.Draw(image)
        draw.rectangle((10, 10, 69, 69), fill=(94, 78, 126, 255))
        draw.rectangle((20, 20, 59, 59), fill=(94, 78, 126, 128))
        soundness, _ = PIPELINE.alpha_stats(image)
        self.assertLess(soundness, 0.95)

    def test_raised_weapon_does_not_move_the_foot_anchor(self):
        body = Image.new("RGBA", (120, 120))
        ImageDraw.Draw(body).rectangle((45, 10, 75, 110), fill=(90, 80, 70, 255))
        armed = body.copy()
        ImageDraw.Draw(armed).rectangle((3, 28, 50, 33), fill=(130, 145, 160, 255))
        self.assertEqual(PIPELINE.foot_center(body, PIPELINE.bbox_of(body)),
                         PIPELINE.foot_center(armed, PIPELINE.bbox_of(armed)))

    def test_translucent_edge_colors_are_premultiplied_once(self):
        image = Image.new("RGBA", (2, 1))
        image.putdata([(255, 0, 0, 255), (0, 255, 0, 128)])
        red, green, blue, alpha = PIPELINE.premultiplied_resize(image, (1, 1)).getpixel((0, 0))
        self.assertAlmostEqual(red, 170, delta=2)
        self.assertAlmostEqual(green, 85, delta=2)
        self.assertEqual(blue, 0)
        self.assertAlmostEqual(alpha, 192, delta=2)


if __name__ == "__main__":
    unittest.main()
