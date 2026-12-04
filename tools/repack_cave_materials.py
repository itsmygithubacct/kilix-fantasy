#!/usr/bin/env python3
"""Pack the Rootglass floor and transparent ledge into one streamed field bitmap."""

from pathlib import Path
from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[1] / "assets/graphics"
SOURCES = ROOT / "source/painted"
OUTPUT = ROOT / "bitmaps/painted-backdrops/rootglass-materials"
SIZE = (960, 576)


def pack():
    with Image.open(SOURCES / "rootglass-gallery.png") as gallery:
        floor = gallery.crop((0, 0, 1536, 510)).convert("RGB").resize(SIZE, Image.Resampling.LANCZOS)
        ridge = np.array(gallery.crop((5, 550, 1531, 958)).convert("RGB"), dtype=float)
    with Image.open(SOURCES / "rootglass-materials.png") as slate:
        floor_grain = slate.crop((1, 1, 1535, 510)).convert("RGB").resize(SIZE, Image.Resampling.LANCZOS)
    floor = Image.blend(floor, floor_grain, 0.28)
    # Magenta key around the isolated ridge. Unmix the narrow painted contour.
    key = np.array([255, 0, 255])
    distance = np.abs(ridge - key).max(axis=2)
    alpha = np.clip((distance - 55) / 100, 0, 1)[..., None]
    rgb = np.clip((ridge - key * (1 - alpha)) / np.maximum(alpha, 1/255), 0, 255)
    rgba = np.concatenate((rgb, alpha * 255), axis=2).round().astype("uint8")
    ledge = Image.fromarray(rgba).resize((960, 256), Image.Resampling.LANCZOS)
    sheet = Image.new("RGBA", (960, 832))
    sheet.paste(floor, (0, 0))
    sheet.paste(ledge, (0, 576))
    sheet.save(OUTPUT.with_suffix(".png"))
    sheet.convert("RGB").save(OUTPUT.with_suffix(".ppm"))


if __name__ == "__main__":
    pack()
