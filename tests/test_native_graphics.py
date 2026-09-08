#!/usr/bin/env python3
"""Per-record graphics approval lifecycle and release-gate coverage."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import unittest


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
        self.assertEqual(len(self.records), 164)
        self.assertEqual(histogram["candidate"], 72)
        self.assertEqual(histogram["approved"], 0)
        self.assertEqual(histogram["scaffold"], 81)
        self.assertEqual(histogram["concept"], 11)
        for record in self.records:
            self.assertIsNone(record["approval"]["review"])

    def test_generated_reductions_remain_scaffolds(self) -> None:
        authoring = [
            record["approval"]["authoring"] for record in self.records
        ]
        self.assertEqual(
            authoring.count("generated-source-reduction"), 73
        )
        self.assertEqual(authoring.count("procedural-repack"), 4)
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
            and record["approval"]["runtime_loaded"] is True
            and record["approval"]["review"] is None
            for record in generated
        ))

    def test_visual_approval_is_a_derived_aggregate(self) -> None:
        derived = VALIDATOR.derive_visual_approval(self.records)
        self.assertEqual(self.manifest["visual_approval"], derived)
        self.assertEqual(derived["state"], "concept")
        self.assertEqual(derived["default_profile_state"], "scaffold")
        self.assertFalse(derived["human_approved"])
        self.assertEqual(derived["approved_scene_ids"], [])

    def test_runtime_loaded_records_match_the_runtime(self) -> None:
        runtime = [
            record for record in self.records
            if record["approval"]["runtime_loaded"] is True
        ]
        self.assertEqual(len(runtime), 153)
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
        self.assertIn("scaffold=81", result.stdout)
        self.assertIn("approved=0", result.stdout)

    def test_release_gate_fails_while_assets_are_unapproved(self) -> None:
        result = self.run_validator("--release")
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn(
            "RELEASE-BLOCKED native-graphics unapproved-default-profile=164",
            result.stdout,
        )


if __name__ == "__main__":
    unittest.main()
