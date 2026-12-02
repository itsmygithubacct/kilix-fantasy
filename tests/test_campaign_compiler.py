#!/usr/bin/env python3
"""Negative and determinism tests for the campaign compiler."""

from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "compile_campaign", ROOT / "tools" / "compile_campaign.py"
)
assert SPEC is not None and SPEC.loader is not None
COMPILER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(COMPILER)


class CampaignCompilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.source = ROOT / "content" / "campaign.json"
        cls.campaign = json.loads(cls.source.read_text(encoding="utf-8"))

    def write(self, campaign: dict) -> Path:
        temporary = tempfile.NamedTemporaryFile(
            mode="w", suffix=".json", encoding="utf-8", delete=False
        )
        with temporary:
            json.dump(campaign, temporary)
        self.addCleanup(Path(temporary.name).unlink, missing_ok=True)
        return Path(temporary.name)

    def rejected(self, campaign: dict, pattern: str) -> None:
        with self.assertRaisesRegex(SystemExit, pattern):
            COMPILER.load_campaign(self.write(campaign))

    def test_checked_in_campaign_is_valid_and_deterministic(self) -> None:
        cinematic_ids = COMPILER.load_cinematic_ids(
            ROOT / "assets" / "graphics" / "cinematics" / "index.json"
        )
        loaded = COMPILER.load_campaign(self.source, cinematic_ids)
        first = COMPILER.render_header(loaded, self.source)
        second = COMPILER.render_header(loaded, self.source)
        self.assertEqual(first, second)

    def test_schema_and_catalog_order_are_frozen(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["schema_version"] = 10
        self.rejected(campaign, "schema_version must be 15")
        campaign = deepcopy(self.campaign)
        campaign["spells"][6], campaign["spells"][7] = (
            campaign["spells"][7],
            campaign["spells"][6],
        )
        self.rejected(campaign, "stable spell order")
        campaign = deepcopy(self.campaign)
        campaign["gear"][9], campaign["gear"][10] = (
            campaign["gear"][10],
            campaign["gear"][9],
        )
        self.rejected(campaign, "gear must preserve the legacy prefix")
        campaign = deepcopy(self.campaign)
        campaign["items"][0]["id"] = "item.changed"
        self.rejected(campaign, "items must preserve the legacy prefix")
        campaign = deepcopy(self.campaign)
        campaign["summons"][0], campaign["summons"][1] = (
            campaign["summons"][1],
            campaign["summons"][0],
        )
        self.rejected(campaign, "stable summon order")
        campaign = deepcopy(self.campaign)
        campaign["field_guide"]["leads"] = []
        self.rejected(campaign, "exactly 45 lead records")
        campaign = deepcopy(self.campaign)
        campaign["field_guide"]["leads"][0]["event"] = "event.unknown"
        self.rejected(campaign, "lead 0 event binding is invalid")
        campaign = deepcopy(self.campaign)
        campaign["field_guide"]["tutorials"][5]["flag"] = "story.unknown"
        self.rejected(campaign, "tutorial 5 values are invalid")

    def test_supporting_cast_and_dialogue_bindings_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["speakers"][0], campaign["speakers"][1] = (
            campaign["speakers"][1],
            campaign["speakers"][0],
        )
        self.rejected(campaign, "12-identity supporting-cast order")
        campaign = deepcopy(self.campaign)
        campaign["speakers"][1]["name"] = campaign["speakers"][0]["name"]
        self.rejected(campaign, "identity or native binding")
        campaign = deepcopy(self.campaign)
        campaign["speakers"][0]["sprite"] = 57
        self.rejected(campaign, "identity or native binding")
        campaign = deepcopy(self.campaign)
        campaign["speakers"][0]["portrait"] = 16
        self.rejected(campaign, "identity or native binding")
        campaign = deepcopy(self.campaign)
        event = next(
            entry for entry in campaign["events"]
            if "speakers" in entry
        )
        event["speakers"][0] = "speaker.unknown"
        self.rejected(campaign, "speaker bindings are invalid")
        campaign = deepcopy(self.campaign)
        event = next(
            entry for entry in campaign["events"]
            if "expressions" in entry
        )
        event["expressions"][0] = 4
        self.rejected(campaign, "speaker bindings are invalid")
        campaign = deepcopy(self.campaign)
        for event in campaign["events"]:
            if event.get("speakers"):
                for index, speaker in enumerate(event["speakers"]):
                    if speaker == "speaker.keeper-sen":
                        event["speakers"][index] = None
                        event["expressions"][index] = 0
        self.rejected(
            campaign,
            "every supporting-cast speaker needs an authored event binding",
        )

    def test_service_field_identity_requires_a_known_speaker_at_its_anchor(self) -> None:
        for value in (None, 1, [], "speaker.unknown"):
            with self.subTest(value=value):
                campaign = deepcopy(self.campaign)
                event = next(entry for entry in campaign["events"]
                             if entry["id"] == "event.interior-lumen-mallow-and-steel")
                event["field_speaker"] = value
                self.rejected(campaign, "field speaker binding is invalid")
        for change in ({"kind": "transition"}, {"x": 9}):
            with self.subTest(change=change):
                campaign = deepcopy(self.campaign)
                event = next(entry for entry in campaign["events"]
                             if entry["id"] == "event.interior-lumen-mallow-and-steel")
                event.update(change)
                self.rejected(campaign, "field speaker binding is invalid")

    def test_service_field_identity_is_optional_and_does_not_bind_dialogue(self) -> None:
        campaign = deepcopy(self.campaign)
        event = next(entry for entry in campaign["events"]
                     if entry["id"] == "event.interior-lumen-mallow-and-steel")
        del event["field_speaker"]
        loaded = COMPILER.load_campaign(self.write(campaign))
        header = COMPILER.render_header(loaded, self.source)
        row = next(line for line in header.splitlines()
                   if line.startswith('    {"event.interior-lumen-mallow-and-steel",'))
        self.assertIn("-1, {-1, -1, -1}, {0, 0, 0}", row)
        event["field_speaker"] = "speaker.mallow"
        loaded = COMPILER.load_campaign(self.write(campaign))
        header = COMPILER.render_header(loaded, self.source)
        row = next(line for line in header.splitlines()
                   if line.startswith('    {"event.interior-lumen-mallow-and-steel",'))
        self.assertIn("1, {-1, -1, -1}, {0, 0, 0}", row)

    def test_generated_header_contains_supporting_cast_catalog(self) -> None:
        cinematic_ids = COMPILER.load_cinematic_ids(
            ROOT / "assets" / "graphics" / "cinematics" / "index.json"
        )
        loaded = COMPILER.load_campaign(self.source, cinematic_ids)
        header = COMPILER.render_header(loaded, self.source)
        self.assertIn("#define FANTASY_SPEAKER_COUNT 12", header)
        self.assertIn("FANTASY_SPEAKERS[FANTASY_SPEAKER_COUNT]", header)
        self.assertIn('"speaker.keeper-sen", "Keeper Sen"', header)
        self.assertIn('"speaker.kilnmaster-hesh", "Kilnmaster Hesh"', header)
        self.assertIn("{0, -1, -1}, {0, 0, 0}", header)

    def test_dungeon_interactions_and_template_bindings_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["map_interactions"][0]["flag"] = None
        self.rejected(campaign, "map interaction 0 persistence is invalid")
        campaign = deepcopy(self.campaign)
        campaign["map_interactions"][3]["requires"] = []
        self.rejected(campaign, "map interaction 3 gate has no prerequisite")
        campaign = deepcopy(self.campaign)
        campaign["dungeon_templates"][0]["roles"]["treasure"] = (
            "interaction.rootglass-relay-whisper"
        )
        self.rejected(
            campaign, "dungeon template 0 identity or roles are invalid"
        )
        campaign = deepcopy(self.campaign)
        campaign["dungeon_templates"][0]["checkpoint"] = (
            "event.rootglass-relay-warden"
        )
        self.rejected(campaign, "dungeon template 0 checkpoint is invalid")

    def test_generated_header_contains_dungeon_catalogs(self) -> None:
        cinematic_ids = COMPILER.load_cinematic_ids(
            ROOT / "assets" / "graphics" / "cinematics" / "index.json"
        )
        loaded = COMPILER.load_campaign(self.source, cinematic_ids)
        header = COMPILER.render_header(loaded, self.source)
        self.assertIn("#define FANTASY_MAP_INTERACTION_COUNT 168", header)
        self.assertIn("#define FANTASY_MINOR_INTERIOR_COUNT 80", header)
        self.assertIn("#define FANTASY_DUNGEON_TEMPLATE_COUNT 1", header)
        self.assertIn("FANTASY_MAP_INTERACTIONS", header)
        self.assertIn("FANTASY_DUNGEON_TEMPLATES", header)

    def test_minor_interiors_have_paired_cross_zone_routes(self) -> None:
        campaign = deepcopy(self.campaign)
        entrance = next(
            interaction
            for interaction in campaign["map_interactions"]
            if interaction["id"].startswith("interaction.enter-minor-")
        )
        entrance["id"] += "-mismatch"
        self.rejected(campaign, "minor-interior entrance binding is invalid")
        campaign = deepcopy(self.campaign)
        exit_route = next(
            interaction
            for interaction in campaign["map_interactions"]
            if interaction["id"].startswith("interaction.leave-minor-")
        )
        exit_route["worlds"] = ["world.crowned"]
        self.rejected(
            campaign,
            "non-template interactions must be unconditional "
            "three-world interior routes",
        )

    def test_town_services_and_template_bindings_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["services"][17]["requires"] = ["story.ione-call"]
        self.rejected(
            campaign,
            "event 132 does not preserve service availability",
        )
        campaign = deepcopy(self.campaign)
        campaign["town_templates"][0]["roles"]["formation"] = (
            "event.lumen-route-board"
        )
        self.rejected(
            campaign,
            "town template 0 identity or roles are invalid",
        )
        campaign = deepcopy(self.campaign)
        campaign["services"][2]["buy_percent"] = 201
        self.rejected(campaign, "service 2 shop range is invalid")
        campaign = deepcopy(self.campaign)
        campaign["services"][19]["shop_start"] = 25
        self.rejected(
            campaign,
            "shop services must partition every listing exactly once",
        )

    def test_generated_header_contains_town_service_catalog(self) -> None:
        cinematic_ids = COMPILER.load_cinematic_ids(
            ROOT / "assets" / "graphics" / "cinematics" / "index.json"
        )
        loaded = COMPILER.load_campaign(self.source, cinematic_ids)
        header = COMPILER.render_header(loaded, self.source)
        self.assertIn("#define FANTASY_TOWN_TEMPLATE_COUNT 1", header)
        self.assertIn("#define FANTASY_SERVICE_COUNT 41", header)
        self.assertIn("#define FANTASY_ITEM_COUNT 80", header)
        self.assertIn("#define FANTASY_SHOP_COUNT 239", header)
        self.assertIn("FANTASY_TOWN_TEMPLATES", header)
        self.assertIn("town.lumen-crowned", header)

    def test_encounter_templates_and_sprite_mappings_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["sprite"] = 100
        self.rejected(campaign, "enemy 0 sprite is invalid")
        campaign = deepcopy(self.campaign)
        campaign["encounter_templates"][0]["roles"]["hazard"] = 45
        self.rejected(
            campaign,
            "encounter template 0 identity or roles are invalid",
        )
        campaign = deepcopy(self.campaign)
        campaign["encounter_templates"][0]["clue"] = (
            "event.lumen-route-board"
        )
        self.rejected(
            campaign,
            "encounter template 0 clue binding is invalid",
        )
        campaign = deepcopy(self.campaign)
        campaign["events"][126]["requires"].append("boss.bellray-heart")
        self.rejected(
            campaign,
            "encounter template 0 optional path is invalid",
        )

    def test_combat_catalog_capacities_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["enemies"].extend(
            deepcopy(campaign["enemies"][-1])
            for _ in range(COMPILER.MAX_ENEMY_RECORDS + 1 - len(campaign["enemies"]))
        )
        self.rejected(campaign, "enemy catalog exceeds 128 records")
        campaign = deepcopy(self.campaign)
        campaign["encounter_regions"][0]["encounters"] = [0] * (
            COMPILER.MAX_REGION_ENCOUNTERS + 1
        )
        self.rejected(campaign, "encounter region 0 values are invalid")

    def test_generated_header_contains_encounter_template_catalog(self) -> None:
        cinematic_ids = COMPILER.load_cinematic_ids(
            ROOT / "assets" / "graphics" / "cinematics" / "index.json"
        )
        loaded = COMPILER.load_campaign(self.source, cinematic_ids)
        header = COMPILER.render_header(loaded, self.source)
        self.assertIn("#define FANTASY_ENCOUNTER_TEMPLATE_COUNT 1", header)
        self.assertIn("#define FANTASY_ENEMY_CATALOG_COUNT 100", header)
        self.assertIn("FANTASY_ENCOUNTER_TEMPLATES", header)
        self.assertIn("encounter.glassfin-shoals", header)

    def test_character_story_bindings_and_programs_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["character_stories"][0]["member"] = "roster.mira"
        self.rejected(campaign, "character story 0 identity is invalid")
        campaign = deepcopy(self.campaign)
        campaign["events"][136]["requires"] = []
        self.rejected(campaign, "character story 0 completion binding is invalid")
        campaign = deepcopy(self.campaign)
        campaign["character_stories"][0]["art"] = "command.night-handoff"
        self.rejected(campaign, "character story 0 art binding is invalid")
        campaign = deepcopy(self.campaign)
        del campaign["character_stories"][0]["art"]
        self.rejected(campaign, "character story 0 fields are invalid")
        campaign = deepcopy(self.campaign)
        script = next(
            entry
            for entry in campaign["scripts"]
            if entry["id"] == "script.character-arden-open-gate"
        )
        script["program"][3]["args"][2] = 7
        self.rejected(campaign, "character story 0 script contract is invalid")

    def test_generated_header_contains_character_story_catalog(self) -> None:
        cinematic_ids = COMPILER.load_cinematic_ids(
            ROOT / "assets" / "graphics" / "cinematics" / "index.json"
        )
        loaded = COMPILER.load_campaign(self.source, cinematic_ids)
        header = COMPILER.render_header(loaded, self.source)
        self.assertIn("#define FANTASY_CHARACTER_STORY_COUNT 12", header)
        self.assertIn("#define FANTASY_FIELD_GUIDE_LEAD_COUNT 45", header)
        self.assertIn(
            "#define FANTASY_FIELD_GUIDE_CRITICAL_LEAD_COUNT 32", header
        )
        self.assertIn(
            "#define FANTASY_FIELD_GUIDE_TUTORIAL_COUNT 12", header
        )
        self.assertIn("FANTASY_FIELD_GUIDE_LEADS", header)
        self.assertIn("FANTASY_FIELD_GUIDE_TUTORIALS", header)
        self.assertIn("lead.last-atlas-confrontation", header)
        self.assertIn("tutorial.optional-clues", header)
        self.assertIn("FANTASY_CHARACTER_STORIES", header)
        self.assertIn("sidequest.arden-open-gate", header)
        self.assertIn("sidequest.edda-second-harbor", header)
        self.assertIn("command.relief-watch", header)
        self.assertIn("command.second-sounding", header)

    def test_air_destinations_and_safe_landing_bindings_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["air_destinations"][0]["name"] = ""
        self.rejected(campaign, "air destination 0 values are invalid")
        campaign = deepcopy(self.campaign)
        campaign["air_destinations"][0]["vehicle"] = "vehicle.unknown"
        self.rejected(campaign, "air destination 0 vehicle binding is invalid")
        campaign = deepcopy(self.campaign)
        campaign["air_destinations"][0]["world"] = "world.crowned"
        self.rejected(campaign, "air destination 0 world binding is invalid")
        campaign = deepcopy(self.campaign)
        campaign["air_destinations"][0]["approach_x"] = 14
        self.rejected(campaign, "approach lacks its landing marker")
        campaign = deepcopy(self.campaign)
        campaign["air_destinations"][0]["requires"] = ["story.unknown"]
        self.rejected(campaign, "air destination 0 flag contract is invalid")
        campaign = deepcopy(self.campaign)
        campaign["air_destinations"][3]["event"] = "event.phase-five-finale"
        self.rejected(campaign, "air destination 3 event binding is invalid")
        campaign = deepcopy(self.campaign)
        destination = campaign["air_destinations"][0]
        rows = campaign["zones"][0]["variants"][2]["rows"]
        row = list(rows[destination["landing_y"]])
        row[destination["landing_x"]] = "~"
        rows[destination["landing_y"]] = "".join(row)
        self.rejected(campaign, "air destination 0 landing is unsafe")

    def test_generated_header_contains_air_destination_catalog(self) -> None:
        cinematic_ids = COMPILER.load_cinematic_ids(
            ROOT / "assets" / "graphics" / "cinematics" / "index.json"
        )
        loaded = COMPILER.load_campaign(self.source, cinematic_ids)
        header = COMPILER.render_header(loaded, self.source)
        self.assertIn("#define FANTASY_AIR_DESTINATION_COUNT 4", header)
        self.assertIn("FANTASY_AIR_DESTINATIONS", header)
        self.assertIn("destination.gale-vigil", header)

    def test_generated_header_is_replaced_atomically(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            destination = Path(directory) / "generated.h"
            destination.write_text("old", encoding="utf-8")
            COMPILER.write_atomic(destination, "new\n")
            self.assertEqual(destination.read_text(encoding="utf-8"), "new\n")
            self.assertEqual(list(destination.parent.glob(".*.tmp")), [])

    def test_cli_requires_the_cinematic_catalog(self) -> None:
        result = subprocess.run(
            [
                sys.executable,
                str(ROOT / "tools" / "compile_campaign.py"),
                "--check-only",
                str(self.source),
            ],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("--cinematic-index", result.stderr)

    def test_start_must_be_in_bounds(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["start"]["x"] = -1
        self.rejected(campaign, "start position")
        campaign = deepcopy(self.campaign)
        campaign["start"]["y"] = COMPILER.HEIGHT
        self.rejected(campaign, "start position")

    def test_transition_destination_must_be_safe(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["events"][1]["next_x"] = COMPILER.WIDTH
        self.rejected(campaign, "transition destination")

    def test_authored_events_must_be_reachable(self) -> None:
        campaign = deepcopy(self.campaign)
        rows = campaign["zones"][3]["variants"][0]["rows"]
        for x, y in ((5, 3), (4, 4), (5, 5)):
            row = list(rows[y])
            row[x] = "#"
            rows[y] = "".join(row)
        self.rejected(campaign, "unreachable from every .* zone entry")

    def test_event_programs_are_finite_and_forward_only(self) -> None:
        campaign = deepcopy(self.campaign)
        script = next(
            entry
            for entry in campaign["scripts"]
            if any(
                instruction["op"] == "branch"
                for instruction in entry["program"]
            )
        )
        branch = next(
            instruction
            for instruction in script["program"]
            if instruction["op"] == "branch"
        )
        branch["args"][2] = 0
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        program = campaign["scripts"][0]["program"]
        program[-1:-1] = [
            {"op": "wait", "args": [1, 0, 0], "text": ""}
            for _ in range(33)
        ]
        self.rejected(campaign, "32-step resumable-event limit")
        campaign = deepcopy(self.campaign)
        flexible = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"]
            if instruction["op"] == "party-flex"
        )
        flexible["text"] = "roster.not-authored"
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        flexible = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"]
            if instruction["op"] == "party-flex"
        )
        flexible["text"] = campaign["roster"][
            flexible["args"][0]
        ]["id"]
        self.rejected(campaign, "instruction .* contract")

    def test_event_catalog_fits_the_save_continuation_index(self) -> None:
        campaign = deepcopy(self.campaign)
        while len(campaign["events"]) <= COMPILER.MAX_EVENT_RECORDS:
            campaign["events"].append(deepcopy(campaign["events"][-1]))
        self.rejected(campaign, "one-byte save index capacity")

    def test_service_world_bindings_are_enforced(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["services"][3]["worlds"] = ["world.manyroad"]
        self.rejected(campaign, "unavailable in one event world")

    def test_campaign_flag_cycles_are_rejected(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["events"][0]["requires"] = [
            "story.phase-five-finale"
        ]
        self.rejected(campaign, "unattainable campaign path")

    def test_semantic_story_flag_contracts_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["story_flags"][-1] = campaign["story_flags"][-2]
        self.rejected(campaign, "stable semantic order")
        campaign = deepcopy(self.campaign)
        campaign["events"][0]["requires"] = ["story.not-authored"]
        self.rejected(campaign, "flag contract")
        campaign = deepcopy(self.campaign)
        instruction = next(
            entry
            for script in campaign["scripts"]
            for entry in script["program"]
            if entry["op"] == "flag"
        )
        instruction["args"][1] = "story.not-authored"
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        instruction = next(
            entry
            for script in campaign["scripts"]
            for entry in script["program"]
            if entry["op"] == "objective"
        )
        instruction["args"][0] = 100
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        instruction = next(
            entry
            for script in campaign["scripts"]
            for entry in script["program"]
            if entry["op"] == "cinematic"
        )
        instruction["text"] = "../cinematic"
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        instruction = next(
            entry
            for script in campaign["scripts"]
            for entry in script["program"]
            if entry["op"] == "wager"
        )
        instruction["args"][1] = 0
        self.rejected(campaign, "instruction .* contract")

    def test_event_state_inspections_are_complete_and_strict(self) -> None:
        instructions = [
            instruction
            for script in self.campaign["scripts"]
            for instruction in script["program"] + script["skip"]
        ]
        inspections = [
            instruction
            for instruction in instructions
            if instruction["op"] == "inspect"
        ]
        self.assertEqual(
            {instruction["op"] for instruction in instructions},
            set(COMPILER.EVENT_OPCODES),
        )
        self.assertEqual(
            {instruction["args"][1] for instruction in inspections},
            set(COMPILER.EVENT_STATE_KINDS),
        )

        invalid_operands = {
            "inventory": COMPILER.MAX_INVENTORY_ITEMS,
            "party-owner": len(self.campaign["roster"]),
            "roster-state": -1,
            "boss-state": 0,
            "world-state": 1,
            "objective": 1,
        }
        for kind, invalid_operand in invalid_operands.items():
            with self.subTest(kind=kind):
                campaign = deepcopy(self.campaign)
                instruction = next(
                    instruction
                    for script in campaign["scripts"]
                    for instruction in script["program"] + script["skip"]
                    if (
                        instruction["op"] == "inspect"
                        and instruction["args"][1] == kind
                    )
                )
                instruction["args"][2] = invalid_operand
                self.rejected(campaign, "instruction .* contract")

        campaign = deepcopy(self.campaign)
        instruction = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"] + script["skip"]
            if instruction["op"] == "inspect"
        )
        instruction["args"][0] = 4
        self.rejected(campaign, "instruction .* contract")

        campaign = deepcopy(self.campaign)
        instruction = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"] + script["skip"]
            if instruction["op"] == "inspect"
        )
        instruction["args"][1] = "unknown-state"
        self.rejected(campaign, "instruction .* contract")

    def test_boss_state_inspection_requires_a_stable_completion_event(
        self,
    ) -> None:
        campaign = deepcopy(self.campaign)
        boss_event = next(
            event
            for event in campaign["events"]
            if event["kind"] == "boss" and event["arg"] == 5
        )
        boss_event["flag"] = None
        self.rejected(
            campaign,
            "boss-state inspection lacks a stable completion event",
        )

    def test_runtime_domains_are_enforced(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["shop"][0]["item"] = COMPILER.MAX_INVENTORY_ITEMS
        self.rejected(campaign, "reward is out of range")
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["ai"] = COMPILER.MAX_AI_PATTERN + 1
        self.rejected(campaign, "field ai")
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["hp"] = 0
        self.rejected(campaign, "field hp")

    def test_tactical_domains_are_enforced(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["encounters"][0]["formation"] = "diagonal"
        self.rejected(campaign, "formation type")
        campaign = deepcopy(self.campaign)
        campaign["encounters"][1]["objective"]["value"] = 0
        self.rejected(campaign, "survive objective")
        campaign = deepcopy(self.campaign)
        campaign["encounters"][4]["objective"]["target"] = 2
        self.rejected(campaign, "protect objective")
        campaign = deepcopy(self.campaign)
        campaign["encounters"][6]["objective"]["value"] = 32
        self.rejected(campaign, "scripted objective")
        campaign = deepcopy(self.campaign)
        campaign["encounters"][5]["escape"] = "normal"
        self.rejected(campaign, "boss escape")
        campaign = deepcopy(self.campaign)
        suppressed = next(
            encounter
            for encounter in campaign["encounters"]
            if encounter.get("rewards") == "none"
        )
        suppressed["rewards"] = "unbounded"
        self.rejected(campaign, "reward policy")
        campaign = deepcopy(self.campaign)
        campaign["encounters"][0]["party_limit"] = 0
        self.rejected(campaign, "party limit")
        campaign = deepcopy(self.campaign)
        campaign["encounters"][0]["reward_item"] = 0
        campaign["encounters"][0]["reward_quantity"] = 0
        self.rejected(campaign, "configured item reward")
        campaign = deepcopy(self.campaign)
        suppressed = next(
            encounter
            for encounter in campaign["encounters"]
            if encounter.get("rewards") == "none"
        )
        suppressed["reward_item"] = 0
        suppressed["reward_quantity"] = 1
        self.rejected(campaign, "suppressed rewards include an item")

    def test_affinities_and_traits_are_unambiguous(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["enemies"][4]["immune"] = ["ice"]
        self.rejected(campaign, "affinities overlap")
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["traits"] = ["spawn-add"]
        self.rejected(campaign, "requires transform")
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["resists"] = [[]]
        self.rejected(campaign, "field resists")
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["status_immunities"] = [{}]
        self.rejected(campaign, "status immunities")

    def test_phase_four_spell_and_gear_contracts_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["spells"][12]["target"] = "single-ally"
        self.rejected(campaign, "spell 12 effect contract")
        campaign = deepcopy(self.campaign)
        campaign["spells"][0]["flags"] = ["physical", "physical"]
        self.rejected(campaign, "spell 0 flags")
        campaign = deepcopy(self.campaign)
        campaign["gear"][0]["hooks"] = []
        self.rejected(campaign, "gear 0 slot or hook contract")
        campaign = deepcopy(self.campaign)
        campaign["gear"][8]["resists"] = ["shadow"]
        self.rejected(campaign, "gear 8 elemental affinities overlap")

    def test_phase_four_summon_learning_and_eligibility_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["summons"][0]["spells"][1]["spell"] = \
            campaign["summons"][0]["spells"][0]["spell"]
        self.rejected(campaign, "summon 0 learning list")
        campaign = deepcopy(self.campaign)
        campaign["summons"][0]["level_bonus"]["amount"] = 0
        self.rejected(campaign, "summon 0 level bonus")
        campaign = deepcopy(self.campaign)
        campaign["roster"][0]["summons"][0] = "summon.unknown"
        self.rejected(campaign, "roster member 0 traits or eligibility")
        campaign = deepcopy(self.campaign)
        campaign["commands"][0]["granted_spell"] = "spell.unknown"
        self.rejected(campaign, "command 0 scalar fields")

    def test_campaign_exercises_phase_two_matrix(self) -> None:
        self.assertEqual(
            {entry["formation"] for entry in self.campaign["encounters"]},
            set(COMPILER.FORMATIONS),
        )
        self.assertEqual(
            {
                entry["objective"]["kind"]
                for entry in self.campaign["encounters"]
            },
            set(COMPILER.OBJECTIVES),
        )

    def test_progression_and_command_modules_are_bounded(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["progression"]["xp_factor"] = True
        self.rejected(campaign, "progression contract")
        campaign = deepcopy(self.campaign)
        campaign["progression"]["reserve_xp_percent"] = 101
        self.rejected(campaign, "progression contract")
        campaign = deepcopy(self.campaign)
        campaign["commands"][0], campaign["commands"][1] = (
            campaign["commands"][1],
            campaign["commands"][0],
        )
        self.rejected(campaign, "stable command order")
        campaign = deepcopy(self.campaign)
        campaign["commands"][1]["sequence"] = []
        self.rejected(campaign, "behavior contract")
        campaign = deepcopy(self.campaign)
        campaign["commands"][3]["flags"] = ["physical", "physical"]
        self.rejected(campaign, "flags are invalid")
        campaign = deepcopy(self.campaign)
        campaign["commands"][4]["behavior"] = "direct"
        self.rejected(campaign, "every behavior module")

    def test_roster_identity_and_formation_contracts_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["roster"][0], campaign["roster"][1] = (
            campaign["roster"][1],
            campaign["roster"][0],
        )
        self.rejected(campaign, "stable roster order")
        campaign = deepcopy(self.campaign)
        campaign["roster"][0]["equipment"] = [1]
        self.rejected(campaign, "ineligible equipment")
        campaign = deepcopy(self.campaign)
        campaign["roster"][3]["initial_slot"] = 2
        self.rejected(campaign, "initial formation")
        campaign = deepcopy(self.campaign)
        campaign["roster"][13]["commands"] = ["command.oath"]
        self.rejected(campaign, "noncombatant contract")
        campaign = deepcopy(self.campaign)
        campaign["roster"][12]["initial_condition"] = "ready"
        self.rejected(campaign, "guest lifecycle")
        campaign = deepcopy(self.campaign)
        campaign["roster"][4]["sprite"] = 0
        self.rejected(campaign, "one native identity per member")

    def test_alternate_form_override_is_validated(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["forms"] = []
        self.rejected(campaign, "Stormwritten override")
        campaign = deepcopy(self.campaign)
        campaign["forms"][0]["roster"] = "roster.arden"
        self.rejected(campaign, "Stormwritten roster binding")
        campaign = deepcopy(self.campaign)
        campaign["forms"][0]["commands"] = []
        self.rejected(campaign, "traits or command kit")
        campaign = deepcopy(self.campaign)
        campaign["forms"][0]["duration"] = 0
        self.rejected(campaign, "field duration")
        campaign = deepcopy(self.campaign)
        campaign["forms"][0]["sprite"] = 1
        self.rejected(campaign, "Stormwritten sprite identity")

    def test_endgame_branch_form_and_reserve_contracts_are_strict(self) -> None:
        campaign = deepcopy(self.campaign)
        branch = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"]
            if instruction["op"] == "branch-flag"
        )
        branch["args"][1] = "story.not-authored"
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        branch = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"]
            if instruction["op"] == "branch-flag"
        )
        branch["args"][2] = 0
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        form = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"]
            if instruction["op"] == "form"
            and instruction["args"][1] >= 0
        )
        form["args"][0] = 0
        self.rejected(campaign, "instruction .* contract")
        campaign = deepcopy(self.campaign)
        reserve = next(
            instruction
            for script in campaign["scripts"]
            for instruction in script["program"]
            if instruction["op"] == "party"
            and instruction["args"][2] == -1
        )
        reserve["args"][2] = -2
        self.rejected(campaign, "instruction .* contract")

    def test_boolean_is_not_an_integer(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["encounters"][0]["boss"] = True
        self.rejected(campaign, "boss marker")

    def test_cinematic_hooks_are_semantic_and_boss_only(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["encounters"][0]["on_complete_cinematic"] = "cin.not-a-boss"
        self.rejected(campaign, "requires a boss")
        campaign = deepcopy(self.campaign)
        campaign["encounters"][-1]["on_complete_cinematic"] = "../unsafe"
        self.rejected(campaign, "cinematic hook")

    def test_malformed_scalar_types_are_rejected_cleanly(self) -> None:
        campaign = deepcopy(self.campaign)
        campaign["campaign_id"] = 7
        self.rejected(campaign, "campaign_id")
        campaign = deepcopy(self.campaign)
        campaign["zones"][0]["id"] = []
        self.rejected(campaign, "invalid or duplicate id")
        campaign = deepcopy(self.campaign)
        campaign["enemies"][0]["element"] = []
        self.rejected(campaign, "element is invalid")
        campaign = deepcopy(self.campaign)
        campaign["events"][0]["kind"] = []
        self.rejected(campaign, "kind is invalid")


if __name__ == "__main__":
    unittest.main()
