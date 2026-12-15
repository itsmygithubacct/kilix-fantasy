"""Decode the game's one-character-per-pixel authoring tables.

Coordinates in the drawings are final atlas pixels. A shorter line has clear
pixels to the right. The caller places the drawing at the declared anchor.
"""
from __future__ import annotations

from PIL import Image

# Four ink values, brass, cream, copper, jade, coral, blue and violet.
INK = {
    ".": (0, 0, 0, 0),
    **{code: bytes.fromhex(value) + bytes([255]) for code, value in (
        ("k", "151525"), ("s", "28304a"), ("i", "49566c"), ("a", "92a5af"),
        ("b", "78412e"), ("o", "b46b36"), ("g", "ecac4b"), ("y", "ffe38e"),
        ("w", "fff6d7"), ("t", "126264"), ("j", "249a86"), ("m", "94e5bd"),
        ("r", "963251"), ("c", "ec6258"), ("p", "ffb17e"), ("n", "234d87"),
        ("u", "398ec7"), ("l", "7bdcf0"), ("v", "533581"), ("h", "9a6adb"),
        ("f", "e6adea"), ("d", "5d9162"), ("e", "c4df76"),
    )},
}


def drawing(rows: str, width: int, height: int) -> Image.Image:
    lines = rows.strip().splitlines()
    size = max(map(len, lines))
    if size > width or len(lines) > height:
        raise ValueError(f"drawing {size}x{len(lines)} exceeds {width}x{height}")
    pixels = [tuple(INK[ink]) for line in lines for ink in line.ljust(size, ".")]
    if not any(px[3] for px in pixels):
        raise ValueError("empty drawing")
    tile = Image.new("RGBA", (size, len(lines)))
    tile.putdata(pixels)
    return tile
