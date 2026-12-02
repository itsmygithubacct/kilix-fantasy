#!/usr/bin/env python3
"""Schema, binding, and anti-inflation tests for the content dashboard."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_content_scale", ROOT / "tools" / "validate_content_scale.py"
)
assert SPEC is not None and SPEC.loader is not None
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


class ContentScaleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.dashboard = json.loads(
            (ROOT / "content/scale.json").read_text(encoding="utf-8")
        )
        cls.campaign = json.loads(
            (ROOT / "content/campaign.json").read_text(encoding="utf-8")
        )
        cls.rules = json.loads(
            (ROOT / "content/rules.json").read_text(encoding="utf-8")
        )

    def validate(
        self,
        dashboard: dict | None = None,
        campaign: dict | None = None,
    ) -> dict:
        return VALIDATOR.validate_dashboard(
            dashboard if dashboard is not None else self.dashboard,
            campaign if campaign is not None else self.campaign,
            self.rules,
        )

    def test_checked_in_dashboard_matches_authored_content(self) -> None:
        report = self.validate()
        self.assertEqual((report["met"], report["total"]), (17, 17))
        self.assertEqual(
            (report["subtargets_met"], report["subtargets_total"]), (3, 3)
        )
        self.assertEqual(report["metrics"]["major_hubs"], 10)
        self.assertEqual(report["metrics"]["major_sites"], 24)
        self.assertEqual(report["metrics"]["minor_interiors"], 80)
        self.assertEqual(report["metrics"]["enemy_records"], 100)
        self.assertEqual(report["metrics"]["encounter_formations"], 167)
        self.assertEqual(report["metrics"]["optional_sequences"], 26)
        self.assertEqual(report["metrics"]["character_stories"], 12)
        self.assertEqual(report["metrics"]["spells_arts"], 61)
        self.assertEqual(report["metrics"]["shop_inventories"], 30)
        self.assertEqual(report["metrics"]["weapons"], 48)
        self.assertEqual(report["metrics"]["defensive_gear"], 72)
        self.assertEqual(report["metrics"]["relics"], 48)
        self.assertEqual(report["metrics"]["goods"], 80)
        self.assertEqual(report["submetrics"]["boss_setpieces"], 24)

    def test_targets_are_exact_and_cannot_be_lowered(self) -> None:
        dashboard = deepcopy(self.dashboard)
        dashboard["targets"]["enemy_records"] = 20
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "scale targets differ"
        ):
            self.validate(dashboard=dashboard)

    def test_enemy_families_cover_each_enemy_once(self) -> None:
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["enemy_families"][1]["members"] = [
            "Bogjelly Knight"
        ]
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "classify every enemy exactly once"
        ):
            self.validate(dashboard=dashboard)

    def test_catalog_records_cannot_inflate_unreachable_counts(self) -> None:
        dashboard = deepcopy(self.dashboard)
        campaign = deepcopy(self.campaign)
        campaign["enemies"].append(deepcopy(campaign["enemies"][-1]))
        campaign["enemies"][-1]["name"] = "Unplaced Ledger Beast"
        dashboard["classifications"]["enemy_families"][-1][
            "members"
        ].append("Unplaced Ledger Beast")
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "must all appear in authored encounters"
        ):
            self.validate(dashboard=dashboard, campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["encounters"].append(deepcopy(campaign["encounters"][-1]))
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "must all be reachable"
        ):
            self.validate(campaign=campaign)

    def test_boss_counts_require_distinct_locked_setpieces(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["encounters"][-1] = deepcopy(campaign["encounters"][-2])
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "set-piece signatures must be unique"
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["encounters"][-1]["escape"] = "normal"
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "locked defeat-all encounters"
        ):
            self.validate(campaign=campaign)

    def test_classifications_must_bind_to_campaign(self) -> None:
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["sites"][0]["event"] = (
            "event.absent-site"
        )
        with self.assertRaisesRegex(VALIDATOR.ScaleError, "references no event"):
            self.validate(dashboard=dashboard)

    def test_classification_references_cannot_inflate_counts(self) -> None:
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["optional_sequences"][1]["event"] = (
            dashboard["classifications"]["optional_sequences"][0]["event"]
        )
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "optional sequence events must be unique"
        ):
            self.validate(dashboard=dashboard)
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["interiors"][1]["anchor"] = (
            dashboard["classifications"]["interiors"][0]["anchor"]
        )
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "interior anchors must be unique"
        ):
            self.validate(dashboard=dashboard)
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["interiors"][1]["zone"] = (
            dashboard["classifications"]["interiors"][0]["zone"]
        )
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "interior zones must be unique"
        ):
            self.validate(dashboard=dashboard)
        campaign = deepcopy(self.campaign)
        interior_zones = [
            zone for zone in campaign["zones"]
            if zone["kind"] == "minor-interior"
        ]
        interior_zones[1]["variants"][0]["rows"] = deepcopy(
            interior_zones[0]["variants"][0]["rows"]
        )
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError,
            "minor-interior layouts must be distinct",
        ):
            self.validate(campaign=campaign)

    def test_character_stories_cover_the_permanent_roster_once(self) -> None:
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["character_stories"][1]["member"] = (
            dashboard["classifications"]["character_stories"][0]["member"]
        )
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "permanent member in order"
        ):
            self.validate(dashboard=dashboard)
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["optional_sequences"] = (
            dashboard["classifications"]["optional_sequences"][:-1]
        )
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "character stories must be optional"
        ):
            self.validate(dashboard=dashboard)
        dashboard = deepcopy(self.dashboard)
        dashboard["classifications"]["character_stories"][0]["art"] = (
            "command.oath"
        )
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "complete two-command permanent kits"
        ):
            self.validate(dashboard=dashboard)

    def test_shop_network_partitions_listings_and_covers_every_hub_world(
        self,
    ) -> None:
        campaign = deepcopy(self.campaign)
        campaign["services"][19]["shop_start"] = 25
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError,
            "partition every listing exactly once",
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        manyroad_shop = next(
            event for event in campaign["events"]
            if event["id"] == "event.manyroad-travel-shop"
        )
        manyroad_shop["zone"] = 3
        with self.assertRaisesRegex(
            VALIDATOR.ScaleError, "cover every hub in every world"
        ):
            self.validate(campaign=campaign)


if __name__ == "__main__":
    unittest.main()
