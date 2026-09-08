"""Painted alpha and actor anchors must survive runtime packing."""

import importlib.util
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
