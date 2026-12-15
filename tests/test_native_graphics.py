#!/usr/bin/env python3
"""Per-record graphics approval lifecycle and release-gate coverage."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import unittest

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))
SPEC = importlib.util.spec_from_file_location(
    "validate_native_graphics",
    TOOLS / "validate_native_graphics.py",
)
assert SPEC is not None and SPEC.loader is not None
VALIDATOR = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = VALIDATOR
SPEC.loader.exec_module(VALIDATOR)

MANIFEST = ROOT / "assets/graphics/manifest.json"
RULES = ROOT / "content/rules.json"


def scaffold_record() -> dict:
    return {
        "id": "example",
        "sha256": "a" * 64,
        "approval": VALIDATOR.default_approval(
            "scaffold", "procedural-repack", True
        ),
    }


class ApprovalLifecycleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        cls.rules = json.loads(RULES.read_text(encoding="utf-8"))
        cls.records = cls.manifest["atlases"] + cls.manifest["bitmaps"]
        # Later reviews supersede earlier decisions for a revised asset.
        approved = {}
        for ledger in sorted((ROOT / "assets/graphics/reviews").glob("*.json")):
            review = json.loads(ledger.read_text(encoding="utf-8"))
            approved.update({row["id"]: row for row in review["approved_assets"]})
        cls.review = {"approved_assets": list(approved.values())}

    def test_states_come_from_the_rules_contract(self) -> None:
        self.assertEqual(
            VALIDATOR.ASSET_STATES,
            self.rules["presentation"]["asset_states"],
        )
        self.assertEqual(
            VALIDATOR.APPROVAL_GATES,
            self.rules["presentation"]["approval_requires"],
        )
        self.assertEqual(VALIDATOR.RELEASE_STATE, "approved")

    def test_manifest_separates_painted_candidates_from_approval(self) -> None:
        histogram = VALIDATOR.approval_histogram(self.records)
        self.assertEqual(len(self.records), 172)
        self.assertEqual(histogram["candidate"] + histogram["approved"], 97)
        self.assertEqual(histogram["approved"], len(self.review["approved_assets"]))
        self.assertEqual(histogram["scaffold"], 64)
        self.assertEqual(histogram["concept"], 11)
        for record in self.records:
            if record["approval"]["state"] != "approved":
                self.assertIsNone(record["approval"]["review"])

    def test_native_tables_have_bound_masters_and_clear_stale_reviews(self) -> None:
        from sync_native_graphics_manifest import synchronize

        original = deepcopy(self.manifest)
        actual = set()
        for row in original["atlases"]:
            if row["approval"]["authoring"] != "native-redraw":
                continue
            actual.add(row["id"])
            broken = deepcopy(row)
            broken["native_sources"][0]["sha256"] = "0" * 64
            with self.assertRaisesRegex(ValueError, "pixel sources differ"):
                VALIDATOR.validate_atlas(broken)
            row["sha256"] = "0" * 64
        self.assertEqual(actual, {"environment", "interface", "items-effects", "vehicles"})
        for row in synchronize(original)["atlases"]:
            if row["id"] in actual:
                self.assertEqual(row["approval"], VALIDATOR.default_approval(
                    "candidate", "native-redraw", True))

    def test_generated_reductions_remain_scaffolds(self) -> None:
        authoring = [
            record["approval"]["authoring"] for record in self.records
        ]
        self.assertEqual(
            authoring.count("generated-source-reduction"), 60
        )
        self.assertEqual(authoring.count("procedural-repack"), 0)
        self.assertEqual(
            authoring.count("authored-source-reduction"), 4
        )
        self.assertEqual(authoring.count("reference-derivative"), 11)
        generated = [
            record for record in self.records
            if record["approval"]["authoring"]
            == "generated-source-reduction"
        ]
        self.assertTrue(all(
            record["approval"]["state"] == "scaffold"
            and record["approval"]["runtime_loaded"] is False
            and record["approval"]["review"] is None
            for record in generated
        ))

    def test_visual_approval_is_a_derived_aggregate(self) -> None:
        derived = VALIDATOR.derive_visual_approval(self.records)
        self.assertEqual(derived["contract_version"], 3)
        self.assertEqual(derived["release_scope"], "runtime-default-profile")
        self.assertEqual(derived["release_required_count"], 97)
        self.assertEqual(self.manifest["visual_approval"], derived)
        self.assertEqual(derived["state"], "concept")
        self.assertEqual(derived["default_profile_state"], "approved")
        self.assertFalse(derived["human_approved"])
        self.assertTrue(derived["visually_approved"])
        self.assertEqual(derived["approved_scene_ids"], sorted({
            scene for row in self.review["approved_assets"]
            for scene in row["scene_ids"]
        }))

    def test_assistant_approval_is_not_human_observation(self) -> None:
        record = deepcopy(next(row for row in self.records
                               if row["approval"]["state"] == "approved"))
        self.assertEqual(VALIDATOR.validate_approval(record["id"], record, True),
                         "approved")
        aggregate = VALIDATOR.derive_visual_approval([record])
        self.assertTrue(aggregate["visually_approved"])
        self.assertFalse(aggregate["human_approved"])
        record["approval"]["review"]["reviewer_kind"] = "human"
        self.assertTrue(VALIDATOR.derive_visual_approval([record])["human_approved"])

    def test_retired_and_reference_assets_do_not_block_runtime_approval(self) -> None:
        approved = deepcopy(next(row for row in self.records
                                 if row["approval"]["state"] == "approved"))
        retired = next(row for row in self.records if row["id"] == "characters")
        reference = next(row for row in self.records if row["id"].startswith("cin."))
        for record in (retired, reference):
            VALIDATOR.validate_approval(record["id"], record, False)
        aggregate = VALIDATOR.derive_visual_approval([approved, retired, reference])
        self.assertEqual(aggregate["release_required_count"], 1)
        self.assertEqual(aggregate["state"], "concept")
        self.assertEqual(aggregate["default_profile_state"], "approved")
        self.assertTrue(aggregate["visually_approved"])
        self.assertFalse(aggregate["human_approved"])

    def test_retired_backdrops_are_outside_runtime_release_scope(self) -> None:
        backdrop = deepcopy(next(row for row in self.records
                                 if row["id"] in VALIDATOR.BACKDROP_IDS))
        VALIDATOR.validate_approval(backdrop["id"], backdrop, False)
        aggregate = VALIDATOR.derive_visual_approval([backdrop])
        self.assertEqual(aggregate["release_required_count"], 0)
        self.assertFalse(aggregate["visually_approved"])
        backdrop["approval"]["runtime_loaded"] = True
        with self.assertRaisesRegex(ValueError, "misreports"):
            VALIDATOR.validate_approval(backdrop["id"], backdrop, False)

    def test_legacy_sync_preserves_painted_assets_and_retirement(self) -> None:
        from sync_native_graphics_manifest import synchronize

        updated = synchronize(deepcopy(self.manifest))
        before = {row["id"]: row for row in self.records}
        after = {row["id"]: row for row in updated["atlases"] + updated["bitmaps"]}
        self.assertEqual(set(before), set(after))
        for identifier, record in before.items():
            if identifier.startswith("painted") or identifier == "enemies-painted":
                self.assertEqual(after[identifier], record)
            self.assertEqual(after[identifier]["approval"]["runtime_loaded"],
                             record["approval"]["runtime_loaded"])
        self.assertEqual(updated["visual_approval"], self.manifest["visual_approval"])

    def test_legacy_sync_preserves_revised_source_lineage(self) -> None:
        from sync_native_graphics_manifest import synchronize_sources

        sources = json.loads((ROOT / "assets/graphics/source-manifest.json").read_text())
        self.assertEqual(synchronize_sources(deepcopy(sources)), sources)

    def test_empty_runtime_scope_cannot_claim_visual_approval(self) -> None:
        reference = next(row for row in self.records if row["id"].startswith("cin."))
        for records in ([], [reference]):
            with self.subTest(records=len(records)):
                aggregate = VALIDATOR.derive_visual_approval(records)
                self.assertEqual(aggregate["release_required_count"], 0)
                self.assertFalse(aggregate["visually_approved"])
                self.assertFalse(aggregate["human_approved"])

    def test_unrecognized_reviewer_kind_is_rejected(self) -> None:
        record = deepcopy(next(row for row in self.records
                               if row["approval"]["state"] == "approved"))
        for kind in ("automatic-validator", None, [], 1):
            with self.subTest(kind=kind):
                record["approval"]["review"]["reviewer_kind"] = kind
                with self.assertRaisesRegex(ValueError, "unknown reviewer kind"):
                    VALIDATOR.validate_approval(record["id"], record, True)

    def test_review_record_matches_the_approved_asset_bytes(self) -> None:
        approved = {row["id"]: row for row in self.records
                    if row["approval"]["state"] == "approved"}
        self.assertEqual(set(approved),
                         {row["id"] for row in self.review["approved_assets"]})
        for entry in self.review["approved_assets"]:
            record = approved[entry["id"]]
            self.assertEqual(entry["approved_sha256"],
                             VALIDATOR.record_checksum(record))
            self.assertEqual(entry["scene_ids"], record["approval"]["review"]["scene_ids"])
            self.assertEqual({frame["variant"] for frame in entry["captures"]},
                             {"exact-1x", "large-text", "grayscale", "high-contrast"})

    def test_cropped_painted_plates_preserve_the_source_pixels(self) -> None:
        sources = json.loads((ROOT / "assets/graphics/source-manifest.json")
                             .read_text(encoding="utf-8"))["assets"]
        cropped = [record for record in self.manifest["bitmaps"]
                   if "source_crop" in record]
        self.assertTrue(cropped)
        for record in cropped:
            with self.subTest(asset=record["id"]):
                masters = [source for source in sources
                           if record["png"] in source["used_by"]]
                self.assertEqual(len(masters), 1)
                self.assertEqual(record["approval"]["authoring"],
                                 "authored-painted-master")
                crop = record["source_crop"]
                with Image.open(ROOT / masters[0]["path"]) as source:
                    self.assertTrue(0 <= crop[0] < crop[2] <= source.width)
                    self.assertTrue(0 <= crop[1] < crop[3] <= source.height)
                    expected = source.convert("RGBA").crop(crop)
                    if "channel_bits" in record:
                        mask = (255 << (8 - record["channel_bits"])) & 255
                        expected = expected.convert("RGB").point(lambda c: c & mask).convert("RGBA")
                for kind in ("png", "ppm"):
                    self.assertIn(record[kind], masters[0]["used_by"])
                    with Image.open(ROOT / record[kind]) as image:
                        self.assertEqual(image.size, expected.size)
                        self.assertEqual(image.convert("RGBA").tobytes(),
                                         expected.tobytes())

    def test_runtime_loaded_records_match_the_runtime(self) -> None:
        runtime = [
            record for record in self.records
            if record["approval"]["runtime_loaded"] is True
        ]
        self.assertEqual(len(runtime), 97)
        for record in self.records:
            if str(record["id"]).startswith("cin."):
                self.assertFalse(record["approval"]["runtime_loaded"])
                self.assertEqual(record["approval"]["state"], "concept")

    def test_untyped_approval_blocks_are_rejected(self) -> None:
        record = scaffold_record()
        del record["approval"]["profile"]
        with self.assertRaisesRegex(ValueError, "not fully typed"):
            VALIDATOR.validate_approval("example", record, True)

    def test_repack_cannot_claim_candidate(self) -> None:
        record = scaffold_record()
        record["approval"]["state"] = "candidate"
        with self.assertRaisesRegex(ValueError, "the ceiling is 'scaffold'"):
            VALIDATOR.validate_approval("example", record, True)

    def test_painted_candidates_require_the_painted_asset_class(self) -> None:
        record = scaffold_record()
        record["approval"] = VALIDATOR.default_approval(
            "candidate", "authored-painted-master", True)
        with self.assertRaisesRegex(ValueError, "is not a painted asset"):
            VALIDATOR.validate_approval("characters", record, True)
        self.assertEqual(VALIDATOR.validate_approval("painted-effects", record, True),
                         "candidate")
        record["approval"]["state"] = "approved"
        with self.assertRaisesRegex(ValueError, "without a fully typed review"):
            VALIDATOR.validate_approval("painted-effects", record, True)

    def test_painted_enemy_identity_order_is_binding(self) -> None:
        record = deepcopy(next(record for record in self.records
                               if record["id"] == "enemies-painted"))
        record["row_labels"][0], record["row_labels"][1] = (
            record["row_labels"][1], record["row_labels"][0])
        with self.assertRaisesRegex(ValueError, "painted identity table"):
            VALIDATOR.validate_painted_atlas(record)

    def test_generated_reduction_cannot_claim_candidate(self) -> None:
        record = scaffold_record()
        record["approval"]["state"] = "candidate"
        record["approval"]["authoring"] = "generated-source-reduction"
        with self.assertRaisesRegex(ValueError, "the ceiling is 'scaffold'"):
            VALIDATOR.validate_approval("example", record, True)

    def test_reference_derivative_cannot_leave_concept(self) -> None:
        record = scaffold_record()
        record["approval"]["authoring"] = "reference-derivative"
        with self.assertRaisesRegex(ValueError, "the ceiling is 'concept'"):
            VALIDATOR.validate_approval("example", record, True)

    def test_concept_art_is_never_loaded_by_the_runtime(self) -> None:
        record = scaffold_record()
        record["approval"]["state"] = "concept"
        with self.assertRaisesRegex(ValueError, "only a concept"):
            VALIDATOR.validate_approval("example", record, True)

    def test_review_requires_approval(self) -> None:
        record = scaffold_record()
        record["approval"]["review"] = {
            "reviewer": "unnamed",
            "reviewer_kind": "human",
            "date": "2026-07-27",
            "scene_ids": ["G-V1-01"],
            "gates": list(VALIDATOR.APPROVAL_GATES),
            "approved_sha256": record["sha256"],
        }
        with self.assertRaisesRegex(ValueError, "without being approved"):
            VALIDATOR.validate_approval("example", record, True)

    def test_approval_requires_native_redraw_and_a_full_review(self) -> None:
        record = scaffold_record()
        record["approval"]["state"] = "approved"
        with self.assertRaisesRegex(ValueError, "cannot be approved"):
            VALIDATOR.validate_approval("example", record, True)
        record["approval"]["authoring"] = "native-redraw"
        with self.assertRaisesRegex(ValueError, "fully typed review"):
            VALIDATOR.validate_approval("example", record, True)
        record["approval"]["review"] = {
            "reviewer": "unnamed",
            "reviewer_kind": "human",
            "date": "2026-07-27",
            "scene_ids": ["G-V1-01"],
            "gates": list(VALIDATOR.APPROVAL_GATES)[:-1],
            "approved_sha256": record["sha256"],
        }
        with self.assertRaisesRegex(ValueError, "every contract gate"):
            VALIDATOR.validate_approval("example", record, True)
        record["approval"]["review"]["gates"] = list(VALIDATOR.APPROVAL_GATES)
        self.assertEqual(
            VALIDATOR.validate_approval("example", record, True), "approved"
        )

    def test_a_repack_invalidates_an_existing_approval(self) -> None:
        record = scaffold_record()
        record["approval"] = {
            "state": "approved",
            "authoring": "native-redraw",
            "profile": "default",
            "runtime_loaded": True,
            "review": {
                "reviewer": "unnamed",
                "reviewer_kind": "human",
                "date": "2026-07-27",
                "scene_ids": ["G-V1-01"],
                "gates": list(VALIDATOR.APPROVAL_GATES),
                "approved_sha256": record["sha256"],
            },
        }
        approved = deepcopy(record["approval"])
        record["sha256"] = "b" * 64
        with self.assertRaisesRegex(ValueError, "checksum is stale"):
            VALIDATOR.validate_approval("example", record, True)
        carried = VALIDATOR.carried_approval(
            approved,
            VALIDATOR.default_approval(
                "scaffold", "procedural-repack", True
            ),
            True,
        )
        self.assertEqual(carried["state"], "scaffold")
        self.assertIsNone(carried["review"])
        self.assertEqual(
            VALIDATOR.validate_approval(
                "example", {"sha256": "b" * 64, "approval": carried}, True
            ),
            "scaffold",
        )

    def test_carry_forward_keeps_concept_records_at_concept(self) -> None:
        concept = VALIDATOR.default_approval(
            "concept", "reference-derivative", False
        )
        carried = VALIDATOR.carried_approval(concept, concept, True)
        self.assertEqual(carried["state"], "concept")
        self.assertEqual(
            VALIDATOR.carried_approval(None, concept, False), concept
        )


class ReleaseGateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        cls.records = manifest["atlases"] + manifest["bitmaps"]

    def run_validator(self, *arguments: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, "tools/validate_native_graphics.py", *arguments],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=False,
        )

    def test_validation_passes_with_a_state_histogram(self) -> None:
        result = self.run_validator()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("PASS native-graphics-approval", result.stdout)
        self.assertIn("scaffold=64", result.stdout)
        approved = sum(row["approval"]["state"] == "approved"
                       for row in self.records)
        self.assertIn(f"approved={approved}", result.stdout)

    def test_release_gate_matches_unapproved_records(self) -> None:
        blocked = sum(row["approval"]["profile"] == "default"
                      and row["approval"]["runtime_loaded"] is True
                      and row["approval"]["state"] != "approved"
                      for row in self.records)
        result = self.run_validator("--release")
        self.assertEqual(result.returncode, int(blocked > 0), result.stderr)
        if blocked:
            self.assertIn(
                f"RELEASE-BLOCKED native-graphics unapproved-default-profile={blocked}",
                result.stdout,
                result.stderr,
            )
        else:
            self.assertIn("PASS native-graphics-release", result.stdout)


if __name__ == "__main__":
    unittest.main()
