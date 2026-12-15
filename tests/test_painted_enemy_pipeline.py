"""Authored creature silhouettes must survive packing and pose changes."""

import hashlib
from pathlib import Path
import sys
import tempfile
import unittest

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import painted_enemy_pipeline as PIPELINE


def source_sheet() -> Image.Image:
    sheet = Image.new("RGBA", (1536, 1024))
    draw = ImageDraw.Draw(sheet)
    for row in range(2):
        for column, top in enumerate((230, 170, 340)):
            x, y = column * 512, row * 512
            draw.rectangle((x + 190, y + top, x + 310, y + 439),
                           fill=(80 + row * 50, 110, 170, 253))
    return sheet


class PaintedEnemyPipelineTests(unittest.TestCase):
    def test_recurring_cast_verifies_both_versions_after_a_repaint(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            live = root / "cast.png"
            live.write_bytes(b"new")
            current = {"path": live.name, "sha256": hashlib.sha256(b"new").hexdigest()}
            report = {"via_atlas": live.name, "via_atlas_sha256": current["sha256"]}
            self.assertEqual(PIPELINE.recorded_cast(root, current, report), live)
            digest = hashlib.sha256(b"old").hexdigest()
            report["via_atlas_sha256"] = digest
            saved = root / "tools" / "derivations" / (digest + ".png")
            saved.parent.mkdir(parents=True)
            for data in (None, b"changed"):
                if data:
                    saved.write_bytes(data)
                with self.assertRaisesRegex(ValueError, "recorded battle cast"):
                    PIPELINE.recorded_cast(root, current, report)
            saved.write_bytes(b"old")
            self.assertEqual(PIPELINE.recorded_cast(root, current, report), saved)
            with self.assertRaisesRegex(ValueError, "invalid recurring"):
                PIPELINE.recorded_cast(root, current, dict(report, via_atlas_sha256="../other"))
            with self.assertRaisesRegex(ValueError, "must come from"):
                PIPELINE.recorded_cast(root, current, dict(report, via_atlas="unrelated.png"))
            live.write_bytes(b"old")
            with self.assertRaisesRegex(ValueError, "installed battle cast"):
                PIPELINE.recorded_cast(root, current, report)

    def test_recurring_boss_preserves_cast_paint_and_ko_scale(self):
        atlas = Image.new("RGBA", (12 * 92, 92))
        draw = ImageDraw.Draw(atlas)
        for column, top in ((0, 10), (3, 5), (9, 60)):
            draw.rectangle((column * 92 + 30, top, column * 92 + 60, 91),
                           fill=(180, 110, 70, 253))
        packed, report = PIPELINE.pack_battle_actor(atlas, 0, setpiece=True)
        self.assertEqual(report["shared_scale"], 1.0)
        for pose, source_column in enumerate((0, 3, 9)):
            actual = packed.crop((pose * 204 + 56, 20,
                                  pose * 204 + 56 + 92, 112))
            expected = atlas.crop((source_column * 92, 0,
                                   (source_column + 1) * 92, 92))
            self.assertEqual(actual.tobytes(), expected.tobytes())

    def test_attack_and_defeat_keep_body_scale_and_contact_line(self):
        packed, report = PIPELINE.pack_identity(source_sheet(), 0)
        cells = report["cells"]
        self.assertEqual(len({c["destination"][2] for c in cells}), 1)
        self.assertGreater(cells[1]["destination"][3], cells[0]["destination"][3])
        self.assertLess(cells[2]["destination"][3], cells[0]["destination"][3])
        for column in range(3):
            cell = packed.crop((column * 204, 0, (column + 1) * 204, 112))
            self.assertEqual(cell.getchannel("A").getbbox()[3], 112)
            self.assertEqual(cell.getpixel((102, 100))[3], 253)

    def test_raised_effect_survives_a_shifted_empty_gutter(self):
        sheet = source_sheet()
        # Paint crosses the nominal column divider, but a real gap exists
        # before the next pose. The complete raised effect belongs to idle.
        ImageDraw.Draw(sheet).rectangle((300, 180, 535, 200),
                                        fill=(240, 160, 40, 255))
        _, report = PIPELINE.pack_identity(sheet, 0)
        self.assertGreater(report["source_grid_cuts"]["x"][1], 535)
        self.assertEqual(report["cells"][0]["source_box"][2], 536)

    def test_touching_poses_are_rejected(self):
        sheet = source_sheet()
        ImageDraw.Draw(sheet).rectangle((390, 240, 650, 260),
                                        fill=(80, 110, 170, 255))
        with self.assertRaisesRegex(ValueError, "empty gutter"):
            PIPELINE.pack_identity(sheet, 0)

    def test_alpha_gate_applies_to_the_selected_creature(self):
        sheet = source_sheet()
        draw = ImageDraw.Draw(sheet)
        for column in range(3):
            draw.rectangle((column * 512 + 210, 512 + 350,
                            column * 512 + 290, 512 + 420),
                           fill=(80, 110, 170, 100))
        PIPELINE.pack_identity(sheet, 0)
        with self.assertRaisesRegex(ValueError, "selected identity alpha"):
            PIPELINE.pack_identity(sheet, 1)

    def test_empty_or_repeated_poses_are_rejected(self):
        sheet = source_sheet()
        sheet.paste((0, 0, 0, 0), (1024, 0, 1536, 512))
        with self.assertRaisesRegex(ValueError, "empty creature pose"):
            PIPELINE.pack_identity(sheet, 0)
        sheet = source_sheet()
        for column in (1, 2):
            sheet.paste(sheet.crop((0, 0, 512, 512)), (column * 512, 0))
        with self.assertRaisesRegex(ValueError, "three distinct"):
            PIPELINE.pack_identity(sheet, 0)


if __name__ == "__main__":
    unittest.main()
