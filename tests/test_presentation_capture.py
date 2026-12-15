#!/usr/bin/env python3
"""Focused captures retain the selected scene and every display variant."""

import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "kilix-fantasy"
VARIANT_SIZES = {"exact-1x": (480, 270), "integer-4x": (1920, 1080),
                 "grayscale": (480, 270), "high-contrast": (480, 270),
                 "large-text": (384, 216)}


class PresentationCaptureTests(unittest.TestCase):
    def painted_asset_root(self, root: Path, manifest: dict) -> dict:
        """Build an isolated package containing only runtime image banks."""
        assets = root / "assets/graphics"
        bitmaps = assets / "bitmaps"
        bitmaps.mkdir(parents=True)
        (assets / "atlases").symlink_to(ROOT / "assets/graphics/atlases",
                                      target_is_directory=True)
        for name in ("painted-fields", "painted-backdrops"):
            (bitmaps / name).symlink_to(ROOT / "assets/graphics/bitmaps" / name,
                                     target_is_directory=True)
        (assets / "manifest.json").write_text(json.dumps(manifest) + "\n")
        return dict(os.environ, KILIX_FANTASY_ASSET_ROOT=str(root))

    def assert_candidate_frame(self, output: Path, capture: dict) -> None:
        self.assertEqual(capture["approval_state"], "candidate")
        self.assertFalse(capture["human_approved"])
        with Image.open(output / capture["file"]) as frame:
            self.assertEqual(frame.size, VARIANT_SIZES[capture["variant"]])

    def test_selected_scene_has_all_pages_and_variants(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "captures"
            result = subprocess.run(
                [str(BINARY), "--cinematic-presentation-capture",
                 "cin.lantern-cut-rescue", str(output)],
                cwd=ROOT, capture_output=True, text=True, timeout=60,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            report = json.loads((output / "candidates.json").read_text())
            self.assertEqual(report["kind"], "campaign-presentation-candidates")
            self.assertEqual(report["scene_count"], 5)
            for count in ("painted_fields", "painted_battle_stages",
                          "painted_npcs", "painted_enemies"):
                self.assertEqual(report[count], 0)
            pages = {f"STORY-01-{page}": set() for page in range(5)}
            self.assertEqual(len(report["captures"]), len(pages) * len(VARIANT_SIZES))
            for capture in report["captures"]:
                self.assertIn(capture["id"], pages)
                pages[capture["id"]].add(capture["variant"])
                self.assert_candidate_frame(output, capture)
            self.assertTrue(all(variants == set(VARIANT_SIZES) for variants in pages.values()))

    def test_selected_battle_has_only_its_stage_and_all_variants(self) -> None:
        for backdrop, scene in (("verdant-march", "BATTLE-00"),
                                ("battle-region.lantern-manyroad", "BATTLE-16"),
                                ("battle-boss-23", "BATTLE-59")):
            with self.subTest(backdrop=backdrop), tempfile.TemporaryDirectory() as temporary:
                output = Path(temporary) / "captures"
                result = subprocess.run(
                    [str(BINARY), "--battle-presentation-capture", backdrop, str(output)],
                    cwd=ROOT, capture_output=True, text=True, timeout=60,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                report = json.loads((output / "candidates.json").read_text())
                self.assertEqual(report["kind"], "campaign-presentation-candidates")
                self.assertEqual(report["scene_count"], 1)
                self.assertEqual(report["painted_battle_stages"], 1)
                for count in ("painted_fields", "painted_npcs", "painted_enemies"):
                    self.assertEqual(report[count], 0)
                self.assertEqual(len(report["captures"]), len(VARIANT_SIZES))
                self.assertEqual({c["variant"] for c in report["captures"]}, set(VARIANT_SIZES))
                for capture in report["captures"]:
                    self.assertEqual(capture["id"], scene)
                    self.assert_candidate_frame(output, capture)

    def test_cast_capture_has_every_group_pose_and_variant(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "captures"
            result = subprocess.run(
                [str(BINARY), "--cast-presentation-capture", str(output)],
                cwd=ROOT, capture_output=True, text=True, timeout=120,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            report = json.loads((output / "candidates.json").read_text())
            self.assertEqual(report["scene_count"], 16)
            for count in ("painted_fields", "painted_battle_stages",
                          "painted_npcs", "painted_enemies"):
                self.assertEqual(report[count], 0)
            scenes = {f"CAST-{group}-{pose}": set()
                      for group in range(1, 5) for pose in range(4)}
            self.assertEqual(len(report["captures"]), len(scenes) * len(VARIANT_SIZES))
            for capture in report["captures"]:
                self.assertIn(capture["id"], scenes)
                scenes[capture["id"]].add(capture["variant"])
                self.assert_candidate_frame(output, capture)
            self.assertTrue(all(variants == set(VARIANT_SIZES) for variants in scenes.values()))

    def test_field_capture_covers_every_registered_plate_and_variant(self) -> None:
        manifest = json.loads((ROOT / "assets/graphics/manifest.json").read_text())
        scenes = {}
        for record in manifest["bitmaps"]:
            if record["id"].startswith("painted.field."):
                _, _, zone, world = record["id"].split(".")
                scenes[f"FIELD-{int(zone[1:]):02d}-{int(world[1:])}"] = set()
        campaign = json.loads((ROOT / "content/campaign.json").read_text())
        for index, zone in enumerate(campaign["zones"]):
            if zone["id"] == "rootglass-hollow" or zone["id"].startswith("minor-rootglass-"):
                for world in range(3):
                    scenes.setdefault(f"FIELD-{index:02d}-{world}", set())
        self.assertTrue(scenes)
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "captures"
            result = subprocess.run(
                [str(BINARY), "--field-presentation-capture", str(output)],
                cwd=ROOT, capture_output=True, text=True, timeout=120,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            report = json.loads((output / "candidates.json").read_text())
            self.assertEqual(report["scene_count"], len(scenes))
            self.assertEqual(report["painted_fields"], len(scenes))
            for count in ("painted_battle_stages", "painted_npcs", "painted_enemies"):
                self.assertEqual(report[count], 0)
            self.assertEqual(len(report["captures"]), len(scenes) * len(VARIANT_SIZES))
            for capture in report["captures"]:
                self.assertIn(capture["id"], scenes)
                scenes[capture["id"]].add(capture["variant"])
                self.assert_candidate_frame(output, capture)
            self.assertTrue(all(variants == set(VARIANT_SIZES) for variants in scenes.values()))

    def test_unknown_scene_and_extra_arguments_are_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "captures"
            for arguments in (
                ["--cinematic-presentation-capture", "cin.missing", str(output)],
                ["--cinematic-presentation-capture", "cin.lantern-cut-rescue", str(output), "extra"],
                ["--cinematic-presentation-capture", "battle-boss-23", str(output)],
                ["--battle-presentation-capture", "battle-boss-99", str(output)],
                ["--battle-presentation-capture", "battle-boss-23", str(output), "extra"],
                ["--battle-presentation-capture", "cin.lantern-cut-rescue", str(output)],
                ["--battle-presentation-capture", "battle-boss-23"],
                ["--cast-presentation-capture"],
                ["--cast-presentation-capture", str(output), "extra"],
                ["--field-presentation-capture"],
                ["--field-presentation-capture", str(output), "extra"],
            ):
                with self.subTest(arguments=arguments):
                    result = subprocess.run(
                        [str(BINARY), *arguments],
                        cwd=ROOT, capture_output=True, text=True, timeout=10,
                    )
                    self.assertNotEqual(result.returncode, 0)
                    self.assertFalse(output.exists())

    def test_failed_asset_initialization_cleans_up_partial_capture(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            assets = root / "assets/graphics"
            assets.mkdir(parents=True)
            (assets / "manifest.json").write_text("{}\n")
            output = root / "captures"
            environment = dict(os.environ, KILIX_FANTASY_ASSET_ROOT=str(root))
            result = subprocess.run(
                [str(BINARY), "--cast-presentation-capture", str(output)],
                cwd=ROOT, env=environment, capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stdout, "")
            # Exact stderr also rejects leak/error reports in sanitizer runs.
            self.assertEqual(result.stderr, "FAIL campaign-presentation capture\n")
            self.assertFalse((output / "candidates.json").exists())

    def test_graphics_run_without_archived_backdrop_files(self) -> None:
        manifest = json.loads((ROOT / "assets/graphics/manifest.json").read_text())
        with tempfile.TemporaryDirectory() as temporary:
            environment = self.painted_asset_root(Path(temporary), manifest)
            result = subprocess.run(
                [str(BINARY), "--graphics-test"], cwd=ROOT, env=environment,
                capture_output=True, text=True, timeout=120,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stderr, "")
            self.assertIn("resident-atlases=8 painted-backdrops=60", result.stdout)

    def test_missing_painted_stages_fail_without_publishing_candidates(self) -> None:
        for failure in ("missing-binding", "battle-file", "cast-file", "story-file", "field-file"):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as temporary:
                manifest = json.loads((ROOT / "assets/graphics/manifest.json").read_text())
                identifier = {
                    "story-file": "painted.cin.lantern-cut-rescue",
                    "field-file": "painted.field.z02.w0",
                }.get(failure, "painted.verdant-march")
                if failure == "missing-binding":
                    manifest["bitmaps"] = [row for row in manifest["bitmaps"]
                                           if row["id"] != "painted.battle-boss-23"]
                else:
                    for row in manifest["bitmaps"]:
                        if (row["id"] == identifier or
                                failure == "cast-file" and row["id"].startswith("painted.")):
                            row["png"] = "assets/graphics/missing-stage.png"
                root = Path(temporary)
                environment = self.painted_asset_root(root, manifest)
                output = root / "captures"
                arguments = {
                    "story-file": ["--cinematic-presentation-capture", "cin.lantern-cut-rescue"],
                    "cast-file": ["--cast-presentation-capture"],
                    "field-file": ["--field-presentation-capture"],
                }.get(failure, ["--battle-presentation-capture", "verdant-march"])
                result = subprocess.run(
                    [str(BINARY), *arguments, str(output)], cwd=ROOT, env=environment,
                    capture_output=True, text=True, timeout=60,
                )
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout, "")
                self.assertEqual(result.stderr, "FAIL campaign-presentation capture\n")
                self.assertFalse((output / "candidates.json").exists())


if __name__ == "__main__":
    unittest.main()
