#!/usr/bin/env python3
"""Pack the Rootglass floor and transparent ledge into one streamed field bitmap."""

from pathlib import Path
from PIL import Image, ImageFilter
import numpy as np

ROOT = Path(__file__).resolve().parents[1] / "assets/graphics"
SOURCES = ROOT / "source/painted"
OUTPUT = ROOT / "bitmaps/painted-backdrops/rootglass-materials"
SIZE = (960, 576)


def keyed_cutout(rgb):
    # Magenta key around the isolated ridge. Unmix the narrow painted contour.
    key = np.array([255, 0, 255])
    distance = np.abs(rgb - key).max(axis=2)
    alpha = np.clip((distance - 55) / 100, 0, 1)[..., None]
    rgb = np.clip((rgb - key * (1 - alpha)) / np.maximum(alpha, 1/255), 0, 255)
    rgba = np.concatenate((rgb, alpha * 255), axis=2).round().astype("uint8")
    return Image.fromarray(rgba)


def grounded(image):
    """Keep a short contact shadow under the painted footprint."""
    shadow = Image.new("RGBA", image.size, (24, 13, 37, 0))
    mask = image.getchannel("A").filter(ImageFilter.GaussianBlur(3)).point(lambda a: a // 2)
    shifted = Image.new("L", mask.size)
    shifted.paste(mask, (2, 4))
    shadow.putalpha(shifted)
    shadow.alpha_composite(image)
    return shadow


def pack():
    with Image.open(SOURCES / "rootglass-gallery.png") as gallery:
        floor = gallery.crop((0, 0, 1536, 510)).convert("RGB").resize(SIZE, Image.Resampling.LANCZOS)
        ridge = np.array(gallery.crop((5, 550, 1531, 958)).convert("RGB"), dtype=float)
    with Image.open(SOURCES / "rootglass-materials.png") as slate:
        floor_grain = slate.crop((1, 1, 1535, 510)).convert("RGB").resize(SIZE, Image.Resampling.LANCZOS)
    floor = Image.blend(floor, floor_grain, 0.28)
    ledge = keyed_cutout(ridge).resize((960, 256), Image.Resampling.LANCZOS)
    sheet = Image.new("RGBA", (960, 1464))
    sheet.paste(floor, (0, 0))
    sheet.paste(grounded(ledge), (0, 576))
    with Image.open(SOURCES / "rootglass-ridges.png") as source:
        for i in range(2):
            crop = source.crop((0, i * 512, 1536, (i + 1) * 512)).convert("RGB")
            wall = keyed_cutout(np.array(crop, dtype=float))
            wall = wall.crop(wall.getchannel("A").getbbox()).resize((960, 250), Image.Resampling.LANCZOS)
            padded = Image.new("RGBA", (960, 256))
            padded.paste(wall, (0, 0))
            sheet.paste(grounded(padded), (0, 952 + 256 * i))
    with Image.open(SOURCES / "rootglass-fixtures.png") as source:
        for i in range(8):
            col, row = i % 4, i // 4
            rect = (col * source.width // 4, row * source.height // 2,
                    (col + 1) * source.width // 4, (row + 1) * source.height // 2)
            fixture = keyed_cutout(np.array(source.crop(rect).convert("RGB"), dtype=float))
            fixture = fixture.crop(fixture.getchannel("A").getbbox())
            fixture.thumbnail((118, 118), Image.Resampling.LANCZOS)
            sheet.paste(fixture, (i * 120 + (120 - fixture.width) // 2, 951 - fixture.height))
    # Seven bits per material channel keep packed RGB bytes deterministic.
    sheet = Image.merge("RGBA", tuple(band.point(lambda value: value & 254)
                                      for band in sheet.split()[:3]) + (sheet.getchannel("A"),))
    sheet.save(OUTPUT.with_suffix(".png"), compress_level=4, compress_type=0)
    sheet.convert("RGB").save(OUTPUT.with_suffix(".ppm"))


if __name__ == "__main__":
    pack()
