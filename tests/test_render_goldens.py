#!/usr/bin/env python3
"""Schema and pre-approval freeze tests for the render-golden ledger."""

from copy import deepcopy
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_render_goldens", ROOT / "tools" / "validate_render_goldens.py"
)
assert SPEC is not None and SPEC.loader is not None
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


BUILDER_SPEC = importlib.util.spec_from_file_location(
    "build_render_goldens", ROOT / "tools/build_render_goldens.py"
)
assert BUILDER_SPEC is not None and BUILDER_SPEC.loader is not None
BUILDER = importlib.util.module_from_spec(BUILDER_SPEC)
BUILDER_SPEC.loader.exec_module(BUILDER)


class RenderGoldenTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.ledger = json.loads(
            (ROOT / "content/render-goldens.json").read_text(encoding="utf-8")
        )
        cls.rules = json.loads(
            (ROOT / "content/rules.json").read_text(encoding="utf-8")
        )

    def validate(
        self,
        ledger: dict | None = None,
        rules: dict | None = None,
    ) -> dict:
        return VALIDATOR.validate_render_goldens(
            ledger if ledger is not None else self.ledger,
            rules if rules is not None else self.rules,
        )

    def test_checked_in_ledger_covers_the_proving_slice(self) -> None:
        report = self.validate()
        proving_slice = self.rules["presentation"]["proving_slice"]
        self.assertEqual(report["phase"], proving_slice["phase"])
        self.assertEqual(report["rows"], len(proving_slice["goldens"]))
        self.assertEqual(
            [entry["id"] for entry in self.ledger["goldens"]],
            proving_slice["goldens"],
        )
        self.assertEqual(
            [entry["scene"] for entry in self.ledger["goldens"]],
            proving_slice["scenes"],
        )

    def candidate_ledger(self) -> dict:
        ledger = deepcopy(self.ledger)
        for entry in ledger["goldens"]:
            entry.update(approval_state="candidate", checksum=None,
                         reviewer=None, approved_at=None,
                         must_prove_status="shown-pending-review")
        return ledger

    def test_reviewed_stills_keep_partial_motion_evidence(self) -> None:
        report = self.validate()
        self.assertEqual((report["approved"], report["frozen"]), (12, 12))
        self.assertEqual(report["evidence"], {"partial": 4, "shown": 8})
        candidate = self.candidate_ledger()
        candidate["goldens"][0]["must_prove_status"] = "shown"
        with self.assertRaisesRegex(VALIDATOR.GoldenError, "before review"):
            self.validate(ledger=candidate)

    def test_frozen_scene_binds_pixels_and_companions_without_trusting_crc(self) -> None:
        for index, companion in [(7, "reduced-flash"), (10, "text-revealed")]:
            with self.subTest(companion=companion), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                entry = deepcopy(self.ledger["goldens"][index])
                frames = {}
                data = bytearray(b"kilix-fantasy-scene-v1\0")
                data.extend(entry["id"].encode() + b"\0" + entry["scene"].encode() + b"\0")
                variants = {"exact-1x", "integer-4x", "grayscale", "large-text",
                            "high-contrast", companion}
                for n, variant in enumerate(sorted(variants)):
                    pixels = bytes((n, 22, 91))
                    filename = variant + ".ppm"
                    (root / filename).write_bytes(b"P6\n1 1\n255\n" + pixels)
                    frames[variant] = dict(slug=entry["scene"], file=filename, width=1,
                                           height=1, observed_crc32="00000000")
                    data.extend(variant.encode() + b"\x001x1\x00" + pixels)
                entry["checksum"] = hashlib.sha256(data).hexdigest()[:8]
                BUILDER.verify_row(entry, frames, root)
                saved = deepcopy(entry)
                for variant in sorted(variants):
                    filename = root / frames[variant]["file"]
                    before = filename.read_bytes()
                    filename.write_bytes(before[:-1] + b"!")
                    with self.assertRaisesRegex(BUILDER.GoldenBuildError, "differs"):
                        BUILDER.verify_row(entry, frames, root)
                    filename.write_bytes(before)
                del frames[companion]
                with self.assertRaisesRegex(BUILDER.GoldenBuildError, "variant set"):
                    BUILDER.verify_row(entry, frames, root)
                self.assertEqual(entry, saved)

    def test_no_golden_is_frozen_before_visual_approval(self) -> None:
        report = self.validate(ledger=self.candidate_ledger())
        self.assertEqual(report["approved"], 0)
        self.assertEqual(report["frozen"], 0)
        self.assertEqual(report["states"], {"candidate": 12})

    def test_checksum_on_a_candidate_row_is_rejected(self) -> None:
        ledger = self.candidate_ledger()
        ledger["goldens"][0]["checksum"] = "8a418cca"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "checksum must stay null until"
        ):
            self.validate(ledger=ledger)

    def test_reviewer_alone_cannot_freeze_a_candidate_row(self) -> None:
        ledger = self.candidate_ledger()
        ledger["goldens"][4]["reviewer"] = "art-director"
        ledger["goldens"][4]["checksum"] = "d1033c25"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "checksum must stay null until"
        ):
            self.validate(ledger=ledger)
        ledger = self.candidate_ledger()
        ledger["goldens"][4]["approved_at"] = "2026-07-27"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "approved_at must be null before approval"
        ):
            self.validate(ledger=ledger)

    def test_approval_requires_a_reviewer_date_and_checksum(self) -> None:
        ledger = self.candidate_ledger()
        ledger["goldens"][0]["approval_state"] = "approved"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "approval requires a reviewer"
        ):
            self.validate(ledger=ledger)
        ledger["goldens"][0]["reviewer"] = "art-director"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "approved_at must be an ISO date"
        ):
            self.validate(ledger=ledger)
        ledger["goldens"][0]["approved_at"] = "2026-07-27"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "approval requires a frozen checksum"
        ):
            self.validate(ledger=ledger)
        ledger["goldens"][0]["checksum"] = "8A418CCA"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "checksum must be null or lowercase 8-hex"
        ):
            self.validate(ledger=ledger)
        ledger["goldens"][0]["checksum"] = "8a418cca"
        report = self.validate(ledger=ledger)
        self.assertEqual((report["approved"], report["frozen"]), (1, 1))

    def test_approval_states_come_from_the_rules_vocabulary(self) -> None:
        ledger = deepcopy(self.ledger)
        ledger["goldens"][2]["approval_state"] = "signed-off"
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "approval state is not a rules state"
        ):
            self.validate(ledger=ledger)

    def test_rows_must_bind_the_rules_proving_slice_in_order(self) -> None:
        ledger = deepcopy(self.ledger)
        ledger["goldens"][1], ledger["goldens"][2] = (
            ledger["goldens"][2],
            ledger["goldens"][1],
        )
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "must bind the rules proving slice row"
        ):
            self.validate(ledger=ledger)
        ledger = deepcopy(self.ledger)
        ledger["goldens"] = ledger["goldens"][:-1]
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "must carry 12 rows"
        ):
            self.validate(ledger=ledger)

    def test_rows_need_grayscale_and_an_access_variant(self) -> None:
        ledger = deepcopy(self.ledger)
        ledger["goldens"][0]["variants"] = ["standard", "high-contrast"]
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "standard first and grayscale"
        ):
            self.validate(ledger=ledger)
        ledger["goldens"][0]["variants"] = ["standard", "grayscale"]
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "relevant access variant"
        ):
            self.validate(ledger=ledger)
        ledger["goldens"][0]["variants"] = [
            "standard", "grayscale", "colorblind"
        ]
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "unknown variants"
        ):
            self.validate(ledger=ledger)

    def test_captures_are_per_row_and_carry_a_scaled_qualification(
        self,
    ) -> None:
        ledger = deepcopy(self.ledger)
        ledger["goldens"][1]["capture"] = deepcopy(
            ledger["goldens"][0]["capture"]
        )
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "native_png must be"
        ):
            self.validate(ledger=ledger)
        ledger = deepcopy(self.ledger)
        ledger["goldens"][0]["capture"]["scale"] = 3
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "must name its integer scale"
        ):
            self.validate(ledger=ledger)
        ledger = deepcopy(self.ledger)
        ledger["goldens"][6]["capture"]["motion_seconds"] = 2
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "null or 3 to 10 seconds"
        ):
            self.validate(ledger=ledger)

    def test_ledger_binds_the_rules_freeze_prohibition(self) -> None:
        rules = deepcopy(self.rules)
        rules["presentation"]["evidence_policy"][
            "freeze_golden_before_visual_approval"
        ] = True
        with self.assertRaisesRegex(
            VALIDATOR.GoldenError, "forbid freezing a golden before approval"
        ):
            self.validate(rules=rules)


if __name__ == "__main__":
    unittest.main()
