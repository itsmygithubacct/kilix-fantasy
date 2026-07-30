#!/usr/bin/env python3
"""Migrate native cinematic staging from 320x168 to 256x152."""

from __future__ import annotations

import argparse
import json
from pathlib import Path


OLD_CANVAS = {
    "width": 320,
    "height": 240,
    "stage_height": 168,
    "fps": 60,
    "dialogue_safe_bottom": 72,
}
NEW_CANVAS = {
    "width": 256,
    "height": 224,
    "stage_height": 152,
    "fps": 60,
    "dialogue_safe_bottom": 72,
}


def scaled(value: int, numerator: int, denominator: int) -> int:
    sign = -1 if value < 0 else 1
    magnitude = abs(value)
    return sign * (
        (magnitude * numerator + denominator // 2) // denominator
    )


def migrate_layer(layer: dict) -> None:
    for key in ("x", "x2"):
        if key in layer:
            layer[key] = scaled(layer[key], 4, 5)
    for key in ("y", "y2"):
        if key in layer:
            layer[key] = scaled(layer[key], 19, 21)
    if layer["kind"] in {"rect", "ellipse"}:
        if "width" in layer:
            layer["width"] = max(1, scaled(layer["width"], 4, 5))
        if "height" in layer:
            layer["height"] = max(
                1, scaled(layer["height"], 19, 21)
            )
    for key, numerator, denominator in (
        ("x_track", 4, 5),
        ("y_track", 19, 21),
    ):
        for frame in layer.get(key, []):
            frame["value"] = scaled(
                frame["value"], numerator, denominator
            )


def migrate(document: dict) -> bool:
    canvas = document.get("canvas")
    if canvas == NEW_CANVAS:
        return False
    if canvas != OLD_CANVAS:
        raise ValueError("native cinematic canvas is neither source nor target")
    scenes = document.get("scenes")
    if not isinstance(scenes, list):
        raise ValueError("native cinematic scene array is absent")
    for scene in scenes:
        layers = scene.get("layers")
        if not isinstance(layers, list):
            raise ValueError(f"{scene.get('id', '<unknown>')} has no layers")
        for layer in layers:
            if not isinstance(layer, dict) or "kind" not in layer:
                raise ValueError("native cinematic layer is invalid")
            migrate_layer(layer)
    document["canvas"] = dict(NEW_CANVAS)
    return True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--write", action="store_true")
    arguments = parser.parse_args()
    document = json.loads(arguments.manifest.read_text(encoding="utf-8"))
    changed = migrate(document)
    if changed and not arguments.write:
        print(
            "native cinematic canvas is stale; rerun with --write"
        )
        return 1
    if changed:
        arguments.manifest.write_text(
            json.dumps(document, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )
        print(
            f"WROTE {arguments.manifest} canvas=256x224 stage=256x152"
        )
        return 0
    print("PASS native-cinematic-canvas canvas=256x224 stage=256x152")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
