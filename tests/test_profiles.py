#!/usr/bin/env python3
"""Schema and drift tests for the public parity and rules contracts."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "validate_profiles", ROOT / "tools" / "validate_profiles.py"
)
assert SPEC is not None and SPEC.loader is not None
VALIDATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VALIDATOR)


class ProfileContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.profiles = json.loads(
            (ROOT / "content/profiles.json").read_text(encoding="utf-8")
        )
        cls.rules = json.loads(
            (ROOT / "content/rules.json").read_text(encoding="utf-8")
        )
        cls.campaign = json.loads(
            (ROOT / "content/campaign.json").read_text(encoding="utf-8")
        )
        cls.header = (ROOT / "src/game.h").read_text(encoding="utf-8")
        cls.source = "\n".join(path.read_text(encoding="utf-8")
                               for path in sorted((ROOT / "src").glob("*.c")))

    def validate(
        self,
        profiles: dict | None = None,
        rules: dict | None = None,
        campaign: dict | None = None,
    ) -> dict:
        return VALIDATOR.validate_contracts(
            profiles if profiles is not None else self.profiles,
            rules if rules is not None else self.rules,
            root=ROOT,
            campaign=campaign if campaign is not None else self.campaign,
            header_text=self.header,
            source_text=self.source,
        )

    def test_checked_in_contracts_match_runtime_and_campaign(self) -> None:
        report = self.validate()
        self.assertEqual(report["requirements"], 158)
        self.assertEqual(
            tuple(report["primary"][key]
                  for key in ("done", "partial", "missing")),
            (82, 1, 0),
        )
        self.assertEqual(
            tuple(report["secondary"][key]
                  for key in ("done", "partial", "missing")),
            (0, 3, 9),
        )
        self.assertEqual(
            tuple(report["presentation"][key]
                  for key in ("done", "partial", "missing")),
            (0, 45, 18),
        )
        self.assertEqual(self.profiles["contract_version"], 4)
        self.assertEqual(report["stable_ids"], 1283)
        self.assertEqual(report["save_bytes"], 8192)
        self.assertEqual(report["save_version"], 12)
        self.assertEqual(report["contract_version"], 42)

    def test_requirement_inventory_is_exact_and_ordered(self) -> None:
        profiles = deepcopy(self.profiles)
        profiles["requirements"][1]["id"] = profiles["requirements"][0]["id"]
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "missing, duplicated, or out of canonical order"
        ):
            self.validate(profiles=profiles)

    def test_status_and_claims_cannot_overstate_evidence(self) -> None:
        profiles = deepcopy(self.profiles)
        profiles["requirements"][0]["evidence"] = []
        with self.assertRaisesRegex(VALIDATOR.ContractError, "has no evidence"):
            self.validate(profiles=profiles)
        profiles = deepcopy(self.profiles)
        profiles["claims"]["primary"] = "complete"
        with self.assertRaisesRegex(VALIDATOR.ContractError, "must be in-development"):
            self.validate(profiles=profiles)
        profiles = deepcopy(self.profiles)
        profiles["claims"]["presentation"] = "complete"
        with self.assertRaisesRegex(VALIDATOR.ContractError, "must be in-development"):
            self.validate(profiles=profiles)

    def test_evidence_paths_must_be_safe_and_present(self) -> None:
        profiles = deepcopy(self.profiles)
        profiles["requirements"][0]["evidence"] = ["../private-note.md"]
        with self.assertRaisesRegex(VALIDATOR.ContractError, "unsafe or absent"):
            self.validate(profiles=profiles)

    def test_presentation_done_requires_visual_review_evidence(self) -> None:
        profiles = deepcopy(self.profiles)
        entry = next(
            requirement
            for requirement in profiles["requirements"]
            if requirement["id"].startswith("KF-CLASSIC-")
        )
        entry["status"] = "done"
        entry["evidence"] = ["tools/validate_native_graphics.py"]
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "without visual-review evidence"
        ):
            self.validate(profiles=profiles)
        entry["evidence"].append("review:in-context-scene-review")
        self.validate(profiles=profiles)

    def test_presentation_approval_registry_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        del rules["presentation"]["approval_registry"]
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "presentation contract"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["presentation"]["approval_registry"][
            "record_scope"
        ] = "subset"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "approval registry differs"
        ):
            self.validate(rules=rules)

    def test_active_and_wait_pause_semantics_are_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["clock"]["wait_mode_pauses"].remove("target-select")
        with self.assertRaisesRegex(VALIDATOR.ContractError, "Wait-mode pauses"):
            self.validate(rules=rules)

    def test_cadence_matrix_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["clock"]["cadence_matrix"]["render_rates_hz"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "cadence render rates"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["clock"]["cadence_matrix"]["hard_pause_freezes"].remove(
            "form-timers"
        )
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "hard-pause freeze set"
        ):
            self.validate(rules=rules)

    def test_performance_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["performance"]["render_rates_hz"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "performance render rates"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["performance"]["budgets"]["graphics_bytes"] += 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "performance budgets"
        ):
            self.validate(rules=rules)

    def test_production_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["production"]["writable_paths"]["reject"].pop()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "production writable-path"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["production"]["diagnostic_log"]["capacity_bytes"] += 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "production diagnostic-log"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["production"]["soak"]["wall_qualification_seconds"] -= 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "production soak"
        ):
            self.validate(rules=rules)

    def test_npc_presentation_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["npc_presentation"]["reusable_rows"]["civilian"] -= 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "NPC presentation breadth"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["npc_presentation"]["portrait_expressions"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "NPC presentation breadth"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["speakers"][0]["sprite"] += 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "campaign supporting cast"
        ):
            self.validate(campaign=campaign)

    def test_battle_settings_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["clock"]["battle_settings"]["menu_order"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "battle settings menu order"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["clock"]["battle_settings"]["auto_battle"] = "automatic"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "auto-battle policy"
        ):
            self.validate(rules=rules)

    def test_comprehensive_settings_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["settings"]["menu_order"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "game settings menu order"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["settings"]["audio_buses"].remove("ambience")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "settings audio buses"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["settings"]["persistence"] = "separate-config-file"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "save-compatible defaults"
        ):
            self.validate(rules=rules)

    def test_enemy_ai_feature_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["enemy_ai"]["pattern_weights"][0][0] -= 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "pattern weights"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["enemy_ai"]["feature_matrix"].remove("multipart-bosses")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "feature matrix"
        ):
            self.validate(rules=rules)

    def test_special_sequence_and_reward_contracts_are_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["special_sequences"]["kinds"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "special sequence kinds"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["battle_rewards"]["enemy_credit"] = "all-present"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "enemy-credit policy"
        ):
            self.validate(rules=rules)

    def test_battle_explanation_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["battle_explanations"]["categories"].remove("counter")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "battle explanation categories"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["battle_explanations"]["visibility_policy"]["counter"] = \
            "always-visible"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "visibility policy"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["battle_explanations"]["current_encoding"][
            "element_outcome_shift"
        ] = 8
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "current battle explanation encoding"
        ):
            self.validate(rules=rules)

    def test_save_boundary_matrix_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["save"]["stable_boundaries"].remove("protected-ledger")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "stable save boundaries"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["save"]["reserved_domains"].remove("rng")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "reserved save domains"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["save"]["boundary_matrix"]["case_count"] = 18
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "save boundary case count"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["save"]["slot_system"]["manual_slots"] = 2
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "save slot system"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["save"]["slot_system"]["startup_order"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "save slot system"
        ):
            self.validate(rules=rules)

    def test_target_and_effect_record_schemas_are_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["targets"]["record_schema"]["required_fields"].remove("selection")
        with self.assertRaisesRegex(VALIDATOR.ContractError, "target record schema"):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["effects"]["record_schema"]["effect_list_limit"] = 65
        with self.assertRaisesRegex(VALIDATOR.ContractError, "effect record schema"):
            self.validate(rules=rules)

    def test_magic_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["magic"]["negative_fixture_count"] = 15
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "magic negative fixture count"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["magic"]["field_effects"].remove("escape")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "magic field effects"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["magic"]["category_counts"]["revival"] = 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "magic category breadth"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["magic"]["ability_browser"]["sorts"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "ability browser sorts"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["magic"]["ability_browser"]["filters"].remove("learnable")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "ability browser filters"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["magic"]["ability_browser"]["pseudo_layout"][
            "column_budget"
        ] = 48
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "ability browser pseudo layout"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["spells"][0]["animation"] = 1
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "spell animation indices"
        ):
            self.validate(campaign=campaign)

    def test_world_transformation_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["world_transformation"]["domains"].remove("music")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "world transformation domains"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["world_transformation"]["migration_versions"] = [10, 11]
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "world transformation migration versions"
        ):
            self.validate(rules=rules)

    def test_audio_state_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["audio_state"]["states"].remove("boss")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "audio states"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["audio_state"]["transients_ms"]["victory"] = 1000
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "audio transient durations"
        ):
            self.validate(rules=rules)

    def test_campaign_route_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["campaign_routes"]["profiles"].remove("major-world-state")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "campaign route profiles"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["campaign_routes"]["save_roundtrips_per_profile"] = 4
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "campaign route save count"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["campaign_routes"]["endgame_party_viability"][
            "roster_sizes"
        ].remove(10)
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "endgame party viability"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["campaign_routes"]["endgame_party_viability"][
            "resolution"
        ] = "instant"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "endgame party viability"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["field_guide"]["pages"].remove("history")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "Field Guide pages"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["field_guide"]["bestiary_visibility"]["unseen"] = "name-only"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "Field Guide bestiary privacy"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["field_guide"]["leads"][0]["id"] = "lead.changed"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "stable lead IDs"
        ):
            self.validate(campaign=campaign)

    def test_dungeon_interaction_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["dungeon_interactions"]["activation"]["hidden"] = (
            "action-exact-or-adjacent"
        )
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "interaction activation"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["dungeon_interactions"]["template_roles"].remove("shortcut")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "template roles"
        ):
            self.validate(rules=rules)

    def test_town_service_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["town_services"]["roles"].remove("checkpoint")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "town service roles"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["town_services"]["price_rounding"] = "nearest"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "town price rounding"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["town_templates"][0]["roles"]["formation"] = (
            "event.lumen-route-board"
        )
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "town service role binding"
        ):
            self.validate(campaign=campaign)
        rules = deepcopy(self.rules)
        rules["town_services"]["regional_shop_inventories"] = 29
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "regional shop inventory count"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["services"][19]["shop_start"] = 25
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "regional shop listing partition"
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        manyroad_shop = next(
            event for event in campaign["events"]
            if event["id"] == "event.manyroad-travel-shop"
        )
        manyroad_shop["zone"] = 3
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "regional shop hub-world coverage"
        ):
            self.validate(campaign=campaign)

    def test_encounter_kit_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["encounter_kits"]["roles"].remove("boss")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "encounter kit roles"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["encounter_kits"]["enemy_graphics"] = "catalog-index"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "enemy graphics policy"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["encounter_kits"]["enemy_catalog_capacity"] = 64
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "enemy catalog capacity"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["encounter_kits"]["region_formation_capacity"] = 4
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "region formation capacity"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["encounter_templates"][0]["roles"]["hazard"] = 45
        with self.assertRaisesRegex(
            VALIDATOR.ContractError,
            "roles overlap|role binding",
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["enemies"][-1]["sprite"] = 100
        with self.assertRaisesRegex(
            VALIDATOR.ContractError,
            "packaged-atlas mappings",
        ):
            self.validate(campaign=campaign)

    def test_character_story_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["character_stories"]["count"] = 11
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "character story count"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["character_stories"]["choice_policy"] = "single-response"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "dialogue contract"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["character_stories"]["art_count"] = 11
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "character story art contract"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["character_stories"]["audit"]["art_execution"] = "sampled"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "character story audit"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["character_stories"][0]["member"] = "roster.mira"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "character story identity"
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["character_stories"][0]["art"] = "command.oath"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "character story art binding"
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["events"][136]["requires"] = []
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "character story event binding"
        ):
            self.validate(campaign=campaign)

    def test_optional_world_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["optional_world"]["secrets"].pop()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "optional world secrets"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["optional_world"]["state_flag_count"] = 39
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "story or state breadth"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        recruit = next(
            event for event in campaign["events"]
            if event["id"] == "event.recruit-ilex"
        )
        recruit["requires"] = []
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "recruitment binding"
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        critical = next(
            lead for lead in campaign["field_guide"]["leads"]
            if lead["critical"]
        )
        critical["requires"].append("boss.bellray-heart")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError,
            "critical clues depend on optional completion",
        ):
            self.validate(campaign=campaign)

    def test_air_travel_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["air_travel"]["selection_modes"].remove("free-traversal")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "air travel selection modes"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["air_travel"]["landing_terrains"] = ["deep"]
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "air travel landing contract"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["air_destinations"][0]["landing_x"] = 15
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "campaign air landing binding"
        ):
            self.validate(campaign=campaign)

    def test_party_information_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["party_information"]["pages"].remove("affinities")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "party information pages"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["party_information"]["derived_values"].remove("spell-cost")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "party information derived values"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["party_information"]["audit"]["catalog_counts"]["gear"] = 23
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "party information audit"
        ):
            self.validate(rules=rules)

    def test_loadout_management_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["loadout_management"]["operations"].remove("swap")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "loadout management operations"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["loadout_management"]["preserved_domains"].remove(
            "protected-goods"
        )
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "loadout preserved domains"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["loadout_management"]["audit"]["property_cases"] = 383
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "loadout management audit"
        ):
            self.validate(rules=rules)

    def test_item_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["items"]["role_counts"]["teaching"] = 11
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "item role coverage"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        campaign["items"][45]["policy"] = "consume"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "campaign item policy coverage"
        ):
            self.validate(campaign=campaign)

    def test_event_state_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["events"]["condition_types"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "event condition types"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["events"]["operation_types"].remove("inspect")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "event operation types"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["events"]["suspension_boundaries"].remove("shop-service")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "event suspension boundaries"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["events"]["transition_boundaries"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "event transition boundaries"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["events"]["recovery_boundaries"].remove("quit-restart")
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "event recovery boundaries"
        ):
            self.validate(rules=rules)
        campaign = deepcopy(self.campaign)
        inspection = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"] + script["skip"]
            if (
                instruction["op"] == "inspect"
                and instruction["args"][1] == "objective"
            )
        )
        inspection["args"][1] = "world-state"
        with self.assertRaisesRegex(
            VALIDATOR.ContractError,
            "campaign event state inspection coverage",
        ):
            self.validate(campaign=campaign)

    def test_enemy_ai_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["enemy_ai"]["trigger_priority"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "enemy AI trigger priority"
        ):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["enemy_ai"]["catalog_soak_actions"] = 3
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "catalog soak depth"
        ):
            self.validate(rules=rules)

    def test_resolution_priority_contract_is_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["actions"]["resolution_order"].reverse()
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "action resolution order"
        ):
            self.validate(rules=rules)

    def test_formation_and_objective_contracts_are_frozen(self) -> None:
        rules = deepcopy(self.rules)
        rules["formations"]["base_escape_attempts"]["pincer"] = 4
        with self.assertRaisesRegex(VALIDATOR.ContractError, "escape vectors"):
            self.validate(rules=rules)
        rules = deepcopy(self.rules)
        rules["objectives"]["battle_end_priority"].reverse()
        with self.assertRaisesRegex(VALIDATOR.ContractError, "battle end priority"):
            self.validate(rules=rules)

    def test_stable_ids_are_namespaced_and_unique(self) -> None:
        rules = deepcopy(self.rules)
        rules["stable_ids"]["collections"]["roster"][1] = \
            rules["stable_ids"]["collections"]["roster"][0]
        with self.assertRaisesRegex(VALIDATOR.ContractError, "globally unique"):
            self.validate(rules=rules)

    def test_save_manifest_must_match_runtime_constants(self) -> None:
        rules = deepcopy(self.rules)
        rules["save"]["payload_bytes"] = 2048
        with self.assertRaisesRegex(VALIDATOR.ContractError, "8192 bytes"):
            self.validate(rules=rules)

    def test_campaign_indices_must_retain_stable_bindings(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["name"] = "Renamed Slime"
        with self.assertRaisesRegex(VALIDATOR.ContractError, "stable enemy IDs"):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["roster"][0], campaign["roster"][1] = (
            campaign["roster"][1],
            campaign["roster"][0],
        )
        with self.assertRaisesRegex(
            VALIDATOR.ContractError,
            "stable roster IDs|character story identity",
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["speakers"][0], campaign["speakers"][1] = (
            campaign["speakers"][1],
            campaign["speakers"][0],
        )
        with self.assertRaisesRegex(
            VALIDATOR.ContractError,
            "stable speaker IDs|campaign supporting cast",
        ):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["commands"][0]["id"] = "command.changed"
        with self.assertRaisesRegex(VALIDATOR.ContractError, "stable command IDs"):
            self.validate(campaign=campaign)
        campaign = deepcopy(self.campaign)
        campaign["story_flags"][23], campaign["story_flags"][24] = (
            campaign["story_flags"][24],
            campaign["story_flags"][23],
        )
        with self.assertRaisesRegex(
            VALIDATOR.ContractError, "stable story flag IDs"
        ):
            self.validate(campaign=campaign)


if __name__ == "__main__":
    unittest.main()
