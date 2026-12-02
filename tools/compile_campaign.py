#!/usr/bin/env python3
"""Validate and compile Kilix Fantasy's authored campaign into C data."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile

WIDTH = 20
HEIGHT = 12
MAX_ENEMIES = 3
MAX_ACTIVE_PARTY = 4
MAX_INVENTORY_ITEMS = 80
MAX_GEAR = 168
MAX_SPELLS = 32
MAX_SUMMONS = 18
MAX_SUMMON_SPELLS = 4
MAX_SHOP_SLOTS = 256
MAX_ENEMY_RECORDS = 128
MAX_REGION_ENCOUNTERS = 8
MAX_EVENT_RECORDS = 255
MAX_EVENT_INSTRUCTIONS = 1024
MAX_STORY_FLAGS = 96
MAX_ZONES = 128
WORLD_STATE_COUNT = 3
VEHICLE_COUNT = 4
SERVICE_COUNT_LIMIT = 48
MAX_AI_PATTERN = 4
MAX_PARTY_GROUPS = 3
MAX_COMMAND_KIT = 3
MAX_COMMAND_SEQUENCE = 4
MAX_MAP_INTERACTIONS = 192
MAX_DUNGEON_TEMPLATES = 16
MAX_TOWN_TEMPLATES = 16
MAX_ENCOUNTER_TEMPLATES = 16
MAX_CHARACTER_STORIES = 12
MAX_AIR_DESTINATIONS = 16
FIELD_GUIDE_LEAD_COUNT = 45
FIELD_GUIDE_CRITICAL_LEAD_COUNT = 32
FIELD_GUIDE_TUTORIAL_COUNT = 12
ENEMY_SPRITE_ROWS = 100
MAX_U32 = (1 << 32) - 1
EVENT_KINDS = {
    "dialogue": "FANTASY_EVENT_DIALOGUE",
    "transition": "FANTASY_EVENT_TRANSITION",
    "shop": "FANTASY_EVENT_SHOP",
    "save_point": "FANTASY_EVENT_SAVE_POINT",
    "boss": "FANTASY_EVENT_BOSS",
    "vehicle": "FANTASY_EVENT_VEHICLE",
    "chest": "FANTASY_EVENT_CHEST",
    "cutscene": "FANTASY_EVENT_CUTSCENE",
    "script": "FANTASY_EVENT_SCRIPT",
    "service": "FANTASY_EVENT_SERVICE",
}
MAP_INTERACTION_KINDS = {
    "treasure": "FANTASY_MAP_INTERACTION_TREASURE",
    "hidden": "FANTASY_MAP_INTERACTION_HIDDEN",
    "switch": "FANTASY_MAP_INTERACTION_SWITCH",
    "door": "FANTASY_MAP_INTERACTION_DOOR",
    "hazard": "FANTASY_MAP_INTERACTION_HAZARD",
    "one-way": "FANTASY_MAP_INTERACTION_ONE_WAY",
    "puzzle": "FANTASY_MAP_INTERACTION_PUZZLE",
    "shortcut": "FANTASY_MAP_INTERACTION_SHORTCUT",
}
MAP_INTERACTION_ACTION_KINDS = {
    "treasure", "hidden", "switch", "door", "puzzle", "shortcut",
}
MAP_INTERACTION_STEP_KINDS = {"hazard", "one-way"}
DUNGEON_ROLE_KEYS = set(MAP_INTERACTION_KINDS)
TOWN_SERVICE_ROLES = (
    "shop",
    "inn",
    "information",
    "formation",
    "checkpoint",
)
ENCOUNTER_TEMPLATE_ROLES = (
    "patrol",
    "advantage",
    "hazard",
    "crossfire",
    "boss",
)
ENCOUNTER_TEMPLATE_FORMATIONS = {
    "patrol": "normal",
    "advantage": "preemptive",
    "hazard": "pincer",
    "crossfire": "side",
    "boss": "back",
}
WORLD_STATES = {
    "world.crowned": "FANTASY_WORLD_CROWNED",
    "world.overprint": "FANTASY_WORLD_OVERPRINT",
    "world.manyroad": "FANTASY_WORLD_MANYROAD",
}
TERRAINS = {
    "land": "FANTASY_TERRAIN_LAND",
    "shallow": "FANTASY_TERRAIN_SHALLOW",
    "deep": "FANTASY_TERRAIN_DEEP",
    "mountain": "FANTASY_TERRAIN_MOUNTAIN",
}
TILE_TERRAINS = {
    ".": "land", "N": "land", "S": "land", "C": "land",
    "V": "land", "!": "land", "B": "land", ">": "land",
    "P": "land", "+": "land", "%": "land", "A": "land",
    "~": "shallow", "=": "deep", "^": "mountain",
}
ENCOUNTER_POLICIES = {
    "normal": "FANTASY_ENCOUNTERS_NORMAL",
    "half": "FANTASY_ENCOUNTERS_HALF",
    "none": "FANTASY_ENCOUNTERS_NONE",
}
SERVICE_KINDS = {
    "inn": "FANTASY_SERVICE_INN",
    "shop": "FANTASY_SERVICE_SHOP",
    "information": "FANTASY_SERVICE_INFORMATION",
    "formation": "FANTASY_SERVICE_FORMATION",
    "checkpoint": "FANTASY_SERVICE_CHECKPOINT",
}
EVENT_OPCODES = {
    "dialogue": "FANTASY_EVENT_OP_DIALOGUE",
    "choice": "FANTASY_EVENT_OP_CHOICE",
    "actor-spawn": "FANTASY_EVENT_OP_ACTOR_SPAWN",
    "actor-move": "FANTASY_EVENT_OP_ACTOR_MOVE",
    "actor-pose": "FANTASY_EVENT_OP_ACTOR_POSE",
    "party": "FANTASY_EVENT_OP_PARTY",
    "roster": "FANTASY_EVENT_OP_ROSTER",
    "camera": "FANTASY_EVENT_OP_CAMERA",
    "wait": "FANTASY_EVENT_OP_WAIT",
    "audio": "FANTASY_EVENT_OP_AUDIO",
    "effect": "FANTASY_EVENT_OP_EFFECT",
    "flag": "FANTASY_EVENT_OP_FLAG",
    "variable": "FANTASY_EVENT_OP_VARIABLE",
    "goods": "FANTASY_EVENT_OP_GOODS",
    "money": "FANTASY_EVENT_OP_MONEY",
    "battle": "FANTASY_EVENT_OP_BATTLE",
    "transition": "FANTASY_EVENT_OP_TRANSITION",
    "vehicle": "FANTASY_EVENT_OP_VEHICLE",
    "branch": "FANTASY_EVENT_OP_BRANCH",
    "service": "FANTASY_EVENT_OP_SERVICE",
    "world": "FANTASY_EVENT_OP_WORLD",
    "party-switch": "FANTASY_EVENT_OP_PARTY_SWITCH",
    "checkpoint": "FANTASY_EVENT_OP_CHECKPOINT",
    "objective": "FANTASY_EVENT_OP_OBJECTIVE",
    "cinematic": "FANTASY_EVENT_OP_CINEMATIC",
    "form": "FANTASY_EVENT_OP_FORM",
    "branch-flag": "FANTASY_EVENT_OP_BRANCH_FLAG",
    "wager": "FANTASY_EVENT_OP_WAGER",
    "inspect": "FANTASY_EVENT_OP_INSPECT",
    "party-flex": "FANTASY_EVENT_OP_PARTY_FLEX",
    "end": "FANTASY_EVENT_OP_END",
}
EVENT_STATE_KINDS = {
    "inventory": "FANTASY_EVENT_STATE_INVENTORY",
    "party-owner": "FANTASY_EVENT_STATE_PARTY_OWNER",
    "roster-state": "FANTASY_EVENT_STATE_ROSTER_STATE",
    "boss-state": "FANTASY_EVENT_STATE_BOSS_STATE",
    "world-state": "FANTASY_EVENT_STATE_WORLD_STATE",
    "objective": "FANTASY_EVENT_STATE_OBJECTIVE",
}
FIELD_GUIDE_UNLOCKS = {
    "always": "FANTASY_GUIDE_UNLOCK_ALWAYS",
    "bestiary-seen": "FANTASY_GUIDE_UNLOCK_BESTIARY_SEEN",
    "bestiary-scanned": "FANTASY_GUIDE_UNLOCK_BESTIARY_SCANNED",
    "story-flag": "FANTASY_GUIDE_UNLOCK_STORY_FLAG",
}
ELEMENTS = {
    "none": "FANTASY_ELEMENT_NONE",
    "fire": "FANTASY_ELEMENT_FIRE",
    "ice": "FANTASY_ELEMENT_ICE",
    "lightning": "FANTASY_ELEMENT_LIGHTNING",
    "water": "FANTASY_ELEMENT_WATER",
    "earth": "FANTASY_ELEMENT_EARTH",
    "wind": "FANTASY_ELEMENT_WIND",
    "holy": "FANTASY_ELEMENT_HOLY",
    "shadow": "FANTASY_ELEMENT_SHADOW",
}
STATUSES = {
    "ko": "FANTASY_STATUS_KO",
    "poison": "FANTASY_STATUS_POISON",
    "silence": "FANTASY_STATUS_SILENCE",
    "blind": "FANTASY_STATUS_BLIND",
    "sleep": "FANTASY_STATUS_SLEEP",
    "confusion": "FANTASY_STATUS_CONFUSION",
    "berserk": "FANTASY_STATUS_BERSERK",
    "charm": "FANTASY_STATUS_CHARM",
    "haste": "FANTASY_STATUS_HASTE",
    "slow": "FANTASY_STATUS_SLOW",
    "stop": "FANTASY_STATUS_STOP",
    "reflect": "FANTASY_STATUS_REFLECT",
    "regen": "FANTASY_STATUS_REGEN",
    "sap": "FANTASY_STATUS_SAP",
    "float": "FANTASY_STATUS_FLOAT",
    "doom": "FANTASY_STATUS_DOOM",
    "vanish": "FANTASY_STATUS_VANISH",
}
ENEMY_TRAITS = {
    "counter": "FANTASY_TRAIT_COUNTER",
    "final-action": "FANTASY_TRAIT_FINAL_ACTION",
    "transform": "FANTASY_TRAIT_TRANSFORM",
    "spawn-add": "FANTASY_TRAIT_SPAWN_ADD",
}
FORMATIONS = {
    "normal": "FANTASY_FORMATION_NORMAL",
    "preemptive": "FANTASY_FORMATION_PREEMPTIVE",
    "back": "FANTASY_FORMATION_BACK",
    "pincer": "FANTASY_FORMATION_PINCER",
    "side": "FANTASY_FORMATION_SIDE",
}
OBJECTIVES = {
    "defeat-all": "FANTASY_OBJECTIVE_DEFEAT_ALL",
    "survive": "FANTASY_OBJECTIVE_SURVIVE",
    "protect": "FANTASY_OBJECTIVE_PROTECT",
    "scripted": "FANTASY_OBJECTIVE_SCRIPTED",
}
CINEMATIC_ID = re.compile(r"cin\.[a-z0-9]+(?:-[a-z0-9]+)*")
STABLE_ID = re.compile(r"[a-z][a-z0-9]*\.[a-z0-9]+(?:-[a-z0-9]+)*")
COMMAND_BEHAVIORS = {
    "steal": "FANTASY_BEHAVIOR_STEAL",
    "tool": "FANTASY_BEHAVIOR_TOOL",
    "charge-release": "FANTASY_BEHAVIOR_CHARGE_RELEASE",
    "input-sequence": "FANTASY_BEHAVIOR_INPUT_SEQUENCE",
    "learned-art": "FANTASY_BEHAVIOR_LEARNED_ART",
    "stance-terrain": "FANTASY_BEHAVIOR_STANCE_TERRAIN",
    "repeat": "FANTASY_BEHAVIOR_REPEAT",
    "creature-control": "FANTASY_BEHAVIOR_CREATURE_CONTROL",
    "jump-delay": "FANTASY_BEHAVIOR_JUMP_DELAY",
    "direct": "FANTASY_BEHAVIOR_DIRECT",
}
COMMAND_TARGETS = {
    "self": "FANTASY_TARGET_SELF",
    "single-ally": "FANTASY_TARGET_SINGLE_ALLY",
    "all-allies": "FANTASY_TARGET_ALL_ALLIES",
    "single-enemy": "FANTASY_TARGET_SINGLE_ENEMY",
    "all-enemies": "FANTASY_TARGET_ALL_ENEMIES",
    "dead-ally": "FANTASY_TARGET_DEAD_ALLY",
    "row": "FANTASY_TARGET_ROW",
    "everyone": "FANTASY_TARGET_EVERYONE",
    "objective": "FANTASY_TARGET_OBJECTIVE",
}
COMMAND_FLAGS = {
    "physical": "FANTASY_COMMAND_FLAG_PHYSICAL",
    "magical": "FANTASY_COMMAND_FLAG_MAGICAL",
    "heal": "FANTASY_COMMAND_FLAG_HEAL",
    "cleanse": "FANTASY_COMMAND_FLAG_CLEANSE",
    "all": "FANTASY_COMMAND_FLAG_ALL",
    "cover": "FANTASY_COMMAND_FLAG_COVER",
    "intercept": "FANTASY_COMMAND_FLAG_INTERCEPT",
    "counter": "FANTASY_COMMAND_FLAG_COUNTER",
    "gauge": "FANTASY_COMMAND_FLAG_GAUGE",
    "scan": "FANTASY_COMMAND_FLAG_SCAN",
    "status": "FANTASY_COMMAND_FLAG_STATUS",
    "rage": "FANTASY_COMMAND_FLAG_RAGE",
}
GEAR_SLOTS = {
    "weapon": "FANTASY_GEAR_SLOT_WEAPON",
    "offhand": "FANTASY_GEAR_SLOT_OFFHAND",
    "head": "FANTASY_GEAR_SLOT_HEAD",
    "body": "FANTASY_GEAR_SLOT_BODY",
    "relic": "FANTASY_GEAR_SLOT_RELIC",
}
GEAR_HOOKS = {
    "one-hand": "FANTASY_GEAR_HOOK_ONE_HAND",
    "two-hand": "FANTASY_GEAR_HOOK_TWO_HAND",
    "ranged": "FANTASY_GEAR_HOOK_RANGED",
    "shield": "FANTASY_GEAR_HOOK_SHIELD",
    "dual-wield": "FANTASY_GEAR_HOOK_DUAL_WIELD",
    "two-hand-boost": "FANTASY_GEAR_HOOK_TWO_HAND_BOOST",
    "half-mp": "FANTASY_GEAR_HOOK_HALF_MP",
    "cover": "FANTASY_GEAR_HOOK_COVER",
    "counter": "FANTASY_GEAR_HOOK_COUNTER",
    "encounter-half": "FANTASY_GEAR_HOOK_ENCOUNTER_HALF",
    "encounter-none": "FANTASY_GEAR_HOOK_ENCOUNTER_NONE",
    "command-add": "FANTASY_GEAR_HOOK_COMMAND_ADD",
    "command-replace": "FANTASY_GEAR_HOOK_COMMAND_REPLACE",
}
SPELL_EFFECTS = {
    "damage": "FANTASY_EFFECT_DAMAGE",
    "heal": "FANTASY_EFFECT_HEAL",
    "revive": "FANTASY_EFFECT_REVIVE",
    "add-status": "FANTASY_EFFECT_ADD_STATUS",
    "remove-status": "FANTASY_EFFECT_REMOVE_STATUS",
    "modify-resource": "FANTASY_EFFECT_MODIFY_RESOURCE",
    "escape": "FANTASY_EFFECT_ESCAPE",
    "scan": "FANTASY_EFFECT_SCAN",
}
ITEM_EFFECTS = {
    **SPELL_EFFECTS,
    "none": "FANTASY_EFFECT_KIND_COUNT",
    "modify-gauge": "FANTASY_EFFECT_MODIFY_GAUGE",
}
ITEM_ROLES = {
    "recovery": "FANTASY_ITEM_ROLE_RECOVERY",
    "attack": "FANTASY_ITEM_ROLE_ATTACK",
    "cure": "FANTASY_ITEM_ROLE_CURE",
    "support": "FANTASY_ITEM_ROLE_SUPPORT",
    "escape": "FANTASY_ITEM_ROLE_ESCAPE",
    "teaching": "FANTASY_ITEM_ROLE_TEACHING",
    "scripted": "FANTASY_ITEM_ROLE_SCRIPTED",
    "key": "FANTASY_ITEM_ROLE_KEY",
}
ITEM_POLICIES = {
    "consume": "FANTASY_ITEM_CONSUME",
    "reusable": "FANTASY_ITEM_REUSABLE",
    "key": "FANTASY_ITEM_KEY",
}
ITEM_USES = {
    "field": "FANTASY_ITEM_USE_FIELD",
    "battle": "FANTASY_ITEM_USE_BATTLE",
    "scripted": "FANTASY_ITEM_USE_SCRIPTED",
}
SPELL_FLAGS = {
    "physical": "FANTASY_SPELL_FLAG_PHYSICAL",
    "magical": "FANTASY_SPELL_FLAG_MAGICAL",
    "reflectable": "FANTASY_SPELL_FLAG_REFLECTABLE",
    "field": "FANTASY_SPELL_FLAG_FIELD",
    "drain": "FANTASY_SPELL_FLAG_DRAIN",
    "percentage": "FANTASY_SPELL_FLAG_PERCENTAGE",
    "instant": "FANTASY_SPELL_FLAG_INSTANT",
}
SPELL_CATEGORIES = {
    "damage", "healing", "revival", "status-cure", "buff", "debuff",
    "instant", "drain", "percentage", "scan", "travel", "utility",
}
SUMMON_BONUS_STATS = {
    "hp": "FANTASY_SUMMON_BONUS_HP",
    "mp": "FANTASY_SUMMON_BONUS_MP",
    "attack": "FANTASY_SUMMON_BONUS_ATTACK",
    "magic": "FANTASY_SUMMON_BONUS_MAGIC",
    "speed": "FANTASY_SUMMON_BONUS_SPEED",
}
PARTY_TRAITS = {
    "cover": "FANTASY_TRAIT_COVER",
    "counter": "FANTASY_TRAIT_COUNTER",
    "final-action": "FANTASY_TRAIT_FINAL_ACTION",
    "replace-attack": "FANTASY_TRAIT_REPLACE_ATTACK",
    "intercept": "FANTASY_TRAIT_INTERCEPT",
}
ROSTER_ROLES = {
    "permanent": "FANTASY_ROSTER_ROLE_PERMANENT",
    "guest": "FANTASY_ROSTER_ROLE_GUEST",
    "noncombatant": "FANTASY_ROSTER_ROLE_NONCOMBATANT",
}
CONTROL_POLICIES = {
    "player": "FANTASY_CONTROL_PLAYER",
    "ai": "FANTASY_CONTROL_AI",
    "none": "FANTASY_CONTROL_NONE",
}
ROSTER_CONDITIONS = {
    "unrecruited": "FANTASY_ROSTER_UNRECRUITED",
    "ready": "FANTASY_ROSTER_READY",
    "guest": "FANTASY_ROSTER_GUEST",
    "unavailable": "FANTASY_ROSTER_UNAVAILABLE",
    "separated": "FANTASY_ROSTER_SEPARATED",
    "injured": "FANTASY_ROSTER_INJURED",
    "departed": "FANTASY_ROSTER_DEPARTED",
}
EXPECTED_ROSTER_IDS = [
    "roster.arden", "roster.mira", "roster.sol", "roster.tamsin",
    "roster.nyra", "roster.ilex", "roster.oru", "roster.fen",
    "roster.kiva", "roster.rue", "roster.ione", "roster.edda",
    "guest.cairn", "guest.mayor-pell", "guest.neral-quoin",
]
EXPECTED_COMMAND_IDS = [
    "command.oath", "command.weave", "command.refrain", "command.rig",
    "command.borrow", "command.facet", "command.gloss", "command.accord",
    "command.traverse", "command.measure", "command.convene",
    "command.sounding", "command.tail", "command.core", "command.crown",
    "command.survey", "command.tempest",
]
EXPECTED_SECONDARY_ART_IDS = [
    "command.relief-watch", "command.errata-storm",
    "command.living-keepsake", "command.night-handoff",
    "command.private-route", "command.named-offcut",
    "command.door-note", "command.wayleave",
    "command.returning-wind", "command.error-range",
    "command.open-convening", "command.second-sounding",
]
EXPECTED_COMMAND_IDS += EXPECTED_SECONDARY_ART_IDS
EXPECTED_SPELL_IDS = [
    "spell.crescent", "spell.fire", "spell.frost", "spell.cure",
    "spell.purify", "spell.thunder", "spell.tide", "spell.stonewake",
    "spell.gale", "spell.radiance", "spell.umbral", "spell.mend",
    "spell.return", "spell.haste", "spell.slow", "spell.silence",
    "spell.sleep", "spell.drain", "spell.gravity", "spell.vanish",
    "spell.scan", "spell.waystep", "spell.aetherwell", "spell.regen",
    "spell.rekindle", "spell.clearwater", "spell.stillpoint",
    "spell.rootdraw", "spell.half-light", "spell.appraise",
    "spell.hearthpath", "spell.deepwell",
]
EXPECTED_LEGACY_GEAR_IDS = [
    "gear.bronze-blade", "gear.ash-staff", "gear.yew-rod",
    "gear.steel-rondel", "gear.ember-rod", "gear.sage-crook",
    "gear.leather-mail", "gear.prism-mail", "gear.ward-charm",
    "gear.reed-buckler", "gear.mirror-buckler", "gear.scribe-hood",
    "gear.storm-circlet", "gear.rootglass-coat", "gear.courier-mantle",
    "gear.twinleaf-sigil", "gear.greatroad-clasp", "gear.ember-lens",
    "gear.sentinel-knot", "gear.tide-seal", "gear.hush-bell",
    "gear.wayfarer-thread", "gear.chorus-loop", "gear.null-compass",
]
EXPECTED_LEGACY_ITEM_IDS = [
    "item.potion", "item.mana-draught", "item.antidote",
    "item.phoenix-feather",
]
EXPECTED_SUMMON_IDS = [
    "summon.reed-at-low-water", "summon.lantern-stag",
    "summon.hearth-under-rain", "summon.bell-without-tower",
    "summon.moth-of-the-margin", "summon.glass-orchard",
    "summon.north-window", "summon.ashwing-courier",
    "summon.stone-that-yielded", "summon.tide-in-a-cup",
    "summon.parliament-root", "summon.quiet-thunder",
    "summon.unlost-child", "summon.ferrymans-promise",
    "summon.wolf-who-waited", "summon.open-hand-of-noon",
    "summon.wyrm-uncrowned", "summon.manyroad-chorus",
]
EXPECTED_WORLD_IDS = [
    "world.crowned", "world.overprint", "world.manyroad",
]
EXPECTED_VEHICLE_IDS = [
    "vehicle.reed-skiff", "vehicle.lantern-barge",
    "vehicle.rootstrider", "vehicle.starling-kite",
]
EXPECTED_AIR_DESTINATION_IDS = [
    "destination.manyroad-march",
    "destination.lumen-crossroads",
    "destination.crown-crater",
    "destination.gale-vigil",
]
EXPECTED_SPEAKER_IDS = [
    "speaker.keeper-sen",
    "speaker.mallow",
    "speaker.steel",
    "speaker.surveyor-aven",
    "speaker.lockkeeper-brin",
    "speaker.healer-sio",
    "speaker.bellkeeper-vey",
    "speaker.clerk-aris",
    "speaker.rootspeaker-loam",
    "speaker.reader-nemi",
    "speaker.graftkeeper-iri",
    "speaker.kilnmaster-hesh",
]
NAMED_SPEAKER_FIELD_START = 56
NAMED_SPEAKER_PORTRAIT_START = 15
EXPECTED_LEGACY_EVENT_IDS = [
    "event.ione-call", "event.enter-lumen", "event.enter-rootglass",
    "event.reed-skiff-loan", "event.sen-ice-lesson",
    "event.enter-archive", "event.leave-lumen",
    "event.lumen-travel-shop", "event.lumen-inn",
    "event.pell-rootglass-warning", "event.rue-storm-notation",
    "event.open-crater-road", "event.leave-rootglass",
    "event.rootglass-ether-coffer", "event.rootglass-save",
    "event.glass-mural", "event.rootglass-sentinel",
    "event.leave-archive", "event.archive-antidote-seal",
    "event.oru-wyrm-sigils", "event.archive-save",
    "event.archive-relic-shop", "event.crater-lift",
    "event.leave-crater", "event.crater-phoenix-cache",
    "event.crater-save", "event.verse-resonance",
    "event.crowned-wyrm",
]
EXPECTED_LEGACY_STORY_FLAGS = [
    "story.ione-call",
    "capability.reed-skiff",
    "story.sen-lesson",
    "story.pell-warning",
    "story.rue-notation",
    "treasure.rootglass-ether",
    "capability.formation-ledger",
    "boss.rootglass-sentinel",
    "treasure.archive-antidote",
    "story.oru-sigils",
    "treasure.crater-phoenix",
    "story.verse-resonance",
    "boss.crowned-wyrm",
    "character.cairn-enabled",
    "world.route-anomalies",
    "world.overprint-active",
    "scenario.relay-conclave",
    "capability.lantern-barge",
    "capability.rootstrider",
    "scenario.relay-second-party",
    "world.manyroad-stable",
    "capability.starling-kite",
    "story.phase-five-finale",
]


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"campaign validation failed: {message}")


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def bitmask_expression(values: list[str], vocabulary: dict[str, str]) -> str:
    expression = " | ".join(vocabulary[value] for value in values)
    return expression or "UINT32_C(0)"


def world_mask_expression(values: list[str]) -> str:
    return " | ".join(
        f"(UINT32_C(1) << {EXPECTED_WORLD_IDS.index(value)})"
        for value in values
    ) or "UINT32_C(0)"


def story_mask_initializer(
    values: list[str], indexes: dict[str, int]
) -> str:
    words = [0, 0, 0]
    for value in values:
        index = indexes[value]
        words[index // 32] |= 1 << (index % 32)
    return "{" + ", ".join(f"UINT32_C({word})" for word in words) + "}"


def index_mask_initializer(values: list[int], word_count: int) -> str:
    words = [0] * word_count
    for value in values:
        words[value // 32] |= 1 << (value % 32)
    return "{" + ", ".join(f"UINT32_C({word})" for word in words) + "}"


def is_integer(value: object) -> bool:
    """JSON booleans are not valid campaign integers."""
    return type(value) is int


def valid_text(value: object, maximum: int) -> bool:
    return (
        isinstance(value, str)
        and 0 < len(value) <= maximum
        and all(ord(character) >= 32 and ord(character) != 127 for character in value)
    )


def load_cinematic_ids(path: Path) -> set[str]:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(f"cannot read cinematic index: {exc}")
    scenes = data.get("scenes") if isinstance(data, dict) else None
    if (
        not isinstance(data, dict)
        or data.get("schema_version") != 1
        or data.get("game") != "kilix-fantasy"
        or not isinstance(scenes, list)
        or not scenes
        or any(
            not isinstance(scene, dict)
            or not isinstance(scene.get("id"), str)
            or CINEMATIC_ID.fullmatch(scene["id"]) is None
            for scene in scenes
        )
    ):
        fail("cinematic index scene catalog is invalid")
    identifiers = {scene["id"] for scene in scenes}
    if len(identifiers) != len(scenes):
        fail("cinematic index scene catalog is invalid")
    return identifiers


def load_campaign(
    path: Path, cinematic_ids: set[str] | None = None
) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        fail(str(exc))
    if not isinstance(data, dict):
        fail("root must be an object")
    if not is_integer(data.get("schema_version")) or data["schema_version"] != 15:
        fail("schema_version must be 15")
    campaign_id = data.get("campaign_id")
    if not isinstance(campaign_id, str) or not re.fullmatch(r"[a-z0-9-]+", campaign_id):
        fail("campaign_id must be a lowercase slug")

    story_flags = data.get("story_flags")
    if (
        not isinstance(story_flags, list)
        or not len(EXPECTED_LEGACY_STORY_FLAGS)
        <= len(story_flags)
        <= MAX_STORY_FLAGS
        or story_flags[:len(EXPECTED_LEGACY_STORY_FLAGS)]
        != EXPECTED_LEGACY_STORY_FLAGS
        or any(
            not isinstance(flag_id, str)
            or STABLE_ID.fullmatch(flag_id) is None
            for flag_id in story_flags
        )
        or len(story_flags) != len(set(story_flags))
    ):
        fail(
            "story_flags must preserve stable semantic order "
            f"within the {MAX_STORY_FLAGS}-flag capacity"
        )
    story_flag_indexes = {
        flag_id: index for index, flag_id in enumerate(story_flags)
    }

    progression = data.get("progression")
    if (
        not isinstance(progression, dict)
        or set(progression) != {
            "level_cap", "xp_factor", "active_xp_percent",
            "reserve_xp_percent", "catchup_level_gap"
        }
        or not all(is_integer(value) for value in progression.values())
        or not 1 <= progression["level_cap"] <= 99
        or not 1 <= progression["xp_factor"] <= 10000
        or progression["active_xp_percent"] != 100
        or not 0 <= progression["reserve_xp_percent"] <= 100
        or not 0 <= progression["catchup_level_gap"] <= 20
    ):
        fail("progression contract is invalid")

    commands = data.get("commands")
    if (
        not isinstance(commands, list)
        or [entry.get("id") if isinstance(entry, dict) else None
            for entry in commands] != EXPECTED_COMMAND_IDS
    ):
        fail("commands must preserve the stable command order")
    command_ids = set(EXPECTED_COMMAND_IDS)
    for index, command in enumerate(commands):
        if set(command) != {
            "id", "name", "description", "behavior", "target", "element",
            "power", "resource", "duration", "flags", "sequence",
            "granted_spell"
        }:
            fail(f"command {index} fields are invalid")
        if (
            STABLE_ID.fullmatch(command["id"]) is None
            or not valid_text(command.get("name"), 24)
            or not valid_text(command.get("description"), 120)
            or command.get("behavior") not in COMMAND_BEHAVIORS
            or command.get("target") not in COMMAND_TARGETS
            or command.get("element") not in ELEMENTS
            or not is_integer(command.get("power"))
            or not 0 <= command["power"] <= 10000
            or not is_integer(command.get("resource"))
            or not -1 <= command["resource"] < MAX_INVENTORY_ITEMS
            or not is_integer(command.get("duration"))
            or not 0 <= command["duration"] <= 10000
            or (
                command.get("granted_spell") is not None
                and command.get("granted_spell") not in EXPECTED_SPELL_IDS
            )
        ):
            fail(f"command {index} scalar fields are invalid")
        flags = command.get("flags")
        if (
            not isinstance(flags, list)
            or any(not isinstance(flag, str) or flag not in COMMAND_FLAGS
                   for flag in flags)
            or len(flags) != len(set(flags))
            or ("physical" in flags and "magical" in flags)
        ):
            fail(f"command {index} flags are invalid")
        sequence = command.get("sequence")
        if (
            not isinstance(sequence, list)
            or len(sequence) > MAX_COMMAND_SEQUENCE
            or any(not is_integer(value) or not 0 <= value <= 3
                   for value in sequence)
        ):
            fail(f"command {index} sequence is invalid")
        if (
            (command["behavior"] == "input-sequence") != bool(sequence)
            or command["behavior"] in {"charge-release", "jump-delay"}
            and command["duration"] < 1
            or "all" in flags
            and command["target"] not in {"all-enemies", "all-allies",
                                           "everyone", "row"}
            or command["target"].startswith("all-") and "all" not in flags
        ):
            fail(f"command {index} behavior contract is invalid")
    if {command["behavior"] for command in commands} != set(COMMAND_BEHAVIORS):
        fail("commands must exercise every behavior module")

    spells = data.get("spells")
    if (
        not isinstance(spells, list)
        or [entry.get("id") if isinstance(entry, dict) else None
            for entry in spells] != EXPECTED_SPELL_IDS
    ):
        fail("spells must preserve the stable spell order")
    spell_ids = set(EXPECTED_SPELL_IDS)
    for index, spell in enumerate(spells):
        if set(spell) != {
            "id", "name", "description", "category", "cost", "power",
            "element", "effect", "target", "status", "chance",
            "duration", "flags", "animation", "audio", "ai_value"
        }:
            fail(f"spell {index} fields are invalid")
        if (
            STABLE_ID.fullmatch(spell["id"]) is None
            or not valid_text(spell.get("name"), 24)
            or not valid_text(spell.get("description"), 120)
            or spell.get("category") not in SPELL_CATEGORIES
            or spell.get("element") not in ELEMENTS
            or spell.get("effect") not in SPELL_EFFECTS
            or spell.get("target") not in COMMAND_TARGETS
            or spell.get("status") not in ({"none"} | set(STATUSES))
        ):
            fail(f"spell {index} identity or vocabulary is invalid")
        for field, minimum, maximum in (
            ("cost", 0, 999), ("power", 0, 10000),
            ("chance", 0, 65535), ("duration", 0, 65535),
            ("animation", 0, 255), ("audio", 0, 15),
            ("ai_value", 0, 10000),
        ):
            if (
                not is_integer(spell.get(field))
                or not minimum <= spell[field] <= maximum
            ):
                fail(f"spell {index} field {field} is invalid")
        flags = spell.get("flags")
        if (
            not isinstance(flags, list)
            or any(not isinstance(flag, str) or flag not in SPELL_FLAGS
                   for flag in flags)
            or len(flags) != len(set(flags))
            or ("physical" in flags and "magical" in flags)
            or ("physical" not in flags and "magical" not in flags)
            or ("reflectable" in flags and "magical" not in flags)
        ):
            fail(f"spell {index} flags are invalid")
        if (
            (spell["effect"] == "add-status") !=
                (spell["status"] != "none")
            or spell["effect"] == "add-status" and spell["duration"] < 1
            or spell["effect"] == "revive" and
                spell["target"] != "dead-ally"
            or spell["effect"] == "escape" and spell["target"] != "self"
            or spell["effect"] == "scan" and
                spell["target"] != "single-enemy"
            or "drain" in flags and spell["effect"] != "damage"
            or "percentage" in flags and spell["effect"] != "damage"
            or "instant" in flags and spell["effect"] != "add-status"
            or "field" in flags and spell["effect"] not in {
                "heal", "revive", "remove-status", "modify-resource",
                "escape"
            }
        ):
            fail(f"spell {index} effect contract is invalid")
    if {spell["category"] for spell in spells} != SPELL_CATEGORIES:
        fail("spells must exercise every retained magic category")
    category_counts = {
        category: sum(
            spell["category"] == category for spell in spells
        )
        for category in SPELL_CATEGORIES
    }
    if any(count < 2 for count in category_counts.values()):
        fail("spells must provide two records per retained magic category")

    items = data.get("items")
    item_ids = [
        entry.get("id") if isinstance(entry, dict) else None
        for entry in items
    ] if isinstance(items, list) else []
    if (
        not isinstance(items, list)
        or len(items) != MAX_INVENTORY_ITEMS
        or item_ids[:len(EXPECTED_LEGACY_ITEM_IDS)] !=
            EXPECTED_LEGACY_ITEM_IDS
        or any(
            not isinstance(identifier, str)
            or STABLE_ID.fullmatch(identifier) is None
            or not identifier.startswith("item.")
            for identifier in item_ids
        )
        or len(item_ids) != len(set(item_ids))
    ):
        fail(
            "items must preserve the legacy prefix and fill the "
            f"{MAX_INVENTORY_ITEMS}-record catalog"
        )
    for index, item in enumerate(items):
        if set(item) != {
            "id", "name", "description", "role", "policy", "uses",
            "effect", "target", "power", "element", "status", "chance",
            "duration", "resource", "teaches_spell", "price"
        }:
            fail(f"item {index} fields are invalid")
        if (
            not valid_text(item.get("name"), 32)
            or not valid_text(item.get("description"), 120)
            or item.get("role") not in ITEM_ROLES
            or item.get("policy") not in ITEM_POLICIES
            or item.get("effect") not in ITEM_EFFECTS
            or item.get("target") not in COMMAND_TARGETS
            or item.get("element") not in ELEMENTS
            or item.get("status") not in ({"none"} | set(STATUSES))
            or (
                item.get("teaches_spell") is not None
                and item.get("teaches_spell") not in spell_ids
            )
        ):
            fail(f"item {index} identity or vocabulary is invalid")
        uses = item.get("uses")
        if (
            not isinstance(uses, list)
            or not uses
            or any(
                not isinstance(use, str) or use not in ITEM_USES
                for use in uses
            )
            or len(uses) != len(set(uses))
        ):
            fail(f"item {index} use flags are invalid")
        for field, minimum, maximum in (
            ("power", 0, 10000), ("chance", 0, 65535),
            ("duration", 0, 65535), ("resource", 0, 3),
            ("price", 0, 100000),
        ):
            if (
                not is_integer(item.get(field))
                or not minimum <= item[field] <= maximum
            ):
                fail(f"item {index} field {field} is invalid")
        role = item["role"]
        effect = item["effect"]
        if (
            effect == "add-status" and item["status"] == "none"
            or effect not in {"add-status", "remove-status"}
                and item["status"] != "none"
            or effect == "add-status" and item["duration"] < 1
            or effect == "revive" and item["target"] != "dead-ally"
            or effect == "escape" and item["target"] != "self"
            or role == "attack" and (
                effect != "damage"
                or item["target"] not in {
                    "single-enemy", "all-enemies", "row", "everyone"
                }
            )
            or role == "recovery" and effect not in {
                "heal", "revive", "modify-resource"
            }
            or role == "cure" and effect != "remove-status"
            or role == "support" and effect not in {
                "add-status", "modify-gauge"
            }
            or role == "escape" and effect != "escape"
            or role == "teaching" and (
                effect != "none"
                or item["teaches_spell"] is None
                or "field" not in uses
            )
            or role in {"scripted", "key"} and effect != "none"
            or role in {"scripted", "key"} and "scripted" not in uses
            or role == "key" and item["policy"] != "key"
            or role != "key" and item["policy"] == "key"
            or role != "teaching" and item["teaches_spell"] is not None
            or "battle" in uses and role in {
                "teaching", "scripted", "key"
            }
            or "field" in uses and role == "attack"
            or role in {"scripted", "key"} and item["price"] != 0
        ):
            fail(f"item {index} behavior contract is invalid")
    if {item["role"] for item in items} != set(ITEM_ROLES):
        fail("items must exercise every retained item role")
    if {item["policy"] for item in items} != set(ITEM_POLICIES):
        fail("items must exercise every retained item policy")

    gear = data.get("gear")
    gear_ids = [
        entry.get("id") if isinstance(entry, dict) else None
        for entry in gear
    ] if isinstance(gear, list) else []
    if (
        not isinstance(gear, list)
        or len(gear) != MAX_GEAR
        or gear_ids[:len(EXPECTED_LEGACY_GEAR_IDS)] !=
            EXPECTED_LEGACY_GEAR_IDS
        or any(
            not isinstance(identifier, str)
            or STABLE_ID.fullmatch(identifier) is None
            or not identifier.startswith("gear.")
            for identifier in gear_ids
        )
        or len(gear_ids) != len(set(gear_ids))
    ):
        fail(
            "gear must preserve the legacy prefix and fill the "
            f"{MAX_GEAR}-record catalog"
        )
    for index, item in enumerate(gear):
        required_gear_fields = {
            "id", "name", "description", "slot", "attack", "defense",
            "magic_power", "magic_defense", "speed", "max_hp", "max_mp",
            "hit", "evasion", "resists", "absorbs",
            "status_immunities", "auto_status", "granted_spell",
            "granted_command", "hooks"
        }
        if set(item) not in (
            required_gear_fields,
            required_gear_fields | {"immune"},
        ):
            fail(f"gear {index} fields are invalid")
        if (
            STABLE_ID.fullmatch(item["id"]) is None
            or not valid_text(item.get("name"), 32)
            or not valid_text(item.get("description"), 120)
            or item.get("slot") not in GEAR_SLOTS
            or item.get("auto_status") not in ({"none"} | set(STATUSES))
            or (
                item.get("granted_spell") is not None
                and item.get("granted_spell") not in spell_ids
            )
            or (
                item.get("granted_command") is not None
                and item.get("granted_command") not in command_ids
            )
        ):
            fail(f"gear {index} identity or vocabulary is invalid")
        for field in (
            "attack", "defense", "magic_power", "magic_defense", "speed",
            "max_hp", "max_mp", "hit", "evasion",
        ):
            if (
                not is_integer(item.get(field))
                or not -1000 <= item[field] <= 10000
            ):
                fail(f"gear {index} field {field} is invalid")
        hooks = item.get("hooks")
        if (
            not isinstance(hooks, list)
            or any(not isinstance(hook, str) or hook not in GEAR_HOOKS
                   for hook in hooks)
            or len(hooks) != len(set(hooks))
        ):
            fail(f"gear {index} hooks are invalid")
        for field, vocabulary in (
            ("resists", ELEMENTS), ("absorbs", ELEMENTS),
            ("immune", ELEMENTS),
            ("status_immunities", STATUSES),
        ):
            values = item.get(field, [])
            if (
                not isinstance(values, list)
                or any(not isinstance(value, str) or value not in vocabulary
                       or value == "none" for value in values)
                or len(values) != len(set(values))
            ):
                fail(f"gear {index} field {field} is invalid")
        affinity_groups = (
            set(item["resists"]), set(item["absorbs"]),
            set(item.get("immune", [])),
        )
        if any(
            affinity_groups[left] & affinity_groups[right]
            for left in range(len(affinity_groups))
            for right in range(left + 1, len(affinity_groups))
        ):
            fail(f"gear {index} elemental affinities overlap")
        command_hooks = {"command-add", "command-replace"} & set(hooks)
        if (
            bool(command_hooks) != (item["granted_command"] is not None)
            or len(command_hooks) > 1
            or item["slot"] == "weapon" and not
                ({"one-hand", "two-hand", "ranged"} & set(hooks))
            or item["slot"] == "offhand" and "shield" not in hooks
            or item["slot"] != "relic" and
                (set(hooks) & {
                    "dual-wield", "two-hand-boost", "half-mp",
                    "encounter-half", "encounter-none", "command-add",
                    "command-replace",
                })
        ):
            fail(f"gear {index} slot or hook contract is invalid")
    represented_hooks = {
        hook for item in gear for hook in item["hooks"]
    }
    if represented_hooks != set(GEAR_HOOKS):
        fail("gear must exercise every retained rule hook")

    summons = data.get("summons")
    if (
        not isinstance(summons, list)
        or [entry.get("id") if isinstance(entry, dict) else None
            for entry in summons] != EXPECTED_SUMMON_IDS
    ):
        fail("summons must preserve the stable summon order")
    for index, summon in enumerate(summons):
        if set(summon) != {
            "id", "name", "description", "cost", "power", "element",
            "effect", "target", "status", "chance", "duration",
            "spells", "level_bonus", "animation", "audio"
        }:
            fail(f"summon {index} fields are invalid")
        if (
            STABLE_ID.fullmatch(summon["id"]) is None
            or not valid_text(summon.get("name"), 32)
            or not valid_text(summon.get("description"), 120)
            or summon.get("element") not in ELEMENTS
            or summon.get("effect") not in SPELL_EFFECTS
            or summon.get("target") not in COMMAND_TARGETS
            or summon.get("status") not in ({"none"} | set(STATUSES))
        ):
            fail(f"summon {index} identity or vocabulary is invalid")
        for field, minimum, maximum in (
            ("cost", 0, 999), ("power", 0, 10000),
            ("chance", 0, 65535), ("duration", 0, 65535),
            ("animation", 0, 255), ("audio", 0, 255),
        ):
            if (
                not is_integer(summon.get(field))
                or not minimum <= summon[field] <= maximum
            ):
                fail(f"summon {index} field {field} is invalid")
        lessons = summon.get("spells")
        if (
            not isinstance(lessons, list)
            or not 1 <= len(lessons) <= MAX_SUMMON_SPELLS
            or any(
                not isinstance(lesson, dict)
                or set(lesson) != {"spell", "rate"}
                or lesson.get("spell") not in spell_ids
                or not is_integer(lesson.get("rate"))
                or not 1 <= lesson["rate"] <= 100
                for lesson in lessons
            )
            or len({lesson["spell"] for lesson in lessons}) != len(lessons)
        ):
            fail(f"summon {index} learning list is invalid")
        bonus = summon.get("level_bonus")
        if (
            not isinstance(bonus, dict)
            or set(bonus) != {"stat", "amount"}
            or bonus.get("stat") not in SUMMON_BONUS_STATS
            or not is_integer(bonus.get("amount"))
            or not 1 <= bonus["amount"] <= 100
        ):
            fail(f"summon {index} level bonus is invalid")
        if (
            (summon["effect"] == "add-status") !=
                (summon["status"] != "none")
            or summon["effect"] == "add-status" and summon["duration"] < 1
            or summon["effect"] == "revive" and
                summon["target"] != "dead-ally"
            or summon["effect"] == "escape" and summon["target"] != "self"
            or summon["effect"] == "scan" and
                summon["target"] != "single-enemy"
        ):
            fail(f"summon {index} effect contract is invalid")

    roster = data.get("roster")
    if (
        not isinstance(roster, list)
        or [entry.get("id") if isinstance(entry, dict) else None
            for entry in roster] != EXPECTED_ROSTER_IDS
    ):
        fail("roster must preserve the stable roster order")
    roster_ids = set(EXPECTED_ROSTER_IDS)
    initial_slots: set[int] = set()
    for index, member in enumerate(roster):
        if set(member) != {
            "id", "name", "job", "role", "control", "base_hp",
            "hp_growth", "base_mp", "mp_growth", "speed", "attack",
            "magic_power", "traits", "equipment", "magic", "summons",
            "sprite", "row", "weapon", "offhand", "head", "armor",
            "accessory", "relic2", "summon", "initial_condition",
            "initial_party", "initial_slot", "required",
            "equipment_locked", "persistent_growth", "commands"
        }:
            fail(f"roster member {index} fields are invalid")
        if (
            STABLE_ID.fullmatch(member["id"]) is None
            or not valid_text(member.get("name"), 32)
            or not valid_text(member.get("job"), 40)
            or member.get("role") not in ROSTER_ROLES
            or member.get("control") not in CONTROL_POLICIES
            or member.get("initial_condition") not in ROSTER_CONDITIONS
        ):
            fail(f"roster member {index} identity is invalid")
        numeric_ranges = {
            "base_hp": (1, 10000), "hp_growth": (0, 1000),
            "base_mp": (0, 10000), "mp_growth": (0, 1000),
            "speed": (1, 255), "attack": (0, 1000),
            "magic_power": (0, 1000),
            "sprite": (0, 14), "row": (0, 1),
            "initial_party": (-1, MAX_PARTY_GROUPS - 1),
            "initial_slot": (-1, 3),
        }
        for field, (minimum, maximum) in numeric_ranges.items():
            if (
                not is_integer(member.get(field))
                or not minimum <= member[field] <= maximum
            ):
                fail(f"roster member {index} field {field} is invalid")
        for field in (
            "weapon", "offhand", "head", "armor", "accessory", "relic2"
        ):
            if (
                not is_integer(member.get(field))
                or not -1 <= member[field] < MAX_GEAR
            ):
                fail(f"roster member {index} field {field} is invalid")
        if (
            not is_integer(member.get("summon"))
            or not -1 <= member["summon"] < MAX_SUMMONS
        ):
            fail(f"roster member {index} field summon is invalid")
        for field in ("required", "equipment_locked", "persistent_growth"):
            if type(member.get(field)) is not bool:
                fail(f"roster member {index} field {field} must be boolean")
        traits = member.get("traits")
        equipment = member.get("equipment")
        magic = member.get("magic")
        summon_eligibility = member.get("summons")
        kit = member.get("commands")
        if (
            not isinstance(traits, list)
            or any(not isinstance(trait, str) or trait not in PARTY_TRAITS
                   for trait in traits)
            or len(traits) != len(set(traits))
            or not isinstance(equipment, list)
            or any(not is_integer(value) or not 0 <= value < MAX_GEAR
                   for value in equipment)
            or len(equipment) != len(set(equipment))
            or not isinstance(magic, list)
            or any(not is_integer(value) or not 0 <= value < MAX_SPELLS
                   for value in magic)
            or len(magic) != len(set(magic))
            or not isinstance(summon_eligibility, list)
            or any(
                not isinstance(value, str) or value not in EXPECTED_SUMMON_IDS
                for value in summon_eligibility
            )
            or len(summon_eligibility) != len(set(summon_eligibility))
            or not isinstance(kit, list)
            or len(kit) > MAX_COMMAND_KIT
            or any(not isinstance(value, str) or value not in command_ids
                   for value in kit)
            or len(kit) != len(set(kit))
        ):
            fail(f"roster member {index} traits or eligibility are invalid")
        if any(
            member[field] != -1 and member[field] not in equipment
            for field in (
                "weapon", "offhand", "head", "armor", "accessory", "relic2"
            )
        ):
            fail(f"roster member {index} starts with ineligible equipment")
        slot_fields = {
            "weapon": "weapon", "offhand": "offhand", "head": "head",
            "armor": "body", "accessory": "relic", "relic2": "relic",
        }
        for field, slot in slot_fields.items():
            gear_index = member[field]
            if gear_index >= 0 and gear[gear_index]["slot"] != slot:
                fail(f"roster member {index} starts with gear in the wrong slot")
        if (
            member["summon"] >= 0
            and EXPECTED_SUMMON_IDS[member["summon"]] not in summon_eligibility
        ):
            fail(f"roster member {index} starts with an ineligible summon")
        if member["role"] == "permanent":
            if not member["id"].startswith("roster.") or index >= 12:
                fail(f"roster member {index} permanent identity is invalid")
        elif not member["id"].startswith("guest.") or index < 12:
            fail(f"roster member {index} guest identity is invalid")
        if (
            member["role"] == "noncombatant"
            and (
                member["control"] != "none" or kit or equipment or magic
                or summon_eligibility or member["summon"] != -1
            )
        ):
            fail(f"roster member {index} noncombatant contract is invalid")
        if (
            member["role"] != "noncombatant"
            and (member["control"] == "none" or not kit)
        ):
            fail(f"roster member {index} combat kit is invalid")
        if (
            (member["role"] == "guest" and
             member["initial_condition"] == "ready")
            or (member["role"] == "permanent" and
                member["initial_condition"] == "guest")
            or (member["role"] == "noncombatant" and
                member["initial_condition"] in {"ready", "guest"})
        ):
            fail(f"roster member {index} guest lifecycle is invalid")
        if member["required"] and member["role"] != "permanent":
            fail(f"roster member {index} guest cannot be globally required")
        if (
            member["initial_condition"] == "unrecruited"
            and (member["initial_party"] != -1 or
                 member["initial_slot"] != -1)
        ):
            fail(f"roster member {index} unrecruited ownership is invalid")
        if member["initial_slot"] >= 0:
            if (
                member["initial_condition"] not in {"ready", "guest"}
                or member["initial_party"] != 0
                or member["role"] == "noncombatant"
                or member["initial_slot"] in initial_slots
            ):
                fail(f"roster member {index} initial formation is invalid")
            initial_slots.add(member["initial_slot"])
        elif member["initial_condition"] == "ready" and index < 4:
            fail(f"roster member {index} is missing its initial slot")
    if initial_slots != set(range(4)):
        fail("initial formation must fill all four active slots")
    if any(not member["summons"] for member in roster[:12]):
        fail("every permanent roster member needs summon eligibility")
    if [member["sprite"] for member in roster] != list(
        range(len(EXPECTED_ROSTER_IDS))
    ):
        fail("roster sprites must preserve one native identity per member")
    if {
        summon for member in roster[:12] for summon in member["summons"]
    } != set(EXPECTED_SUMMON_IDS):
        fail("permanent roster must cover every summon identity")
    if {
        gear_index
        for member in roster
        if member["role"] != "noncombatant"
        for gear_index in member["equipment"]
    } != set(range(MAX_GEAR)):
        fail("combat roster eligibility must cover every gear identity")

    forms = data.get("forms")
    if not isinstance(forms, list) or len(forms) != 1:
        fail("forms must contain the Stormwritten override")
    for index, form in enumerate(forms):
        if set(form) != {
            "id", "name", "roster", "control", "hp_bonus", "mp_bonus",
            "speed_bonus", "attack_bonus", "traits", "sprite",
            "equipment_locked", "duration", "commands"
        }:
            fail(f"form {index} fields are invalid")
        if (
            form.get("id") != "guest.mira-stormwritten"
            or not valid_text(form.get("name"), 40)
            or form.get("roster") not in roster_ids
            or form.get("control") not in CONTROL_POLICIES
            or type(form.get("equipment_locked")) is not bool
        ):
            fail(f"form {index} identity is invalid")
        if form["roster"] != "roster.mira":
            fail("Stormwritten roster binding is invalid")
        if form["sprite"] != len(EXPECTED_ROSTER_IDS):
            fail("Stormwritten sprite identity is invalid")
        for field, minimum, maximum in (
            ("hp_bonus", 0, 10000), ("mp_bonus", 0, 10000),
            ("speed_bonus", -254, 254), ("attack_bonus", 0, 1000),
            ("sprite", 0, 15), ("duration", 1, 100000),
        ):
            if (
                not is_integer(form.get(field))
                or not minimum <= form[field] <= maximum
            ):
                fail(f"form {index} field {field} is invalid")
        traits = form.get("traits")
        kit = form.get("commands")
        if (
            not isinstance(traits, list)
            or any(not isinstance(trait, str) or trait not in PARTY_TRAITS
                   for trait in traits)
            or len(traits) != len(set(traits))
            or not isinstance(kit, list)
            or not 1 <= len(kit) <= MAX_COMMAND_KIT
            or any(not isinstance(value, str) or value not in command_ids
                   for value in kit)
            or len(kit) != len(set(kit))
        ):
            fail(f"form {index} traits or command kit is invalid")

    world_states = data.get("world_states")
    if (
        not isinstance(world_states, list)
        or [entry.get("id") if isinstance(entry, dict) else None
            for entry in world_states] != EXPECTED_WORLD_IDS
    ):
        fail("world states must preserve the stable world order")
    for index, world in enumerate(world_states):
        if set(world) != {
            "id", "name", "description", "music", "backdrop"
        }:
            fail(f"world state {index} fields are invalid")
        if (
            not valid_text(world.get("name"), 32)
            or not valid_text(world.get("description"), 120)
            or not is_integer(world.get("music"))
            or not 0 <= world["music"] <= 255
            or not is_integer(world.get("backdrop"))
            or not 0 <= world["backdrop"] <= 255
        ):
            fail(f"world state {index} values are invalid")

    vehicles = data.get("vehicles")
    if (
        not isinstance(vehicles, list)
        or [entry.get("id") if isinstance(entry, dict) else None
            for entry in vehicles] != EXPECTED_VEHICLE_IDS
    ):
        fail("vehicles must preserve the stable vehicle order")
    represented_terrain: set[str] = set()
    for index, vehicle in enumerate(vehicles):
        if set(vehicle) != {
            "id", "name", "role", "movement", "landing", "speed",
            "encounters", "worlds", "start", "visual", "audio"
        }:
            fail(f"vehicle {index} fields are invalid")
        movement = vehicle.get("movement")
        landing = vehicle.get("landing")
        worlds = vehicle.get("worlds")
        start_position = vehicle.get("start")
        if (
            not valid_text(vehicle.get("name"), 32)
            or not valid_text(vehicle.get("role"), 32)
            or not isinstance(movement, list)
            or not movement
            or any(value not in TERRAINS for value in movement)
            or len(movement) != len(set(movement))
            or not isinstance(landing, list)
            or not landing
            or any(value not in TERRAINS for value in landing)
            or len(landing) != len(set(landing))
            or not is_integer(vehicle.get("speed"))
            or not 1 <= vehicle["speed"] <= 3
            or vehicle.get("encounters") not in ENCOUNTER_POLICIES
            or not isinstance(worlds, list)
            or not worlds
            or any(value not in WORLD_STATES for value in worlds)
            or len(worlds) != len(set(worlds))
            or not isinstance(start_position, dict)
            or set(start_position) != {"world", "zone", "x", "y"}
            or start_position.get("world") not in worlds
            or not all(
                is_integer(start_position.get(field))
                for field in ("zone", "x", "y")
            )
            or not is_integer(vehicle.get("visual"))
            or not 0 <= vehicle["visual"] <= 255
            or not is_integer(vehicle.get("audio"))
            or not 0 <= vehicle["audio"] <= 255
        ):
            fail(f"vehicle {index} values are invalid")
        represented_terrain.update(movement)
    if represented_terrain != set(TERRAINS):
        fail("vehicle movement roles must cover every terrain family")
    if {vehicle["encounters"] for vehicle in vehicles} != \
            set(ENCOUNTER_POLICIES):
        fail("vehicles must exercise every encounter policy")

    zones = data.get("zones")
    if not isinstance(zones, list) or not 2 <= len(zones) <= MAX_ZONES:
        fail(f"zones must contain 2..{MAX_ZONES} entries")
    zone_ids: set[str] = set()
    for index, zone in enumerate(zones):
        if not isinstance(zone, dict) or set(zone) != {
            "id", "kind", "variants"
        }:
            fail(f"zone {index} fields are invalid")
        zone_id = zone.get("id", "")
        if (not isinstance(zone_id, str) or
                not re.fullmatch(r"[a-z0-9-]+", zone_id) or zone_id in zone_ids):
            fail(f"zone {index} has an invalid or duplicate id")
        zone_ids.add(zone_id)
        if not valid_text(zone.get("kind"), 24):
            fail(f"zone {zone_id} needs a bounded printable kind")
        variants = zone.get("variants")
        if (
            not isinstance(variants, list)
            or len(variants) != WORLD_STATE_COUNT
            or [variant.get("world") if isinstance(variant, dict) else None
                for variant in variants] != EXPECTED_WORLD_IDS
        ):
            fail(f"zone {zone_id} must define every world variant in order")
        for world_index, variant in enumerate(variants):
            if set(variant) != {
                "world", "name", "encounter_region", "music",
                "backdrop", "rows"
            }:
                fail(
                    f"zone {zone_id} world variant {world_index} "
                    "fields are invalid"
                )
            if (
                not valid_text(variant.get("name"), 48)
                or (
                    variant.get("encounter_region") is not None
                    and STABLE_ID.fullmatch(
                        variant.get("encounter_region", "")) is None
                )
                or not is_integer(variant.get("music"))
                or not 0 <= variant["music"] <= 255
                or not is_integer(variant.get("backdrop"))
                or not 0 <= variant["backdrop"] <= 255
            ):
                fail(
                    f"zone {zone_id} world variant {world_index} "
                    "values are invalid"
                )
            rows = variant.get("rows")
            if not isinstance(rows, list) or len(rows) != HEIGHT:
                fail(
                    f"zone {zone_id} world variant {world_index} "
                    f"must have {HEIGHT} rows"
                )
            for row in rows:
                if not isinstance(row, str) or len(row) != WIDTH:
                    fail(
                        f"zone {zone_id} world variant {world_index} "
                        f"rows must be {WIDTH} characters"
                    )
                if any(tile != "#" and tile not in TILE_TERRAINS
                       for tile in row):
                    fail(
                        f"zone {zone_id} world variant {world_index} "
                        "contains an unknown tile"
                    )

    zone_indexes = {
        zone["id"]: index for index, zone in enumerate(zones)
    }
    speakers = data.get("speakers")
    if (
        not isinstance(speakers, list)
        or len(speakers) != len(EXPECTED_SPEAKER_IDS)
        or [
            speaker.get("id") if isinstance(speaker, dict) else None
            for speaker in speakers
        ] != EXPECTED_SPEAKER_IDS
    ):
        fail("speakers must preserve the 12-identity supporting-cast order")
    speaker_indexes = {
        speaker_id: index
        for index, speaker_id in enumerate(EXPECTED_SPEAKER_IDS)
    }
    speaker_names: set[str] = set()
    speaker_roles: set[str] = set()
    for index, speaker in enumerate(speakers):
        if not isinstance(speaker, dict) or set(speaker) != {
            "id", "name", "role", "region", "sprite", "portrait"
        }:
            fail(f"speaker {index} fields are invalid")
        if (
            not valid_text(speaker.get("name"), 24)
            or speaker["name"] in speaker_names
            or not isinstance(speaker.get("role"), str)
            or re.fullmatch(
                r"[a-z][a-z0-9]*(?:-[a-z0-9]+)*",
                speaker["role"],
            ) is None
            or speaker["role"] in speaker_roles
            or speaker.get("region") not in zone_indexes
            or speaker.get("sprite") !=
                NAMED_SPEAKER_FIELD_START + index
            or speaker.get("portrait") !=
                NAMED_SPEAKER_PORTRAIT_START + index
        ):
            fail(f"speaker {index} identity or native binding is invalid")
        speaker_names.add(speaker["name"])
        speaker_roles.add(speaker["role"])
    interactions = data.get("map_interactions")
    if (
        not isinstance(interactions, list)
        or not 1 <= len(interactions) <= MAX_MAP_INTERACTIONS
    ):
        fail(
            "map_interactions must contain "
            f"1..{MAX_MAP_INTERACTIONS} records"
        )
    interaction_ids: set[str] = set()
    interaction_by_id: dict[str, dict] = {}
    interaction_position_worlds: dict[
        tuple[int, int, int], set[str]
    ] = {}
    interaction_produced_flags: set[str] = set()
    required_interaction_tiles = {
        "treasure": "!",
        "hidden": ".",
        "switch": "P",
        "door": "+",
        "hazard": "%",
        "one-way": ">",
        "puzzle": "P",
        "shortcut": "+",
    }
    for index, interaction in enumerate(interactions):
        if not isinstance(interaction, dict) or set(interaction) != {
            "id", "zone", "x", "y", "kind", "worlds", "flag",
            "requires", "forbids", "arg", "value", "next_zone",
            "next_x", "next_y", "text", "locked_text",
        }:
            fail(f"map interaction {index} fields are invalid")
        interaction_id = interaction.get("id")
        zone_id = interaction.get("zone")
        x = interaction.get("x")
        y = interaction.get("y")
        kind = interaction.get("kind")
        worlds = interaction.get("worlds")
        flag_id = interaction.get("flag")
        requires = interaction.get("requires")
        forbids = interaction.get("forbids")
        if (
            not isinstance(interaction_id, str)
            or STABLE_ID.fullmatch(interaction_id) is None
            or not interaction_id.startswith("interaction.")
            or interaction_id in interaction_ids
        ):
            fail(f"map interaction {index} identity is invalid")
        if (
            zone_id not in zone_indexes
            or not is_integer(x)
            or not is_integer(y)
            or not 0 <= x < WIDTH
            or not 0 <= y < HEIGHT
            or kind not in MAP_INTERACTION_KINDS
            or not isinstance(worlds, list)
            or not worlds
            or any(world not in WORLD_STATES for world in worlds)
            or len(worlds) != len(set(worlds))
        ):
            fail(f"map interaction {index} placement is invalid")
        if (
            (flag_id is not None and flag_id not in story_flag_indexes)
            or not isinstance(requires, list)
            or not isinstance(forbids, list)
            or any(flag not in story_flag_indexes for flag in requires)
            or any(flag not in story_flag_indexes for flag in forbids)
            or len(requires) != len(set(requires))
            or len(forbids) != len(set(forbids))
            or set(requires) & set(forbids)
            or flag_id in set(requires) | set(forbids)
        ):
            fail(f"map interaction {index} flag contract is invalid")
        if (
            (kind in MAP_INTERACTION_ACTION_KINDS and flag_id is None)
            or (kind in MAP_INTERACTION_STEP_KINDS and flag_id is not None)
        ):
            fail(f"map interaction {index} persistence is invalid")
        if flag_id is not None:
            if flag_id in interaction_produced_flags:
                fail("map interaction completion flags must be unique")
            interaction_produced_flags.add(flag_id)
        if (
            not is_integer(interaction.get("arg"))
            or not is_integer(interaction.get("value"))
            or not is_integer(interaction.get("next_x"))
            or not is_integer(interaction.get("next_y"))
            or not valid_text(interaction.get("text"), 120)
            or not valid_text(interaction.get("locked_text"), 120)
        ):
            fail(f"map interaction {index} values are invalid")
        if kind in {"treasure", "hidden"}:
            if (
                not 0 <= interaction["arg"] < MAX_INVENTORY_ITEMS
                or not 1 <= interaction["value"] <= 99
                or interaction.get("next_zone") is not None
                or interaction["next_x"] != 0
                or interaction["next_y"] != 0
            ):
                fail(f"map interaction {index} reward is invalid")
        elif kind == "hazard":
            if (
                interaction["arg"] != 0
                or not 1 <= interaction["value"] <= 999
                or interaction.get("next_zone") is not None
                or interaction["next_x"] != 0
                or interaction["next_y"] != 0
            ):
                fail(f"map interaction {index} hazard is invalid")
        elif kind in {"one-way", "shortcut"}:
            next_zone = interaction.get("next_zone")
            next_x = interaction["next_x"]
            next_y = interaction["next_y"]
            if (
                interaction["arg"] != 0
                or interaction["value"] != 0
                or next_zone not in zone_indexes
                or not 0 <= next_x < WIDTH
                or not 0 <= next_y < HEIGHT
            ):
                fail(f"map interaction {index} destination is invalid")
            for world in worlds:
                world_index = EXPECTED_WORLD_IDS.index(world)
                tile = zones[zone_indexes[next_zone]]["variants"][
                    world_index
                ]["rows"][next_y][next_x]
                if TILE_TERRAINS.get(tile) != "land":
                    fail(
                        f"map interaction {index} destination is unsafe"
                    )
        elif (
            interaction["arg"] != 0
            or interaction["value"] != 0
            or interaction.get("next_zone") is not None
            or interaction["next_x"] != 0
            or interaction["next_y"] != 0
        ):
            fail(f"map interaction {index} unused values differ")
        if kind in {"door", "puzzle", "shortcut"} and not requires:
            fail(f"map interaction {index} gate has no prerequisite")
        position = (zone_indexes[zone_id], x, y)
        occupied_worlds = interaction_position_worlds.setdefault(
            position, set()
        )
        if occupied_worlds & set(worlds):
            fail(f"duplicate map interaction position {position}")
        occupied_worlds.update(worlds)
        for world in worlds:
            world_index = EXPECTED_WORLD_IDS.index(world)
            tile = zones[zone_indexes[zone_id]]["variants"][
                world_index
            ]["rows"][y][x]
            if tile != required_interaction_tiles[kind]:
                fail(
                    f"map interaction {index} lacks its authored map symbol"
                )
        interaction_ids.add(interaction_id)
        interaction_by_id[interaction_id] = interaction

    for index, vehicle in enumerate(vehicles):
        start_position = vehicle["start"]
        zone = start_position["zone"]
        x = start_position["x"]
        y = start_position["y"]
        world_index = EXPECTED_WORLD_IDS.index(start_position["world"])
        if (
            not 0 <= zone < len(zones)
            or not 0 <= x < WIDTH
            or not 0 <= y < HEIGHT
            or zones[zone]["variants"][world_index]["rows"][y][x] == "#"
        ):
            fail(f"vehicle {index} start position is invalid")

    start = data.get("start", {})
    if (
        not isinstance(start, dict)
        or set(start) != {"world", "zone", "x", "y"}
        or start.get("world") not in WORLD_STATES
        or not all(is_integer(start.get(key)) for key in ("zone", "x", "y"))
    ):
        fail("start is invalid")
    if not 0 <= start["zone"] < len(zones):
        fail("start zone is invalid")
    if not 0 <= start["x"] < WIDTH or not 0 <= start["y"] < HEIGHT:
        fail("start position is outside its zone")
    start_world = EXPECTED_WORLD_IDS.index(start["world"])
    if zones[start["zone"]]["variants"][start_world]["rows"][
            start["y"]][start["x"]] in "#~=":
        fail("start tile is blocked")

    enemies = data.get("enemies")
    if not isinstance(enemies, list) or not enemies:
        fail("at least one enemy is required")
    if len(enemies) > MAX_ENEMY_RECORDS:
        fail(f"enemy catalog exceeds {MAX_ENEMY_RECORDS} records")
    for index, enemy in enumerate(enemies):
        if not isinstance(enemy, dict):
            fail(f"enemy {index} must be an object")
        if not valid_text(enemy.get("name"), 48):
            fail(f"enemy {index} needs a name")
        if (
            not is_integer(enemy.get("sprite"))
            or not 0 <= enemy["sprite"] < ENEMY_SPRITE_ROWS
        ):
            fail(f"enemy {index} sprite is invalid")
        if not is_integer(enemy.get("hp")) or not 1 <= enemy["hp"] <= 100000:
            fail(f"enemy {index} field hp is invalid")
        if not is_integer(enemy.get("level")) or not 1 <= enemy["level"] <= 99:
            fail(f"enemy {index} field level is invalid")
        for field in (
            "attack", "defense", "magic_defense", "xp", "marks",
            "magic_points"
        ):
            if not is_integer(enemy.get(field)) or not 0 <= enemy[field] <= 100000:
                fail(f"enemy {index} field {field} is invalid")
        if not is_integer(enemy.get("ai")) or not 0 <= enemy["ai"] <= MAX_AI_PATTERN:
            fail(f"enemy {index} field ai is invalid")
        element = enemy.get("element")
        weakness = enemy.get("weakness")
        if (not isinstance(element, str) or not isinstance(weakness, str) or
                element not in ELEMENTS or weakness not in ELEMENTS):
            fail(f"enemy {index} element is invalid")
        for field in ("resists", "immune", "absorbs"):
            values = enemy.get(field)
            if (
                not isinstance(values, list)
                or any(
                    not isinstance(value, str)
                    or value == "none"
                    or value not in ELEMENTS
                    for value in values
                )
                or len(values) != len(set(values))
            ):
                fail(f"enemy {index} field {field} is invalid")
        affinity_values = (
            ([] if weakness == "none" else [weakness])
            + enemy["resists"]
            + enemy["immune"]
            + enemy["absorbs"]
        )
        if len(affinity_values) != len(set(affinity_values)):
            fail(f"enemy {index} element affinities overlap")
        immunities = enemy.get("status_immunities")
        if (
            not isinstance(immunities, list)
            or any(
                not isinstance(value, str) or value not in STATUSES
                for value in immunities
            )
            or len(immunities) != len(set(immunities))
        ):
            fail(f"enemy {index} status immunities are invalid")
        traits = enemy.get("traits")
        if (
            not isinstance(traits, list)
            or any(
                not isinstance(value, str) or value not in ENEMY_TRAITS
                for value in traits
            )
            or len(traits) != len(set(traits))
        ):
            fail(f"enemy {index} traits are invalid")
        if "spawn-add" in traits and "transform" not in traits:
            fail(f"enemy {index} spawn-add trait requires transform")

    encounters = data.get("encounters")
    if not isinstance(encounters, list) or not encounters:
        fail("at least one encounter is required")
    cinematic_hooks: set[str] = set()
    cinematic_references: set[str] = set()
    for index, encounter in enumerate(encounters):
        if not isinstance(encounter, dict):
            fail(f"encounter {index} must be an object")
        formation = encounter.get("enemies")
        if not isinstance(formation, list) or not 1 <= len(formation) <= MAX_ENEMIES:
            fail(f"encounter {index} formation size is invalid")
        if not is_integer(encounter.get("zone")) or not 0 <= encounter["zone"] < len(zones):
            fail(f"encounter {index} zone is invalid")
        if not is_integer(encounter.get("boss")) or encounter["boss"] not in (0, 1):
            fail(f"encounter {index} boss marker is invalid")
        if any(not is_integer(enemy) or not 0 <= enemy < len(enemies) for enemy in formation):
            fail(f"encounter {index} references an unknown enemy")
        formation_kind = encounter.get("formation")
        if (
            not isinstance(formation_kind, str)
            or formation_kind not in FORMATIONS
        ):
            fail(f"encounter {index} formation type is invalid")
        objective = encounter.get("objective")
        if (
            not isinstance(objective, dict)
            or set(objective) != {"kind", "value", "target"}
            or not isinstance(objective.get("kind"), str)
            or objective["kind"] not in OBJECTIVES
            or not is_integer(objective.get("value"))
            or not 0 <= objective["value"] <= 1000000
            or not is_integer(objective.get("target"))
            or not -1 <= objective["target"] < MAX_ENEMIES
        ):
            fail(f"encounter {index} objective is invalid")
        if (
            objective["kind"] == "survive"
            and objective["value"] < 1
        ):
            fail(f"encounter {index} survive objective needs a duration")
        if (
            objective["kind"] == "protect"
            and not 0 <= objective["target"] < len(formation)
        ):
            fail(f"encounter {index} protect objective needs a target")
        if (
            objective["kind"] == "protect"
            and objective["value"] != 0
        ):
            fail(f"encounter {index} protect objective value must be zero")
        if (
            objective["kind"] == "scripted"
            and not 0 <= objective["value"] < 32
        ):
            fail(f"encounter {index} scripted objective needs a flag bit")
        if (
            objective["kind"] in {"defeat-all", "survive", "scripted"}
            and objective["target"] != -1
        ):
            fail(f"encounter {index} objective target is not applicable")
        if (
            objective["kind"] == "defeat-all"
            and objective["value"] != 0
        ):
            fail(f"encounter {index} defeat-all objective value must be zero")
        if encounter.get("escape") not in ("normal", "locked"):
            fail(f"encounter {index} escape policy is invalid")
        if encounter.get("rewards", "normal") not in ("normal", "none"):
            fail(f"encounter {index} reward policy is invalid")
        party_limit = encounter.get("party_limit", MAX_ACTIVE_PARTY)
        if (
            not is_integer(party_limit)
            or not 1 <= party_limit <= MAX_ACTIVE_PARTY
        ):
            fail(f"encounter {index} party limit is invalid")
        reward_item = encounter.get("reward_item", -1)
        reward_quantity = encounter.get("reward_quantity", 0)
        if (
            not is_integer(reward_item)
            or not -1 <= reward_item < MAX_INVENTORY_ITEMS
            or not is_integer(reward_quantity)
            or not 0 <= reward_quantity <= 99
            or (reward_item < 0) != (reward_quantity == 0)
        ):
            fail(f"encounter {index} configured item reward is invalid")
        if (
            encounter.get("rewards", "normal") == "none"
            and reward_quantity != 0
        ):
            fail(f"encounter {index} suppressed rewards include an item")
        if encounter["boss"] == 1 and encounter["escape"] != "locked":
            fail(f"encounter {index} boss escape policy must be locked")
        cinematic = encounter.get("on_complete_cinematic")
        if cinematic is not None:
            if (
                not isinstance(cinematic, str)
                or CINEMATIC_ID.fullmatch(cinematic) is None
                or cinematic in cinematic_hooks
            ):
                fail(f"encounter {index} cinematic hook is invalid or duplicated")
            if encounter["boss"] != 1:
                fail(f"encounter {index} cinematic hook requires a boss")
            cinematic_hooks.add(cinematic)
            cinematic_references.add(cinematic)
    if {encounter["formation"] for encounter in encounters} != set(FORMATIONS):
        fail("campaign must exercise every formation type")
    if {
        encounter["objective"]["kind"] for encounter in encounters
    } != set(OBJECTIVES):
        fail("campaign must exercise every objective type")
    affinity_outcomes = {
        field
        for enemy in enemies
        for field in ("resists", "immune", "absorbs")
        if enemy[field]
    }
    if affinity_outcomes != {"resists", "immune", "absorbs"}:
        fail("campaign must exercise resist, immune, and absorb affinities")

    encounter_regions = data.get("encounter_regions")
    if (
        not isinstance(encounter_regions, list)
        or not encounter_regions
        or len(encounter_regions) > 32
    ):
        fail("encounter regions must contain 1..32 entries")
    encounter_region_ids: set[str] = set()
    for index, region in enumerate(encounter_regions):
        if not isinstance(region, dict) or set(region) != {
            "id", "zone", "worlds", "terrains", "step_min",
            "step_max", "terrain", "backdrop", "encounters"
        }:
            fail(f"encounter region {index} fields are invalid")
        region_id = region.get("id")
        worlds = region.get("worlds")
        terrains = region.get("terrains")
        region_encounters = region.get("encounters")
        if (
            not isinstance(region_id, str)
            or STABLE_ID.fullmatch(region_id) is None
            or not region_id.startswith("region.")
            or region_id in encounter_region_ids
            or not is_integer(region.get("zone"))
            or not 0 <= region["zone"] < len(zones)
            or not isinstance(worlds, list)
            or not worlds
            or any(world not in WORLD_STATES for world in worlds)
            or len(worlds) != len(set(worlds))
            or not isinstance(terrains, list)
            or not terrains
            or any(terrain not in TERRAINS for terrain in terrains)
            or len(terrains) != len(set(terrains))
            or not is_integer(region.get("step_min"))
            or not is_integer(region.get("step_max"))
            or not 1 <= region["step_min"] <= region["step_max"] <= 10000
            or region.get("terrain") not in ELEMENTS
            or not is_integer(region.get("backdrop"))
            or not 0 <= region["backdrop"] <= 255
            or not isinstance(region_encounters, list)
            or not 1 <= len(region_encounters) <= MAX_REGION_ENCOUNTERS
            or any(
                not is_integer(encounter)
                or not 0 <= encounter < len(encounters)
                or encounters[encounter]["boss"] != 0
                for encounter in region_encounters
            )
            or len(region_encounters) != len(set(region_encounters))
        ):
            fail(f"encounter region {index} values are invalid")
        if any(
            encounters[encounter]["zone"] != region["zone"]
            for encounter in region_encounters
        ):
            fail(f"encounter region {index} formation zone is invalid")
        encounter_region_ids.add(region_id)
    for zone_index, zone in enumerate(zones):
        for world_index, variant in enumerate(zone["variants"]):
            region_id = variant["encounter_region"]
            if region_id is None:
                continue
            matches = [
                region for region in encounter_regions
                if region["id"] == region_id
            ]
            if (
                len(matches) != 1
                or matches[0]["zone"] != zone_index
                or EXPECTED_WORLD_IDS[world_index] not in matches[0]["worlds"]
            ):
                fail(
                    f"zone {zone_index} world variant {world_index} "
                    "encounter region binding is invalid"
                )
    if not any(
        region["step_min"] < region["step_max"]
        for region in encounter_regions
    ):
        fail("an encounter region must exercise a ranged cadence")

    shop = data.get("shop")
    if not isinstance(shop, list) or not 1 <= len(shop) <= MAX_SHOP_SLOTS:
        fail(f"shop must contain 1..{MAX_SHOP_SLOTS} slots")
    shop_items: list[int] = []
    shop_gear: list[int] = []
    for index, entry in enumerate(shop):
        if not isinstance(entry, dict):
            fail(f"shop slot {index} must be an object")
        if not valid_text(entry.get("name"), 32):
            fail(f"shop slot {index} has no name")
        if not is_integer(entry.get("price")) or not 1 <= entry["price"] <= 100000:
            fail(f"shop slot {index} price is invalid")
        if not is_integer(entry.get("item")) or not is_integer(entry.get("gear")):
            fail(f"shop slot {index} reward is invalid")
        item_valid = entry["item"] == -1 or 0 <= entry["item"] < MAX_INVENTORY_ITEMS
        gear_valid = entry["gear"] == -1 or 0 <= entry["gear"] < MAX_GEAR
        if not item_valid or not gear_valid:
            fail(f"shop slot {index} reward is out of range")
        if (entry["item"] != -1) == (entry["gear"] != -1):
            fail(f"shop slot {index} must grant exactly one reward")
        if entry["item"] >= 0:
            if (
                entry["name"] != items[entry["item"]]["name"]
                or entry["price"] != items[entry["item"]]["price"]
            ):
                fail(f"shop slot {index} item catalog binding is invalid")
            shop_items.append(entry["item"])
        else:
            if entry["name"] != gear[entry["gear"]]["name"]:
                fail(f"shop slot {index} gear catalog binding is invalid")
            shop_gear.append(entry["gear"])
    priced_items = {
        index for index, entry in enumerate(items)
        if entry["price"] > 0
    }
    if (
        set(shop_items) != priced_items
        or len(shop_items) != len(set(shop_items))
    ):
        fail("shops must list every commercial item exactly once")
    if (
        set(shop_gear) != set(range(MAX_GEAR))
        or len(shop_gear) != len(set(shop_gear))
    ):
        fail("shops must list every gear identity exactly once")

    services = data.get("services")
    if (
        not isinstance(services, list)
        or not 1 <= len(services) <= SERVICE_COUNT_LIMIT
    ):
        fail(f"services must contain 1..{SERVICE_COUNT_LIMIT} entries")
    service_ids: set[str] = set()
    shop_ranges: set[tuple[int, int]] = set()
    covered_shop_slots: list[int] = []
    for index, service in enumerate(services):
        if not isinstance(service, dict) or set(service) != {
            "id", "name", "kind", "cost", "shop_start",
            "shop_count", "worlds", "requires", "forbids",
            "buy_percent", "sell_percent", "message"
        }:
            fail(f"service {index} fields are invalid")
        service_id = service.get("id")
        worlds = service.get("worlds")
        requires = service.get("requires")
        forbids = service.get("forbids")
        if (
            not isinstance(service_id, str)
            or STABLE_ID.fullmatch(service_id) is None
            or not service_id.startswith("service.")
            or service_id in service_ids
            or not valid_text(service.get("name"), 32)
            or service.get("kind") not in SERVICE_KINDS
            or not is_integer(service.get("cost"))
            or not 0 <= service["cost"] <= 100000
            or not is_integer(service.get("shop_start"))
            or not is_integer(service.get("shop_count"))
            or not isinstance(worlds, list)
            or not worlds
            or any(world not in WORLD_STATES for world in worlds)
            or len(worlds) != len(set(worlds))
            or not isinstance(requires, list)
            or not isinstance(forbids, list)
            or any(flag not in story_flag_indexes for flag in requires)
            or any(flag not in story_flag_indexes for flag in forbids)
            or len(requires) != len(set(requires))
            or len(forbids) != len(set(forbids))
            or set(requires) & set(forbids)
            or not is_integer(service.get("buy_percent"))
            or not is_integer(service.get("sell_percent"))
            or not valid_text(service.get("message"), 94)
        ):
            fail(f"service {index} values are invalid")
        if service["kind"] == "shop":
            if (
                service["cost"] != 0
                or service["shop_start"] < 0
                or service["shop_count"] < 1
                or service["shop_start"] + service["shop_count"] > len(shop)
                or not 50 <= service["buy_percent"] <= 200
                or not 1 <= service["sell_percent"] <= 100
            ):
                fail(f"service {index} shop range is invalid")
            shop_range = (
                service["shop_start"],
                service["shop_count"],
            )
            if shop_range in shop_ranges:
                fail("shop service ranges must be unique")
            shop_ranges.add(shop_range)
            covered_shop_slots.extend(
                range(
                    service["shop_start"],
                    service["shop_start"] + service["shop_count"],
                )
            )
        elif (
            service["shop_start"] != -1
            or service["shop_count"] != 0
            or service["buy_percent"] != 100
            or service["sell_percent"] != 0
        ):
            fail(f"service {index} non-shop range is invalid")
        service_ids.add(service_id)
    if sorted(covered_shop_slots) != list(range(len(shop))):
        fail("shop services must partition every listing exactly once")
    if set(service["kind"] for service in services) != set(SERVICE_KINDS):
        fail("services must exercise every retained service kind")

    scripts = data.get("scripts")
    if not isinstance(scripts, list) or not scripts:
        fail("at least one event script is required")
    script_ids: set[str] = set()
    script_produced_flags: dict[str, set[str]] = {}
    represented_opcodes: set[str] = set()
    represented_state_kinds: set[str] = set()
    inspected_boss_encounters: set[int] = set()
    scripted_item_sources = {"program": set(), "skip": set()}
    instruction_total = 0
    for script_index, script in enumerate(scripts):
        if not isinstance(script, dict) or set(script) != {
            "id", "program", "skip"
        }:
            fail(f"script {script_index} fields are invalid")
        script_id = script.get("id")
        if (
            not isinstance(script_id, str)
            or STABLE_ID.fullmatch(script_id) is None
            or not script_id.startswith("script.")
            or script_id in script_ids
        ):
            fail(f"script {script_index} identity is invalid")
        script_ids.add(script_id)
        script_produced_flags[script_id] = set()
        for part_name in ("program", "skip"):
            instructions = script.get(part_name)
            if not isinstance(instructions, list) or not instructions:
                fail(f"script {script_index} {part_name} is empty")
            if part_name == "program" and len(instructions) > 32:
                fail(
                    f"script {script_index} program exceeds the "
                    "32-step resumable-event limit"
                )
            if instructions[-1].get("op") != "end":
                fail(f"script {script_index} {part_name} must end explicitly")
            for instruction_index, instruction in enumerate(instructions):
                if (
                    not isinstance(instruction, dict)
                    or set(instruction) != {"op", "args", "text"}
                    or instruction.get("op") not in EVENT_OPCODES
                    or not isinstance(instruction.get("args"), list)
                    or len(instruction["args"]) != 3
                    or (
                        instruction.get("op") in {"flag", "branch-flag"}
                        and (
                            not is_integer(instruction["args"][0])
                            or not isinstance(
                                instruction["args"][1], str
                            )
                            or not is_integer(instruction["args"][2])
                        )
                    )
                    or (
                        instruction.get("op") == "inspect"
                        and (
                            not is_integer(instruction["args"][0])
                            or not isinstance(
                                instruction["args"][1], str
                            )
                            or not is_integer(instruction["args"][2])
                        )
                    )
                    or (
                        instruction.get("op") not in {
                            "flag", "branch-flag", "inspect"
                        }
                        and any(
                            not is_integer(value)
                            for value in instruction["args"]
                        )
                    )
                    or not isinstance(instruction.get("text"), str)
                    or len(instruction["text"]) > 94
                    or any(
                        ord(character) < 32 or ord(character) == 127
                        for character in instruction["text"]
                    )
                ):
                    fail(
                        f"script {script_index} {part_name} instruction "
                        f"{instruction_index} is invalid"
                    )
                op = instruction["op"]
                a, b, c = instruction["args"]
                text = instruction["text"]
                represented_opcodes.add(op)
                if (
                    (op == "dialogue" and (
                        not -1 <= a < len(roster)
                        or not 0 <= b <= 3 or c != 0 or not text
                    ))
                    or (op == "choice" and (
                        not 0 <= a < 4 or "|" not in text
                        or not -32768 <= b <= 32767
                        or not -32768 <= c <= 32767
                    ))
                    or (op in {"actor-spawn", "actor-move"} and (
                        not 0 <= a < 4 or not 0 <= b < WIDTH
                        or not 0 <= c < HEIGHT or text
                    ))
                    or (op == "actor-pose" and (
                        not 0 <= a < 4 or not 0 <= b <= 15
                        or c not in (0, 1) or text
                    ))
                    or (op == "party" and (
                        not 0 <= a < len(roster)
                        or not 0 <= b < MAX_PARTY_GROUPS
                        or not -1 <= c < 4 or text
                    ))
                    or (op == "party-flex" and (
                        not 0 <= a < len(roster)
                        or not 0 <= b < MAX_PARTY_GROUPS
                        or not -1 <= c < 4
                        or (
                            text
                            and (
                                text not in roster_ids
                                or text == roster[a]["id"]
                            )
                        )
                    ))
                    or (op == "roster" and (
                        not 0 <= a < len(roster)
                        or not 0 <= b < len(ROSTER_CONDITIONS)
                        or c != 0 or text
                    ))
                    or (op == "camera" and (
                        not -WIDTH <= a <= WIDTH
                        or not -HEIGHT <= b <= HEIGHT
                        or not 0 <= c <= 65535 or text
                    ))
                    or (op == "wait" and (
                        not 1 <= a <= 65535 or b != 0 or c != 0 or text
                    ))
                    or (op == "audio" and (
                        not 0 <= a < 16 or b != 0 or c != 0 or text
                    ))
                    or (op == "effect" and (
                        not 1 <= a <= 60 or b != 0 or c != 0 or text
                    ))
                    or (op == "flag" and (
                        a not in (0, 1, 2)
                        or b not in story_flag_indexes
                        or c != 0 or text
                    ))
                    or (op == "variable" and (
                        a not in (0, 1) or not 0 <= b < 4
                        or not -32768 <= c <= 32767 or text
                    ))
                    or (op == "goods" and (
                        a not in (0, 1) or c < 1 or c > 99
                        or (a == 0 and not 0 <= b < MAX_INVENTORY_ITEMS)
                        or (a == 1 and not 0 <= b < MAX_GEAR)
                        or text
                    ))
                    or (op == "money" and (
                        not -100000 <= a <= 100000
                        or b != 0 or c != 0 or text
                    ))
                    or (op == "wager" and (
                        not 0 <= a < 4 or not 1 <= b <= 100000
                        or c != 0 or text
                    ))
                    or (op == "battle" and (
                        not 0 <= a < len(encounters)
                        or b != 0 or c != 0 or text
                    ))
                    or (op == "transition" and (
                        not 0 <= a < len(zones) or not 0 <= b < WIDTH
                        or not 0 <= c < HEIGHT or text
                    ))
                    or (op == "vehicle" and (
                        a not in (0, 1, 2)
                        or not 0 <= b < len(vehicles) or c != 0 or text
                    ))
                    or (op == "branch" and (
                        not 0 <= a < 4 or not -32768 <= b <= 32767
                        or not instruction_index < c < len(instructions)
                        or text
                    ))
                    or (op == "service" and (
                        not 0 <= a < len(services)
                        or b != 0 or c != 0 or text
                    ))
                    or (op == "world" and (
                        not 0 <= a < WORLD_STATE_COUNT
                        or not 0 <= b < len(zones)
                        or not 0 <= c < WIDTH * 256 + HEIGHT
                        or c // 256 >= WIDTH or c % 256 >= HEIGHT or text
                    ))
                    or (op == "party-switch" and (
                        not 0 <= a < MAX_PARTY_GROUPS
                        or b != 0 or c != 0 or text
                    ))
                    or (op == "checkpoint" and (
                        a not in (0, 1) or b != 0 or c != 0 or text
                    ))
                    or (op == "objective" and (
                        not 1 <= a <= 99 or b != 0 or c != 0
                        or not text
                    ))
                    or (op == "cinematic" and (
                        a != 0 or b != 0 or c != 0
                        or CINEMATIC_ID.fullmatch(text) is None
                    ))
                    or (op == "form" and (
                        not 0 <= a < len(roster)
                        or not -1 <= b < len(forms)
                        or c != 0 or text
                        or (
                            b >= 0
                            and forms[b]["roster"] != roster[a]["id"]
                        )
                    ))
                    or (op == "branch-flag" and (
                        a not in (0, 1)
                        or b not in story_flag_indexes
                        or not instruction_index < c < len(instructions)
                        or text
                    ))
                    or (op == "inspect" and (
                        not 0 <= a < 4
                        or b not in EVENT_STATE_KINDS
                        or (
                            b == "inventory"
                            and not 0 <= c < MAX_INVENTORY_ITEMS
                        )
                        or (
                            b in {"party-owner", "roster-state"}
                            and not 0 <= c < len(roster)
                        )
                        or (
                            b == "boss-state"
                            and (
                                not 0 <= c < len(encounters)
                                or encounters[c]["boss"] != 1
                            )
                        )
                        or (
                            b in {"world-state", "objective"}
                            and c != 0
                        )
                        or text
                    ))
                    or (op == "end" and (
                        a != 0 or b != 0 or c != 0 or text
                    ))
                ):
                    fail(
                        f"script {script_index} {part_name} instruction "
                        f"{instruction_index} contract is invalid"
                    )
                if op == "cinematic":
                    cinematic_references.add(text)
                if op == "goods" and a == 0:
                    scripted_item_sources[part_name].add(b)
                if op == "inspect":
                    represented_state_kinds.add(b)
                    if b == "boss-state":
                        inspected_boss_encounters.add(c)
                if part_name == "skip" and op in {
                    "dialogue", "choice", "actor-spawn", "actor-move",
                    "actor-pose", "camera", "wait", "audio", "effect",
                    "battle", "service", "form",
                }:
                    fail(
                        f"script {script_index} skip instruction "
                        f"{instruction_index} can suspend"
                    )
                if (
                    part_name == "skip"
                    and op == "flag"
                    and a == 0
                ):
                    script_produced_flags[script_id].add(b)
            instruction_total += len(instructions)
    if instruction_total > MAX_EVENT_INSTRUCTIONS:
        fail("event scripts exceed the instruction capacity")
    if represented_opcodes != set(EVENT_OPCODES):
        fail("event scripts must exercise every retained opcode")
    if represented_state_kinds != set(EVENT_STATE_KINDS):
        fail("event scripts must exercise every state inspection kind")
    noncommercial_items = {
        index for index, entry in enumerate(items)
        if entry["price"] == 0
    }
    if any(
        not noncommercial_items <= scripted_item_sources[part_name]
        for part_name in ("program", "skip")
    ):
        fail(
            "noncommercial items need matching authored program "
            "and skip sources"
        )
    if (
        cinematic_ids is not None
        and cinematic_references != cinematic_ids
    ):
        fail(
            "campaign cinematic references do not match "
            "the authored scene catalog"
        )

    script_battles = {
        script["id"]: {
            instruction["args"][0]
            for instruction in script["program"]
            if instruction["op"] == "battle"
        }
        for script in scripts
    }
    events = data.get("events")
    if isinstance(events, list) and len(events) > MAX_EVENT_RECORDS:
        fail("events exceed the one-byte save index capacity")
    if (
        not isinstance(events, list)
        or len(events) < len(EXPECTED_LEGACY_EVENT_IDS)
        or [
            event.get("id") if isinstance(event, dict) else None
            for event in events[:len(EXPECTED_LEGACY_EVENT_IDS)]
        ] != EXPECTED_LEGACY_EVENT_IDS
    ):
        fail("events must preserve the stable legacy event order")
    event_ids: set[str] = set()
    position_worlds: dict[tuple[int, int, int], set[str]] = {}
    event_flags: set[str] = set()
    produced_flags: set[str] = set()
    used_speakers: set[str] = set()
    required_tiles = {
        "dialogue": "N",
        "transition": ">",
        "shop": "S",
        "save_point": "C",
        "boss": "B",
        "vehicle": "V",
        "chest": "!",
        "cutscene": "N",
        "script": "P",
        "service": "N",
    }
    for index, event in enumerate(events):
        event_fields = {
            "id", "zone", "x", "y", "kind", "worlds", "arg",
            "flag", "requires", "forbids", "next_zone", "next_x",
            "next_y", "script", "lines"
        }
        speaker_fields = {"speakers", "expressions"}
        if (
            not isinstance(event, dict)
            or set(event) - {"field_speaker"} not in {
                frozenset(event_fields),
                frozenset(event_fields | speaker_fields),
            }
        ):
            fail(f"event {index} fields are invalid")
        event_id = event.get("id")
        zone = event.get("zone")
        x = event.get("x")
        y = event.get("y")
        worlds = event.get("worlds")
        if (
            not isinstance(event_id, str)
            or STABLE_ID.fullmatch(event_id) is None
            or not event_id.startswith("event.")
            or event_id in event_ids
        ):
            fail(f"event {index} identity is invalid")
        event_ids.add(event_id)
        if not all(is_integer(value) for value in (zone, x, y)):
            fail(f"event {index} position is invalid")
        if not 0 <= zone < len(zones) or not 0 <= x < WIDTH or not 0 <= y < HEIGHT:
            fail(f"event {index} is outside its zone")
        if (
            not isinstance(worlds, list)
            or not worlds
            or any(world not in WORLD_STATES for world in worlds)
            or len(worlds) != len(set(worlds))
        ):
            fail(f"event {index} world availability is invalid")
        position = (zone, x, y)
        occupied_worlds = position_worlds.setdefault(position, set())
        if occupied_worlds & set(worlds):
            fail(f"duplicate event position {position} in one world state")
        occupied_worlds.update(worlds)
        if not isinstance(event.get("kind"), str) or event["kind"] not in EVENT_KINDS:
            fail(f"event {index} kind is invalid")
        if "field_speaker" in event and (
            not isinstance(event["field_speaker"], str)
            or event["field_speaker"] not in speaker_indexes
            or event["kind"] not in {"shop", "service"}
            or any(
                zones[zone]["variants"][EXPECTED_WORLD_IDS.index(world)]
                ["rows"][y][x] != required_tiles[event["kind"]]
                for world in worlds
            )
        ):
            fail(f"event {index} field speaker binding is invalid")
        lines = event.get("lines")
        if (not isinstance(lines, list) or len(lines) != 3 or
                any(not isinstance(line, str) or len(line) > 94 or
                    any(ord(character) < 32 or ord(character) == 127 for character in line)
                    for line in lines)):
            fail(f"event {index} must contain three <=94 character lines")
        for field in ("arg", "next_zone", "next_x", "next_y"):
            if not is_integer(event.get(field)):
                fail(f"event {index} field {field} is invalid")
        event_speakers = event.get("speakers", [None, None, None])
        event_expressions = event.get("expressions", [0, 0, 0])
        if (
            not isinstance(event_speakers, list)
            or len(event_speakers) != 3
            or not isinstance(event_expressions, list)
            or len(event_expressions) != 3
            or any(
                speaker is not None and speaker not in speaker_indexes
                for speaker in event_speakers
            )
            or any(
                not is_integer(expression) or not 0 <= expression < 4
                for expression in event_expressions
            )
            or any(
                speaker is None and expression != 0
                for speaker, expression in zip(
                    event_speakers, event_expressions, strict=True
                )
            )
            or any(
                speaker is not None and not lines[line_index]
                for line_index, speaker in enumerate(event_speakers)
            )
            or (
                any(speaker is not None for speaker in event_speakers)
                and event["kind"] not in {"dialogue", "cutscene"}
            )
        ):
            fail(f"event {index} speaker bindings are invalid")
        used_speakers.update(
            speaker for speaker in event_speakers
            if speaker is not None
        )
        flag_id = event.get("flag")
        requires = event.get("requires")
        forbids = event.get("forbids")
        if (
            (flag_id is not None and flag_id not in story_flag_indexes)
            or not isinstance(requires, list)
            or not isinstance(forbids, list)
            or any(flag not in story_flag_indexes for flag in requires)
            or any(flag not in story_flag_indexes for flag in forbids)
            or len(requires) != len(set(requires))
            or len(forbids) != len(set(forbids))
            or set(requires) & set(forbids)
        ):
            fail(f"event {index} flag contract is invalid")
        if flag_id is not None:
            if flag_id in event_flags:
                fail(
                    f"event {index} completion flag must be "
                    "a unique semantic flag"
                )
            event_flags.add(flag_id)
            produced_flags.add(flag_id)
        kind = event["kind"]
        script_id = event.get("script")
        if kind == "script":
            if script_id not in script_ids or event["arg"] != 0:
                fail(f"event {index} script binding is invalid")
            produced_flags.update(script_produced_flags[script_id])
        elif script_id is not None:
            fail(f"event {index} non-script binding is invalid")
        if kind == "boss":
            if not 0 <= event["arg"] < len(encounters) or encounters[event["arg"]]["boss"] != 1:
                fail(f"event {index} boss encounter is invalid")
        elif kind == "shop" and not 0 <= event["arg"] < len(services):
            fail(f"event {index} shop service is invalid")
        elif kind == "shop" and services[event["arg"]]["kind"] != "shop":
            fail(f"event {index} does not reference a shop service")
        elif kind == "save_point" and not 0 <= event["arg"] < len(services):
            fail(f"event {index} checkpoint service is invalid")
        elif kind == "save_point" and services[event["arg"]]["kind"] not in {
            "inn", "checkpoint"
        }:
            fail(f"event {index} does not reference a recovery service")
        elif kind == "service" and not 0 <= event["arg"] < len(services):
            fail(f"event {index} service is invalid")
        elif kind == "vehicle" and not 0 <= event["arg"] < len(vehicles):
            fail(f"event {index} vehicle id is invalid")
        elif kind == "chest" and not 0 <= event["arg"] < MAX_INVENTORY_ITEMS:
            fail(f"event {index} chest item is invalid")
        if kind in {"shop", "save_point", "service"} and (
            any(world not in services[event["arg"]]["worlds"]
                for world in worlds)
        ):
            fail(f"event {index} service is unavailable in one event world")
        if kind in {"shop", "save_point", "service"} and (
            not set(services[event["arg"]]["requires"]).issubset(requires)
            or not set(services[event["arg"]]["forbids"]).issubset(forbids)
        ):
            fail(f"event {index} does not preserve service availability")
        if kind == "transition":
            next_zone = event["next_zone"]
            next_x = event["next_x"]
            next_y = event["next_y"]
            if not 0 <= next_zone < len(zones):
                fail(f"event {index} transition zone is invalid")
            if not 0 <= next_x < WIDTH or not 0 <= next_y < HEIGHT:
                fail(f"event {index} transition destination is outside its zone")
            for world in worlds:
                world_index = EXPECTED_WORLD_IDS.index(world)
                destination = zones[next_zone]["variants"][world_index][
                    "rows"][next_y][next_x]
                if destination in "#~=":
                    fail(f"event {index} transition destination is blocked")
        for world in worlds:
            world_index = EXPECTED_WORLD_IDS.index(world)
            rows = zones[zone]["variants"][world_index]["rows"]
            if rows[y][x] == "#":
                fail(f"event {index} anchor is blocked")
            symbols = {required_tiles[kind]}
            if (
                kind == "script"
                and any(
                    encounters[encounter]["boss"] == 1
                    for encounter in script_battles[script_id]
                )
            ):
                symbols.add("B")
            symbol_nearby = any(
                0 <= x + dx < WIDTH
                and 0 <= y + dy < HEIGHT
                and rows[y + dy][x + dx] in symbols
                for dx, dy in ((0, 0), (-1, 0), (1, 0), (0, -1), (0, 1))
            )
            if not symbol_nearby:
                fail(
                    f"event {index} has no nearby {kind} map symbol "
                    f"in {world}"
                )

    if used_speakers != set(EXPECTED_SPEAKER_IDS):
        fail("every supporting-cast speaker needs an authored event binding")

    stable_boss_encounters: set[int] = set()
    for event in events:
        if event["flag"] is None:
            continue
        if event["kind"] == "boss":
            stable_boss_encounters.add(event["arg"])
        elif event["kind"] == "script":
            stable_boss_encounters.update(script_battles[event["script"]])
    if inspected_boss_encounters - stable_boss_encounters:
        fail("boss-state inspection lacks a stable completion event")

    externally_produced_flags = {
        "character.cairn-enabled",
        "world.route-anomalies",
    }
    produced_flags.update(interaction_produced_flags)
    for index, event in enumerate(events):
        if (
            set(event["requires"]) | set(event["forbids"])
        ) - produced_flags - externally_produced_flags:
            fail(f"event {index} references a flag no event produces")
    for index, service in enumerate(services):
        if (
            set(service["requires"]) | set(service["forbids"])
        ) - produced_flags - externally_produced_flags:
            fail(f"service {index} references a flag no event produces")
    for index, interaction in enumerate(interactions):
        if (
            set(interaction["requires"]) | set(interaction["forbids"])
        ) - produced_flags - externally_produced_flags:
            fail(
                f"map interaction {index} references a flag no event "
                "or interaction produces"
            )

    for world_index, world in enumerate(EXPECTED_WORLD_IDS):
        zone_entries: dict[int, set[tuple[int, int]]] = {}
        if start["world"] == world:
            zone_entries[start["zone"]] = {(start["x"], start["y"])}
        for event in events:
            if world not in event["worlds"]:
                continue
            if event["kind"] == "transition":
                zone_entries.setdefault(event["next_zone"], set()).add(
                    (event["next_x"], event["next_y"])
                )
        for interaction in interactions:
            if (
                world in interaction["worlds"]
                and interaction["kind"] in {"one-way", "shortcut"}
            ):
                zone_entries.setdefault(
                    zone_indexes[interaction["next_zone"]], set()
                ).add((interaction["next_x"], interaction["next_y"]))
        for script in scripts:
            for instruction in script["program"] + script["skip"]:
                if instruction["op"] == "transition":
                    zone_entries.setdefault(
                        instruction["args"][0], set()
                    ).add((
                        instruction["args"][1],
                        instruction["args"][2],
                    ))
                elif instruction["op"] == "world" and \
                        instruction["args"][0] == world_index:
                    packed = instruction["args"][2]
                    zone_entries.setdefault(
                        instruction["args"][1], set()
                    ).add((packed // 256, packed % 256))
        for zone_index, zone in enumerate(zones):
            rows = zone["variants"][world_index]["rows"]
            frontier = list(zone_entries.get(zone_index, set()))
            reachable = set(frontier)
            while True:
                while frontier:
                    current_x, current_y = frontier.pop()
                    for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                        position = (current_x + dx, current_y + dy)
                        next_x, next_y = position
                        if (
                            position in reachable
                            or not 0 <= next_x < WIDTH
                            or not 0 <= next_y < HEIGHT
                        ):
                            continue
                        if rows[next_y][next_x] == "#":
                            continue
                        reachable.add(position)
                        frontier.append(position)
                for interaction in interactions:
                    if (
                        interaction["zone"] != zone["id"]
                        or world not in interaction["worlds"]
                        or interaction["kind"] not in
                            {"one-way", "shortcut"}
                        or interaction["next_zone"] != zone["id"]
                        or (interaction["x"], interaction["y"])
                            not in reachable
                    ):
                        continue
                    destination = (
                        interaction["next_x"], interaction["next_y"]
                    )
                    if destination not in reachable:
                        reachable.add(destination)
                        frontier.append(destination)
                if not frontier:
                    break
            for interaction_index, interaction in enumerate(interactions):
                if (
                    world in interaction["worlds"]
                    and interaction["zone"] == zone["id"]
                    and (interaction["x"], interaction["y"]) not in reachable
                ):
                    fail(
                        f"map interaction {interaction_index} is unreachable "
                        f"from every {world} zone entry"
                    )
            for event_index, event in enumerate(events):
                if (
                    world in event["worlds"]
                    and event["zone"] == zone_index
                    and (event["x"], event["y"]) not in reachable
                ):
                    fail(
                        f"event {event_index} is unreachable from every "
                        f"{world} zone entry"
                    )

    accessible_zones = {start["zone"]}
    attainable_flags: set[str] = set(externally_produced_flags)
    changed = True
    while changed:
        changed = False
        for event in events:
            if (
                event["zone"] not in accessible_zones
                or set(event["requires"]) - attainable_flags
            ):
                continue
            if event["kind"] == "transition" and event["next_zone"] not in accessible_zones:
                accessible_zones.add(event["next_zone"])
                changed = True
            new_flags = set(attainable_flags)
            if event["flag"] is not None:
                new_flags.add(event["flag"])
            if event["kind"] == "script":
                new_flags.update(
                    script_produced_flags[event["script"]]
                )
            if new_flags != attainable_flags:
                attainable_flags = new_flags
                changed = True
        for interaction in interactions:
            if (
                zone_indexes[interaction["zone"]] not in accessible_zones
                or set(interaction["requires"]) - attainable_flags
            ):
                continue
            if interaction["kind"] in {"one-way", "shortcut"}:
                destination_zone = zone_indexes[interaction["next_zone"]]
                if destination_zone not in accessible_zones:
                    accessible_zones.add(destination_zone)
                    changed = True
            if (
                interaction["flag"] is not None
                and interaction["flag"] not in attainable_flags
            ):
                attainable_flags.add(interaction["flag"])
                changed = True
    for event_index, event in enumerate(events):
        if set(event["requires"]) - attainable_flags:
            fail(f"event {event_index} is gated behind an unattainable campaign path")
    for interaction_index, interaction in enumerate(interactions):
        if set(interaction["requires"]) - attainable_flags:
            fail(
                f"map interaction {interaction_index} is gated behind "
                "an unattainable campaign path"
            )

    event_by_id = {event["id"]: event for event in events}
    script_by_id = {script["id"]: script for script in scripts}
    field_guide = data.get("field_guide")
    if (
        not isinstance(field_guide, dict)
        or set(field_guide) != {"leads", "tutorials"}
    ):
        fail("field_guide fields are invalid")
    guide_leads = field_guide.get("leads")
    if (
        not isinstance(guide_leads, list)
        or len(guide_leads) != FIELD_GUIDE_LEAD_COUNT
    ):
        fail(
            "field guide must contain exactly "
            f"{FIELD_GUIDE_LEAD_COUNT} lead records"
        )
    guide_lead_ids: set[str] = set()
    guide_lead_masks: set[tuple[tuple[str, ...], tuple[str, ...]]] = set()
    critical_leads = 0
    for index, lead in enumerate(guide_leads):
        if not isinstance(lead, dict) or set(lead) != {
            "id", "title", "summary", "location", "event", "critical",
            "requires", "completes",
        }:
            fail(f"field guide lead {index} fields are invalid")
        lead_id = lead.get("id")
        event_id = lead.get("event")
        requires = lead.get("requires")
        completes = lead.get("completes")
        if (
            not isinstance(lead_id, str)
            or STABLE_ID.fullmatch(lead_id) is None
            or not lead_id.startswith("lead.")
            or lead_id in guide_lead_ids
            or not valid_text(lead.get("title"), 40)
            or not valid_text(lead.get("summary"), 160)
            or not valid_text(lead.get("location"), 48)
            or type(lead.get("critical")) is not bool
            or not isinstance(requires, list)
            or not isinstance(completes, list)
            or not completes
            or len(requires) != len(set(requires))
            or len(completes) != len(set(completes))
            or set(requires) & set(completes)
        ):
            fail(f"field guide lead {index} values are invalid")
        if (
            any(flag not in story_flag_indexes for flag in requires)
            or any(flag not in story_flag_indexes for flag in completes)
            or set(requires) - attainable_flags
            or set(completes) - attainable_flags
        ):
            fail(f"field guide lead {index} story-flag binding is invalid")
        event = event_by_id.get(event_id)
        if (
            not isinstance(event_id, str)
            or event is None
            or (
                event["flag"] is not None
                and event["flag"] not in completes
                and lead_id != "lead.six-covenants"
            )
        ):
            fail(f"field guide lead {index} event binding is invalid")
        mask_pair = (tuple(sorted(requires)), tuple(sorted(completes)))
        if mask_pair in guide_lead_masks:
            fail(f"field guide lead {index} duplicates a route state")
        if lead["critical"]:
            critical_leads += 1
            if index >= FIELD_GUIDE_CRITICAL_LEAD_COUNT:
                fail("field guide critical lead order is invalid")
        elif index < FIELD_GUIDE_CRITICAL_LEAD_COUNT:
            fail("field guide critical lead order is invalid")
        guide_lead_ids.add(lead_id)
        guide_lead_masks.add(mask_pair)
    if critical_leads != FIELD_GUIDE_CRITICAL_LEAD_COUNT:
        fail(
            "field guide must contain exactly "
            f"{FIELD_GUIDE_CRITICAL_LEAD_COUNT} critical leads"
        )

    guide_tutorials = field_guide.get("tutorials")
    if (
        not isinstance(guide_tutorials, list)
        or len(guide_tutorials) != FIELD_GUIDE_TUTORIAL_COUNT
    ):
        fail(
            "field guide must contain exactly "
            f"{FIELD_GUIDE_TUTORIAL_COUNT} tutorial records"
        )
    guide_tutorial_ids: set[str] = set()
    always_tutorials = 0
    for index, tutorial in enumerate(guide_tutorials):
        if not isinstance(tutorial, dict) or set(tutorial) != {
            "id", "title", "text", "unlock", "flag",
        }:
            fail(f"field guide tutorial {index} fields are invalid")
        tutorial_id = tutorial.get("id")
        unlock = tutorial.get("unlock")
        flag = tutorial.get("flag")
        if (
            not isinstance(tutorial_id, str)
            or STABLE_ID.fullmatch(tutorial_id) is None
            or not tutorial_id.startswith("tutorial.")
            or tutorial_id in guide_tutorial_ids
            or not valid_text(tutorial.get("title"), 40)
            or not valid_text(tutorial.get("text"), 180)
            or unlock not in FIELD_GUIDE_UNLOCKS
            or (
                unlock == "story-flag"
                and (
                    flag not in story_flag_indexes
                    or flag not in attainable_flags
                )
            )
            or (unlock != "story-flag" and flag is not None)
        ):
            fail(f"field guide tutorial {index} values are invalid")
        if unlock == "always":
            always_tutorials += 1
        guide_tutorial_ids.add(tutorial_id)
    if always_tutorials != 3:
        fail("field guide must expose exactly three starting tutorials")

    character_stories = data.get("character_stories")
    if (
        not isinstance(character_stories, list)
        or len(character_stories) != MAX_CHARACTER_STORIES
    ):
        fail(
            "character_stories must contain exactly "
            f"{MAX_CHARACTER_STORIES} records"
        )
    character_story_ids: set[str] = set()
    character_story_events: set[str] = set()
    character_story_flags: set[str] = set()
    expected_story_program = [
        "dialogue", "dialogue", "choice", "branch", "dialogue",
        "branch", "dialogue", "dialogue", "end",
    ]
    for index, story in enumerate(character_stories):
        if not isinstance(story, dict) or set(story) != {
            "id", "member", "event", "completion", "art",
        }:
            fail(f"character story {index} fields are invalid")
        story_id = story.get("id")
        member_id = story.get("member")
        event_id = story.get("event")
        completion = story.get("completion")
        art_id = story.get("art")
        if (
            not isinstance(story_id, str)
            or STABLE_ID.fullmatch(story_id) is None
            or not story_id.startswith("sidequest.")
            or story_id in character_story_ids
            or member_id != EXPECTED_ROSTER_IDS[index]
        ):
            fail(f"character story {index} identity is invalid")
        event = event_by_id.get(event_id)
        if (
            not isinstance(event_id, str)
            or event_id in character_story_events
            or event is None
            or event["kind"] != "script"
            or event["worlds"] != ["world.manyroad"]
            or event["flag"] != completion
        ):
            fail(f"character story {index} event binding is invalid")
        recruit_flag = (
            f"recruit.{member_id.split('.', 1)[1]}"
            if isinstance(member_id, str) and "." in member_id
            else ""
        )
        expected_requirements = {"story.pale-orchard-reunion"}
        if recruit_flag in story_flag_indexes:
            expected_requirements.add(recruit_flag)
        if (
            completion not in story_flag_indexes
            or completion in character_story_flags
            or set(event["requires"]) != expected_requirements
            or event["forbids"]
        ):
            fail(f"character story {index} completion binding is invalid")
        if (
            art_id != EXPECTED_SECONDARY_ART_IDS[index]
            or art_id not in command_ids
            or roster[index]["commands"] != [
                EXPECTED_COMMAND_IDS[index], art_id
            ]
            or commands[EXPECTED_COMMAND_IDS.index(art_id)]["behavior"] !=
                "direct"
            or commands[EXPECTED_COMMAND_IDS.index(art_id)][
                "granted_spell"
            ] is not None
        ):
            fail(f"character story {index} art binding is invalid")
        script = script_by_id.get(event["script"])
        program = script.get("program") if isinstance(script, dict) else None
        skip = script.get("skip") if isinstance(script, dict) else None
        if (
            not isinstance(program, list)
            or [instruction["op"] for instruction in program] !=
                expected_story_program
            or program[2]["args"] != [0, 0, 1]
            or program[3]["args"] != [0, 0, 6]
            or program[5]["args"] != [1, 0, 7]
            or sum(
                instruction["op"] == "dialogue"
                and instruction["args"][0] == index
                for instruction in program
            ) < 2
            or skip != [
                {"op": "end", "args": [0, 0, 0], "text": ""}
            ]
            or script_battles[event["script"]]
        ):
            fail(f"character story {index} script contract is invalid")
        character_story_ids.add(story_id)
        character_story_events.add(event_id)
        character_story_flags.add(completion)
    if any(
        (
            set(event["requires"]) | set(event["forbids"])
        ) & character_story_flags
        for event in events
        if event["id"] not in character_story_events
    ):
        fail("character story completion must remain optional")

    vehicle_by_id = {vehicle["id"]: vehicle for vehicle in vehicles}
    air_destinations = data.get("air_destinations")
    if (
        not isinstance(air_destinations, list)
        or not 1 <= len(air_destinations) <= MAX_AIR_DESTINATIONS
        or [
            entry.get("id") if isinstance(entry, dict) else None
            for entry in air_destinations
        ] != EXPECTED_AIR_DESTINATION_IDS
    ):
        fail("air destinations must preserve the stable destination order")
    optional_air_events: set[str] = set()
    for index, destination in enumerate(air_destinations):
        if not isinstance(destination, dict) or set(destination) != {
            "id", "name", "vehicle", "world", "zone",
            "approach_x", "approach_y", "landing_x", "landing_y",
            "requires", "forbids", "event", "text", "locked_text",
        }:
            fail(f"air destination {index} fields are invalid")
        if (
            not valid_text(destination.get("name"), 32)
            or not valid_text(destination.get("text"), 72)
            or not valid_text(destination.get("locked_text"), 72)
        ):
            fail(f"air destination {index} values are invalid")
        vehicle = vehicle_by_id.get(destination.get("vehicle"))
        if vehicle is None:
            fail(f"air destination {index} vehicle binding is invalid")
        world = destination.get("world")
        if world not in WORLD_STATES or world not in vehicle["worlds"]:
            fail(f"air destination {index} world binding is invalid")
        zone_id = destination.get("zone")
        coordinates = (
            destination.get("approach_x"),
            destination.get("approach_y"),
            destination.get("landing_x"),
            destination.get("landing_y"),
        )
        if (
            zone_id not in zone_indexes
            or not all(is_integer(value) for value in coordinates)
            or not all(
                0 <= value < (WIDTH if position % 2 == 0 else HEIGHT)
                for position, value in enumerate(coordinates)
            )
        ):
            fail(f"air destination {index} map binding is invalid")
        requires = destination.get("requires")
        forbids = destination.get("forbids")
        if (
            not isinstance(requires, list)
            or not isinstance(forbids, list)
            or any(flag not in story_flag_indexes for flag in requires)
            or any(flag not in story_flag_indexes for flag in forbids)
            or len(requires) != len(set(requires))
            or len(forbids) != len(set(forbids))
            or set(requires) & set(forbids)
            or (set(requires) | set(forbids)) -
                produced_flags - externally_produced_flags
            or set(requires) - attainable_flags
        ):
            fail(f"air destination {index} flag contract is invalid")
        zone = zone_indexes[zone_id]
        world_index = EXPECTED_WORLD_IDS.index(world)
        rows = zones[zone]["variants"][world_index]["rows"]
        approach_x, approach_y, landing_x, landing_y = coordinates
        if rows[approach_y][approach_x] != "A":
            fail(f"air destination {index} approach lacks its landing marker")
        if tile_terrain := TILE_TERRAINS.get(rows[landing_y][landing_x]):
            if tile_terrain not in vehicle["landing"]:
                fail(f"air destination {index} landing is unsafe")
        else:
            fail(f"air destination {index} landing is unsafe")
        if (
            TILE_TERRAINS.get(rows[approach_y][approach_x])
            not in vehicle["movement"]
            or abs(approach_x - landing_x) +
                abs(approach_y - landing_y) != 1
        ):
            fail(f"air destination {index} route is invalid")
        event_id = destination.get("event")
        if event_id is not None:
            event = event_by_id.get(event_id)
            if (
                event is None
                or event_id in optional_air_events
                or event["zone"] != zone
                or world not in event["worlds"]
                or not set(event["requires"]).issubset(requires)
            ):
                fail(f"air destination {index} event binding is invalid")
            frontier = [(landing_x, landing_y)]
            reachable = {(landing_x, landing_y)}
            while frontier:
                current_x, current_y = frontier.pop()
                for next_x, next_y in (
                    (current_x - 1, current_y),
                    (current_x + 1, current_y),
                    (current_x, current_y - 1),
                    (current_x, current_y + 1),
                ):
                    position = (next_x, next_y)
                    if (
                        position in reachable
                        or not 0 <= next_x < WIDTH
                        or not 0 <= next_y < HEIGHT
                        or TILE_TERRAINS.get(rows[next_y][next_x]) != "land"
                    ):
                        continue
                    reachable.add(position)
                    frontier.append(position)
            event_access = {
                (event["x"], event["y"]),
                (event["x"] - 1, event["y"]),
                (event["x"] + 1, event["y"]),
                (event["x"], event["y"] - 1),
                (event["x"], event["y"] + 1),
            }
            if not reachable & event_access:
                fail(f"air destination {index} optional event route is invalid")
            optional_air_events.add(event_id)
    if not optional_air_events:
        fail("air destinations must expose optional authored content")

    dungeon_templates = data.get("dungeon_templates")
    if (
        not isinstance(dungeon_templates, list)
        or not 1 <= len(dungeon_templates) <= MAX_DUNGEON_TEMPLATES
    ):
        fail(
            "dungeon_templates must contain "
            f"1..{MAX_DUNGEON_TEMPLATES} records"
        )
    region_by_id = {
        region["id"]: region for region in encounter_regions
    }
    template_ids: set[str] = set()
    assigned_interactions: set[str] = set()
    for index, template in enumerate(dungeon_templates):
        if not isinstance(template, dict) or set(template) != {
            "id", "zone", "world", "encounter_region", "roles",
            "scripted_battle", "checkpoint", "boss_flag", "recovery",
        }:
            fail(f"dungeon template {index} fields are invalid")
        template_id = template.get("id")
        zone_id = template.get("zone")
        world = template.get("world")
        roles = template.get("roles")
        scripted_battle_id = template.get("scripted_battle")
        checkpoint_id = template.get("checkpoint")
        boss_flag = template.get("boss_flag")
        recovery_id = template.get("recovery")
        if (
            not isinstance(template_id, str)
            or STABLE_ID.fullmatch(template_id) is None
            or not template_id.startswith("dungeon.")
            or template_id in template_ids
            or zone_id not in zone_indexes
            or world not in WORLD_STATES
            or "dungeon" not in zones[zone_indexes[zone_id]]["kind"]
            or not isinstance(roles, dict)
            or set(roles) != DUNGEON_ROLE_KEYS
            or any(
                not isinstance(value, str)
                or value not in interaction_by_id
                for value in roles.values()
            )
            or len(set(roles.values())) != len(roles)
        ):
            fail(f"dungeon template {index} identity or roles are invalid")
        for kind, interaction_id in roles.items():
            interaction = interaction_by_id[interaction_id]
            if (
                interaction["kind"] != kind
                or interaction["zone"] != zone_id
                or world not in interaction["worlds"]
            ):
                fail(
                    f"dungeon template {index} interaction role is invalid"
                )
            if interaction_id in assigned_interactions:
                fail("map interactions may belong to only one dungeon template")
            assigned_interactions.add(interaction_id)
        region = region_by_id.get(template.get("encounter_region"))
        if (
            region is None
            or region["zone"] != zone_indexes[zone_id]
            or world not in region["worlds"]
            or not region["encounters"]
        ):
            fail(f"dungeon template {index} encounter set is invalid")
        scripted_battle = event_by_id.get(scripted_battle_id)
        if (
            scripted_battle is None
            or scripted_battle["zone"] != zone_indexes[zone_id]
            or world not in scripted_battle["worlds"]
            or scripted_battle["kind"] != "script"
            or scripted_battle["flag"] != boss_flag
            or boss_flag not in story_flag_indexes
            or boss_flag not in
                script_produced_flags[scripted_battle["script"]]
            or not any(
                encounters[encounter]["boss"] == 1
                for encounter in script_battles[
                    scripted_battle["script"]
                ]
            )
        ):
            fail(f"dungeon template {index} scripted battle is invalid")
        checkpoint = event_by_id.get(checkpoint_id)
        if (
            checkpoint is None
            or checkpoint["zone"] != zone_indexes[zone_id]
            or world not in checkpoint["worlds"]
            or checkpoint["kind"] != "save_point"
        ):
            fail(f"dungeon template {index} checkpoint is invalid")
        if (
            recovery_id != roles["shortcut"]
            or interaction_by_id[recovery_id]["kind"] != "shortcut"
        ):
            fail(f"dungeon template {index} recovery route is invalid")
        template_ids.add(template_id)
    interior_zone_ids = {
        zone["id"] for zone in zones if zone["kind"] == "minor-interior"
    }
    unassigned_interactions = interaction_ids - assigned_interactions
    interior_entries: dict[str, str] = {}
    interior_exits: dict[str, str] = {}
    for interaction_id in unassigned_interactions:
        interaction = interaction_by_id[interaction_id]
        source_zone = interaction["zone"]
        destination_zone = interaction["next_zone"]
        if (
            interaction["kind"] != "one-way"
            or interaction["worlds"] != EXPECTED_WORLD_IDS
            or interaction["requires"]
            or interaction["forbids"]
        ):
            fail(
                "non-template interactions must be unconditional "
                "three-world interior routes"
            )
        if interaction_id.startswith("interaction.enter-minor-"):
            if (
                source_zone in interior_zone_ids
                or destination_zone not in interior_zone_ids
                or interaction_id !=
                    f"interaction.enter-{destination_zone}"
                or destination_zone in interior_entries
            ):
                fail("minor-interior entrance binding is invalid")
            interior_entries[destination_zone] = source_zone
        elif interaction_id.startswith("interaction.leave-minor-"):
            if (
                source_zone not in interior_zone_ids
                or destination_zone in interior_zone_ids
                or interaction_id != f"interaction.leave-{source_zone}"
                or source_zone in interior_exits
            ):
                fail("minor-interior exit binding is invalid")
            interior_exits[source_zone] = destination_zone
        else:
            fail("every non-interior map interaction needs a dungeon template")
    if (
        set(interior_entries) != interior_zone_ids
        or set(interior_exits) != interior_zone_ids
        or any(
            interior_entries[zone_id] != interior_exits[zone_id]
            for zone_id in interior_zone_ids
        )
    ):
        fail("every minor interior needs one paired entrance and exit")

    town_templates = data.get("town_templates")
    if (
        not isinstance(town_templates, list)
        or not 1 <= len(town_templates) <= MAX_TOWN_TEMPLATES
    ):
        fail(
            "town_templates must contain "
            f"1..{MAX_TOWN_TEMPLATES} records"
        )
    town_template_ids: set[str] = set()
    assigned_town_events: set[str] = set()
    expected_event_kinds = {
        "shop": "shop",
        "inn": "save_point",
        "information": "service",
        "formation": "service",
        "checkpoint": "save_point",
    }
    for index, template in enumerate(town_templates):
        if not isinstance(template, dict) or set(template) != {
            "id", "zone", "world", "roles",
        }:
            fail(f"town template {index} fields are invalid")
        template_id = template.get("id")
        zone_id = template.get("zone")
        world = template.get("world")
        roles = template.get("roles")
        if (
            not isinstance(template_id, str)
            or STABLE_ID.fullmatch(template_id) is None
            or not template_id.startswith("town.")
            or template_id in town_template_ids
            or zone_id not in zone_indexes
            or world not in WORLD_STATES
            or zones[zone_indexes[zone_id]]["kind"] not in {"town", "capital"}
            or not isinstance(roles, dict)
            or set(roles) != set(TOWN_SERVICE_ROLES)
            or any(
                not isinstance(event_id, str)
                or event_id not in event_by_id
                for event_id in roles.values()
            )
            or len(set(roles.values())) != len(roles)
        ):
            fail(f"town template {index} identity or roles are invalid")
        for role, event_id in roles.items():
            event = event_by_id[event_id]
            if (
                event["zone"] != zone_indexes[zone_id]
                or world not in event["worlds"]
                or event["kind"] != expected_event_kinds[role]
                or not 0 <= event["arg"] < len(services)
                or services[event["arg"]]["kind"] != role
                or not set(services[event["arg"]]["requires"]).issubset(
                    event["requires"]
                )
                or not set(services[event["arg"]]["forbids"]).issubset(
                    event["forbids"]
                )
            ):
                fail(f"town template {index} service role is invalid")
            if event_id in assigned_town_events:
                fail("town service events may belong to only one template")
            assigned_town_events.add(event_id)
        town_template_ids.add(template_id)

    encounter_templates = data.get("encounter_templates")
    if (
        not isinstance(encounter_templates, list)
        or not 1 <= len(encounter_templates) <= MAX_ENCOUNTER_TEMPLATES
    ):
        fail(
            "encounter_templates must contain "
            f"1..{MAX_ENCOUNTER_TEMPLATES} records"
        )
    encounter_template_ids: set[str] = set()
    assigned_template_encounters: set[int] = set()
    assigned_template_events: set[str] = set()
    for index, template in enumerate(encounter_templates):
        if not isinstance(template, dict) or set(template) != {
            "id", "zone", "world", "encounter_region", "roles",
            "clue", "scripted_battle", "checkpoint", "clue_flag",
            "boss_flag",
        }:
            fail(f"encounter template {index} fields are invalid")
        template_id = template.get("id")
        zone_id = template.get("zone")
        world = template.get("world")
        roles = template.get("roles")
        clue_id = template.get("clue")
        scripted_battle_id = template.get("scripted_battle")
        checkpoint_id = template.get("checkpoint")
        clue_flag = template.get("clue_flag")
        boss_flag = template.get("boss_flag")
        if (
            not isinstance(template_id, str)
            or STABLE_ID.fullmatch(template_id) is None
            or not template_id.startswith("encounter.")
            or template_id in encounter_template_ids
            or zone_id not in zone_indexes
            or world not in WORLD_STATES
            or not isinstance(roles, dict)
            or set(roles) != set(ENCOUNTER_TEMPLATE_ROLES)
            or any(
                not is_integer(encounter)
                or not 0 <= encounter < len(encounters)
                for encounter in roles.values()
            )
            or len(set(roles.values())) != len(roles)
            or clue_flag not in story_flag_indexes
            or boss_flag not in story_flag_indexes
            or clue_flag == boss_flag
        ):
            fail(
                f"encounter template {index} identity or roles are invalid"
            )
        zone = zone_indexes[zone_id]
        for role in ENCOUNTER_TEMPLATE_ROLES:
            encounter_index = roles[role]
            encounter = encounters[encounter_index]
            if (
                encounter["zone"] != zone
                or encounter["formation"] !=
                    ENCOUNTER_TEMPLATE_FORMATIONS[role]
                or encounter["boss"] !=
                    (1 if role == "boss" else 0)
                or (
                    role == "boss"
                    and encounter["escape"] != "locked"
                )
                or (
                    role == "hazard"
                    and encounter["objective"]["kind"] != "survive"
                )
            ):
                fail(
                    f"encounter template {index} role binding is invalid"
                )
            if encounter_index in assigned_template_encounters:
                fail(
                    "encounters may belong to only one encounter template"
                )
            assigned_template_encounters.add(encounter_index)
        region = region_by_id.get(template.get("encounter_region"))
        if (
            region is None
            or region["zone"] != zone
            or world not in region["worlds"]
            or region["encounters"][:len(ENCOUNTER_TEMPLATE_ROLES) - 1] != [
                roles[role]
                for role in ENCOUNTER_TEMPLATE_ROLES[:-1]
            ]
        ):
            fail(f"encounter template {index} encounter set is invalid")
        clue = event_by_id.get(clue_id)
        if (
            clue is None
            or clue["zone"] != zone
            or world not in clue["worlds"]
            or clue["kind"] != "dialogue"
            or clue["flag"] != clue_flag
        ):
            fail(f"encounter template {index} clue binding is invalid")
        scripted_battle = event_by_id.get(scripted_battle_id)
        if (
            scripted_battle is None
            or scripted_battle["zone"] != zone
            or world not in scripted_battle["worlds"]
            or scripted_battle["kind"] != "script"
            or scripted_battle["flag"] != boss_flag
            or clue_flag not in scripted_battle["requires"]
            or boss_flag not in
                script_produced_flags[scripted_battle["script"]]
            or script_battles[scripted_battle["script"]] != {
                roles["boss"]
            }
        ):
            fail(
                f"encounter template {index} scripted battle is invalid"
            )
        checkpoint = event_by_id.get(checkpoint_id)
        if (
            checkpoint is None
            or checkpoint["zone"] != zone
            or world not in checkpoint["worlds"]
            or checkpoint["kind"] != "save_point"
        ):
            fail(f"encounter template {index} checkpoint is invalid")
        role_events = {clue_id, scripted_battle_id, checkpoint_id}
        if (
            any(event_id in assigned_template_events
                for event_id in role_events)
        ):
            fail(
                "events may belong to only one encounter template"
            )
        if any(
            boss_flag in event["requires"]
            for event in events
            if event["id"] not in role_events
        ):
            fail(
                f"encounter template {index} optional path is invalid"
            )
        assigned_template_events.update(role_events)
        encounter_template_ids.add(template_id)

    return data


def render_header(
    data: dict, source: Path, locale_sha256: str | None = None
) -> str:
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    zone_indexes = {
        zone["id"]: index for index, zone in enumerate(data["zones"])
    }
    event_indexes = {
        event["id"]: index for index, event in enumerate(data["events"])
    }
    interaction_indexes = {
        interaction["id"]: index
        for index, interaction in enumerate(data["map_interactions"])
    }
    command_indexes = {
        command["id"]: index for index, command in enumerate(data["commands"])
    }
    spell_indexes = {
        spell["id"]: index for index, spell in enumerate(data["spells"])
    }
    summon_indexes = {
        summon["id"]: index for index, summon in enumerate(data["summons"])
    }
    roster_indexes = {
        member["id"]: index for index, member in enumerate(data["roster"])
    }
    speaker_indexes = {
        speaker["id"]: index
        for index, speaker in enumerate(data["speakers"])
    }
    region_indexes = {
        region["id"]: index
        for index, region in enumerate(data["encounter_regions"])
    }
    story_flag_indexes = {
        flag_id: index
        for index, flag_id in enumerate(data["story_flags"])
    }
    flattened_instructions: list[dict] = []
    script_ranges: dict[str, tuple[int, int, int, int]] = {}
    for script in data["scripts"]:
        program_start = len(flattened_instructions)
        for instruction in script["program"]:
            normalized = dict(instruction)
            normalized["args"] = list(instruction["args"])
            if instruction["op"] in {"flag", "branch-flag"}:
                normalized["args"][1] = story_flag_indexes[
                    instruction["args"][1]
                ]
            elif instruction["op"] == "inspect":
                normalized["args"][1] = EVENT_STATE_KINDS[
                    instruction["args"][1]
                ]
            flattened_instructions.append(normalized)
        skip_start = len(flattened_instructions)
        for instruction in script["skip"]:
            normalized = dict(instruction)
            normalized["args"] = list(instruction["args"])
            if instruction["op"] in {"flag", "branch-flag"}:
                normalized["args"][1] = story_flag_indexes[
                    instruction["args"][1]
                ]
            elif instruction["op"] == "inspect":
                normalized["args"][1] = EVENT_STATE_KINDS[
                    instruction["args"][1]
                ]
            flattened_instructions.append(normalized)
        script_ranges[script["id"]] = (
            program_start, len(script["program"]),
            skip_start, len(script["skip"]),
        )
    progression = data["progression"]
    lines = [
        "/* Generated by tools/compile_campaign.py; do not edit. */",
        "#ifndef KILIX_FANTASY_CAMPAIGN_DATA_H",
        "#define KILIX_FANTASY_CAMPAIGN_DATA_H",
        f"#define FANTASY_CAMPAIGN_SOURCE_SHA256 {c_string(digest)}",
        f"#define FANTASY_SIGNATURE_COMMAND_COUNT {len(data['commands'])}",
        f"#define FANTASY_FORM_COUNT {len(data['forms'])}",
        f"#define FANTASY_ZONE_COUNT {len(data['zones'])}",
        f"#define FANTASY_MINOR_INTERIOR_COUNT "
        f"{sum(zone['kind'] == 'minor-interior' for zone in data['zones'])}",
        f"#define FANTASY_SPEAKER_COUNT {len(data['speakers'])}",
        f"#define FANTASY_EVENT_COUNT {len(data['events'])}",
        f"#define FANTASY_MAP_INTERACTION_COUNT "
        f"{len(data['map_interactions'])}",
        f"#define FANTASY_DUNGEON_TEMPLATE_COUNT "
        f"{len(data['dungeon_templates'])}",
        f"#define FANTASY_TOWN_TEMPLATE_COUNT "
        f"{len(data['town_templates'])}",
        f"#define FANTASY_ENCOUNTER_TEMPLATE_COUNT "
        f"{len(data['encounter_templates'])}",
        f"#define FANTASY_CHARACTER_STORY_COUNT "
        f"{len(data['character_stories'])}",
        f"#define FANTASY_FIELD_GUIDE_LEAD_COUNT "
        f"{len(data['field_guide']['leads'])}",
        f"#define FANTASY_FIELD_GUIDE_CRITICAL_LEAD_COUNT "
        f"{sum(lead['critical'] for lead in data['field_guide']['leads'])}",
        f"#define FANTASY_FIELD_GUIDE_TUTORIAL_COUNT "
        f"{len(data['field_guide']['tutorials'])}",
        f"#define FANTASY_AIR_DESTINATION_COUNT "
        f"{len(data['air_destinations'])}",
        f"#define FANTASY_EVENT_INSTRUCTION_COUNT "
        f"{len(flattened_instructions)}",
        f"#define FANTASY_STORY_FLAG_COUNT {len(data['story_flags'])}",
        f"#define FANTASY_ENCOUNTER_REGION_COUNT "
        f"{len(data['encounter_regions'])}",
        f"#define FANTASY_SERVICE_COUNT {len(data['services'])}",
        f"#define FANTASY_ENEMY_CATALOG_COUNT {len(data['enemies'])}",
        f"#define FANTASY_ENCOUNTER_COUNT {len(data['encounters'])}",
        f"#define FANTASY_ITEM_COUNT {len(data['items'])}",
        f"#define FANTASY_SHOP_COUNT {len(data['shop'])}",
        f"#define FANTASY_START_WORLD "
        f"{WORLD_STATES[data['start']['world']]}",
        f"#define FANTASY_START_ZONE {data['start']['zone']}",
        f"#define FANTASY_START_X {data['start']['x']}",
        f"#define FANTASY_START_Y {data['start']['y']}",
        f"#define FANTASY_LEVEL_CAP {progression['level_cap']}",
        f"#define FANTASY_XP_FACTOR {progression['xp_factor']}",
        f"#define FANTASY_ACTIVE_XP_PERCENT {progression['active_xp_percent']}",
        f"#define FANTASY_RESERVE_XP_PERCENT {progression['reserve_xp_percent']}",
        f"#define FANTASY_CATCHUP_LEVEL_GAP {progression['catchup_level_gap']}",
        f"_Static_assert(FANTASY_ROSTER_COUNT == {len(data['roster'])}, "
        "\"compiled roster count mismatch\");",
        f"_Static_assert(FANTASY_SPELL_COUNT == {len(data['spells'])}, "
        "\"compiled spell count mismatch\");",
        f"_Static_assert(FANTASY_INVENTORY_COUNT == {len(data['items'])}, "
        "\"compiled item count mismatch\");",
        f"_Static_assert(FANTASY_GEAR_COUNT == {len(data['gear'])}, "
        "\"compiled gear count mismatch\");",
        f"_Static_assert(FANTASY_SUMMON_COUNT == {len(data['summons'])}, "
        "\"compiled summon count mismatch\");",
        f"_Static_assert(FANTASY_WORLD_STATE_COUNT == "
        f"{len(data['world_states'])}, "
        "\"compiled world-state count mismatch\");",
        f"_Static_assert(FANTASY_VEHICLE_COUNT == {len(data['vehicles'])}, "
        "\"compiled vehicle count mismatch\");",
        "_Static_assert(FANTASY_STORY_FLAG_WORD_COUNT == 3, "
        "\"compiled story flag word count mismatch\");",
        "static const char *const "
        "FANTASY_STORY_FLAG_IDS[FANTASY_STORY_FLAG_COUNT] = {",
        *(
            "    " + c_string(flag_id) + ","
            for flag_id in data["story_flags"]
        ),
        "};",
        "static const fantasy_signature_command_data "
        "FANTASY_SIGNATURE_COMMANDS[FANTASY_SIGNATURE_COMMAND_COUNT] = {",
    ]
    if locale_sha256 is not None:
        lines.insert(
            4,
            "#define FANTASY_CAMPAIGN_LOCALE_SHA256 "
            f"{c_string(locale_sha256)}",
        )
    for command in data["commands"]:
        flag_expression = " | ".join(
            COMMAND_FLAGS[flag] for flag in command["flags"]
        ) or "UINT32_C(0)"
        sequence = command["sequence"] + [0] * (
            MAX_COMMAND_SEQUENCE - len(command["sequence"])
        )
        values = [
            c_string(command["id"]),
            c_string(command["name"]),
            c_string(command["description"]),
            COMMAND_BEHAVIORS[command["behavior"]],
            COMMAND_TARGETS[command["target"]],
            ELEMENTS[command["element"]],
            str(command["power"]),
            str(command["resource"]),
            str(command["duration"]),
            flag_expression,
            str(len(command["sequence"])),
            "{" + ", ".join(map(str, sequence)) + "}",
            (
                "-1" if command["granted_spell"] is None
                else str(spell_indexes[command["granted_spell"]])
            ),
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend(("};", "static const fantasy_spell_data "
                  "FANTASY_SPELLS[FANTASY_SPELL_COUNT] = {"))
    for spell in data["spells"]:
        flag_expression = " | ".join(
            SPELL_FLAGS[flag] for flag in spell["flags"]
        ) or "UINT32_C(0)"
        values = [
            c_string(spell["id"]), c_string(spell["name"]),
            c_string(spell["description"]), c_string(spell["category"]),
            str(spell["cost"]), str(spell["power"]),
            ELEMENTS[spell["element"]], SPELL_EFFECTS[spell["effect"]],
            COMMAND_TARGETS[spell["target"]],
            (
                "FANTASY_STATUS_NONE"
                if spell["status"] == "none"
                else STATUSES[spell["status"]]
            ),
            str(spell["chance"]), str(spell["duration"]),
            flag_expression, str(spell["animation"]), str(spell["audio"]),
            str(spell["ai_value"]),
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend(("};", "static const fantasy_item_data "
                  "FANTASY_ITEMS[FANTASY_INVENTORY_COUNT] = {"))
    for item in data["items"]:
        use_expression = " | ".join(
            ITEM_USES[use] for use in item["uses"]
        ) or "UINT32_C(0)"
        values = [
            c_string(item["id"]), c_string(item["name"]),
            c_string(item["description"]), ITEM_ROLES[item["role"]],
            ITEM_POLICIES[item["policy"]], use_expression,
            ITEM_EFFECTS[item["effect"]],
            COMMAND_TARGETS[item["target"]], str(item["power"]),
            ELEMENTS[item["element"]],
            (
                "FANTASY_STATUS_NONE"
                if item["status"] == "none"
                else STATUSES[item["status"]]
            ),
            str(item["chance"]), str(item["duration"]),
            str(item["resource"]),
            (
                "-1" if item["teaches_spell"] is None
                else str(spell_indexes[item["teaches_spell"]])
            ),
            str(item["price"]),
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend(("};", "static const fantasy_gear_data "
                  "FANTASY_GEAR[FANTASY_GEAR_COUNT] = {"))
    for item in data["gear"]:
        hook_expression = " | ".join(
            GEAR_HOOKS[hook] for hook in item["hooks"]
        ) or "UINT32_C(0)"
        resist_expression = " | ".join(
            f"FANTASY_ELEMENT_BIT({ELEMENTS[value]})"
            for value in item["resists"]
        ) or "UINT32_C(0)"
        absorb_expression = " | ".join(
            f"FANTASY_ELEMENT_BIT({ELEMENTS[value]})"
            for value in item["absorbs"]
        ) or "UINT32_C(0)"
        immune_expression = " | ".join(
            f"FANTASY_ELEMENT_BIT({ELEMENTS[value]})"
            for value in item.get("immune", [])
        ) or "UINT32_C(0)"
        immunity_expression = " | ".join(
            f"FANTASY_STATUS_BIT({STATUSES[value]})"
            for value in item["status_immunities"]
        ) or "UINT32_C(0)"
        values = [
            c_string(item["id"]), c_string(item["name"]),
            c_string(item["description"]), GEAR_SLOTS[item["slot"]],
            str(item["attack"]), str(item["defense"]),
            str(item["magic_power"]), str(item["magic_defense"]),
            str(item["speed"]), str(item["max_hp"]), str(item["max_mp"]),
            str(item["hit"]), str(item["evasion"]), resist_expression,
            absorb_expression, immune_expression, immunity_expression,
            (
                "FANTASY_STATUS_NONE"
                if item["auto_status"] == "none"
                else STATUSES[item["auto_status"]]
            ),
            (
                "-1" if item["granted_spell"] is None
                else str(spell_indexes[item["granted_spell"]])
            ),
            (
                "-1" if item["granted_command"] is None
                else str(command_indexes[item["granted_command"]])
            ),
            hook_expression,
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend(("};", "static const fantasy_summon_data "
                  "FANTASY_SUMMONS[FANTASY_SUMMON_COUNT] = {"))
    for summon in data["summons"]:
        lesson_spells = [
            spell_indexes[lesson["spell"]] for lesson in summon["spells"]
        ]
        lesson_rates = [lesson["rate"] for lesson in summon["spells"]]
        lesson_spells.extend(
            [-1] * (MAX_SUMMON_SPELLS - len(lesson_spells))
        )
        lesson_rates.extend(
            [0] * (MAX_SUMMON_SPELLS - len(lesson_rates))
        )
        values = [
            c_string(summon["id"]), c_string(summon["name"]),
            c_string(summon["description"]), str(summon["cost"]),
            str(summon["power"]), ELEMENTS[summon["element"]],
            SPELL_EFFECTS[summon["effect"]],
            COMMAND_TARGETS[summon["target"]],
            (
                "FANTASY_STATUS_NONE"
                if summon["status"] == "none"
                else STATUSES[summon["status"]]
            ),
            str(summon["chance"]), str(summon["duration"]),
            str(len(summon["spells"])),
            "{" + ", ".join(map(str, lesson_spells)) + "}",
            "{" + ", ".join(map(str, lesson_rates)) + "}",
            SUMMON_BONUS_STATS[summon["level_bonus"]["stat"]],
            str(summon["level_bonus"]["amount"]),
            str(summon["animation"]), str(summon["audio"]),
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend((
        "};",
        "static const fantasy_roster_data "
        "FANTASY_ROSTER_DATA[FANTASY_ROSTER_COUNT] = {",
    ))
    for member in data["roster"]:
        trait_expression = " | ".join(
            PARTY_TRAITS[trait] for trait in member["traits"]
        ) or "UINT32_C(0)"
        equipment_expression = index_mask_initializer(
            member["equipment"], (MAX_GEAR + 31) // 32
        )
        magic_expression = " | ".join(
            f"(UINT32_C(1) << {value})" for value in member["magic"]
        ) or "UINT32_C(0)"
        summon_expression = " | ".join(
            f"(UINT32_C(1) << {summon_indexes[value]})"
            for value in member["summons"]
        ) or "UINT32_C(0)"
        kit = [command_indexes[value] for value in member["commands"]]
        kit.extend([-1] * (MAX_COMMAND_KIT - len(kit)))
        values = [
            c_string(member["id"]),
            c_string(member["name"]),
            c_string(member["job"]),
            ROSTER_ROLES[member["role"]],
            CONTROL_POLICIES[member["control"]],
            str(member["base_hp"]),
            str(member["hp_growth"]),
            str(member["base_mp"]),
            str(member["mp_growth"]),
            str(member["speed"]),
            str(member["attack"]),
            str(member["magic_power"]),
            trait_expression,
            equipment_expression,
            magic_expression,
            summon_expression,
            str(member["sprite"]),
            str(member["row"]),
            str(member["weapon"]),
            str(member["offhand"]),
            str(member["head"]),
            str(member["armor"]),
            str(member["accessory"]),
            str(member["relic2"]),
            str(member["summon"]),
            ROSTER_CONDITIONS[member["initial_condition"]],
            str(member["initial_party"]),
            str(member["initial_slot"]),
            "true" if member["required"] else "false",
            "true" if member["equipment_locked"] else "false",
            "true" if member["persistent_growth"] else "false",
            str(len(member["commands"])),
            "{" + ", ".join(map(str, kit)) + "}",
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend((
        "};",
        "static const fantasy_form_data FANTASY_FORMS[FANTASY_FORM_COUNT] = {",
    ))
    for form in data["forms"]:
        trait_expression = " | ".join(
            PARTY_TRAITS[trait] for trait in form["traits"]
        ) or "UINT32_C(0)"
        kit = [command_indexes[value] for value in form["commands"]]
        kit.extend([-1] * (MAX_COMMAND_KIT - len(kit)))
        values = [
            c_string(form["id"]),
            c_string(form["name"]),
            str(roster_indexes[form["roster"]]),
            CONTROL_POLICIES[form["control"]],
            str(form["hp_bonus"]),
            str(form["mp_bonus"]),
            str(form["speed_bonus"]),
            str(form["attack_bonus"]),
            trait_expression,
            str(form["sprite"]),
            "true" if form["equipment_locked"] else "false",
            str(form["duration"]),
            str(len(form["commands"])),
            "{" + ", ".join(map(str, kit)) + "}",
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend((
        "};",
        "static const fantasy_world_data "
        "FANTASY_WORLDS[FANTASY_WORLD_STATE_COUNT] = {",
    ))
    for world in data["world_states"]:
        lines.append(
            "    {" + ", ".join((
                c_string(world["id"]), c_string(world["name"]),
                c_string(world["description"]), str(world["music"]),
                str(world["backdrop"]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_zone_data FANTASY_ZONES[FANTASY_ZONE_COUNT] = {",
    ))
    for zone in data["zones"]:
        variants = []
        for variant in zone["variants"]:
            rows = ", ".join(c_string(row) for row in variant["rows"])
            region = variant["encounter_region"]
            variants.append(
                "{" + ", ".join((
                    c_string(variant["name"]),
                    "-1" if region is None else str(region_indexes[region]),
                    str(variant["music"]), str(variant["backdrop"]),
                    "{" + rows + "}",
                )) + "}"
            )
        lines.append(
            "    {" + ", ".join((
                c_string(zone["id"]), c_string(zone["kind"]),
                "{" + ", ".join(variants) + "}",
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_map_interaction_data "
        "FANTASY_MAP_INTERACTIONS[FANTASY_MAP_INTERACTION_COUNT] = {",
    ))
    for interaction in data["map_interactions"]:
        lines.append(
            "    {" + ", ".join((
                c_string(interaction["id"]),
                str(zone_indexes[interaction["zone"]]),
                str(interaction["x"]), str(interaction["y"]),
                MAP_INTERACTION_KINDS[interaction["kind"]],
                world_mask_expression(interaction["worlds"]),
                (
                    "-1"
                    if interaction["flag"] is None
                    else str(story_flag_indexes[interaction["flag"]])
                ),
                story_mask_initializer(
                    interaction["requires"], story_flag_indexes
                ),
                story_mask_initializer(
                    interaction["forbids"], story_flag_indexes
                ),
                str(interaction["arg"]), str(interaction["value"]),
                (
                    "-1"
                    if interaction["next_zone"] is None
                    else str(zone_indexes[interaction["next_zone"]])
                ),
                str(interaction["next_x"]), str(interaction["next_y"]),
                c_string(interaction["text"]),
                c_string(interaction["locked_text"]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_encounter_region_data "
        "FANTASY_ENCOUNTER_REGIONS[FANTASY_ENCOUNTER_REGION_COUNT] = {",
    ))
    for region in data["encounter_regions"]:
        region_encounters = region["encounters"] + [0] * (
            MAX_REGION_ENCOUNTERS - len(region["encounters"])
        )
        lines.append(
            "    {" + ", ".join((
                c_string(region["id"]), str(region["zone"]),
                world_mask_expression(region["worlds"]),
                bitmask_expression(region["terrains"], TERRAINS),
                str(region["step_min"]), str(region["step_max"]),
                ELEMENTS[region["terrain"]], str(region["backdrop"]),
                str(len(region["encounters"])),
                "{" + ", ".join(map(str, region_encounters)) + "}",
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_vehicle_data "
        "FANTASY_VEHICLES[FANTASY_VEHICLE_COUNT] = {",
    ))
    for vehicle in data["vehicles"]:
        start_position = vehicle["start"]
        lines.append(
            "    {" + ", ".join((
                c_string(vehicle["id"]), c_string(vehicle["name"]),
                c_string(vehicle["role"]),
                bitmask_expression(vehicle["movement"], TERRAINS),
                bitmask_expression(vehicle["landing"], TERRAINS),
                str(vehicle["speed"]),
                ENCOUNTER_POLICIES[vehicle["encounters"]],
                world_mask_expression(vehicle["worlds"]),
                str(EXPECTED_WORLD_IDS.index(start_position["world"])),
                str(start_position["zone"]), str(start_position["x"]),
                str(start_position["y"]), str(vehicle["visual"]),
                str(vehicle["audio"]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_air_destination_data "
        "FANTASY_AIR_DESTINATIONS[FANTASY_AIR_DESTINATION_COUNT] = {",
    ))
    for destination in data["air_destinations"]:
        lines.append(
            "    {" + ", ".join((
                c_string(destination["id"]),
                c_string(destination["name"]),
                str(EXPECTED_VEHICLE_IDS.index(destination["vehicle"])),
                str(EXPECTED_WORLD_IDS.index(destination["world"])),
                str(zone_indexes[destination["zone"]]),
                str(destination["approach_x"]),
                str(destination["approach_y"]),
                str(destination["landing_x"]),
                str(destination["landing_y"]),
                story_mask_initializer(
                    destination["requires"], story_flag_indexes
                ),
                story_mask_initializer(
                    destination["forbids"], story_flag_indexes
                ),
                (
                    "-1" if destination["event"] is None
                    else str(event_indexes[destination["event"]])
                ),
                c_string(destination["text"]),
                c_string(destination["locked_text"]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_service_data "
        "FANTASY_SERVICES[FANTASY_SERVICE_COUNT] = {",
    ))
    for service in data["services"]:
        lines.append(
            "    {" + ", ".join((
                c_string(service["id"]), c_string(service["name"]),
                SERVICE_KINDS[service["kind"]], str(service["cost"]),
                str(service["shop_start"]), str(service["shop_count"]),
                world_mask_expression(service["worlds"]),
                story_mask_initializer(
                    service["requires"], story_flag_indexes
                ),
                story_mask_initializer(
                    service["forbids"], story_flag_indexes
                ),
                str(service["buy_percent"]),
                str(service["sell_percent"]),
                c_string(service["message"]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_speaker_data "
        "FANTASY_SPEAKERS[FANTASY_SPEAKER_COUNT] = {",
    ))
    for speaker in data["speakers"]:
        lines.append(
            "    {" + ", ".join((
                c_string(speaker["id"]),
                c_string(speaker["name"]),
                c_string(speaker["role"]),
                str(zone_indexes[speaker["region"]]),
                str(speaker["sprite"]),
                str(speaker["portrait"]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_event_instruction "
        "FANTASY_EVENT_INSTRUCTIONS[FANTASY_EVENT_INSTRUCTION_COUNT] = {",
    ))
    for instruction in flattened_instructions:
        a, b, c = instruction["args"]
        lines.append(
            "    {" + ", ".join((
                EVENT_OPCODES[instruction["op"]], str(a), str(b), str(c),
                c_string(instruction["text"]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_event_data "
        "FANTASY_EVENTS[FANTASY_EVENT_COUNT] = {",
    ))
    for event in data["events"]:
        script_range = script_ranges.get(
            event["script"], (-1, 0, -1, 0)
        )
        values = [
            c_string(event["id"]),
            *(str(event[field]) for field in ("zone", "x", "y")),
            EVENT_KINDS[event["kind"]],
            world_mask_expression(event["worlds"]),
            str(event["arg"]),
            (
                "-1"
                if event["flag"] is None
                else str(story_flag_indexes[event["flag"]])
            ),
            story_mask_initializer(
                event["requires"], story_flag_indexes
            ),
            story_mask_initializer(
                event["forbids"], story_flag_indexes
            ),
            *(str(event[field])
              for field in ("next_zone", "next_x", "next_y")),
            *(str(value) for value in script_range),
            str(speaker_indexes[event["field_speaker"]])
            if "field_speaker" in event else "-1",
        ]
        values.append(
            "{" + ", ".join(
                "-1" if speaker is None else str(speaker_indexes[speaker])
                for speaker in event.get("speakers", [None, None, None])
            ) + "}"
        )
        values.append(
            "{" + ", ".join(
                str(expression)
                for expression in event.get("expressions", [0, 0, 0])
            ) + "}"
        )
        values.append("{" + ", ".join(c_string(line) for line in event["lines"]) + "}")
        lines.append("    {" + ", ".join(values) + "},")
    lines.extend((
        "};",
        "static const fantasy_field_guide_lead_data "
        "FANTASY_FIELD_GUIDE_LEADS[FANTASY_FIELD_GUIDE_LEAD_COUNT] = {",
    ))
    for lead in data["field_guide"]["leads"]:
        lines.append(
            "    {" + ", ".join((
                c_string(lead["id"]),
                c_string(lead["title"]),
                c_string(lead["summary"]),
                c_string(lead["location"]),
                str(event_indexes[lead["event"]]),
                "1" if lead["critical"] else "0",
                story_mask_initializer(
                    lead["requires"], story_flag_indexes
                ),
                story_mask_initializer(
                    lead["completes"], story_flag_indexes
                ),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_field_guide_tutorial_data "
        "FANTASY_FIELD_GUIDE_TUTORIALS"
        "[FANTASY_FIELD_GUIDE_TUTORIAL_COUNT] = {",
    ))
    for tutorial in data["field_guide"]["tutorials"]:
        lines.append(
            "    {" + ", ".join((
                c_string(tutorial["id"]),
                c_string(tutorial["title"]),
                c_string(tutorial["text"]),
                FIELD_GUIDE_UNLOCKS[tutorial["unlock"]],
                (
                    "-1"
                    if tutorial["flag"] is None
                    else str(story_flag_indexes[tutorial["flag"]])
                ),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_character_story_data "
        "FANTASY_CHARACTER_STORIES[FANTASY_CHARACTER_STORY_COUNT] = {",
    ))
    for story in data["character_stories"]:
        lines.append(
            "    {" + ", ".join((
                c_string(story["id"]),
                str(roster_indexes[story["member"]]),
                str(event_indexes[story["event"]]),
                str(story_flag_indexes[story["completion"]]),
                str(command_indexes[story["art"]]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_dungeon_template_data "
        "FANTASY_DUNGEON_TEMPLATES[FANTASY_DUNGEON_TEMPLATE_COUNT] = {",
    ))
    for template in data["dungeon_templates"]:
        role_indexes = [
            interaction_indexes[template["roles"][kind]]
            for kind in MAP_INTERACTION_KINDS
        ]
        lines.append(
            "    {" + ", ".join((
                c_string(template["id"]),
                str(zone_indexes[template["zone"]]),
                WORLD_STATES[template["world"]],
                str(region_indexes[template["encounter_region"]]),
                "{" + ", ".join(map(str, role_indexes)) + "}",
                str(event_indexes[template["scripted_battle"]]),
                str(event_indexes[template["checkpoint"]]),
                str(story_flag_indexes[template["boss_flag"]]),
                str(interaction_indexes[template["recovery"]]),
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_town_template_data "
        "FANTASY_TOWN_TEMPLATES[FANTASY_TOWN_TEMPLATE_COUNT] = {",
    ))
    for template in data["town_templates"]:
        role_events = [
            event_indexes[template["roles"][role]]
            for role in TOWN_SERVICE_ROLES
        ]
        role_services = [
            data["events"][event_index]["arg"]
            for event_index in role_events
        ]
        lines.append(
            "    {" + ", ".join((
                c_string(template["id"]),
                str(zone_indexes[template["zone"]]),
                WORLD_STATES[template["world"]],
                "{" + ", ".join(map(str, role_events)) + "}",
                "{" + ", ".join(map(str, role_services)) + "}",
            )) + "},"
        )
    lines.extend((
        "};",
        "static const fantasy_encounter_template_data "
        "FANTASY_ENCOUNTER_TEMPLATES"
        "[FANTASY_ENCOUNTER_TEMPLATE_COUNT] = {",
    ))
    for template in data["encounter_templates"]:
        role_encounters = [
            template["roles"][role]
            for role in ENCOUNTER_TEMPLATE_ROLES
        ]
        lines.append(
            "    {" + ", ".join((
                c_string(template["id"]),
                str(zone_indexes[template["zone"]]),
                WORLD_STATES[template["world"]],
                str(region_indexes[template["encounter_region"]]),
                "{" + ", ".join(map(str, role_encounters)) + "}",
                str(event_indexes[template["clue"]]),
                str(event_indexes[template["scripted_battle"]]),
                str(event_indexes[template["checkpoint"]]),
                str(story_flag_indexes[template["clue_flag"]]),
                str(story_flag_indexes[template["boss_flag"]]),
            )) + "},"
        )
    lines.append("};")
    lines.append("static const fantasy_enemy_data FANTASY_ENEMY_CATALOG[FANTASY_ENEMY_CATALOG_COUNT] = {")
    for enemy in data["enemies"]:
        element_mask_fields = []
        for field in ("resists", "immune", "absorbs"):
            expression = " | ".join(
                f"FANTASY_ELEMENT_BIT({ELEMENTS[value]})"
                for value in enemy[field]
            )
            element_mask_fields.append(expression or "UINT32_C(0)")
        immunity_expression = " | ".join(
            f"FANTASY_STATUS_BIT({STATUSES[value]})"
            for value in enemy["status_immunities"]
        ) or "UINT32_C(0)"
        trait_expression = " | ".join(
            ENEMY_TRAITS[value] for value in enemy["traits"]
        ) or "UINT32_C(0)"
        values = [
            c_string(enemy["name"]),
            str(enemy["sprite"]),
            str(enemy["level"]),
            str(enemy["hp"]),
            str(enemy["attack"]),
            str(enemy["defense"]),
            str(enemy["magic_defense"]),
            ELEMENTS[enemy["element"]],
            f"FANTASY_ELEMENT_BIT({ELEMENTS[enemy['weakness']]})"
            if enemy["weakness"] != "none" else "UINT32_C(0)",
            *element_mask_fields,
            immunity_expression,
            trait_expression,
            str(enemy["ai"]),
            str(enemy["xp"]),
            str(enemy["marks"]),
            str(enemy["magic_points"]),
        ]
        lines.append("    {" + ", ".join(values) + "},")
    lines.append("};")
    lines.append("static const fantasy_encounter_data FANTASY_ENCOUNTERS[FANTASY_ENCOUNTER_COUNT] = {")
    for encounter in data["encounters"]:
        formation = encounter["enemies"] + [0] * (MAX_ENEMIES - len(encounter["enemies"]))
        cinematic = encounter.get("on_complete_cinematic")
        cinematic_value = c_string(cinematic) if cinematic is not None else "NULL"
        objective = encounter["objective"]
        lines.append(
            f"    {{{encounter['zone']}, {encounter['boss']}, "
            f"{FORMATIONS[encounter['formation']]}, "
            f"{OBJECTIVES[objective['kind']]}, {objective['value']}, "
            f"{objective['target']}, "
            f"{1 if encounter['escape'] == 'normal' else 0}, "
            f"{len(encounter['enemies'])}, "
            + "{" + ", ".join(map(str, formation)) + "}, "
            + f"{encounter.get('party_limit', MAX_ACTIVE_PARTY)}, "
            + f"{1 if encounter.get('rewards', 'normal') == 'normal' else 0}, "
            + f"{encounter.get('reward_item', -1)}, "
            + f"{encounter.get('reward_quantity', 0)}, "
            + cinematic_value + "},"
        )
    lines.append("};")
    lines.append("static const fantasy_shop_data FANTASY_SHOP[FANTASY_SHOP_COUNT] = {")
    for entry in data["shop"]:
        lines.append(f"    {{{c_string(entry['name'])}, {entry['item']}, {entry['price']}, {entry['gear']}}},")
    lines.extend(("};", "#endif", ""))
    return "\n".join(lines)


def write_atomic(path: Path, contents: str) -> None:
    """Durably replace generated output without exposing a partial header."""
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w",
            encoding="utf-8",
            dir=path.parent,
            prefix=f".{path.name}.",
            suffix=".tmp",
            delete=False,
        ) as stream:
            temporary_path = Path(stream.name)
            stream.write(contents)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary_path, path)
        temporary_path = None
        directory = os.open(path.parent, os.O_RDONLY | getattr(os, "O_DIRECTORY", 0))
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cinematic-index", type=Path, required=True)
    parser.add_argument("--rules", type=Path)
    parser.add_argument("--locale", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", nargs="?", type=Path)
    parser.add_argument("--check-only", action="store_true")
    args = parser.parse_args()
    if (args.rules is None) != (args.locale is None):
        parser.error("--rules and --locale must be provided together")
    cinematic_ids = load_cinematic_ids(args.cinematic_index)
    data = load_campaign(args.source, cinematic_ids)
    locale_sha256 = None
    if args.locale is not None and args.rules is not None:
        from compile_localization import (
            apply_localized_strings,
            load_localization,
            load_object,
        )
        localization = load_localization(
            args.source, args.rules, args.locale
        )
        apply_localized_strings(
            data,
            load_object(args.rules, "rules"),
            localization["records"],
        )
        locale_sha256 = localization["locale_sha256"]
    if args.check_only:
        print(f"PASS campaign id={data['campaign_id']} zones={len(data['zones'])} "
              f"events={len(data['events'])} speakers={len(data['speakers'])} "
              f"encounters={len(data['encounters'])}"
              f"{' locale=en-US' if locale_sha256 is not None else ''}")
        return 0
    if args.output is None:
        parser.error("output is required unless --check-only is used")
    output = render_header(data, args.source, locale_sha256)
    write_atomic(args.output, output)
    print(f"COMPILED campaign {args.source} -> {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
