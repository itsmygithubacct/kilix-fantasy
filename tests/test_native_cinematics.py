#!/usr/bin/env python3
"""Native cinematic compiler integrity and determinism coverage."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import sys
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "compile_native_cinematics",
    ROOT / "tools" / "compile_native_cinematics.py",
)
assert SPEC is not None and SPEC.loader is not None
COMPILER = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = COMPILER
SPEC.loader.exec_module(COMPILER)

MANIFEST = ROOT / "assets/graphics/cinematics/native-scenes.json"
INDEX = ROOT / "assets/graphics/cinematics/index.json"
DERIVATIVES = ROOT / "assets/graphics/cinematics/derivatives.json"


class NativeCinematicCompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        cls.index = json.loads(INDEX.read_text(encoding="utf-8"))
        cls.derivatives = json.loads(
            DERIVATIVES.read_text(encoding="utf-8")
        )
        cls.scene_contract = COMPILER.load_scene_contract(cls.index)
        cls.composition_contract = COMPILER.load_composition_contract(
            cls.derivatives, cls.scene_contract
        )

    def compile(self, manifest: dict) -> dict:
        return COMPILER.compile_manifest(
            manifest,
            self.scene_contract,
            self.composition_contract,
        )

    def test_checked_in_program_is_complete_and_deterministic(self) -> None:
        first = self.compile(self.manifest)
        second = self.compile(self.manifest)
        self.assertEqual(first, second)
        self.assertEqual(len(first["scenes"]), 11)
        self.assertEqual(
            sum(len(scene["layers"]) for scene in first["scenes"]),
            155,
        )
        header = COMPILER.render_header(
            first,
            COMPILER.file_sha256(MANIFEST),
            COMPILER.file_sha256(INDEX),
            COMPILER.file_sha256(DERIVATIVES),
        )
        self.assertEqual(
            header,
            COMPILER.render_header(
                second,
                COMPILER.file_sha256(MANIFEST),
                COMPILER.file_sha256(INDEX),
                COMPILER.file_sha256(DERIVATIVES),
            ),
        )
        self.assertIn(
            "FANTASY_NATIVE_CINEMATIC_DERIVATIVES_SHA256", header
        )

    def test_fractional_tracks_are_rejected(self) -> None:
        manifest = deepcopy(self.manifest)
        manifest["scenes"][0]["camera_x"][1]["value"] = 1.5
        with self.assertRaisesRegex(SystemExit, "must be an integer"):
            self.compile(manifest)

    def test_rescue_stages_its_speakers_and_party_on_the_bridgehead(self) -> None:
        scene = next(row for row in self.compile(self.manifest)["scenes"]
                     if row["id"] == "cin.lantern-cut-rescue")
        # Quoin speaks on three pages; omitting him made the old rescue staging
        # disagree with its own dialogue. Keep him and the four companions in
        # the physical scene throughout the conversation.
        for page in range(scene["page_count"]):
            cast = [layer["row"] for layer in scene["layers"]
                    if layer["kind"] == COMPILER.KIND_IDS["character"]
                    and layer["page_mask"] & (1 << page)]
            self.assertCountEqual(cast, [0, 1, 2, 3, 14])

    def test_composition_source_drift_is_rejected(self) -> None:
        manifest = deepcopy(self.manifest)
        manifest["scenes"][0]["composition_source_sha256"] = "0" * 64
        with self.assertRaisesRegex(
            SystemExit, "differs from the derivative ledger"
        ):
            self.compile(manifest)

    def test_page_masks_must_reference_existing_script_pages(self) -> None:
        manifest = deepcopy(self.manifest)
        manifest["scenes"][0]["layers"][0]["pages"] = [99]
        with self.assertRaisesRegex(SystemExit, "must be an integer"):
            self.compile(manifest)

    def test_painted_stage_rejects_feet_outside_its_floor(self) -> None:
        for change in ("position", "track", "parallax"):
            with self.subTest(change=change):
                manifest = deepcopy(self.manifest)
                scene = next(s for s in manifest["scenes"]
                             if s["id"] == "cin.skyward-revision")
                actor = next(layer for layer in scene["layers"]
                             if layer["kind"] == "character")
                if change == "position":
                    actor["y"] = scene["standing_area"]["bottom"] + 1
                elif change == "track":
                    actor["y_track"] = [{"frame": 0, "value": actor["y"]},
                                        {"frame": 60, "value": 150}]
                else:
                    actor["parallax"] = 1
                with self.assertRaisesRegex(SystemExit, "feet leave the painted standing area"):
                    self.compile(manifest)


if __name__ == "__main__":
    unittest.main()
