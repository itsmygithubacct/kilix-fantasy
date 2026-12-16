#!/usr/bin/env python3
"""Validate the public Kilix Fantasy parity and rules contracts."""

from __future__ import annotations

import argparse
from collections import Counter
from fractions import Fraction
import json
from pathlib import Path, PurePosixPath
import re
import sys
from typing import Any


GAME = "kilix-fantasy"
REQUIREMENT_GROUPS = (
    ("KF-WORLD", 12),
    ("KF-PARTY", 9),
    ("KF6-ATB", 10),
    ("KF6-BATTLE", 13),
    ("KF6-MAGIC", 9),
    ("KF-EQUIP", 8),
    ("KF-CAMP", 9),
    ("KF-PROD", 13),
    ("KF1", 12),
    ("KF-CLASSIC-FRAME", 8),
    ("KF-CLASSIC-FIELD", 10),
    ("KF-CLASSIC-BATTLE", 12),
    ("KF-CLASSIC-UI", 10),
    ("KF-CLASSIC-CIN", 6),
    ("KF-CLASSIC-AUDIO", 4),
    ("KF-CLASSIC-FEEL", 3),
    ("KF-CLASSIC-PROD", 10),
)
SUITES = {
    "atb-clock",
    "audio-license",
    "battle-interactions",
    "build-matrix",
    "campaign-headless",
    "content-negative",
    "economy-progression",
    "event-boundary",
    "release-clean",
    "render-input-access",
    "roster-property",
    "world-graph",
}
REQUIREMENT_KEYS = {
    "id", "profile", "priority", "status", "phase", "suite", "evidence"
}
RUNTIME_EVIDENCE = re.compile(r"runtime:[a-z0-9]+(?:-[a-z0-9]+)*")
REVIEW_EVIDENCE = re.compile(r"review:[a-z0-9]+(?:-[a-z0-9]+)*")
DATE = re.compile(r"20[0-9]{2}-[01][0-9]-[0-3][0-9]")
ID_PATTERN = r"^[a-z][a-z0-9]*\.[a-z0-9]+(?:-[a-z0-9]+)*$"
COLLECTION_COUNTS = {
    "roster": 12,
    "guest": 4,
    "speaker": 12,
    "command": 35,
    "effect": 14,
    "spell": 32,
    "summon": 18,
    "gear": 168,
    "item": 80,
    "zone": 97,
    "enemy": 100,
    "formation": 167,
    "vehicle": 4,
    "destination": 4,
    "world": 3,
    "region": 32,
    "service": 41,
    "sidequest": 12,
    "script": 45,
    "event": 250,
    "story_flag": 96,
    "lead": 45,
    "tutorial": 12,
}
LEGACY_BINDINGS = {
    "roster": 4,
    "spell": 6,
    "gear": 9,
    "item": 4,
    "zone": 5,
    "enemy": 9,
    "formation": 8,
    "event": 28,
    "vehicle": 1,
    "story_flag": 23,
}
ACTOR_PHASES = [
    "filling", "ready", "selecting", "queued", "preparing", "executing",
    "recovery", "removed",
]
PAUSE_CONTEXTS = [
    "none", "command-root", "ability-list", "item-list", "target-select",
    "execution-lock", "manual-pause", "focus-lost", "settings",
]
ACTIVE_PAUSES = [
    "execution-lock", "manual-pause", "focus-lost", "settings",
]
WAIT_PAUSES = [
    "ability-list", "item-list", "target-select", "execution-lock",
    "manual-pause", "focus-lost", "settings",
]
CADENCE_RENDER_RATES = [15, 30, 60, 120]
CADENCE_PAUSE_PATTERNS = [
    "none", "manual-pause", "focus-lost", "settings", "combined",
]
CADENCE_MESSAGE_SPEEDS = [0, 1, 2, 3, 4]
CADENCE_PRESENTATION_MODES = [
    "standard", "high-contrast", "reduced-motion", "large-text",
]
CADENCE_HARD_PAUSE_FREEZES = [
    "global-tick", "atb-tick", "form-timers", "visual-timers", "telemetry",
]
BATTLE_SETTING_MENU_ORDER = [
    "time-mode", "pause-on-ready", "command-memory", "cursor-memory",
    "turn-confirmation",
]
BATTLE_SETTING_CURSOR_MEMORY = [
    "target", "ability", "signature-input",
]
BATTLE_SETTING_CONTROLLER_NAVIGATION = [
    "open", "move", "adjust", "close",
]
SETTING_MENU_ORDER = [
    "presentation", "flash", "encounters", "display-scale", "color-cues",
    "battle-speed", "message-speed", "music-volume", "effects-volume",
    "ambience-volume", "difficulty",
]
SETTING_PRESENTATION_MODES = [
    "standard", "high-contrast", "reduced-motion", "large-text",
]
SETTING_FLASH_MODES = ["standard", "reduced", "off"]
SETTING_ENCOUNTER_MODES = ["standard", "reduced", "off"]
SETTING_DISPLAY_SCALE_MODES = ["auto", "1x", "2x", "3x"]
SETTING_COLOR_CUES = ["text", "shapes-plus-text"]
SETTING_TIMING_ASSISTS = [
    "active-wait", "battle-speed", "pause-on-ready", "manual-pause",
]
SETTING_MEMORY_OPTIONS = ["command", "cursor", "turn-confirmation"]
SETTING_AUDIO_BUSES = ["music", "effects", "ambience"]
SETTING_AUDIO_LEVELS = [100, 75, 50, 25, 0]
PERFORMANCE_RENDER_RATES = [15, 30, 60, 120]
PERFORMANCE_SCENE_FAMILIES = [
    "maximum-battle", "authored-event", "overworld", "cinematics",
    "low-resource",
]
PERFORMANCE_LOW_RESOURCE_SETTINGS = {
    "presentation": "reduced-motion",
    "flash": "off",
    "encounters": "off",
    "display_scale": "1x",
    "color_cues": "text",
    "audio_buses": "muted",
}
ACTION_PHASES = [
    "selected", "preparing", "executing", "resolving", "recovering",
    "complete", "cancelled",
]
ENEMY_AI_TRIGGER_PRIORITY = [
    "event", "hp", "element", "status", "prior-action", "time", "default",
]
ENEMY_AI_REACTIVE_TRIGGERS = [
    "time", "hp", "event", "element", "status", "prior-action",
]
ENEMY_AI_WEIGHTED_ACTIONS = ["strike", "tactic", "pressure"]
ENEMY_AI_PATTERN_WEIGHTS = [
    [70, 20, 10],
    [45, 40, 15],
    [55, 30, 15],
    [40, 35, 25],
    [30, 30, 40],
]
ENEMY_AI_FORMATION_COORDINATION = ["pincer", "side", "multipart"]
ENEMY_AI_FEATURE_MATRIX = [
    "weighted-actions", "conditions", "phases", "counters",
    "formation-coordination", "scripted-events", "transformation", "adds",
    "multipart-bosses",
]
SPECIAL_SEQUENCE_KINDS = [
    "solo-duel", "protected-target", "timed-survival",
    "multi-party-switch", "scripted-outcome",
]
BATTLE_REWARD_DOMAINS = [
    "xp", "marks", "item", "magic-points", "event-result",
]
BATTLE_EXPLANATION_CATEGORIES = [
    "invalid-target", "row", "element", "absorb", "reflect", "condition",
    "counter", "learning", "reward",
]
BATTLE_EXPLANATION_SURFACES = [
    "pre-commit-forecast", "causal-battle-log", "post-battle-summary",
]
RESOLUTION_ORDER = [
    "battle-end-gate", "forced-removal", "revival", "intercept", "cover",
    "reflection", "replacement", "primary-effects", "reactions",
    "final-actions", "periodic-effects", "ready-enqueue",
]
TARGET_MODES = [
    "self", "single-ally", "all-allies", "single-enemy", "all-enemies",
    "side", "random", "dead-ally", "row", "everyone", "objective",
]
SELECTION_POLICIES = [
    "manual", "automatic", "random-stable", "lowest-hp", "highest-threat",
]
SPLIT_POWER = ["none", "divide-by-targets", "scaled-group"]
TARGET_RECORD_SCHEMA = {
    "required_fields": ["mode", "selection"],
    "optional_fields": [
        "side", "row", "count", "include_ko", "allow_empty", "split_power",
    ],
    "side_values": ["source", "allied", "opposing", "either"],
    "row_values": ["front", "back", "either"],
    "boolean_fields": ["include_ko", "allow_empty"],
    "count_range": [1, 16],
    "unknown_field_policy": "reject",
}
EFFECT_KINDS = [
    "damage", "heal", "revive", "add-status", "remove-status",
    "modify-gauge", "modify-resource", "move-row", "escape", "scan",
    "transform", "spawn", "remove", "set-battle-flag",
]
ELEMENTS = [
    "none", "fire", "ice", "lightning", "water", "earth", "wind", "holy",
    "shadow",
]
ELEMENT_OUTCOMES = ["normal", "weak", "resist", "immune", "absorb"]
STATUSES = [
    "ko", "poison", "silence", "blind", "sleep", "confusion", "berserk",
    "charm", "haste", "slow", "stop", "reflect", "regen", "sap", "float",
    "doom", "vanish",
]
STACK_ORDER = [
    "base", "source-stats", "equipment", "commands", "status", "formation",
    "target-defense", "element", "guard-cover", "variance-critical", "caps",
]
FORMATION_KINDS = ["normal", "preemptive", "back", "pincer", "side"]
FORMATION_GAUGES = {
    "normal": {"party": [0, 1], "enemy": [0, 1]},
    "preemptive": {"party": [3, 4], "enemy": [0, 1]},
    "back": {"party": [0, 1], "enemy": [1, 2]},
    "pincer": {"party": [1, 8], "enemy": [3, 4]},
    "side": {"party": [1, 3], "enemy": [1, 3]},
}
FORMATION_ESCAPE = {
    "normal": 3, "preemptive": 1, "back": 4, "pincer": 5, "side": 2,
}
OBJECTIVE_KINDS = ["defeat-all", "survive", "protect", "scripted"]
EFFECT_RECORD_SCHEMA = {
    "required_fields": ["kind", "target"],
    "optional_fields": [
        "power", "element", "status", "chance", "duration_ticks", "resource",
        "amount", "flags",
    ],
    "target_field_type": "target-record",
    "chance_range": [0, 65535],
    "integer_range": [-2147483648, 2147483647],
    "effect_list_limit": 64,
    "unknown_field_policy": "reject",
}
SPELL_RECORD_FIELDS = [
    "id", "name", "description", "category", "cost", "power", "element",
    "effect", "target", "status", "chance", "duration", "flags",
    "animation", "audio", "ai_value",
]
FIELD_SPELL_EFFECTS = [
    "heal", "revive", "remove-status", "modify-resource", "escape",
]
MAGIC_CATEGORY_COUNTS = {
    "damage": 9,
    "healing": 2,
    "revival": 2,
    "status-cure": 2,
    "buff": 3,
    "debuff": 2,
    "instant": 2,
    "drain": 2,
    "percentage": 2,
    "scan": 2,
    "travel": 2,
    "utility": 2,
}
ABILITY_BROWSER_SORTS = ["catalog", "name", "mp-cost", "progress"]
ABILITY_BROWSER_FILTERS = ["discovered", "learned", "learnable"]
ABILITY_BROWSER_FILTER_SEMANTICS = {
    "discovered": "learned-source-or-progress",
    "learned": "permanently-learned",
    "learnable": "unlearned-with-learning-source-or-progress",
}
ABILITY_BROWSER_FIELDS = [
    "name", "state", "description", "mp-cost", "base-cost", "power",
    "category", "target", "element", "effect", "status", "chance",
    "progress", "learning-rate", "source", "flags", "duration",
    "ai-value", "animation", "audio",
]
ABILITY_BROWSER_SOURCE_CODES = {
    "innate": "I",
    "equipment": "E",
    "command": "C",
    "summon": "S",
    "learning": "L",
    "permanently-learned": "P",
}
ABILITY_BROWSER_NAVIGATION = {
    "member": "left-right",
    "ability": "up-down",
    "filter": "confirm",
    "sort": "detail",
    "field-cast": "context",
    "page": "party",
}
ITEM_ROLE_COUNTS = {
    "recovery": 16,
    "attack": 20,
    "cure": 12,
    "support": 8,
    "escape": 3,
    "teaching": 12,
    "scripted": 4,
    "key": 5,
}
ITEM_POLICY_COUNTS = {
    "consume": 66,
    "reusable": 9,
    "key": 5,
}
ITEM_USE_SURFACES = ["field", "battle", "scripted"]
EVENT_CONDITION_TYPES = [
    "story-flag", "variable", "inventory", "party-owner", "roster-state",
    "boss-state", "world-state", "objective",
]
EVENT_STATE_INSPECTIONS = [
    "inventory", "party-owner", "roster-state", "boss-state", "world-state",
    "objective",
]
EVENT_OPERATION_TYPES = [
    "dialogue", "choice", "actor-spawn", "actor-move", "actor-pose", "party",
    "roster", "camera", "wait", "audio", "effect", "flag", "variable",
    "goods", "money", "battle", "transition", "vehicle", "branch", "service",
    "world", "party-switch", "checkpoint", "end", "objective", "cinematic",
    "form", "branch-flag", "wager", "inspect", "party-flex",
]
SAVE_BOUNDARIES = [
    "world", "encounter", "dialogue", "shop", "equipment-menu",
    "formation-menu", "cinematic", "chronicle", "authored-event",
    "event-choice", "protected-ledger", "ordinary-inventory",
]
SAVE_DOMAINS = [
    "roster-state", "party-formations", "multi-party-ownership",
    "command-kits", "alternate-forms", "inventory-and-currency",
    "equipment", "rng", "atb-gauges", "action-queue", "battle-script",
    "magic-learning", "summon-state",
    "world-variants", "vehicles", "party-locations", "encounter-cadence",
    "event-continuations", "pending-transitions", "event-actors",
    "event-camera", "event-variables", "semantic-story-flags",
    "checkpoint-world", "settings", "air-travel-settled-state",
]
SAVE_GAME_MODES = [
    "world", "encounter", "dialogue", "shop", "equipment-menu",
    "cinematic", "chronicle", "formation-menu", "authored-event",
    "event-choice", "protected-ledger", "ordinary-inventory",
]
SAVE_EVENT_RESUME_MODES = [
    "dialogue", "wait", "choice", "formation-service", "shop-service",
    "encounter", "cinematic",
]
SAVE_SLOT_SYSTEM = {
    "manual_slots": 3,
    "entries": [
        {"id": "manual-1", "filename": "slot-1.save", "role": "manual"},
        {"id": "manual-2", "filename": "slot-2.save", "role": "manual"},
        {"id": "manual-3", "filename": "slot-3.save", "role": "manual"},
        {"id": "autosave", "filename": "autosave.save", "role": "autosave"},
        {"id": "recovery", "filename": "recovery.save", "role": "recovery"},
    ],
    "storage_location_policy":
        "xdg-data-home-or-home-local-share-private-app-directory",
    "manual_save_policy":
        "world-slot-browser-and-stable-boundary-slot-1-shortcut",
    "preview_fields": [
        "status", "location", "route", "chapter",
        "leader", "level", "playtime", "steps",
    ],
    "preview_statuses": ["empty", "ready", "corrupt", "unavailable"],
    "autosave_triggers": [
        "save-point", "rest", "cinematic-start",
        "cinematic-complete", "clean-exit",
    ],
    "rotation":
        "previous-valid-autosave-to-recovery-before-atomic-commit",
    "startup_order": ["autosave", "recovery", "legacy-campaign"],
    "fallback_heals_autosave": True,
    "legacy_filename": "campaign.save",
    "payload_versions_accepted": list(range(1, 13)),
    "checksum": "crc32",
    "atomic_commit":
        "same-directory-temporary-fsync-rename-directory-fsync",
    "failure_policy": "preserve-last-committed-entry",
    "test_report_crc": "3eeace86",
}
EVENT_SUSPENSION_BOUNDARIES = SAVE_EVENT_RESUME_MODES
EVENT_TRANSITION_BOUNDARIES = [
    "party-switch", "map-transition",
]
EVENT_RECOVERY_BOUNDARIES = [
    "manual-save-load", "quit-restart", "last-committed-recovery",
]
WORLD_TRANSFORM_STATES = [
    "world.crowned", "world.overprint", "world.manyroad",
]
WORLD_TRANSFORM_DOMAINS = [
    "topology", "settlements", "encounters", "services", "visuals", "music",
]
WORLD_TRANSFORM_RETAINED = [
    "inventory-and-currency", "roster-state", "party-formations",
    "equipment", "magic-learning", "story-flags", "vehicles",
    "checkpoint-world",
]
WORLD_TRANSFORM_MIGRATIONS = [9, 10, 11, 12]
CAMPAIGN_ROUTE_PROFILES = [
    "minimum-roster", "ordinary", "completionist", "alternate-party",
    "major-world-state",
]
CAMPAIGN_ROUTE_ENDINGS = [
    "ending.common-road", "ending.open-margin", "ending.living-atlas",
]
FIELD_GUIDE_PAGES = [
    "leads", "history", "bestiary", "tutorials",
]
FIELD_GUIDE_NONLINEAR_GROUPS = [
    ["lead.reed-skiff", "lead.pell-warning"],
    [
        "lead.rootward-consent", "lead.tideward-witness",
        "lead.skyward-revision",
    ],
    ["lead.atlas-needle", "lead.atlas-measure", "lead.atlas-seal"],
]
FIELD_GUIDE_TUTORIAL_UNLOCKS = [
    "always", "bestiary-seen", "bestiary-scanned", "story-flag",
]
OPTIONAL_WORLD_LEADS = [
    "lead.rootglass-relay",
    "lead.open-ledger",
    "lead.seedvault-guard",
    "lead.gale-vigil",
    "lead.glassfin-shoals",
    "lead.character-stories",
    "lead.ten-covenant-federation",
]
OPTIONAL_WORLD_LEAD_EVENTS = [
    "event.rootglass-relay-warden",
    "event.open-ledger-wager",
    "event.seedvault-guard",
    "event.gale-vigil",
    "event.glassfin-shoals",
    "event.character-arden-open-gate",
    "event.ten-covenant-federation",
]
OPTIONAL_WORLD_RECRUITMENTS = [
    "event.recruit-ilex", "event.recruit-oru",
]
OPTIONAL_WORLD_DUNGEONS = ["dungeon.rootglass-relay"]
OPTIONAL_WORLD_BOSSES = [
    "event.rootglass-relay-warden", "event.glassfin-shoals",
]
OPTIONAL_WORLD_SECRETS = [
    "event.rootglass-ether-coffer",
    "event.archive-antidote-seal",
    "event.crater-phoenix-cache",
    "event.interior-rootglass-relay-cache-alcove",
    "event.interior-archive-sealed-index-vault",
    "event.interior-crater-crown-shard-vault",
    "event.interior-registry-bailiff-vault",
    "event.interior-mosswake-seedvault-annex",
    "event.interior-atlas-margin-vault",
    "interaction.rootglass-relay-whisper",
]
OPTIONAL_WORLD_CIVIC_QUESTS = [
    "event.open-ledger-wager",
    "event.seedvault-guard",
    "event.gale-vigil",
    "event.covenant-bellweather",
    "event.covenant-emberstep",
    "event.covenant-orchard",
    "event.covenant-meridian",
]
OPTIONAL_WORLD_DEPENDENT_EVENTS = {
    "event.glassfin-shoals",
    "event.rootglass-relay-warden",
    "event.ten-covenant-federation",
    "event.character-ilex-chosen-facet",
    "event.character-oru-necessary-footnote",
}
OPTIONAL_WORLD_DEPENDENT_INTERACTIONS = {
    "interaction.rootglass-relay-door",
    "interaction.rootglass-relay-puzzle",
    "interaction.rootglass-relay-shortcut",
}
AUDIO_STATES = [
    "field", "town", "dungeon", "vehicle", "battle", "boss", "victory",
    "event", "world-transformation", "ui",
]
AUDIO_ROUTING = {
    "field": "zone-variant",
    "town": "zone-variant",
    "dungeon": "zone-variant",
    "vehicle": "vehicle-role",
    "battle": "music.crown-crater",
    "boss": "music.crown-crater",
    "victory": "retain-battle",
    "event": "retain-location",
    "world-transformation": "new-world-state",
    "ui": "retain-underlay",
}
AUDIO_DUCKING_BUSES = ["music", "sfx", "ambience"]
DUNGEON_INTERACTION_KINDS = [
    "treasure", "hidden", "switch", "door", "hazard", "one-way",
    "puzzle", "shortcut",
]
DUNGEON_INTERACTION_ACTIVATION = {
    "treasure": "action-exact-or-adjacent",
    "hidden": "action-exact-no-prompt",
    "switch": "action-exact-or-adjacent",
    "door": "action-exact-or-adjacent",
    "hazard": "step",
    "one-way": "step",
    "puzzle": "action-exact-or-adjacent",
    "shortcut": "action-exact-or-adjacent-reusable",
}
DUNGEON_PERSISTENT_KINDS = [
    "treasure", "hidden", "switch", "door", "puzzle", "shortcut",
]
DUNGEON_REQUIRED_BINDINGS = [
    "encounter-region", "scripted-boss", "checkpoint",
    "shortcut-recovery",
]
TOWN_SERVICE_ROLES = [
    "shop", "inn", "information", "formation", "checkpoint",
]
REGIONAL_SHOP_HUB_ZONES = [
    "zone.lumen-village",
    "zone.sky-archive",
    "zone.bracken-ferry",
    "zone.blackwake-lighthouse",
    "zone.meridian-commons",
    "zone.mosswake-burrows",
    "zone.orrery-reach",
    "zone.pale-orchard",
    "zone.bellweather",
    "zone.emberstep",
]
ENCOUNTER_KIT_ROLES = [
    "patrol", "advantage", "hazard", "crossfire", "boss",
]
ENCOUNTER_KIT_FORMATIONS = [
    "normal", "preemptive", "pincer", "side", "back",
]
ENCOUNTER_KIT_REQUIRED_BINDINGS = [
    "encounter-region", "discoverability-clue", "scripted-boss",
    "checkpoint",
]
CHARACTER_STORY_PROGRAM = [
    "dialogue", "dialogue", "choice", "branch", "dialogue",
    "branch", "dialogue", "dialogue", "end",
]
AIR_TRAVEL_SELECTION_MODES = [
    "free-traversal", "authored-destination", "local-safe-landing",
]
AIR_TRAVEL_SETTLED_DOMAINS = [
    "world-variant", "party-location", "parked-vehicle",
]
PARTY_INFORMATION_PAGES = [
    "loadout", "status", "affinities", "commands", "magic", "summon",
]
PARTY_INFORMATION_FIELDS = [
    "derived-stats", "element-resist", "element-immune", "element-absorb",
    "status-immunity", "equipment-effects", "command-details",
    "learned-magic", "summon-learning", "level-bonus", "xp-to-next",
]
PARTY_INFORMATION_DERIVED_VALUES = [
    "max-hp", "max-mp", "attack", "magic", "speed", "defense",
    "magic-defense", "hit", "evasion", "weapon-style", "spell-cost",
    "affinity-outcome",
]
PARTY_INFORMATION_EQUIPMENT_FIELDS = [
    "description", "attack", "defense", "magic-power", "magic-defense",
    "speed", "max-hp", "max-mp", "hit", "evasion", "resist-elements",
    "absorb-elements", "immune-elements", "status-immunities",
    "auto-status", "granted-spell", "granted-command", "hooks",
]
LOADOUT_FOCUSES = [
    "weapon", "offhand", "head", "body", "relic-1", "relic-2",
    "summon", "optimize", "remove-all", "preset", "swap", "sort",
]
LOADOUT_OPERATIONS = [
    "optimize", "remove-all", "compare", "swap", "preset", "sort",
]
LOADOUT_STRATEGIES = ["catalog", "power", "guard"]
LOADOUT_TRANSACTIONAL_OPERATIONS = ["optimize", "swap", "preset"]
LOADOUT_PRESET_POLICIES = [
    "authored-catalog", "power-scored", "guard-scored",
]
LOADOUT_DEPENDENCY_ORDER = [
    "relic-1", "relic-2", "weapon", "offhand", "head", "body",
]
LOADOUT_PRESERVED_DOMAINS = [
    "gear-owned-mask", "gear-total-counts", "ordinary-goods",
    "protected-goods", "roster-identity", "personal-progression",
]
LOADOUT_ROSTER_SCOPES = ["active", "reserve", "scenario-party"]


class ContractError(ValueError):
    """Raised when a public contract violates its schema or invariants."""


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ContractError(message)


def require_keys(value: Any, keys: set[str], label: str) -> dict[str, Any]:
    require(isinstance(value, dict), f"{label} must be an object")
    actual = set(value)
    require(actual == keys, f"{label} keys differ: {sorted(actual ^ keys)}")
    return value


def require_integer(value: Any, label: str, minimum: int | None = None,
                    maximum: int | None = None) -> int:
    require(isinstance(value, int) and not isinstance(value, bool),
            f"{label} must be an integer")
    if minimum is not None:
        require(value >= minimum, f"{label} must be at least {minimum}")
    if maximum is not None:
        require(value <= maximum, f"{label} must be at most {maximum}")
    return value


def require_exact_list(value: Any, expected: list[str], label: str) -> None:
    require(isinstance(value, list), f"{label} must be an array")
    require(value == expected, f"{label} differs from the frozen contract")


def expected_requirement_ids() -> list[str]:
    return [
        f"{prefix}-{index:03d}"
        for prefix, count in REQUIREMENT_GROUPS
        for index in range(1, count + 1)
    ]


def safe_evidence_path(value: str, root: Path | None) -> bool:
    path = PurePosixPath(value)
    if (
        not value
        or path.is_absolute()
        or path.as_posix() != value
        or "." in path.parts
        or ".." in path.parts
        or any(ord(character) < 32 or ord(character) == 127
               for character in value)
    ):
        return False
    if root is None:
        return True
    candidate = (root / value).resolve()
    try:
        candidate.relative_to(root.resolve())
    except ValueError:
        return False
    return candidate.is_file()


def validate_profiles(data: Any, root: Path | None) -> dict[str, Counter[str]]:
    document = require_keys(
        data,
        {
            "schema_version", "game", "contract_version", "updated_at",
            "claims", "requirements",
        },
        "profile manifest",
    )
    require(document["schema_version"] == 1, "profile schema version must be 1")
    require(document["game"] == GAME, "profile game identity mismatch")
    require_integer(document["contract_version"], "profile contract version", 1)
    require(isinstance(document["updated_at"], str) and
            DATE.fullmatch(document["updated_at"]) is not None,
            "profile updated_at must be an ISO date")
    claims = require_keys(
        document["claims"],
        {"primary", "secondary", "presentation"},
        "profile claims",
    )
    requirements = document["requirements"]
    require(isinstance(requirements, list), "requirements must be an array")
    expected_ids = expected_requirement_ids()
    require(len(requirements) == len(expected_ids),
            f"requirements must contain exactly {len(expected_ids)} entries")

    actual_ids: list[str] = []
    counts: dict[str, Counter[str]] = {
        "primary": Counter(),
        "secondary": Counter(),
        "presentation": Counter(),
    }
    for position, raw in enumerate(requirements):
        entry = require_keys(raw, REQUIREMENT_KEYS,
                             f"requirement at index {position}")
        identifier = entry["id"]
        require(isinstance(identifier, str), "requirement id must be a string")
        actual_ids.append(identifier)
        if identifier.startswith("KF-CLASSIC-"):
            expected_profile = "presentation"
        elif identifier.startswith("KF1-"):
            expected_profile = "secondary"
        else:
            expected_profile = "primary"
        require(entry["profile"] == expected_profile,
                f"{identifier} has the wrong profile")
        if expected_profile == "secondary":
            require(entry["priority"] == "P3",
                    f"{identifier} must use priority P3")
        else:
            require(entry["priority"] in {"P0", "P1", "P2"},
                    f"{identifier} has an invalid primary priority")
        status = entry["status"]
        require(status in {"done", "partial", "missing"},
                f"{identifier} has an invalid status")
        require_integer(entry["phase"], f"{identifier} phase", 0, 8)
        require(entry["suite"] in SUITES,
                f"{identifier} has an unknown verification suite")
        evidence = entry["evidence"]
        require(isinstance(evidence, list),
                f"{identifier} evidence must be an array")
        require(len(evidence) == len(set(evidence)),
                f"{identifier} evidence contains duplicates")
        if status == "missing":
            require(not evidence,
                    f"{identifier} is missing but declares evidence")
        else:
            require(bool(evidence),
                    f"{identifier} is {status} but has no evidence")
        reviewed = False
        for value in evidence:
            require(isinstance(value, str),
                    f"{identifier} evidence entries must be strings")
            if REVIEW_EVIDENCE.fullmatch(value) is not None:
                reviewed = True
            elif RUNTIME_EVIDENCE.fullmatch(value) is None:
                require(safe_evidence_path(value, root),
                        f"{identifier} evidence path is unsafe or absent: {value}")
        if expected_profile == "presentation" and status == "done":
            require(reviewed,
                    f"{identifier} claims visual done without "
                    "visual-review evidence")
        counts[expected_profile][status] += 1

    require(actual_ids == expected_ids,
            "requirement IDs are missing, duplicated, or out of canonical order")
    for profile in ("primary", "secondary", "presentation"):
        expected_claim = (
            "complete"
            if counts[profile]["done"] == sum(counts[profile].values())
            else "in-development"
        )
        require(claims[profile] == expected_claim,
                f"{profile} claim must be {expected_claim}")
    return {
        "counts": (
            counts["primary"] + counts["secondary"] + counts["presentation"]
        ),
        **counts,
    }


def validate_rate(value: Any, label: str, allow_zero: bool = False) -> tuple[int, int]:
    require(isinstance(value, list) and len(value) == 2,
            f"{label} must be a numerator/denominator pair")
    numerator = require_integer(value[0], f"{label} numerator",
                                0 if allow_zero else 1)
    denominator = require_integer(value[1], f"{label} denominator", 1)
    return numerator, denominator


def slug(value: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", value.lower()).strip("-")


def validate_campaign_bindings(campaign: Any,
                               collections: dict[str, list[str]]) -> None:
    require(isinstance(campaign, dict), "campaign must be an object")
    require(campaign.get("schema_version") == 15,
            "campaign schema version must be 15")
    require(campaign.get("campaign_id") == "kilix-fantasy-crystal-road",
            "campaign identity mismatch")
    zones = campaign.get("zones")
    enemies = campaign.get("enemies")
    encounters = campaign.get("encounters")
    events = campaign.get("events")
    speakers = campaign.get("speakers")
    roster = campaign.get("roster")
    commands = campaign.get("commands")
    forms = campaign.get("forms")
    spells = campaign.get("spells")
    summons = campaign.get("summons")
    items = campaign.get("items")
    gear = campaign.get("gear")
    worlds = campaign.get("world_states")
    vehicles = campaign.get("vehicles")
    destinations = campaign.get("air_destinations")
    regions = campaign.get("encounter_regions")
    services = campaign.get("services")
    scripts = campaign.get("scripts")
    story_flags = campaign.get("story_flags")
    interactions = campaign.get("map_interactions")
    dungeon_templates = campaign.get("dungeon_templates")
    town_templates = campaign.get("town_templates")
    encounter_templates = campaign.get("encounter_templates")
    character_stories = campaign.get("character_stories")
    field_guide = campaign.get("field_guide")
    require(isinstance(zones, list), "campaign zones must be an array")
    require(isinstance(enemies, list), "campaign enemies must be an array")
    require(isinstance(encounters, list), "campaign encounters must be an array")
    require(isinstance(events, list), "campaign events must be an array")
    require(isinstance(speakers, list), "campaign speakers must be an array")
    require(isinstance(roster, list), "campaign roster must be an array")
    require(isinstance(commands, list), "campaign commands must be an array")
    require(isinstance(forms, list), "campaign forms must be an array")
    require(isinstance(spells, list), "campaign spells must be an array")
    require(isinstance(summons, list), "campaign summons must be an array")
    require(isinstance(items, list), "campaign items must be an array")
    require(isinstance(gear, list), "campaign gear must be an array")
    require(isinstance(worlds, list), "campaign worlds must be an array")
    require(isinstance(vehicles, list), "campaign vehicles must be an array")
    require(isinstance(destinations, list),
            "campaign air destinations must be an array")
    require(isinstance(regions, list),
            "campaign encounter regions must be an array")
    require(isinstance(services, list), "campaign services must be an array")
    require(isinstance(scripts, list), "campaign scripts must be an array")
    require(isinstance(story_flags, list),
            "campaign story flags must be an array")
    require(isinstance(interactions, list),
            "campaign map interactions must be an array")
    require(isinstance(dungeon_templates, list),
            "campaign dungeon templates must be an array")
    require(isinstance(town_templates, list),
            "campaign town templates must be an array")
    require(isinstance(encounter_templates, list),
            "campaign encounter templates must be an array")
    require(isinstance(character_stories, list),
            "campaign character stories must be an array")
    require(isinstance(field_guide, dict),
            "campaign field guide must be an object")
    guide_leads = field_guide.get("leads")
    guide_tutorials = field_guide.get("tutorials")
    require(isinstance(guide_leads, list),
            "campaign field guide leads must be an array")
    require(isinstance(guide_tutorials, list),
            "campaign field guide tutorials must be an array")
    zone_ids = [
        f"zone.{zone.get('id')}" if isinstance(zone, dict) else ""
        for zone in zones
    ]
    enemy_ids = [
        f"enemy.{slug(enemy.get('name', ''))}" if isinstance(enemy, dict) else ""
        for enemy in enemies
    ]
    require(zone_ids == collections["zone"],
            "stable zone IDs differ from campaign index order")
    require(enemy_ids == collections["enemy"],
            "stable enemy IDs differ from campaign index order")
    require(len(encounters) == len(collections["formation"]),
            "stable formation count differs from campaign index order")
    require(len(events) == len(collections["event"]),
            "stable event count differs from campaign index order")
    require(
        [member.get("id") for member in roster[:12]] ==
        collections["roster"],
        "stable roster IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in speakers] ==
        collections["speaker"],
        "stable speaker IDs differ from campaign index order",
    )
    guest_ids = [
        roster[12].get("id") if len(roster) > 12 else "",
        roster[13].get("id") if len(roster) > 13 else "",
        forms[0].get("id") if forms else "",
        roster[14].get("id") if len(roster) > 14 else "",
    ]
    require(guest_ids == collections["guest"],
            "stable guest IDs differ from campaign index order")
    root_commands = [
        "command.attack", "command.magic", "command.item", "command.defend",
        "command.row", "command.scan",
    ]
    require(
        root_commands + [entry.get("id") for entry in commands] ==
        collections["command"],
        "stable command IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in spells] == collections["spell"],
        "stable spell IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in summons] == collections["summon"],
        "stable summon IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in items] == collections["item"],
        "stable item IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in gear] == collections["gear"],
        "stable gear IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in worlds] == collections["world"],
        "stable world IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in vehicles] == collections["vehicle"],
        "stable vehicle IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in destinations] ==
        collections["destination"],
        "stable destination IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in regions] == collections["region"],
        "stable encounter-region IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in services] == collections["service"],
        "stable service IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in character_stories] ==
        collections["sidequest"],
        "stable sidequest IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in scripts] == collections["script"],
        "stable script IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in events] == collections["event"],
        "stable event IDs differ from campaign index order",
    )
    require(
        story_flags == collections["story_flag"],
        "stable story flag IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in guide_leads
         if isinstance(entry, dict)] == collections["lead"],
        "stable lead IDs differ from campaign index order",
    )
    require(
        [entry.get("id") for entry in guide_tutorials
         if isinstance(entry, dict)] == collections["tutorial"],
        "stable tutorial IDs differ from campaign index order",
    )


def parse_define(text: str, name: str, expression: str) -> int:
    match = re.search(
        rf"^[ \t]*#[ \t]*define[ \t]+{re.escape(name)}[ \t]+{expression}[ \t]*$",
        text,
        re.MULTILINE,
    )
    require(match is not None, f"{name} definition is absent")
    return int(match.group(1))


def parse_enum_value(text: str, name: str) -> int:
    match = re.search(
        rf"^[ \t]*{re.escape(name)}[ \t]*=[ \t]*([0-9]+),?[ \t]*$",
        text,
        re.MULTILINE,
    )
    require(match is not None, f"{name} definition is absent")
    return int(match.group(1))


def validate_rules(data: Any, campaign: Any | None = None,
                   header_text: str | None = None,
                   source_text: str | None = None) -> int:
    document = require_keys(
        data,
        {
            "schema_version", "game", "contract_version", "updated_at",
            "presentation", "clock",
            "actions", "enemy_ai", "targets", "effects", "magic", "events",
            "items",
            "formations", "objectives", "special_sequences",
            "battle_rewards", "battle_explanations",
            "dungeon_interactions", "town_services", "encounter_kits",
            "character_stories", "optional_world", "air_travel",
            "party_information",
            "loadout_management", "settings", "audio_state",
            "campaign_routes", "field_guide",
            "world_transformation", "performance", "production",
            "npc_presentation", "stable_ids", "save",
        },
        "rules manifest",
    )
    require(document["schema_version"] == 1, "rules schema version must be 1")
    require(document["game"] == GAME, "rules game identity mismatch")
    require(document["contract_version"] == 42,
            "rules contract version must be 42")
    require(isinstance(document["updated_at"], str) and
            DATE.fullmatch(document["updated_at"]) is not None,
            "rules updated_at must be an ISO date")

    presentation = require_keys(
        document["presentation"],
        {
            "profile", "parity_claim", "default_canvas",
            "accessibility_canvas", "asset_states", "release_asset_state",
            "approval_requires", "evidence_policy", "proving_slice",
            "approval_registry", "recognition_gate", "screen_rules",
        },
        "presentation contract",
    )
    require(
        presentation["profile"]
        == "original-painted-active-time-party-rpg",
        "presentation profile identity mismatch",
    )
    require(presentation["parity_claim"] == "not-achieved",
            "presentation parity must remain unclaimed")
    default_canvas = require_keys(
        presentation["default_canvas"],
        {
            "width", "height", "field_columns", "field_rows",
            "battlefield_height", "battle_ui_height",
            "integer_coordinates", "capture_pixel_aspect", "scaling",
        },
        "default presentation canvas",
    )
    require(
        default_canvas
        == {
            "width": 480,
            "height": 270,
            "field_columns": 30,
            "field_rows": 16,
            "battlefield_height": 180,
            "battle_ui_height": 90,
            "integer_coordinates": True,
            "capture_pixel_aspect": "square",
            "scaling": "nearest-integer",
        },
        "default presentation canvas differs from the painted-canvas contract",
    )
    accessibility_canvas = require_keys(
        presentation["accessibility_canvas"],
        {"width", "height", "role"},
        "accessibility presentation canvas",
    )
    require(
        accessibility_canvas
        == {
            "width": 384,
            "height": 216,
            "role": "large-text-alternate-layout",
        },
        "accessibility presentation canvas differs",
    )
    require(
        presentation["asset_states"]
        == ["concept", "scaffold", "candidate", "approved"],
        "presentation asset states differ",
    )
    require(presentation["release_asset_state"] == "approved",
            "release presentation assets must be approved")
    require(
        presentation["approval_requires"]
        == [
            "authored-scale-silhouette",
            "painted-value-and-material-review",
            "animation-anchor-review",
            "in-context-scene-review",
            "grayscale-readability",
            "accessibility-variants",
            "cross-mode-cohesion",
            "originality-review",
            "visual-approval",
        ],
        "presentation approval requirements differ",
    )
    evidence_policy = require_keys(
        presentation["evidence_policy"],
        {
            "technical_wiring_is_visual_approval",
            "unique_hash_is_visual_approval",
            "palette_budget_is_visual_approval",
            "freeze_golden_before_visual_approval",
        },
        "presentation evidence policy",
    )
    require(
        not any(evidence_policy.values()),
        "technical presentation evidence must not imply visual approval",
    )
    proving_slice = require_keys(
        presentation["proving_slice"],
        {"phase", "goldens", "scenes"},
        "presentation proving slice",
    )
    require(proving_slice["phase"] == "V1",
            "presentation proving-slice phase differs")
    require(
        proving_slice["goldens"]
        == [f"G-V1-{index:02d}" for index in range(1, 13)],
        "presentation proving-slice goldens differ",
    )
    require(
        proving_slice["scenes"]
        == [
            "lumen-exterior",
            "lumen-shop-interior",
            "crowned-overworld",
            "rootglass-hollow",
            "ordinary-battle",
            "crowned-wyrm-battle",
            "physical-attack",
            "fire-spell",
            "main-menu",
            "items",
            "field-dialogue",
            "crown-unbound",
        ],
        "presentation proving-slice scenes differ",
    )
    approval_registry = require_keys(
        presentation["approval_registry"],
        {
            "manifest", "per_record_approval_required",
            "record_scope", "authoring_ceilings", "gate",
        },
        "presentation approval registry",
    )
    require(
        approval_registry
        == {
            "manifest": "assets/graphics/manifest.json",
            "per_record_approval_required": True,
            "record_scope": "runtime-default-profile",
            "authoring_ceilings": {
                "reference-derivative": "concept",
                "procedural-repack": "scaffold",
                "generated-source-reduction": "scaffold",
                "native-redraw": "candidate",
                "authored-source-reduction": "scaffold",
                "authored-painted-master": "candidate",
            },
            "gate": "tools/validate_native_graphics.py --release",
        },
        "presentation approval registry differs",
    )
    recognition_gate = require_keys(
        presentation["recognition_gate"],
        {
            "reviewers_min", "review_mode", "jrpg_percent",
            "late_final_fantasy_like_percent",
            "target_disclosed_before_review",
        },
        "presentation recognition gate",
    )
    require(
        recognition_gate
        == {
            "reviewers_min": 1,
            "review_mode": "owner-or-authorized-assistant",
            "jrpg_percent": "not-applicable",
            "late_final_fantasy_like_percent": "not-applicable",
            "target_disclosed_before_review": False,
        },
        "presentation recognition gate differs",
    )
    screen_rules = require_keys(
        presentation["screen_rules"],
        {
            "persistent_universal_chrome",
            "persistent_battle_objective_banner",
            "persistent_enemy_hp_before_scan",
            "persistent_battle_log",
            "ordinary_dialogue_portraits",
            "ordinary_dialogue_sprite_acting",
            "default_font_style",
            "default_window_style",
        },
        "presentation screen rules",
    )
    require(
        screen_rules
        == {
            "persistent_universal_chrome": False,
            "persistent_battle_objective_banner": False,
            "persistent_enemy_hp_before_scan": False,
            "persistent_battle_log": False,
            "ordinary_dialogue_portraits": False,
            "ordinary_dialogue_sprite_acting": True,
            "default_font_style": "compact-humanist-bitmap",
            "default_window_style": "thin-blue-modular",
        },
        "presentation screen rules differ",
    )

    clock = require_keys(
        document["clock"],
        {
            "fixed_step_hz", "gauge_max", "speed_min", "speed_max",
            "units_per_speed_per_tick", "rate_rounding", "status_rates",
            "battle_speed_rates", "actor_phases", "pause_contexts",
            "active_mode_pauses", "wait_mode_pauses",
            "render_rate_independent", "reduced_motion_changes_simulation",
            "cadence_matrix", "battle_settings",
        },
        "clock contract",
    )
    require(clock["fixed_step_hz"] == 60, "fixed-step clock must run at 60 Hz")
    require(clock["gauge_max"] == 65535, "ATB gauge maximum must be 65535")
    require(clock["speed_min"] == 1 and clock["speed_max"] == 255,
            "ATB speed bounds differ from the frozen contract")
    require(clock["units_per_speed_per_tick"] == 4,
            "ATB units per speed tick must be 4")
    require(clock["rate_rounding"] == "floor",
            "ATB rate rounding must be floor")
    expected_status_rates = {
        "normal": [1, 1], "haste": [3, 2], "slow": [2, 3], "stop": [0, 1]
    }
    require(clock["status_rates"] == expected_status_rates,
            "status rates differ from the frozen contract")
    for status, rate in clock["status_rates"].items():
        validate_rate(rate, f"{status} status rate", allow_zero=status == "stop")
    battle_rates = clock["battle_speed_rates"]
    require(isinstance(battle_rates, list) and len(battle_rates) == 5,
            "battle speed contract must contain five rates")
    seen_speed_ids: set[str] = set()
    numeric_rates: list[Fraction] = []
    for position, entry in enumerate(battle_rates):
        speed = require_keys(entry, {"id", "rate"},
                             f"battle speed at index {position}")
        identifier = speed["id"]
        require(isinstance(identifier, str) and
                re.fullmatch(r"battle-speed\.[a-z]+", identifier) is not None,
                "battle speed ID is invalid")
        require(identifier not in seen_speed_ids, "battle speed IDs must be unique")
        seen_speed_ids.add(identifier)
        numerator, denominator = validate_rate(speed["rate"],
                                               f"{identifier} rate")
        numeric_rates.append(Fraction(numerator, denominator))
    require(numeric_rates == sorted(numeric_rates),
            "battle speed rates must increase in display order")
    require(
        any(entry["id"] == "battle-speed.standard" and entry["rate"] == [1, 1]
            for entry in battle_rates),
        "standard battle speed must use a 1/1 rate",
    )
    require_exact_list(clock["actor_phases"], ACTOR_PHASES, "actor phases")
    require_exact_list(clock["pause_contexts"], PAUSE_CONTEXTS, "pause contexts")
    require_exact_list(clock["active_mode_pauses"], ACTIVE_PAUSES,
                       "Active-mode pauses")
    require_exact_list(clock["wait_mode_pauses"], WAIT_PAUSES,
                       "Wait-mode pauses")
    require(set(ACTIVE_PAUSES) < set(WAIT_PAUSES),
            "Wait mode must pause in more contexts than Active mode")
    require(clock["render_rate_independent"] is True,
            "rendering must be rate-independent")
    require(clock["reduced_motion_changes_simulation"] is False,
            "reduced motion must not alter simulation")
    cadence = require_keys(
        clock["cadence_matrix"],
        {
            "render_rates_hz", "pause_patterns", "message_speed_values",
            "presentation_modes", "animation_clock",
            "render_state_access", "recorded_actions", "through_tick",
            "pause_duration_ticks", "hard_pause_freezes", "comparison",
        },
        "cadence matrix",
    )
    require_exact_list(
        cadence["render_rates_hz"], CADENCE_RENDER_RATES,
        "cadence render rates",
    )
    require_exact_list(
        cadence["pause_patterns"], CADENCE_PAUSE_PATTERNS,
        "cadence pause patterns",
    )
    require_exact_list(
        cadence["message_speed_values"], CADENCE_MESSAGE_SPEEDS,
        "cadence message speeds",
    )
    require_exact_list(
        cadence["presentation_modes"], CADENCE_PRESENTATION_MODES,
        "cadence presentation modes",
    )
    require(cadence["animation_clock"] == "fixed-simulation-ticks",
            "animation clock must use fixed simulation ticks")
    require(cadence["render_state_access"] == "read-only",
            "render state access must remain read-only")
    require(cadence["recorded_actions"] == 8,
            "cadence action stream depth differs")
    require(cadence["through_tick"] == 960,
            "cadence replay horizon differs")
    require(cadence["pause_duration_ticks"] == 16,
            "cadence pause duration differs")
    require_exact_list(
        cadence["hard_pause_freezes"], CADENCE_HARD_PAUSE_FREEZES,
        "cadence hard-pause freeze set",
    )
    require(
        cadence["comparison"] ==
        "recorded-inputs-plus-canonical-save",
        "cadence comparison policy differs",
    )
    battle_settings = require_keys(
        clock["battle_settings"],
        {
            "menu_order", "time_mode", "pause_on_ready",
            "command_memory", "cursor_memory", "turn_confirmation",
            "auto_battle", "controller_navigation", "persistence",
        },
        "battle settings contract",
    )
    require_exact_list(
        battle_settings["menu_order"],
        BATTLE_SETTING_MENU_ORDER,
        "battle settings menu order",
    )
    require_exact_list(
        battle_settings["time_mode"],
        ["wait", "active"],
        "battle settings time modes",
    )
    require(
        battle_settings["pause_on_ready"] ==
        "freeze-uncommitted-gauges",
        "battle settings pause-on-ready policy differs",
    )
    require(
        battle_settings["command_memory"] == "per-roster",
        "battle settings command-memory policy differs",
    )
    require_exact_list(
        battle_settings["cursor_memory"],
        BATTLE_SETTING_CURSOR_MEMORY,
        "battle settings cursor-memory policy",
    )
    require(
        battle_settings["turn_confirmation"] ==
        "optional-double-confirm",
        "battle settings turn-confirmation policy differs",
    )
    require(
        battle_settings["auto_battle"] == "not-offered",
        "battle settings auto-battle policy differs",
    )
    require_exact_list(
        battle_settings["controller_navigation"],
        BATTLE_SETTING_CONTROLLER_NAVIGATION,
        "battle settings controller navigation",
    )
    require(
        battle_settings["persistence"] == "save-v12",
        "battle settings persistence policy differs",
    )

    actions = require_keys(
        document["actions"],
        {
            "phases", "single_target_retarget", "group_target_retarget",
            "dead_target_policy", "invalid_before_prepare",
            "invalid_after_prepare", "interrupt_before_execute",
            "reaction_depth_limit", "effect_budget_per_action",
            "resolution_order",
        },
        "action contract",
    )
    require_exact_list(actions["phases"], ACTION_PHASES, "action phases")
    expected_action_policies = {
        "single_target_retarget": "next-stable-living-id",
        "group_target_retarget": "filter-current-membership",
        "dead_target_policy": "retain-only-for-dead-ally-actions",
        "invalid_before_prepare": "cancel-without-cost",
        "invalid_after_prepare": "consume-cost-and-fizzle",
        "interrupt_before_execute": "cancel-and-apply-declared-refund",
    }
    for key, expected in expected_action_policies.items():
        require(actions[key] == expected, f"{key} differs from the frozen contract")
    require_integer(actions["reaction_depth_limit"], "reaction depth limit", 1, 8)
    require_integer(actions["effect_budget_per_action"],
                    "effect budget per action", 1, 256)
    require_exact_list(actions["resolution_order"], RESOLUTION_ORDER,
                       "action resolution order")

    enemy_ai = require_keys(
        document["enemy_ai"],
        {
            "pattern_count", "readiness_clock", "trigger_priority",
            "reactive_triggers", "low_hp_threshold",
            "weak_element_response", "event_source",
            "prior_action_source", "weighted_actions",
            "pattern_weights", "formation_coordination",
            "feature_matrix", "catalog_soak_actions",
            "stuck_gauge_policy",
        },
        "enemy AI contract",
    )
    require(enemy_ai["pattern_count"] == 5,
            "enemy AI must retain five script patterns")
    require(enemy_ai["readiness_clock"] == "shared-fixed-step",
            "enemy readiness must use the shared fixed-step clock")
    require_exact_list(
        enemy_ai["trigger_priority"], ENEMY_AI_TRIGGER_PRIORITY,
        "enemy AI trigger priority",
    )
    require_exact_list(
        enemy_ai["reactive_triggers"], ENEMY_AI_REACTIVE_TRIGGERS,
        "enemy AI reactive triggers",
    )
    require(enemy_ai["low_hp_threshold"] == [1, 4],
            "enemy AI low-HP threshold differs")
    require(enemy_ai["weak_element_response"] == "power-plus-slow",
            "enemy AI weak-element response differs")
    require(enemy_ai["event_source"] == "battle-flags",
            "enemy AI event source differs")
    require(enemy_ai["prior_action_source"] == "persistent-battle-log",
            "enemy AI prior-action source differs")
    require_exact_list(
        enemy_ai["weighted_actions"], ENEMY_AI_WEIGHTED_ACTIONS,
        "enemy AI weighted actions",
    )
    require(
        enemy_ai["pattern_weights"] == ENEMY_AI_PATTERN_WEIGHTS,
        "enemy AI pattern weights differ",
    )
    require_exact_list(
        enemy_ai["formation_coordination"],
        ENEMY_AI_FORMATION_COORDINATION,
        "enemy AI formation coordination",
    )
    require_exact_list(
        enemy_ai["feature_matrix"], ENEMY_AI_FEATURE_MATRIX,
        "enemy AI feature matrix",
    )
    require(enemy_ai["catalog_soak_actions"] == 4,
            "enemy AI catalog soak depth differs")
    require(enemy_ai["stuck_gauge_policy"] == "bounded-ready-plus-action",
            "enemy AI stuck-gauge policy differs")

    targets = require_keys(
        document["targets"],
        {"modes", "selection_policies", "split_power", "record_schema"},
        "target contract",
    )
    require_exact_list(targets["modes"], TARGET_MODES, "target modes")
    require_exact_list(targets["selection_policies"], SELECTION_POLICIES,
                       "target selection policies")
    require_exact_list(targets["split_power"], SPLIT_POWER, "split-power rules")
    require(targets["record_schema"] == TARGET_RECORD_SCHEMA,
            "target record schema differs from the frozen contract")

    effects = require_keys(
        document["effects"],
        {
            "kinds", "elements", "element_outcomes", "statuses", "stack_order",
            "record_schema",
        },
        "effect contract",
    )
    require_exact_list(effects["kinds"], EFFECT_KINDS, "effect kinds")
    require_exact_list(effects["elements"], ELEMENTS, "elements")
    require_exact_list(effects["element_outcomes"], ELEMENT_OUTCOMES,
                       "element outcomes")
    require_exact_list(effects["statuses"], STATUSES, "statuses")
    require_exact_list(effects["stack_order"], STACK_ORDER, "effect stack order")
    require(effects["record_schema"] == EFFECT_RECORD_SCHEMA,
            "effect record schema differs from the frozen contract")
    require(effects["record_schema"]["effect_list_limit"] ==
            actions["effect_budget_per_action"],
            "effect record limit differs from the action effect budget")

    magic = require_keys(
        document["magic"],
        {
            "spell_count", "legacy_prefix_count",
            "category_minimum_count", "category_counts",
            "record_fields", "negative_fixture_count", "field_effects",
            "field_input_action", "animation_source", "audio_source",
            "automatic_selection", "instant_execution_ticks",
            "ordinary_execution_ticks", "progress_persistence",
            "ability_browser",
        },
        "magic contract",
    )
    require(magic["spell_count"] == 32,
            "magic spell count differs from the frozen contract")
    require(
        magic["legacy_prefix_count"] == 24 and
        magic["category_minimum_count"] == 2 and
        magic["category_counts"] == MAGIC_CATEGORY_COUNTS,
        "magic category breadth differs from the frozen contract",
    )
    require_exact_list(magic["record_fields"], SPELL_RECORD_FIELDS,
                       "magic record fields")
    require(magic["negative_fixture_count"] == len(SPELL_RECORD_FIELDS),
            "magic negative fixture count differs")
    require_exact_list(magic["field_effects"], FIELD_SPELL_EFFECTS,
                       "magic field effects")
    require(magic["field_input_action"] == "context",
            "magic field input action differs")
    require(magic["animation_source"] == "authored-index",
            "magic animation source differs")
    require(magic["audio_source"] == "authored-cue",
            "magic audio source differs")
    require(
        magic["automatic_selection"] ==
        "highest-useful-ai-value-stable-index",
        "magic automatic selection policy differs",
    )
    require(magic["instant_execution_ticks"] == 1,
            "magic instant execution timing differs")
    require(magic["ordinary_execution_ticks"] == 4,
            "magic ordinary execution timing differs")
    require(
        magic["progress_persistence"] ==
        "save-v12-reserved-tail-extension",
        "magic progress persistence differs",
    )
    ability_browser = require_keys(
        magic["ability_browser"],
        {
            "sorts", "progress_direction", "filters",
            "filter_semantics", "fields", "source_codes", "navigation",
            "visible_rows", "empty_state", "cursor_encoding",
            "legacy_cursor_policy", "persistence", "pseudo_layout",
        },
        "ability browser contract",
    )
    require_exact_list(
        ability_browser["sorts"],
        ABILITY_BROWSER_SORTS,
        "ability browser sorts",
    )
    require(
        ability_browser["progress_direction"] ==
        "descending-learned-first",
        "ability browser progress ordering differs",
    )
    require_exact_list(
        ability_browser["filters"],
        ABILITY_BROWSER_FILTERS,
        "ability browser filters",
    )
    require(
        ability_browser["filter_semantics"] ==
        ABILITY_BROWSER_FILTER_SEMANTICS,
        "ability browser filter semantics differ",
    )
    require_exact_list(
        ability_browser["fields"],
        ABILITY_BROWSER_FIELDS,
        "ability browser fields",
    )
    require(
        ability_browser["source_codes"] ==
        ABILITY_BROWSER_SOURCE_CODES,
        "ability browser source codes differ",
    )
    require(
        ability_browser["navigation"] ==
        ABILITY_BROWSER_NAVIGATION,
        "ability browser navigation differs",
    )
    require(
        ability_browser["visible_rows"] == 4 and
        ability_browser["empty_state"] ==
            "explicit-no-matching-abilities" and
        ability_browser["cursor_encoding"] ==
            "append-compatible-filter-sort-strategy-page-spell" and
        ability_browser["legacy_cursor_policy"] ==
            "discovered-catalog-with-existing-strategy-page-spell" and
        ability_browser["persistence"] ==
            "save-v12-menu-spell-field",
        "ability browser presentation or persistence differs",
    )
    ability_pseudo = require_keys(
        ability_browser["pseudo_layout"],
        {"mode", "column_budget", "overflow", "audit"},
        "ability browser pseudo layout",
    )
    require(
        ability_pseudo == {
            "mode": "ascii-expanded",
            "column_budget": 47,
            "overflow": "wrapped-complete",
            "audit": "localization-test",
        },
        "ability browser pseudo layout differs",
    )
    if header_text is not None:
        require(
            parse_define(
                header_text, "FANTASY_SPELL_COUNT", r"([0-9]+)",
            ) == magic["spell_count"] and
            parse_define(
                header_text,
                "FANTASY_LEGACY_SPELL_COUNT", r"([0-9]+)",
            ) == magic["legacy_prefix_count"],
            "magic runtime spell constants differ",
        )
        require(
            parse_enum_value(
                header_text, "FANTASY_ABILITY_SORT_COUNT",
            ) == len(ABILITY_BROWSER_SORTS) and
            parse_enum_value(
                header_text, "FANTASY_ABILITY_FILTER_COUNT",
            ) == len(ABILITY_BROWSER_FILTERS) and
            "FANTASY_SPELL_SOURCE_PERMANENT" in header_text and
            "game_ability_browser_row(" in header_text,
            "ability browser runtime constants differ",
        )
    if source_text is not None:
        require(
            "game_menu_cycle_ability_sort(" in source_text and
            "game_menu_cycle_ability_filter(" in source_text and
            "game_localization_pseudo(" in source_text,
            "ability browser runtime or layout audit is absent",
        )
    if campaign is not None:
        spells = campaign.get("spells")
        require(isinstance(spells, list) and
                len(spells) == magic["spell_count"],
                "campaign spell count differs from the magic contract")
        for position, spell in enumerate(spells):
            require(
                isinstance(spell, dict) and
                set(spell) == set(magic["record_fields"]),
                f"campaign spell {position} fields differ from the magic contract",
            )
        require(
            sorted(spell["animation"] for spell in spells) ==
            list(range(magic["spell_count"])),
            "campaign spell animation indices differ from the magic contract",
        )
        require(
            all(0 <= spell["audio"] <= 15 for spell in spells),
            "campaign spell audio cues differ from the magic contract",
        )
        require(
            sorted({
                spell["effect"] for spell in spells
                if "field" in spell["flags"]
            }) == sorted(magic["field_effects"]),
            "campaign field spell effects differ from the magic contract",
        )
        category_counts = {
            category: sum(
                spell["category"] == category for spell in spells
            )
            for category in magic["category_counts"]
        }
        require(
            category_counts == magic["category_counts"] and
            all(
                count >= magic["category_minimum_count"]
                for count in category_counts.values()
            ),
            "campaign magic category breadth differs from the contract",
        )

    items_contract = require_keys(
        document["items"],
        {
            "count", "role_counts", "policy_counts", "use_surfaces",
            "stack_capacity", "commercial_count",
            "noncommercial_reward_count", "battle_recording",
            "persistence", "audit",
        },
        "item contract",
    )
    require(items_contract["count"] == 80,
            "item catalog count differs")
    require(items_contract["role_counts"] == ITEM_ROLE_COUNTS,
            "item role coverage differs")
    require(items_contract["policy_counts"] == ITEM_POLICY_COUNTS,
            "item policy coverage differs")
    require_exact_list(
        items_contract["use_surfaces"],
        ITEM_USE_SURFACES,
        "item use surfaces",
    )
    require(items_contract["stack_capacity"] == 99,
            "item stack capacity differs")
    require(items_contract["commercial_count"] == 71,
            "commercial item count differs")
    require(items_contract["noncommercial_reward_count"] == 9,
            "noncommercial item reward count differs")
    require(items_contract["battle_recording"] == "stable-item-index",
            "battle item recording policy differs")
    require(
        items_contract["persistence"] ==
        "save-v12-inventory-selection-and-action",
        "item persistence policy differs",
    )
    item_audit = require_keys(
        items_contract["audit"],
        {"runtime_mode", "render_mode"},
        "item audit",
    )
    require(
        item_audit == {
            "runtime_mode": "selftest",
            "render_mode": "inventory-render",
        },
        "item audit differs",
    )
    if campaign is not None:
        campaign_items = campaign.get("items")
        require(
            isinstance(campaign_items, list) and
            len(campaign_items) == items_contract["count"],
            "campaign item catalog count differs",
        )
        require(
            Counter(
                item.get("role")
                for item in campaign_items
                if isinstance(item, dict)
            ) == Counter(ITEM_ROLE_COUNTS),
            "campaign item role coverage differs",
        )
        require(
            Counter(
                item.get("policy")
                for item in campaign_items
                if isinstance(item, dict)
            ) == Counter(ITEM_POLICY_COUNTS),
            "campaign item policy coverage differs",
        )
        require(
            sorted({
                surface
                for item in campaign_items
                if isinstance(item, dict)
                for surface in item.get("uses", [])
                if isinstance(surface, str)
            }) == sorted(ITEM_USE_SURFACES),
            "campaign item use surfaces differ",
        )
        require(
            sum(
                isinstance(item, dict) and item.get("price", 0) > 0
                for item in campaign_items
            ) == items_contract["commercial_count"],
            "campaign commercial item count differs",
        )
        require(
            sum(
                isinstance(item, dict) and item.get("price") == 0
                for item in campaign_items
            ) == items_contract["noncommercial_reward_count"],
            "campaign noncommercial item count differs",
        )
    if header_text is not None:
        require(
            parse_define(
                header_text, "FANTASY_INVENTORY_COUNT", r"([0-9]+)"
            ) == items_contract["count"],
            "item runtime catalog capacity differs",
        )
    if source_text is not None:
        require(
            all(
                token in source_text
                for token in (
                    "game_open_inventory(",
                    "game_use_inventory_item(",
                    "game_battle_command_record(",
                    "game_battle_replay(",
                    "test_item_catalog_runtime(",
                )
            ),
            "item runtime or audit is absent",
        )

    events = require_keys(
        document["events"],
        {
            "condition_types", "state_inspection_types", "operation_types",
            "local_variable_count", "continuation_step_limit",
            "inspection_result", "state_round_trip",
            "suspension_boundaries", "transition_boundaries",
            "recovery_boundaries",
        },
        "event contract",
    )
    require_exact_list(
        events["condition_types"], EVENT_CONDITION_TYPES,
        "event condition types",
    )
    require_exact_list(
        events["state_inspection_types"], EVENT_STATE_INSPECTIONS,
        "event state inspection types",
    )
    require_exact_list(
        events["operation_types"], EVENT_OPERATION_TYPES,
        "event operation types",
    )
    require(events["local_variable_count"] == 4,
            "event local variable count differs")
    require(events["continuation_step_limit"] == 32,
            "event continuation step limit differs")
    require(
        events["inspection_result"] == "signed-integer-local-variable",
        "event inspection result contract differs",
    )
    require(
        events["state_round_trip"] == "version-12-event-continuation",
        "event state round-trip contract differs",
    )
    require_exact_list(
        events["suspension_boundaries"],
        EVENT_SUSPENSION_BOUNDARIES,
        "event suspension boundaries",
    )
    require_exact_list(
        events["transition_boundaries"],
        EVENT_TRANSITION_BOUNDARIES,
        "event transition boundaries",
    )
    require_exact_list(
        events["recovery_boundaries"],
        EVENT_RECOVERY_BOUNDARIES,
        "event recovery boundaries",
    )
    if campaign is not None:
        scripts = campaign.get("scripts")
        require(isinstance(scripts, list),
                "campaign event scripts are absent")
        instructions = [
            instruction
            for script in scripts
            if isinstance(script, dict)
            for part in ("program", "skip")
            for instruction in script.get(part, [])
            if isinstance(instruction, dict)
        ]
        require(
            {instruction.get("op") for instruction in instructions} ==
            set(events["operation_types"]),
            "campaign event operation coverage differs from the event contract",
        )
        require(
            {
                instruction.get("args", [None, None])[1]
                for instruction in instructions
                if instruction.get("op") == "inspect"
                and len(instruction.get("args", [])) >= 2
            } == set(events["state_inspection_types"]),
            "campaign event state inspection coverage differs from the "
            "event contract",
        )

    formations = require_keys(
        document["formations"],
        {
            "kinds", "initial_gauge_fractions", "base_escape_attempts",
            "escape_speed_margin", "stable_target_order",
        },
        "formation contract",
    )
    require_exact_list(formations["kinds"], FORMATION_KINDS,
                       "formation kinds")
    require(formations["initial_gauge_fractions"] == FORMATION_GAUGES,
            "formation gauge vectors differ from the frozen contract")
    require(formations["base_escape_attempts"] == FORMATION_ESCAPE,
            "formation escape vectors differ from the frozen contract")
    require(formations["escape_speed_margin"] == 8,
            "formation escape speed margin differs")
    require(formations["stable_target_order"] == "ascending-actor-id",
            "formation target order differs")

    objectives = require_keys(
        document["objectives"],
        {
            "kinds", "survive_progress_unit", "protect_failure",
            "scripted_trigger", "scan_sets_scripted_flag",
            "battle_end_priority",
        },
        "objective contract",
    )
    require_exact_list(objectives["kinds"], OBJECTIVE_KINDS,
                       "objective kinds")
    require(objectives["survive_progress_unit"] == "resolved-action",
            "survive objective unit differs")
    require(objectives["protect_failure"] == "checkpoint-defeat",
            "protect objective failure differs")
    require(objectives["scripted_trigger"] == "battle-flag" and
            objectives["scan_sets_scripted_flag"] is True,
            "scripted objective trigger differs")
    require_exact_list(
        objectives["battle_end_priority"],
        ["party-defeat", "protect-failure", "objective-victory"],
        "battle end priority",
    )

    special_sequences = require_keys(
        document["special_sequences"],
        {
            "kinds", "party_limit_range", "save_boundary",
            "scripted_results",
        },
        "special sequence contract",
    )
    require_exact_list(
        special_sequences["kinds"], SPECIAL_SEQUENCE_KINDS,
        "special sequence kinds",
    )
    require(
        special_sequences["party_limit_range"] == [1, 4],
        "special sequence party limit differs",
    )
    require(
        special_sequences["save_boundary"] ==
        "version-12-active-encounter",
        "special sequence save boundary differs",
    )
    require_exact_list(
        special_sequences["scripted_results"],
        ["victory", "checkpoint-defeat"],
        "special sequence scripted results",
    )

    battle_rewards = require_keys(
        document["battle_rewards"],
        {
            "domains", "enemy_credit", "active_rate_percent",
            "reserve_rate_percent", "knocked_out_policy", "guest_policy",
            "form_policy", "item_capacity", "suppressed_policy",
            "defeat_policy",
        },
        "battle reward contract",
    )
    require_exact_list(
        battle_rewards["domains"], BATTLE_REWARD_DOMAINS,
        "battle reward domains",
    )
    require(
        battle_rewards["enemy_credit"] == "defeated-only",
        "battle reward enemy-credit policy differs",
    )
    require(
        battle_rewards["active_rate_percent"] == 100 and
        battle_rewards["reserve_rate_percent"] == 50,
        "battle reward participation rates differ",
    )
    require(
        battle_rewards["knocked_out_policy"] ==
        "no-growth-revive-one-hp",
        "battle reward knocked-out policy differs",
    )
    require(
        battle_rewards["guest_policy"] == "no-persistent-growth",
        "battle reward guest policy differs",
    )
    require(
        battle_rewards["form_policy"] ==
        "base-roster-growth-persists",
        "battle reward form policy differs",
    )
    require(
        battle_rewards["item_capacity"] == 99,
        "battle reward item capacity differs",
    )
    require(
        battle_rewards["suppressed_policy"] == "no-battle-rewards",
        "battle reward suppression policy differs",
    )
    require(
        battle_rewards["defeat_policy"] ==
        "checkpoint-recall-minus-12-marks",
        "battle defeat policy differs",
    )

    explanations = require_keys(
        document["battle_explanations"],
        {
            "categories", "surfaces", "invalid_target_policy",
            "visibility_policy", "log_capacity", "current_encoding",
            "legacy_encoding", "audit",
        },
        "battle explanation contract",
    )
    require_exact_list(
        explanations["categories"],
        BATTLE_EXPLANATION_CATEGORIES,
        "battle explanation categories",
    )
    require_exact_list(
        explanations["surfaces"],
        BATTLE_EXPLANATION_SURFACES,
        "battle explanation surfaces",
    )
    require(
        explanations["invalid_target_policy"] ==
        "reject-before-commit-with-causal-message",
        "battle invalid-target explanation policy differs",
    )
    visibility = require_keys(
        explanations["visibility_policy"],
        {"element", "reflect", "counter", "unseen_reactions"},
        "battle explanation visibility policy",
    )
    require(
        visibility == {
            "element": "exact-after-scan",
            "reflect": "visible-condition",
            "counter": "observed-only",
            "unseen_reactions": "hidden",
        },
        "battle explanation visibility policy differs",
    )
    require(
        explanations["log_capacity"] == 16,
        "battle explanation log capacity differs",
    )
    current_encoding = require_keys(
        explanations["current_encoding"],
        {
            "marker_bit", "element_outcome_shift",
            "status_result_shift", "effect_flags_disjoint",
        },
        "current battle explanation encoding",
    )
    require(
        current_encoding == {
            "marker_bit": 31,
            "element_outcome_shift": 16,
            "status_result_shift": 28,
            "effect_flags_disjoint": True,
        },
        "current battle explanation encoding differs",
    )
    legacy_encoding = require_keys(
        explanations["legacy_encoding"],
        {"save_version", "element_outcome_shift", "readable"},
        "legacy battle explanation encoding",
    )
    require(
        legacy_encoding == {
            "save_version": 11,
            "element_outcome_shift": 8,
            "readable": True,
        },
        "legacy battle explanation encoding differs",
    )
    audit = require_keys(
        explanations["audit"],
        {
            "deterministic_categories", "result_summary_rates",
            "runtime_mode",
        },
        "battle explanation audit",
    )
    require(
        audit == {
            "deterministic_categories": 9,
            "result_summary_rates": [100, 50, 0],
            "runtime_mode": "battle-explanation-test",
        },
        "battle explanation audit differs",
    )

    dungeon = require_keys(
        document["dungeon_interactions"],
        {
            "kinds", "activation", "persistent_kinds",
            "door_collision", "hazard_hp_floor", "teleport_safety",
            "template_roles", "required_bindings",
            "minimum_authored_templates", "state_round_trip", "audit",
        },
        "dungeon interaction contract",
    )
    require_exact_list(
        dungeon["kinds"],
        DUNGEON_INTERACTION_KINDS,
        "dungeon interaction kinds",
    )
    require(
        dungeon["activation"] == DUNGEON_INTERACTION_ACTIVATION,
        "dungeon interaction activation differs",
    )
    require_exact_list(
        dungeon["persistent_kinds"],
        DUNGEON_PERSISTENT_KINDS,
        "persistent dungeon interaction kinds",
    )
    require(
        dungeon["door_collision"] ==
        "blocked-until-completion-flag",
        "dungeon door collision policy differs",
    )
    require(
        dungeon["hazard_hp_floor"] == 1,
        "dungeon hazard HP floor differs",
    )
    require(
        dungeon["teleport_safety"] == "same-zone-land",
        "dungeon teleport safety policy differs",
    )
    require_exact_list(
        dungeon["template_roles"],
        DUNGEON_INTERACTION_KINDS,
        "dungeon template roles",
    )
    require_exact_list(
        dungeon["required_bindings"],
        DUNGEON_REQUIRED_BINDINGS,
        "dungeon required bindings",
    )
    require(
        dungeon["minimum_authored_templates"] == 1,
        "dungeon authored-template minimum differs",
    )
    require(
        dungeon["state_round_trip"] ==
        "semantic-story-flags-save-v12",
        "dungeon state round-trip policy differs",
    )
    dungeon_audit = require_keys(
        dungeon["audit"],
        {"runtime_mode", "report_bytes", "interaction_count"},
        "dungeon interaction audit",
    )
    require(
        dungeon_audit == {
            "runtime_mode": "dungeon-kit-test",
            "report_bytes": 64,
            "interaction_count": 8,
        },
        "dungeon interaction audit differs",
    )
    if campaign is not None:
        interactions = campaign.get("map_interactions")
        templates = campaign.get("dungeon_templates")
        events_by_id = {
            event.get("id"): event
            for event in campaign.get("events", [])
            if isinstance(event, dict)
        }
        regions_by_id = {
            region.get("id"): region
            for region in campaign.get("encounter_regions", [])
            if isinstance(region, dict)
        }
        require(
            isinstance(interactions, list) and
            isinstance(templates, list),
            "campaign dungeon interaction records are absent",
        )
        require(
            len(templates) >= dungeon["minimum_authored_templates"],
            "campaign has too few authored dungeon templates",
        )
        interactions_by_id = {
            interaction.get("id"): interaction
            for interaction in interactions
            if isinstance(interaction, dict)
        }
        require(
            len(interactions_by_id) == len(interactions),
            "campaign dungeon interaction IDs are absent or duplicated",
        )
        require(
            set(
                interaction.get("kind")
                for interaction in interactions
                if isinstance(interaction, dict)
            ) == set(DUNGEON_INTERACTION_KINDS),
            "campaign dungeon interaction kind coverage differs",
        )
        for template in templates:
            require(
                isinstance(template, dict) and
                isinstance(template.get("roles"), dict) and
                list(template["roles"]) == DUNGEON_INTERACTION_KINDS,
                "campaign dungeon template roles differ",
            )
            for kind, interaction_id in template["roles"].items():
                interaction = interactions_by_id.get(interaction_id)
                require(
                    interaction is not None and
                    interaction.get("kind") == kind and
                    interaction.get("zone") == template.get("zone") and
                    template.get("world") in interaction.get("worlds", []),
                    "campaign dungeon template role binding differs",
                )
            require(
                template.get("encounter_region") in regions_by_id and
                template.get("scripted_battle") in events_by_id and
                template.get("checkpoint") in events_by_id and
                template.get("recovery") ==
                    template["roles"]["shortcut"],
                "campaign dungeon required binding differs",
            )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text,
                "FANTASY_MAP_INTERACTION_KIND_COUNT",
            ) == len(DUNGEON_INTERACTION_KINDS),
            "dungeon interaction runtime kind count differs",
        )

    town_services = require_keys(
        document["town_services"],
        {
            "roles", "minimum_authored_templates", "availability",
            "transactions", "protected_goods", "price_rounding",
            "equipment_preview", "regional_shop_inventories",
            "regional_shop_listings", "hub_world_coverage",
            "listing_partition", "hub_zones", "persistence", "audit",
        },
        "town service contract",
    )
    require_exact_list(
        town_services["roles"], TOWN_SERVICE_ROLES,
        "town service roles",
    )
    require(
        town_services["minimum_authored_templates"] == 1,
        "town authored-template minimum differs",
    )
    require(
        town_services["availability"] ==
        "world-mask-and-semantic-flags",
        "town service availability differs",
    )
    require(
        town_services["transactions"] ==
        "ordinary-goods-and-unequipped-gear",
        "town transaction policy differs",
    )
    require(
        town_services["protected_goods"] == "never-listed",
        "town protected-goods policy differs",
    )
    require(
        town_services["price_rounding"] ==
        "buy-ceil-sell-floor-minimum-one",
        "town price rounding differs",
    )
    require(
        town_services["equipment_preview"] ==
        "first-compatible-active-member-exact-deltas",
        "town equipment preview policy differs",
    )
    require(
        town_services["regional_shop_inventories"] == 30,
        "regional shop inventory count differs",
    )
    require(
        town_services["regional_shop_listings"] == 239,
        "regional shop listing count differs",
    )
    require(
        town_services["hub_world_coverage"] ==
        "one-reachable-shop-per-hub-world",
        "regional shop hub-world coverage differs",
    )
    require(
        town_services["listing_partition"] ==
        "unique-nonoverlapping-complete",
        "regional shop listing partition differs",
    )
    require_exact_list(
        town_services["hub_zones"], REGIONAL_SHOP_HUB_ZONES,
        "regional shop hub zones",
    )
    require(
        town_services["persistence"] ==
        "save-v12-shop-mode-and-cursor",
        "town service persistence differs",
    )
    town_audit = require_keys(
        town_services["audit"],
        {"runtime_mode", "report_bytes", "role_count", "shop_count"},
        "town service audit",
    )
    require(
        town_audit == {
            "runtime_mode": "town-service-test",
            "report_bytes": 144,
            "role_count": 5,
            "shop_count": 30,
        },
        "town service audit differs",
    )
    if campaign is not None:
        templates = campaign.get("town_templates")
        campaign_events = campaign.get("events")
        campaign_services = campaign.get("services")
        campaign_zones = campaign.get("zones")
        campaign_shop = campaign.get("shop")
        require(
            isinstance(templates, list) and
            isinstance(campaign_events, list) and
            isinstance(campaign_services, list) and
            isinstance(campaign_zones, list) and
            isinstance(campaign_shop, list),
            "campaign town service records are absent",
        )
        require(
            len(templates) >=
            town_services["minimum_authored_templates"],
            "campaign has too few authored town templates",
        )
        events_by_id = {
            event.get("id"): event
            for event in campaign_events
            if isinstance(event, dict)
        }
        zones_by_id = {
            zone.get("id"): zone
            for zone in campaign_zones
            if isinstance(zone, dict)
        }
        expected_event_kinds = {
            "shop": "shop",
            "inn": "save_point",
            "information": "service",
            "formation": "service",
            "checkpoint": "save_point",
        }
        require(
            any(
                service.get("kind") == "shop" and
                (
                    service.get("buy_percent") != 100 or
                    service.get("sell_percent") != 50
                )
                for service in campaign_services
                if isinstance(service, dict)
            ),
            "campaign lacks an authored regional price modifier",
        )
        shop_services = [
            (index, service)
            for index, service in enumerate(campaign_services)
            if isinstance(service, dict) and service.get("kind") == "shop"
        ]
        shop_events = [
            event
            for event in campaign_events
            if isinstance(event, dict) and event.get("kind") == "shop"
        ]
        require(
            len(shop_services) ==
            town_services["regional_shop_inventories"] and
            len(campaign_shop) ==
            town_services["regional_shop_listings"],
            "campaign regional shop scale differs",
        )
        shop_service_indexes = {index for index, _ in shop_services}
        shop_event_service_indexes = [
            event.get("arg") for event in shop_events
        ]
        require(
            all(
                isinstance(service_index, int) and
                not isinstance(service_index, bool)
                for service_index in shop_event_service_indexes
            ) and
            Counter(shop_event_service_indexes) == {
                service_index: 2
                for service_index in shop_service_indexes
            },
            "campaign regional shop event bindings differ",
        )
        shop_ranges: list[tuple[int, int]] = []
        listing_coverage: list[int] = []
        hub_world_coverage: set[tuple[str, str]] = set()
        for service_index, service in shop_services:
            start = service.get("shop_start")
            count = service.get("shop_count")
            service_worlds = service.get("worlds")
            bound_events = [
                event for event in shop_events
                if event.get("arg") == service_index
            ]
            require(
                isinstance(start, int) and not isinstance(start, bool) and
                isinstance(count, int) and not isinstance(count, bool) and
                count > 0 and 0 <= start <= len(campaign_shop) - count and
                isinstance(service_worlds, list) and
                len(service_worlds) == 1 and len(bound_events) == 2,
                "campaign regional shop range or binding differs",
            )
            hub_events = [
                event for event in bound_events
                if (
                    isinstance(event.get("zone"), int)
                    and not isinstance(event["zone"], bool)
                    and 0 <= event["zone"] < len(campaign_zones)
                    and (
                        "zone." +
                        campaign_zones[event["zone"]].get("id", "")
                    ) in REGIONAL_SHOP_HUB_ZONES
                )
            ]
            interior_events = [
                event for event in bound_events
                if (
                    isinstance(event.get("zone"), int)
                    and not isinstance(event["zone"], bool)
                    and 0 <= event["zone"] < len(campaign_zones)
                    and campaign_zones[event["zone"]].get("kind") ==
                        "minor-interior"
                )
            ]
            require(
                len(hub_events) == 1 and len(interior_events) == 1
                and all(
                    event.get("worlds") == service_worlds
                    for event in bound_events
                ),
                "campaign regional shop hub/interior binding differs",
            )
            event = hub_events[0]
            event_worlds = event.get("worlds")
            zone_index = event.get("zone")
            require(
                event_worlds == service_worlds and
                isinstance(zone_index, int) and
                not isinstance(zone_index, bool) and
                0 <= zone_index < len(campaign_zones),
                "campaign regional shop world binding differs",
            )
            zone = campaign_zones[zone_index]
            require(
                isinstance(zone, dict),
                "campaign regional shop hub binding differs",
            )
            zone_id = "zone." + zone.get("id", "")
            require(
                zone_id in REGIONAL_SHOP_HUB_ZONES,
                "campaign regional shop hub binding differs",
            )
            shop_ranges.append((start, count))
            listing_coverage.extend(range(start, start + count))
            hub_world_coverage.add((zone_id, event_worlds[0]))
        require(
            len(shop_ranges) == len(set(shop_ranges)) and
            sorted(listing_coverage) == list(range(len(campaign_shop))),
            "campaign regional shop listing partition differs",
        )
        expected_hub_world_coverage = {
            (zone_id, world)
            for zone_id in REGIONAL_SHOP_HUB_ZONES
            for world in (
                "world.crowned", "world.overprint", "world.manyroad"
            )
        }
        require(
            hub_world_coverage == expected_hub_world_coverage,
            "campaign regional shop hub-world coverage differs",
        )
        for service in campaign_services:
            require(
                isinstance(service, dict) and
                isinstance(service.get("requires"), list) and
                isinstance(service.get("forbids"), list) and
                isinstance(service.get("buy_percent"), int) and
                isinstance(service.get("sell_percent"), int),
                "campaign service availability or pricing is absent",
            )
        for template in templates:
            require(
                isinstance(template, dict) and
                template.get("id", "").startswith("town.") and
                template.get("zone") in zones_by_id and
                zones_by_id[template["zone"]].get("kind") in
                    {"town", "capital"} and
                isinstance(template.get("roles"), dict) and
                set(template["roles"]) == set(TOWN_SERVICE_ROLES),
                "campaign town template identity or roles differ",
            )
            for role, event_id in template["roles"].items():
                event = events_by_id.get(event_id)
                require(
                    isinstance(event, dict) and
                    event.get("kind") == expected_event_kinds[role] and
                    template.get("world") in event.get("worlds", []) and
                    isinstance(event.get("arg"), int) and
                    0 <= event["arg"] < len(campaign_services) and
                    campaign_services[event["arg"]].get("kind") == role and
                    set(
                        campaign_services[event["arg"]].get("requires", [])
                    ).issubset(event.get("requires", [])) and
                    set(
                        campaign_services[event["arg"]].get("forbids", [])
                    ).issubset(event.get("forbids", [])),
                    "campaign town service role binding differs",
                )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text, "FANTASY_TOWN_SERVICE_ROLE_COUNT"
            ) == len(TOWN_SERVICE_ROLES),
            "town service runtime role count differs",
        )
    if source_text is not None:
        require(
            "game_town_service_selftest" in source_text and
            "game_shop_sell" in source_text and
            "game_shop_listing_preview" in source_text and
            "test_regional_shop_network" in source_text and
            "FANTASY_SERVICE_COUNT != 41" in source_text and
            "FANTASY_SHOP_COUNT != 239" in source_text,
            "town service runtime audit or transaction path is absent",
        )

    encounter_kits = require_keys(
        document["encounter_kits"],
        {
            "roles", "formation_coverage", "required_bindings",
            "optional_path", "enemy_graphics",
            "minimum_authored_templates", "enemy_catalog_capacity",
            "region_formation_capacity", "persistence", "boss_catalog",
            "audit",
        },
        "encounter kit contract",
    )
    require_exact_list(
        encounter_kits["roles"],
        ENCOUNTER_KIT_ROLES,
        "encounter kit roles",
    )
    require_exact_list(
        encounter_kits["formation_coverage"],
        ENCOUNTER_KIT_FORMATIONS,
        "encounter kit formation coverage",
    )
    require_exact_list(
        encounter_kits["required_bindings"],
        ENCOUNTER_KIT_REQUIRED_BINDINGS,
        "encounter kit required bindings",
    )
    require(
        encounter_kits["optional_path"] ==
        "never-required-by-critical-events",
        "encounter kit optional path policy differs",
    )
    require(
        encounter_kits["enemy_graphics"] ==
        "explicit-packaged-atlas-row",
        "encounter kit enemy graphics policy differs",
    )
    require(
        encounter_kits["minimum_authored_templates"] == 1,
        "encounter kit authored-template minimum differs",
    )
    require(
        encounter_kits["enemy_catalog_capacity"] == 128,
        "encounter kit enemy catalog capacity differs",
    )
    require(
        encounter_kits["region_formation_capacity"] == 8,
        "encounter kit region formation capacity differs",
    )
    if header_text is not None:
        enemy_capacity = parse_define(
            header_text,
            "FANTASY_ENEMY_CATALOG_CAPACITY",
            r"([0-9]+)",
        )
        region_capacity = parse_define(
            header_text,
            "FANTASY_REGION_ENCOUNTER_CAPACITY",
            r"([0-9]+)",
        )
        bestiary_words = parse_define(
            header_text,
            "FANTASY_BESTIARY_WORDS",
            r"([0-9]+)",
        )
        require(
            enemy_capacity ==
            encounter_kits["enemy_catalog_capacity"],
            "runtime enemy catalog capacity differs",
        )
        require(
            region_capacity ==
            encounter_kits["region_formation_capacity"],
            "runtime region formation capacity differs",
        )
        require(
            bestiary_words * 32 >= enemy_capacity,
            "runtime bestiary cannot represent the enemy catalog",
        )
    require(
        encounter_kits["persistence"] ==
        "save-v12-mid-battle-event-continuation",
        "encounter kit persistence differs",
    )
    boss_catalog = require_keys(
        encounter_kits["boss_catalog"],
        {
            "count", "multipart_count", "append_only_start",
            "append_only_count", "objective", "escape", "binding",
            "persistence", "runtime_mode", "report_bytes",
        },
        "boss catalog contract",
    )
    require(
        boss_catalog == {
            "count": 24,
            "multipart_count": 23,
            "append_only_start": 160,
            "append_only_count": 7,
            "objective": "defeat-all",
            "escape": "locked",
            "binding": "one-resumable-story-script-per-addition",
            "persistence": "save-v12",
            "runtime_mode": "boss-catalog-test",
            "report_bytes": 128,
        },
        "boss catalog contract differs",
    )
    encounter_audit = require_keys(
        encounter_kits["audit"],
        {"runtime_mode", "report_bytes", "role_count"},
        "encounter kit audit",
    )
    require(
        encounter_audit == {
            "runtime_mode": "encounter-kit-test",
            "report_bytes": 128,
            "role_count": 5,
        },
        "encounter kit audit differs",
    )
    if campaign is not None:
        templates = campaign.get("encounter_templates")
        campaign_events = campaign.get("events")
        campaign_encounters = campaign.get("encounters")
        campaign_regions = campaign.get("encounter_regions")
        campaign_zones = campaign.get("zones")
        campaign_scripts = campaign.get("scripts")
        campaign_enemies = campaign.get("enemies")
        require(
            isinstance(templates, list) and
            isinstance(campaign_events, list) and
            isinstance(campaign_encounters, list) and
            isinstance(campaign_regions, list) and
            isinstance(campaign_zones, list) and
            isinstance(campaign_scripts, list) and
            isinstance(campaign_enemies, list),
            "campaign encounter kit records are absent",
        )
        require(
            len(campaign_enemies) <=
            encounter_kits["enemy_catalog_capacity"],
            "campaign exceeds the enemy catalog capacity",
        )
        transform_enemies = {
            index
            for index, enemy in enumerate(campaign_enemies)
            if (
                isinstance(enemy, dict) and
                "transform" in enemy.get("traits", [])
            )
        }
        boss_encounters = [
            encounter
            for encounter in campaign_encounters
            if (
                isinstance(encounter, dict) and
                encounter.get("boss") == 1
            )
        ]
        multipart_bosses = [
            encounter
            for encounter in boss_encounters
            if (
                len(encounter.get("enemies", [])) > 1 or
                any(
                    enemy in transform_enemies
                    for enemy in encounter.get("enemies", [])
                )
            )
        ]
        require(
            len(boss_encounters) == boss_catalog["count"] and
            len(multipart_bosses) == boss_catalog["multipart_count"] and
            len(campaign_encounters) ==
                boss_catalog["append_only_start"] +
                boss_catalog["append_only_count"] and
            all(
                encounter.get("boss") == 1 and
                encounter.get("escape") == boss_catalog["escape"] and
                isinstance(encounter.get("objective"), dict) and
                encounter["objective"].get("kind") ==
                    boss_catalog["objective"]
                for encounter in campaign_encounters[
                    boss_catalog["append_only_start"]:
                ]
            ),
            "campaign boss catalog differs",
        )
        require(
            all(
                isinstance(region, dict) and
                isinstance(region.get("encounters"), list) and
                len(region["encounters"]) <=
                    encounter_kits["region_formation_capacity"]
                for region in campaign_regions
            ),
            "campaign exceeds the region formation capacity",
        )
        require(
            len(templates) >=
            encounter_kits["minimum_authored_templates"],
            "campaign has too few authored encounter templates",
        )
        events_by_id = {
            event.get("id"): event
            for event in campaign_events
            if isinstance(event, dict)
        }
        regions_by_id = {
            region.get("id"): region
            for region in campaign_regions
            if isinstance(region, dict)
        }
        scripts_by_id = {
            script.get("id"): script
            for script in campaign_scripts
            if isinstance(script, dict)
        }
        zones_by_id = {
            zone.get("id"): index
            for index, zone in enumerate(campaign_zones)
            if isinstance(zone, dict)
        }
        require(
            all(
                isinstance(enemy, dict) and
                isinstance(enemy.get("sprite"), int) and
                not isinstance(enemy.get("sprite"), bool) and
                0 <= enemy["sprite"] < 100
                for enemy in campaign_enemies
            ) and
            {enemy["sprite"] for enemy in campaign_enemies} ==
                set(range(100)),
            "campaign enemy packaged-atlas mappings differ",
        )
        expected_formations = dict(
            zip(ENCOUNTER_KIT_ROLES, ENCOUNTER_KIT_FORMATIONS)
        )
        for template in templates:
            require(
                isinstance(template, dict) and
                template.get("id", "").startswith("encounter.") and
                template.get("zone") in zones_by_id and
                template.get("world") in WORLD_TRANSFORM_STATES and
                isinstance(template.get("roles"), dict) and
                list(template["roles"]) == ENCOUNTER_KIT_ROLES,
                "campaign encounter template identity or roles differ",
            )
            zone = zones_by_id[template["zone"]]
            role_encounters = template["roles"]
            require(
                len(set(role_encounters.values())) ==
                len(ENCOUNTER_KIT_ROLES),
                "campaign encounter template roles overlap",
            )
            for role, encounter_index in role_encounters.items():
                require(
                    isinstance(encounter_index, int) and
                    not isinstance(encounter_index, bool) and
                    0 <= encounter_index < len(campaign_encounters),
                    "campaign encounter template role index differs",
                )
                encounter = campaign_encounters[encounter_index]
                require(
                    isinstance(encounter, dict) and
                    encounter.get("zone") == zone and
                    encounter.get("formation") ==
                        expected_formations[role] and
                    encounter.get("boss") ==
                        (1 if role == "boss" else 0),
                    "campaign encounter template role binding differs",
                )
            region = regions_by_id.get(
                template.get("encounter_region")
            )
            require(
                isinstance(region, dict) and
                region.get("zone") == zone and
                template.get("world") in region.get("worlds", []) and
                region.get("encounters", [])[
                    :len(ENCOUNTER_KIT_ROLES) - 1
                ] == [
                    role_encounters[role]
                    for role in ENCOUNTER_KIT_ROLES[:-1]
                ],
                "campaign encounter kit region binding differs",
            )
            clue = events_by_id.get(template.get("clue"))
            scripted_battle = events_by_id.get(
                template.get("scripted_battle")
            )
            checkpoint = events_by_id.get(template.get("checkpoint"))
            require(
                isinstance(clue, dict) and
                clue.get("zone") == zone and
                template.get("world") in clue.get("worlds", []) and
                clue.get("kind") == "dialogue" and
                clue.get("flag") == template.get("clue_flag"),
                "campaign encounter kit clue binding differs",
            )
            require(
                isinstance(scripted_battle, dict) and
                scripted_battle.get("zone") == zone and
                template.get("world") in
                    scripted_battle.get("worlds", []) and
                scripted_battle.get("kind") == "script" and
                scripted_battle.get("flag") ==
                    template.get("boss_flag") and
                template.get("clue_flag") in
                    scripted_battle.get("requires", []),
                "campaign encounter kit scripted-boss binding differs",
            )
            script = scripts_by_id.get(
                scripted_battle.get("script")
                if isinstance(scripted_battle, dict) else None
            )
            require(
                isinstance(script, dict) and
                {
                    instruction.get("args", [None])[0]
                    for instruction in script.get("program", [])
                    if (
                        isinstance(instruction, dict) and
                        instruction.get("op") == "battle"
                    )
                } == {role_encounters["boss"]} and
                any(
                    isinstance(instruction, dict) and
                    instruction.get("op") == "flag" and
                    instruction.get("args") ==
                        [0, template.get("boss_flag"), 0]
                    for instruction in
                        script.get("program", []) +
                        script.get("skip", [])
                ),
                "campaign encounter kit scripted-boss result differs",
            )
            require(
                isinstance(checkpoint, dict) and
                checkpoint.get("zone") == zone and
                template.get("world") in
                    checkpoint.get("worlds", []) and
                checkpoint.get("kind") == "save_point",
                "campaign encounter kit checkpoint binding differs",
            )
            role_events = {
                template.get("clue"),
                template.get("scripted_battle"),
                template.get("checkpoint"),
            }
            require(
                not any(
                    template.get("boss_flag") in
                        event.get("requires", [])
                    for event in campaign_events
                    if (
                        isinstance(event, dict) and
                        event.get("id") not in role_events
                    )
                ),
                "campaign encounter kit optional path differs",
            )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text,
                "FANTASY_ENCOUNTER_TEMPLATE_ROLE_COUNT",
            ) == len(ENCOUNTER_KIT_ROLES) and
            parse_enum_value(
                header_text,
                "FANTASY_ENEMY_SPRITE_ROW_COUNT",
            ) == 100,
            "encounter kit runtime role or sprite count differs",
        )
    if source_text is not None:
        require(
            "game_encounter_kit_selftest(" in source_text and
            "game_boss_catalog_selftest(" in source_text and
            "game_enemy_sprite(" in source_text and
            "enemy_learning_mask(" in source_text,
            "encounter kit runtime audit or enemy mapping is absent",
        )

    character_stories = require_keys(
        document["character_stories"],
        {
            "count", "member_scope", "world", "prerequisite",
            "dialogue_steps", "choice_policy", "reward", "art_count",
            "art_behavior", "art_unlock", "optional_path", "skip",
            "persistence", "audit",
        },
        "character story contract",
    )
    require(
        character_stories["count"] == 12,
        "character story count must be 12",
    )
    require(
        character_stories["member_scope"] ==
        "all-permanent-roster-members",
        "character story member scope differs",
    )
    require(
        character_stories["world"] == "world.manyroad" and
        character_stories["prerequisite"] ==
        "story.pale-orchard-reunion",
        "character story world or prerequisite differs",
    )
    require(
        character_stories["dialogue_steps"] == 5 and
        character_stories["choice_policy"] ==
        "two-responses-shared-postcondition",
        "character story dialogue contract differs",
    )
    require(
        character_stories["reward"] ==
        "member-bound-secondary-signature-art" and
        character_stories["art_count"] == character_stories["count"] and
        character_stories["art_behavior"] == "direct" and
        character_stories["art_unlock"] == "completion-flag",
        "character story art contract differs",
    )
    require(
        character_stories["optional_path"] ==
        "never-required-by-critical-events" and
        character_stories["skip"] == "completion-flag-only",
        "character story optional or skip policy differs",
    )
    require(
        character_stories["persistence"] ==
        "save-v12-choice-and-art-continuation",
        "character story persistence differs",
    )
    story_audit = require_keys(
        character_stories["audit"],
        {
            "runtime_mode", "report_bytes",
            "art_lock_boundary", "art_execution",
        },
        "character story audit",
    )
    require(
        story_audit == {
            "runtime_mode": "character-story-test",
            "report_bytes": 64,
            "art_lock_boundary": "pre-completion-rejected",
            "art_execution": "all-secondary-arts",
        },
        "character story audit differs",
    )
    if campaign is not None:
        story_records = campaign.get("character_stories")
        campaign_roster = campaign.get("roster")
        campaign_events = campaign.get("events")
        campaign_scripts = campaign.get("scripts")
        campaign_commands = campaign.get("commands")
        require(
            isinstance(story_records, list) and
            isinstance(campaign_roster, list) and
            isinstance(campaign_events, list) and
            isinstance(campaign_scripts, list) and
            isinstance(campaign_commands, list) and
            len(story_records) == character_stories["count"],
            "campaign character story records are absent",
        )
        events_by_id = {
            event.get("id"): event
            for event in campaign_events
            if isinstance(event, dict)
        }
        scripts_by_id = {
            script.get("id"): script
            for script in campaign_scripts
            if isinstance(script, dict)
        }
        story_event_ids = {
            record.get("event")
            for record in story_records
            if isinstance(record, dict)
        }
        completion_flags = {
            record.get("completion")
            for record in story_records
            if isinstance(record, dict)
        }
        story_arts = {
            record.get("art")
            for record in story_records
            if isinstance(record, dict)
        }
        commands_by_id = {
            command.get("id"): command
            for command in campaign_commands
            if isinstance(command, dict)
        }
        require(
            len(story_event_ids) == character_stories["count"] and
            len(completion_flags) == character_stories["count"] and
            len(story_arts) == character_stories["art_count"],
            "campaign character story bindings overlap",
        )
        for index, record in enumerate(story_records):
            require(
                isinstance(record, dict) and
                set(record) == {
                    "id", "member", "event", "completion", "art"
                } and
                record.get("id", "").startswith("sidequest.") and
                record.get("member") ==
                    campaign_roster[index].get("id"),
                "campaign character story identity differs",
            )
            art = commands_by_id.get(record["art"])
            require(
                isinstance(art, dict) and
                art.get("behavior") == character_stories["art_behavior"] and
                art.get("granted_spell") is None and
                campaign_roster[index].get("commands", [])[-1:] ==
                    [record["art"]] and
                len(campaign_roster[index].get("commands", [])) == 2,
                "campaign character story art binding differs",
            )
            event = events_by_id.get(record["event"])
            require(
                isinstance(event, dict) and
                event.get("kind") == "script" and
                event.get("worlds") == [character_stories["world"]] and
                event.get("flag") == record["completion"] and
                character_stories["prerequisite"] in
                    event.get("requires", []),
                "campaign character story event binding differs",
            )
            script = scripts_by_id.get(event.get("script"))
            program = script.get("program") if isinstance(script, dict) else None
            require(
                isinstance(program, list) and
                [
                    instruction.get("op")
                    for instruction in program
                    if isinstance(instruction, dict)
                ] == CHARACTER_STORY_PROGRAM and
                program[2].get("args") == [0, 0, 1] and
                program[3].get("args") == [0, 0, 6] and
                program[5].get("args") == [1, 0, 7] and
                script.get("skip") == [
                    {"op": "end", "args": [0, 0, 0], "text": ""}
                ],
                "campaign character story program differs",
            )
        require(
            not any(
                (
                    set(event.get("requires", [])) |
                    set(event.get("forbids", []))
                ) & completion_flags
                for event in campaign_events
                if (
                    isinstance(event, dict) and
                    event.get("id") not in story_event_ids
                )
            ),
            "campaign character stories gate a non-story event",
        )
    if header_text is not None:
        require(
            parse_define(
                header_text,
                "FANTASY_PERMANENT_ROSTER_COUNT",
                r"([0-9]+)",
            ) == character_stories["count"],
            "character story runtime roster count differs",
        )
    if source_text is not None:
        require(
            "game_character_story_selftest(" in source_text and
            "story->art_command" in source_text,
            "character story or art runtime audit is absent",
        )

    optional_world = require_keys(
        document["optional_world"],
        {
            "field_guide_leads", "recruitment_clue", "recruitments",
            "dungeons", "bosses", "secrets", "civic_quests",
            "civic_consequence", "character_story_count",
            "state_flag_count", "critical_path", "persistence", "audit",
        },
        "optional world contract",
    )
    require_exact_list(
        optional_world["field_guide_leads"],
        OPTIONAL_WORLD_LEADS,
        "optional world Field Guide leads",
    )
    require(
        optional_world["recruitment_clue"] == "event.missing-names",
        "optional world recruitment clue differs",
    )
    require_exact_list(
        optional_world["recruitments"],
        OPTIONAL_WORLD_RECRUITMENTS,
        "optional world recruitments",
    )
    require_exact_list(
        optional_world["dungeons"],
        OPTIONAL_WORLD_DUNGEONS,
        "optional world dungeons",
    )
    require_exact_list(
        optional_world["bosses"],
        OPTIONAL_WORLD_BOSSES,
        "optional world bosses",
    )
    require_exact_list(
        optional_world["secrets"],
        OPTIONAL_WORLD_SECRETS,
        "optional world secrets",
    )
    require_exact_list(
        optional_world["civic_quests"],
        OPTIONAL_WORLD_CIVIC_QUESTS,
        "optional world civic quests",
    )
    require(
        optional_world["civic_consequence"] ==
        "event.ten-covenant-federation",
        "optional world civic consequence differs",
    )
    require(
        optional_world["character_story_count"] == 12 and
        optional_world["state_flag_count"] == 40,
        "optional world story or state breadth differs",
    )
    require(
        optional_world["critical_path"] ==
        "no-optional-completion-required" and
        optional_world["persistence"] ==
        "save-v12-semantic-flags",
        "optional world independence or persistence differs",
    )
    optional_audit = require_keys(
        optional_world["audit"],
        {
            "runtime_mode", "report_bytes", "clue_count",
            "event_dependency_count", "interaction_dependency_count",
        },
        "optional world audit",
    )
    require(
        optional_audit == {
            "runtime_mode": "optional-world-test",
            "report_bytes": 128,
            "clue_count": 8,
            "event_dependency_count": 5,
            "interaction_dependency_count": 3,
        },
        "optional world audit differs",
    )
    if campaign is not None:
        campaign_events = campaign.get("events")
        campaign_interactions = campaign.get("map_interactions")
        campaign_dungeons = campaign.get("dungeon_templates")
        campaign_encounters = campaign.get("encounter_templates")
        campaign_stories = campaign.get("character_stories")
        campaign_scripts = campaign.get("scripts")
        campaign_flags = campaign.get("story_flags")
        campaign_guide = campaign.get("field_guide")
        require(
            isinstance(campaign_events, list) and
            isinstance(campaign_interactions, list) and
            isinstance(campaign_dungeons, list) and
            isinstance(campaign_encounters, list) and
            isinstance(campaign_stories, list) and
            isinstance(campaign_scripts, list) and
            isinstance(campaign_flags, list) and
            isinstance(campaign_guide, dict) and
            isinstance(campaign_guide.get("leads"), list),
            "campaign optional world records are absent",
        )
        events_by_id = {
            event.get("id"): event
            for event in campaign_events
            if isinstance(event, dict)
        }
        interactions_by_id = {
            interaction.get("id"): interaction
            for interaction in campaign_interactions
            if isinstance(interaction, dict)
        }
        dungeons_by_id = {
            dungeon.get("id"): dungeon
            for dungeon in campaign_dungeons
            if isinstance(dungeon, dict)
        }
        encounters_by_id = {
            encounter.get("id"): encounter
            for encounter in campaign_encounters
            if isinstance(encounter, dict)
        }
        scripts_by_id = {
            script.get("id"): script
            for script in campaign_scripts
            if isinstance(script, dict)
        }
        leads_by_id = {
            lead.get("id"): lead
            for lead in campaign_guide["leads"]
            if isinstance(lead, dict)
        }

        for lead_id, event_id in zip(
            OPTIONAL_WORLD_LEADS, OPTIONAL_WORLD_LEAD_EVENTS
        ):
            lead = leads_by_id.get(lead_id)
            require(
                isinstance(lead, dict) and
                lead.get("critical") is False and
                lead.get("event") == event_id,
                "campaign optional world clue binding differs",
            )

        clue = events_by_id.get(optional_world["recruitment_clue"])
        clue_script = scripts_by_id.get(
            clue.get("script") if isinstance(clue, dict) else None
        )
        clue_dialogue_actors = {
            instruction.get("args", [None])[0]
            for instruction in (
                clue_script.get("program", [])
                if isinstance(clue_script, dict)
                else []
            )
            if (
                isinstance(instruction, dict) and
                instruction.get("op") == "dialogue" and
                isinstance(instruction.get("args"), list) and
                instruction["args"]
            )
        }
        require(
            isinstance(clue, dict) and
            clue.get("kind") == "script" and
            clue.get("flag") == "story.missing-names-disclosed" and
            {5, 6}.issubset(clue_dialogue_actors),
            "campaign optional recruitment clue differs",
        )
        recruitment_flags: set[str] = set()
        for event_id, flag in zip(
            OPTIONAL_WORLD_RECRUITMENTS,
            ("recruit.ilex", "recruit.oru"),
        ):
            event = events_by_id.get(event_id)
            require(
                isinstance(event, dict) and
                event.get("kind") == "script" and
                event.get("flag") == flag and
                event.get("requires") == [
                    "story.missing-names-disclosed"
                ],
                "campaign optional recruitment binding differs",
            )
            recruitment_flags.add(flag)

        require(
            set(optional_world["dungeons"]).issubset(dungeons_by_id),
            "campaign optional dungeon binding differs",
        )
        boss_flags: set[str] = set()
        for event_id in OPTIONAL_WORLD_BOSSES:
            event = events_by_id.get(event_id)
            require(
                isinstance(event, dict) and
                event.get("kind") == "script" and
                isinstance(event.get("flag"), str),
                "campaign optional boss binding differs",
            )
            boss_flags.add(event["flag"])

        secret_flags: set[str] = set()
        for record_id in OPTIONAL_WORLD_SECRETS[:-1]:
            event = events_by_id.get(record_id)
            require(
                isinstance(event, dict) and
                event.get("kind") == "chest" and
                isinstance(event.get("flag"), str) and
                event["flag"] not in secret_flags,
                "campaign optional secret event differs",
            )
            secret_flags.add(event["flag"])
        hidden = interactions_by_id.get(OPTIONAL_WORLD_SECRETS[-1])
        require(
            isinstance(hidden, dict) and
            hidden.get("kind") == "hidden" and
            isinstance(hidden.get("flag"), str) and
            hidden["flag"] not in secret_flags,
            "campaign optional hidden discovery differs",
        )
        secret_flags.add(hidden["flag"])

        civic_flags: set[str] = set()
        for event_id in OPTIONAL_WORLD_CIVIC_QUESTS:
            event = events_by_id.get(event_id)
            require(
                isinstance(event, dict) and
                event.get("kind") in {"dialogue", "script"},
                "campaign optional civic quest differs",
            )
            if isinstance(event.get("flag"), str):
                civic_flags.add(event["flag"])
            if event.get("kind") == "script":
                script = scripts_by_id.get(event.get("script"))
                require(
                    isinstance(script, dict),
                    "campaign optional civic script is absent",
                )
                for branch in ("program", "skip"):
                    for instruction in script.get(branch, []):
                        if (
                            isinstance(instruction, dict) and
                            instruction.get("op") == "flag" and
                            isinstance(instruction.get("args"), list) and
                            len(instruction["args"]) == 3 and
                            isinstance(instruction["args"][1], str)
                        ):
                            civic_flags.add(instruction["args"][1])
        require(
            civic_flags == {
                "challenge.open-ledger-wager",
                "challenge.seedvault-guard",
                "challenge.gale-vigil",
                "covenant.bellweather",
                "covenant.emberstep",
                "covenant.orchard",
                "covenant.meridian",
            },
            "campaign optional civic completion flags differ",
        )
        consequence = events_by_id.get(
            optional_world["civic_consequence"]
        )
        require(
            isinstance(consequence, dict) and
            consequence.get("kind") == "cutscene" and
            consequence.get("flag") == "quoin.surrender-available" and
            len(consequence.get("requires", [])) == 10 and
            {
                "covenant.bellweather",
                "covenant.emberstep",
                "covenant.orchard",
                "covenant.meridian",
            }.issubset(consequence["requires"]),
            "campaign optional civic consequence differs",
        )

        glassfin = encounters_by_id.get("encounter.glassfin-shoals")
        rootglass = dungeons_by_id.get("dungeon.rootglass-relay")
        require(
            isinstance(glassfin, dict) and
            isinstance(rootglass, dict),
            "campaign optional encounter templates are absent",
        )
        optional_flags = set(recruitment_flags)
        optional_flags.update(boss_flags)
        optional_flags.update(secret_flags)
        optional_flags.update(civic_flags)
        optional_flags.update(
            {
                glassfin.get("clue_flag"),
                glassfin.get("boss_flag"),
                consequence.get("flag"),
                rootglass.get("boss_flag"),
            }
        )
        for interaction_id in rootglass.get("roles", {}).values():
            interaction = interactions_by_id.get(interaction_id)
            if (
                isinstance(interaction, dict) and
                isinstance(interaction.get("flag"), str)
            ):
                optional_flags.add(interaction["flag"])
        optional_flags.update(
            story.get("completion")
            for story in campaign_stories
            if (
                isinstance(story, dict) and
                isinstance(story.get("completion"), str)
            )
        )
        require(
            len(campaign_stories) ==
                optional_world["character_story_count"] and
            len(optional_flags) == optional_world["state_flag_count"] and
            optional_flags.issubset(set(campaign_flags)),
            "campaign optional world state breadth differs",
        )

        critical_leads = [
            lead
            for lead in campaign_guide["leads"]
            if (
                isinstance(lead, dict) and
                lead.get("critical") is True
            )
        ]
        require(
            not any(
                (
                    set(lead.get("requires", [])) |
                    set(lead.get("completes", []))
                ) & optional_flags
                for lead in critical_leads
            ),
            "campaign critical clues depend on optional completion",
        )
        dependent_events = {
            event.get("id")
            for event in campaign_events
            if (
                isinstance(event, dict) and
                (
                    set(event.get("requires", [])) |
                    set(event.get("forbids", []))
                ) & optional_flags
            )
        }
        dependent_interactions = {
            interaction.get("id")
            for interaction in campaign_interactions
            if (
                isinstance(interaction, dict) and
                (
                    set(interaction.get("requires", [])) |
                    set(interaction.get("forbids", []))
                ) & optional_flags
            )
        }
        require(
            dependent_events == OPTIONAL_WORLD_DEPENDENT_EVENTS and
            len(dependent_events) ==
                optional_audit["event_dependency_count"],
            "campaign optional event dependency inventory differs",
        )
        require(
            dependent_interactions ==
                OPTIONAL_WORLD_DEPENDENT_INTERACTIONS and
            len(dependent_interactions) ==
                optional_audit["interaction_dependency_count"],
            "campaign optional interaction dependency inventory differs",
        )
        branch_users: set[str] = set()
        event_by_script = {
            event.get("script"): event.get("id")
            for event in campaign_events
            if (
                isinstance(event, dict) and
                isinstance(event.get("script"), str)
            )
        }
        for script in campaign_scripts:
            if not isinstance(script, dict):
                continue
            for branch in ("program", "skip"):
                for instruction in script.get(branch, []):
                    if (
                        isinstance(instruction, dict) and
                        instruction.get("op") == "branch-flag" and
                        isinstance(instruction.get("args"), list) and
                        len(instruction["args"]) == 3 and
                        instruction["args"][1] in optional_flags
                    ):
                        branch_users.add(
                            event_by_script.get(script.get("id"), "")
                        )
        require(
            branch_users == {
                "event.open-ledger-wager",
                "event.last-atlas-confrontation",
            },
            "campaign optional branch inventory differs",
        )
    if header_text is not None:
        require(
            parse_define(
                header_text,
                "GAME_OPTIONAL_WORLD_REPORT_BYTES",
                r"([0-9]+)u",
            ) == optional_audit["report_bytes"],
            "optional world runtime report size differs",
        )
    if source_text is not None:
        require(
            all(
                token in source_text
                for token in (
                    "game_optional_world_selftest(",
                    "TEST_OPTIONAL_WORLD_CLUES",
                    "TEST_OPTIONAL_WORLD_CIVIC_EVENTS",
                    "TEST_OPTIONAL_WORLD_SECRET_EVENTS",
                    "test_optional_world_mask_intersects(",
                )
            ),
            "optional world runtime audit is absent",
        )

    air_travel = require_keys(
        document["air_travel"],
        {
            "vehicle", "selection_modes", "destination_count",
            "optional_event_count", "approach_marker", "landing_terrains",
            "transient_overlay", "settled_state_domains", "persistence",
            "audit",
        },
        "air travel contract",
    )
    require(
        air_travel["vehicle"] == "vehicle.starling-kite",
        "air travel vehicle differs",
    )
    require_exact_list(
        air_travel["selection_modes"],
        AIR_TRAVEL_SELECTION_MODES,
        "air travel selection modes",
    )
    require(
        air_travel["destination_count"] == 4,
        "air travel destination count differs",
    )
    require(
        air_travel["optional_event_count"] == 1,
        "air travel optional event count differs",
    )
    require(
        air_travel["approach_marker"] == "A" and
        air_travel["landing_terrains"] == ["land"],
        "air travel landing contract differs",
    )
    require(
        air_travel["transient_overlay"] == "not-serialized",
        "air travel overlay boundary differs",
    )
    require_exact_list(
        air_travel["settled_state_domains"],
        AIR_TRAVEL_SETTLED_DOMAINS,
        "air travel settled state domains",
    )
    require(
        air_travel["persistence"] == "save-v12-settled-state",
        "air travel persistence differs",
    )
    air_audit = require_keys(
        air_travel["audit"],
        {"runtime_mode", "report_bytes", "world_graph_required"},
        "air travel audit",
    )
    require(
        air_audit == {
            "runtime_mode": "air-travel-test",
            "report_bytes": 64,
            "world_graph_required": True,
        },
        "air travel audit differs",
    )
    if campaign is not None:
        destinations = campaign.get("air_destinations")
        zones = campaign.get("zones")
        require(
            isinstance(destinations, list) and
            len(destinations) == air_travel["destination_count"] and
            isinstance(zones, list),
            "campaign air destination count differs",
        )
        air_vehicles = {
            vehicle.get("id"): vehicle
            for vehicle in campaign.get("vehicles", [])
            if isinstance(vehicle, dict)
        }
        air_events = {
            event.get("id"): event
            for event in campaign.get("events", [])
            if isinstance(event, dict)
        }
        zone_indexes = {
            zone.get("id"): index
            for index, zone in enumerate(zones)
            if isinstance(zone, dict)
        }
        optional_events: set[str] = set()
        for destination in destinations:
            require(
                isinstance(destination, dict) and
                destination.get("vehicle") == air_travel["vehicle"] and
                destination.get("vehicle") in air_vehicles and
                destination.get("zone") in zone_indexes and
                destination.get("world") in WORLD_TRANSFORM_STATES and
                destination.get("world") in
                    air_vehicles[destination["vehicle"]].get("worlds", []),
                "campaign air destination binding differs",
            )
            zone_index = zone_indexes[destination["zone"]]
            world = destination["world"]
            world_index = WORLD_TRANSFORM_STATES.index(world)
            variants = zones[zone_index].get("variants")
            require(
                isinstance(variants, list) and
                len(variants) == len(WORLD_TRANSFORM_STATES) and
                isinstance(variants[world_index], dict) and
                isinstance(variants[world_index].get("rows"), list),
                "campaign air destination map differs",
            )
            rows = variants[world_index]["rows"]
            approach_x = destination.get("approach_x")
            approach_y = destination.get("approach_y")
            landing_x = destination.get("landing_x")
            landing_y = destination.get("landing_y")
            require(
                all(
                    isinstance(value, int) and not isinstance(value, bool)
                    for value in (
                        approach_x, approach_y, landing_x, landing_y,
                    )
                ) and
                0 <= approach_x < 20 and 0 <= landing_x < 20 and
                0 <= approach_y < 12 and 0 <= landing_y < 12 and
                len(rows) == 12 and
                rows[approach_y][approach_x] ==
                    air_travel["approach_marker"] and
                rows[landing_y][landing_x] not in "#~=^" and
                abs(approach_x - landing_x) +
                    abs(approach_y - landing_y) == 1,
                "campaign air landing binding differs",
            )
            event_id = destination.get("event")
            if event_id is not None:
                event = air_events.get(event_id)
                require(
                    event is not None and
                    event_id not in optional_events and
                    event.get("zone") == zone_index and
                    world in event.get("worlds", []),
                    "campaign optional air event binding differs",
                )
                optional_events.add(event_id)
        require(
            len(optional_events) == air_travel["optional_event_count"],
            "campaign optional air event count differs",
        )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text,
                "GAME_INPUT_OVERLAY_AIR_DESTINATIONS",
            ) == 3,
            "air destination runtime overlay differs",
        )

    party_information = require_keys(
        document["party_information"],
        {
            "pages", "lines_per_page", "navigation_action",
            "member_navigation", "detail_navigation",
            "spell_navigation_action", "field_cast_action",
            "information_fields", "derived_values", "derivation_policy",
            "equipment_effect_fields", "cursor_encoding",
            "legacy_cursor_policy", "persistence", "audit",
        },
        "party information contract",
    )
    require_exact_list(
        party_information["pages"],
        PARTY_INFORMATION_PAGES,
        "party information pages",
    )
    require(
        party_information["lines_per_page"] == 8,
        "party information line count differs",
    )
    require(
        party_information["navigation_action"] == "party" and
        party_information["member_navigation"] == "left-right" and
        party_information["detail_navigation"] == "up-down" and
        party_information["spell_navigation_action"] == "detail" and
        party_information["field_cast_action"] == "context",
        "party information semantic navigation differs",
    )
    require_exact_list(
        party_information["information_fields"],
        PARTY_INFORMATION_FIELDS,
        "party information fields",
    )
    require_exact_list(
        party_information["derived_values"],
        PARTY_INFORMATION_DERIVED_VALUES,
        "party information derived values",
    )
    require(
        party_information["derivation_policy"] ==
        "total-plus-base-summon-gear-form-style-and-cap",
        "party information derivation policy differs",
    )
    require_exact_list(
        party_information["equipment_effect_fields"],
        PARTY_INFORMATION_EQUIPMENT_FIELDS,
        "party information equipment fields",
    )
    require(
        party_information["cursor_encoding"] ==
        "append-compatible-filter-sort-strategy-page-spell"
        and party_information["legacy_cursor_policy"] ==
        "discovered-catalog-with-existing-strategy-page-spell" and
        party_information["persistence"] ==
        "save-v12-menu-spell-field",
        "party information save-compatible cursor contract differs",
    )
    party_audit = require_keys(
        party_information["audit"],
        {"runtime_mode", "report_bytes", "catalog_counts"},
        "party information audit",
    )
    require(
        party_audit["runtime_mode"] == "party-information-test" and
        party_audit["report_bytes"] == 96 and
        party_audit["catalog_counts"] == {
            "gear": 168,
            "spells": 32,
            "summons": 18,
            "signature_commands": 29,
        },
        "party information audit differs",
    )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text,
                "FANTASY_PARTY_INFORMATION_PAGE_COUNT",
            ) == len(PARTY_INFORMATION_PAGES) and
            parse_define(
                header_text,
                "GAME_PARTY_INFORMATION_REPORT_BYTES",
                r"([0-9]+)",
            ) == party_audit["report_bytes"],
            "party information runtime page count differs",
        )
    if source_text is not None:
        require(
            "game_party_information_line(" in source_text and
            "game_party_information_selftest(" in source_text and
            "game_ability_browser_count(" in source_text,
            "party information runtime presentation or audit is absent",
        )

    loadout = require_keys(
        document["loadout_management"],
        {
            "focuses", "operations", "sort_strategies",
            "inventory_quantity_model", "transactional_operations",
            "comparison_policy", "preset_policies", "dependency_order",
            "preserved_domains", "roster_scopes", "departure_policy",
            "cursor_encoding", "legacy_cursor_policy", "persistence",
            "audit",
        },
        "loadout management contract",
    )
    require_exact_list(
        loadout["focuses"], LOADOUT_FOCUSES,
        "loadout management focuses",
    )
    require_exact_list(
        loadout["operations"], LOADOUT_OPERATIONS,
        "loadout management operations",
    )
    require_exact_list(
        loadout["sort_strategies"], LOADOUT_STRATEGIES,
        "loadout management sort strategies",
    )
    require(
        loadout["inventory_quantity_model"] ==
        "total-owned-including-equipped",
        "loadout inventory quantity model differs",
    )
    require_exact_list(
        loadout["transactional_operations"],
        LOADOUT_TRANSACTIONAL_OPERATIONS,
        "loadout transactional operations",
    )
    require(
        loadout["comparison_policy"] ==
        "next-owned-compatible-exact-derived-delta",
        "loadout comparison policy differs",
    )
    require_exact_list(
        loadout["preset_policies"], LOADOUT_PRESET_POLICIES,
        "loadout preset policies",
    )
    require_exact_list(
        loadout["dependency_order"], LOADOUT_DEPENDENCY_ORDER,
        "loadout dependency order",
    )
    require_exact_list(
        loadout["preserved_domains"], LOADOUT_PRESERVED_DOMAINS,
        "loadout preserved domains",
    )
    require_exact_list(
        loadout["roster_scopes"], LOADOUT_ROSTER_SCOPES,
        "loadout roster scopes",
    )
    require(
        loadout["departure_policy"] ==
        "permanent-departure-releases-gear-without-changing-owned-counts",
        "loadout departure policy differs",
    )
    require(
        loadout["cursor_encoding"] ==
        "strategy-times-page-spell-span-plus-page-times-spell-count-plus-spell"
        and loadout["legacy_cursor_policy"] ==
        "catalog-with-existing-page-and-spell"
        and loadout["persistence"] ==
        "save-v12-existing-menu-and-formation-cursors",
        "loadout save-compatible cursor contract differs",
    )
    loadout_audit = require_keys(
        loadout["audit"],
        {"runtime_mode", "report_bytes", "property_cases"},
        "loadout management audit",
    )
    require(
        loadout_audit == {
            "runtime_mode": "loadout-safety-test",
            "report_bytes": 96,
            "property_cases": 384,
        },
        "loadout management audit differs",
    )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text, "FANTASY_LOADOUT_FOCUS_COUNT",
            ) == len(LOADOUT_FOCUSES) and
            parse_enum_value(
                header_text, "FANTASY_LOADOUT_STRATEGY_COUNT",
            ) == len(LOADOUT_STRATEGIES) and
            parse_define(
                header_text,
                "FANTASY_LOADOUT_PROPERTY_CASE_COUNT",
                r"([0-9]+)",
            ) == loadout_audit["property_cases"] and
            parse_define(
                header_text,
                "FANTASY_LOADOUT_SAFETY_REPORT_BYTES",
                r"([0-9]+)",
            ) == loadout_audit["report_bytes"],
            "loadout runtime constants differ",
        )
    if source_text is not None:
        require(
            all(
                token in source_text
                for token in (
                    "game_optimize_gear(",
                    "game_remove_all_gear(",
                    "game_gear_preview(",
                    "game_swap_loadouts(",
                    "game_apply_loadout_preset(",
                    "game_menu_cycle_loadout_strategy(",
                    "game_loadout_safety_selftest(",
                )
            ),
            "loadout management runtime or audit is absent",
        )

    settings = require_keys(
        document["settings"],
        {
            "menu_order", "presentation_modes", "flash_modes",
            "encounter_modes", "display_scale_modes", "color_cues",
            "battle_speed_values", "message_speed_values",
            "timing_assists", "memory_options", "audio_buses",
            "audio_levels_percent", "persistence", "legacy_default",
            "audit",
        },
        "settings contract",
    )
    require_exact_list(
        settings["menu_order"], SETTING_MENU_ORDER,
        "game settings menu order",
    )
    require_exact_list(
        settings["presentation_modes"], SETTING_PRESENTATION_MODES,
        "settings presentation modes",
    )
    require_exact_list(
        settings["flash_modes"], SETTING_FLASH_MODES,
        "settings flash modes",
    )
    require_exact_list(
        settings["encounter_modes"], SETTING_ENCOUNTER_MODES,
        "settings encounter modes",
    )
    require_exact_list(
        settings["display_scale_modes"], SETTING_DISPLAY_SCALE_MODES,
        "settings display-scale modes",
    )
    require_exact_list(
        settings["color_cues"], SETTING_COLOR_CUES,
        "settings color-independent cues",
    )
    require_exact_list(
        settings["battle_speed_values"], list(range(5)),
        "settings battle-speed values",
    )
    require_exact_list(
        settings["message_speed_values"], list(range(5)),
        "settings message-speed values",
    )
    require_exact_list(
        settings["timing_assists"], SETTING_TIMING_ASSISTS,
        "settings timing assists",
    )
    require_exact_list(
        settings["memory_options"], SETTING_MEMORY_OPTIONS,
        "settings memory options",
    )
    require_exact_list(
        settings["audio_buses"], SETTING_AUDIO_BUSES,
        "settings audio buses",
    )
    require_exact_list(
        settings["audio_levels_percent"], SETTING_AUDIO_LEVELS,
        "settings audio levels",
    )
    require(
        settings["persistence"] ==
        "save-v12-packed-existing-settings-word" and
        settings["legacy_default"] ==
        "zero-is-standard-auto-text-full-volume",
        "settings save-compatible defaults differ",
    )
    require(
        settings["audit"] == {
            "runtime_mode": "settings-test",
            "report_bytes": 96,
        },
        "settings audit differs",
    )
    if header_text is not None:
        require(
            parse_define(
                header_text, "GAME_SETTING_COUNT", r"([0-9]+)",
            ) == len(SETTING_MENU_ORDER) and
            parse_define(
                header_text, "GAME_SETTINGS_REPORT_BYTES", r"([0-9]+)",
            ) == settings["audit"]["report_bytes"],
            "settings runtime constants differ",
        )
    if source_text is not None:
        require(
            all(
                token in source_text
                for token in (
                    "game_setting_value(",
                    "game_open_settings(",
                    "game_adjust_setting(",
                    "presentation_settings << 16u",
                    "GAME_ENCOUNTERS_REDUCED",
                    "GAME_FLASH_REDUCED",
                )
            ),
            "settings runtime or save packing is absent",
        )

    audio = require_keys(
        document["audio_state"],
        {
            "states", "music_track_count", "routing", "loop_policy",
            "transition_policy", "ducking_buses", "transients_ms",
            "persistence", "audit",
        },
        "audio state contract",
    )
    require_exact_list(audio["states"], AUDIO_STATES, "audio states")
    require(
        audio["music_track_count"] == 8,
        "audio music track count differs",
    )
    require(
        audio["routing"] == AUDIO_ROUTING,
        "audio routing differs",
    )
    require(
        audio["loop_policy"] == "all-music-scenes" and
        audio["transition_policy"] == "scene-crossfade",
        "audio transition policy differs",
    )
    require_exact_list(
        audio["ducking_buses"], AUDIO_DUCKING_BUSES,
        "audio ducking buses",
    )
    require(
        audio["transients_ms"] == {
            "victory": 1250,
            "world-transformation": 1500,
        },
        "audio transient durations differ",
    )
    require(
        audio["persistence"] == "derived-from-save-v12-state",
        "audio persistence policy differs",
    )
    require(
        audio["audit"] == {
            "runtime_mode": "audio-state-test",
            "report_bytes": 64,
        },
        "audio state audit differs",
    )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text, "GAME_AUDIO_STATE_COUNT",
            ) == len(AUDIO_STATES),
            "audio runtime state count differs",
        )

    routes = require_keys(
        document["campaign_routes"],
        {
            "profiles", "world_states", "endings",
            "ordered_scenarios_per_profile",
            "ordered_mechanisms_per_profile",
            "save_roundtrips_per_profile", "execution", "convergence",
            "postgame", "persistence", "endgame_party_viability", "audit",
        },
        "campaign route contract",
    )
    require_exact_list(
        routes["profiles"], CAMPAIGN_ROUTE_PROFILES,
        "campaign route profiles",
    )
    require_exact_list(
        routes["world_states"], WORLD_TRANSFORM_STATES,
        "campaign route world states",
    )
    require_exact_list(
        routes["endings"], CAMPAIGN_ROUTE_ENDINGS,
        "campaign route endings",
    )
    require(
        routes["ordered_scenarios_per_profile"] == 3 and
        routes["ordered_mechanisms_per_profile"] == 3,
        "campaign route ordered sequence counts differ",
    )
    require(
        routes["save_roundtrips_per_profile"] == 5,
        "campaign route save count differs",
    )
    require(
        routes["execution"] == "authored-events-battles-and-cinematics" and
        routes["convergence"] ==
        "durable-story-state-and-single-ending" and
        routes["postgame"] == "explorable-manyroad" and
        routes["persistence"] == "byte-stable-save-v12",
        "campaign route execution policy differs",
    )
    require(
        routes["endgame_party_viability"] == {
            "roster_sizes": [10, 11, 12],
            "optional_recruits": ["roster.ilex", "roster.oru"],
            "availability_states": [
                "unrecruited", "unavailable", "injured",
            ],
            "party_size": {"minimum": 3, "maximum": 4},
            "profiles": 5,
            "distinct_final_parties": 5,
            "required_roles": [
                "physical", "magical", "recovery", "support",
            ],
            "battle": "authored-last-atlas-confrontation",
            "resolution": "runtime-atb-autopilot-no-hp-injection",
            "prebattle_persistence": "byte-stable-save-v12",
            "postgame":
                "available-roster-reunited-unavailable-state-preserved",
        },
        "campaign route endgame party viability differs",
    )
    require(
        routes["audit"] == {
            "runtime_mode": "campaign-route-test",
            "report_bytes": 256,
        },
        "campaign route audit differs",
    )
    if header_text is not None:
        require(
            parse_define(
                header_text,
                "GAME_CAMPAIGN_ROUTE_PROFILE_COUNT",
                r"([0-9]+)",
            ) == len(CAMPAIGN_ROUTE_PROFILES) and
            parse_define(
                header_text,
                "GAME_CAMPAIGN_ROUTE_SAVE_COUNT",
                r"([0-9]+)",
            ) == routes["save_roundtrips_per_profile"] and
            parse_define(
                header_text,
                "GAME_CAMPAIGN_ROUTE_REPORT_BYTES",
                r"([0-9]+)",
            ) == routes["audit"]["report_bytes"],
            "campaign route runtime constants differ",
        )
    if source_text is not None:
        require(
            all(
                token in source_text
                for token in (
                    "test_phase6_story_profile(",
                    "test_story_route_checkpoint(",
                    "test_prepare_finale_party(",
                    "test_finish_encounter_with_autopilot(",
                    "game_party_assign_flexible(",
                    "game_campaign_route_selftest(",
                )
            ),
            "campaign route runtime or audit is absent",
        )

    guide = require_keys(
        document["field_guide"],
        {
            "pages", "lead_count", "critical_lead_count",
            "optional_lead_count", "tutorial_count", "lead_visibility",
            "history_visibility", "nonlinear_groups",
            "bestiary_visibility", "tutorial_unlocks",
            "transient_overlay", "controller_navigation", "audit",
        },
        "Field Guide contract",
    )
    require_exact_list(
        guide["pages"], FIELD_GUIDE_PAGES, "Field Guide pages",
    )
    require(
        guide["lead_count"] == 45 and
        guide["critical_lead_count"] == 32 and
        guide["optional_lead_count"] == 13 and
        guide["critical_lead_count"] + guide["optional_lead_count"] ==
        guide["lead_count"] and
        guide["tutorial_count"] == 12,
        "Field Guide authored counts differ",
    )
    require(
        guide["lead_visibility"] ==
        "all-ready-requires-and-incomplete-completion-mask" and
        guide["history_visibility"] ==
        "completed-authored-route-records",
        "Field Guide route visibility differs",
    )
    require(
        guide["nonlinear_groups"] == FIELD_GUIDE_NONLINEAR_GROUPS,
        "Field Guide nonlinear groups differ",
    )
    require(
        guide["bestiary_visibility"] == {
            "unseen": "hidden",
            "seen": "name-only",
            "scanned": "stats-and-affinities",
        },
        "Field Guide bestiary privacy differs",
    )
    require_exact_list(
        guide["tutorial_unlocks"], FIELD_GUIDE_TUTORIAL_UNLOCKS,
        "Field Guide tutorial unlocks",
    )
    require(
        guide["transient_overlay"] == "not-serialized" and
        guide["controller_navigation"] == "dpad-pages-and-entries",
        "Field Guide interaction policy differs",
    )
    require(
        guide["audit"] == {
            "runtime_mode": "field-guide-test",
            "report_bytes": 128,
        },
        "Field Guide audit differs",
    )
    if campaign is not None:
        campaign_guide = campaign.get("field_guide")
        require(
            isinstance(campaign_guide, dict) and
            isinstance(campaign_guide.get("leads"), list) and
            isinstance(campaign_guide.get("tutorials"), list) and
            len(campaign_guide["leads"]) == guide["lead_count"] and
            sum(
                entry.get("critical") is True
                for entry in campaign_guide["leads"]
                if isinstance(entry, dict)
            ) == guide["critical_lead_count"] and
            len(campaign_guide["tutorials"]) == guide["tutorial_count"],
            "campaign Field Guide counts differ from the contract",
        )
    if header_text is not None:
        require(
            parse_enum_value(
                header_text, "GAME_FIELD_GUIDE_PAGE_COUNT",
            ) == len(FIELD_GUIDE_PAGES) and
            parse_enum_value(
                header_text, "GAME_INPUT_OVERLAY_FIELD_GUIDE",
            ) == 6 and
            parse_define(
                header_text,
                "GAME_FIELD_GUIDE_REPORT_BYTES",
                r"([0-9]+)",
            ) == guide["audit"]["report_bytes"] and
            parse_define(
                header_text, "GAME_SYSTEM_MENU_COUNT", r"([0-9]+)",
            ) == 9,
            "Field Guide runtime constants differ",
        )
    if source_text is not None:
        require(
            all(
                token in source_text
                for token in (
                    "game_field_guide_entry_count(",
                    "game_field_guide_entry_at(",
                    "game_open_field_guide(",
                    "game_move_field_guide(",
                    "game_field_guide_selftest(",
                    "FANTASY_FIELD_GUIDE_LEADS",
                    "FANTASY_FIELD_GUIDE_TUTORIALS",
                )
            ),
            "Field Guide runtime or audit is absent",
        )

    transformation = require_keys(
        document["world_transformation"],
        {
            "states", "domains", "zone_variant_count", "retained_domains",
            "migration_versions", "traversal_proof", "music_scene_count",
            "backdrop_count",
        },
        "world transformation contract",
    )
    require_exact_list(
        transformation["states"], WORLD_TRANSFORM_STATES,
        "world transformation states",
    )
    require_exact_list(
        transformation["domains"], WORLD_TRANSFORM_DOMAINS,
        "world transformation domains",
    )
    require(
        transformation["zone_variant_count"] == 291,
        "world transformation variant count differs",
    )
    require_exact_list(
        transformation["retained_domains"], WORLD_TRANSFORM_RETAINED,
        "world transformation retained domains",
    )
    require_exact_list(
        transformation["migration_versions"], WORLD_TRANSFORM_MIGRATIONS,
        "world transformation migration versions",
    )
    require(
        transformation["traversal_proof"] ==
        "authored-world-graph-plus-runtime-matrix",
        "world transformation traversal proof differs",
    )
    require(
        transformation["music_scene_count"] == 8,
        "world transformation music scene count differs",
    )
    require(
        transformation["backdrop_count"] == 60,
        "world transformation backdrop count differs",
    )
    if campaign is not None:
        worlds = campaign.get("world_states")
        zones = campaign.get("zones")
        services = campaign.get("services")
        require(
            isinstance(worlds, list) and
            [entry.get("id") for entry in worlds
             if isinstance(entry, dict)] == WORLD_TRANSFORM_STATES,
            "campaign world states differ from the transformation contract",
        )
        require(
            isinstance(zones, list) and len(zones) == 97 and
            sum(
                len(zone.get("variants", []))
                for zone in zones if isinstance(zone, dict)
            ) == transformation["zone_variant_count"],
            "campaign zone variants differ from the transformation contract",
        )
        require(
            isinstance(services, list),
            "campaign services are absent from the transformation contract",
        )
        domain_values: dict[str, list[object]] = {
            domain: [] for domain in transformation["domains"]
        }
        for world_index, world_id in enumerate(WORLD_TRANSFORM_STATES):
            variants = []
            for zone in zones:
                require(
                    isinstance(zone, dict) and
                    isinstance(zone.get("variants"), list) and
                    len(zone["variants"]) == len(WORLD_TRANSFORM_STATES),
                    "campaign world variant matrix is incomplete",
                )
                variant = zone["variants"][world_index]
                require(
                    isinstance(variant, dict) and
                    variant.get("world") == world_id,
                    "campaign world variant order differs",
                )
                variants.append(variant)
            domain_values["topology"].append(
                tuple(tuple(variant["rows"]) for variant in variants)
            )
            domain_values["settlements"].append(
                tuple(variant["name"] for variant in variants)
            )
            domain_values["encounters"].append(
                tuple(variant["encounter_region"] for variant in variants)
            )
            domain_values["services"].append(
                tuple(
                    service["id"]
                    for service in services
                    if world_id in service.get("worlds", [])
                )
            )
            domain_values["visuals"].append(
                (
                    worlds[world_index]["backdrop"],
                    tuple(variant["backdrop"] for variant in variants),
                )
            )
            domain_values["music"].append(
                (
                    worlds[world_index]["music"],
                    tuple(variant["music"] for variant in variants),
                )
            )
            require(
                all(
                    isinstance(variant["music"], int) and
                    0 <= variant["music"] <
                    transformation["music_scene_count"]
                    for variant in variants
                ),
                "campaign world music scene is outside the contract",
            )
            require(
                all(
                    isinstance(variant["backdrop"], int) and
                    0 <= variant["backdrop"] <
                    transformation["backdrop_count"]
                    for variant in variants
                ),
                "campaign world backdrop is outside the contract",
            )
        for domain, values in domain_values.items():
            require(
                len(set(values)) == len(WORLD_TRANSFORM_STATES),
                f"campaign transformed {domain} are not distinct",
            )

    performance = require_keys(
        document["performance"],
        {
            "runtime_mode", "report_bytes", "logical_framebuffer",
            "standard_framebuffer", "render_rates_hz", "schedule_ticks",
            "scheduled_frames", "scene_families", "capacity",
            "low_resource_settings", "budgets", "audit",
        },
        "performance contract",
    )
    require(
        performance["runtime_mode"] == "performance-test" and
        performance["report_bytes"] == 128,
        "performance runtime audit differs",
    )
    require_exact_list(
        performance["logical_framebuffer"], [480, 270],
        "performance logical framebuffer",
    )
    require_exact_list(
        performance["standard_framebuffer"], [960, 540],
        "performance standard framebuffer",
    )
    require_exact_list(
        performance["render_rates_hz"], PERFORMANCE_RENDER_RATES,
        "performance render rates",
    )
    require(
        performance["render_rates_hz"] ==
        document["clock"]["cadence_matrix"]["render_rates_hz"] and
        performance["schedule_ticks"] == 60 and
        performance["scheduled_frames"] ==
        sum(PERFORMANCE_RENDER_RATES),
        "performance render schedule differs",
    )
    require_exact_list(
        performance["scene_families"], PERFORMANCE_SCENE_FAMILIES,
        "performance scene families",
    )
    capacity = require_keys(
        performance["capacity"],
        {
            "party_actors", "enemy_actors", "event_actors",
            "effects_per_action", "battle_log_entries", "cinematics",
        },
        "performance capacity",
    )
    require(
        capacity == {
            "party_actors": 4,
            "enemy_actors": 3,
            "event_actors": 4,
            "effects_per_action": 64,
            "battle_log_entries": 16,
            "cinematics": 11,
        },
        "performance maximum-load capacity differs",
    )
    require(
        performance["low_resource_settings"] ==
        PERFORMANCE_LOW_RESOURCE_SETTINGS,
        "performance low-resource settings differ",
    )
    budgets = require_keys(
        performance["budgets"],
        {
            "graphics_bytes", "initialization_ns", "single_frame_ns",
            "total_audit_ns",
        },
        "performance budgets",
    )
    require(
        budgets == {
            "graphics_bytes": 134217728,
            "initialization_ns": 10000000000,
            "single_frame_ns": 2000000000,
            "total_audit_ns": 60000000000,
        },
        "performance budgets differ",
    )
    require(
        performance["audit"] == {
            "golden": "crc32",
            "render_state_access": "read-only",
            "rate_comparison": "canonical-save",
            "scene_count": 14,
        },
        "performance audit contract differs",
    )
    if campaign is not None:
        require(
            isinstance(campaign.get("encounters"), list) and
            any(
                isinstance(encounter, dict) and
                len(encounter.get("enemies", [])) ==
                capacity["enemy_actors"]
                for encounter in campaign["encounters"]
            ),
            "campaign lacks a maximum-actor performance encounter",
        )
    if header_text is not None:
        require(
            parse_define(
                header_text, "GAME_PERFORMANCE_REPORT_BYTES",
                r"([0-9]+)u",
            ) == performance["report_bytes"] and
            parse_define(
                header_text, "GAME_PERFORMANCE_LOW_WIDTH",
                r"([0-9]+)",
            ) == performance["logical_framebuffer"][0] and
            parse_define(
                header_text, "GAME_PERFORMANCE_LOW_HEIGHT",
                r"([0-9]+)",
            ) == performance["logical_framebuffer"][1] and
            parse_define(
                header_text, "GAME_PERFORMANCE_STANDARD_WIDTH",
                r"([0-9]+)",
            ) == performance["standard_framebuffer"][0] and
            parse_define(
                header_text, "GAME_PERFORMANCE_STANDARD_HEIGHT",
                r"([0-9]+)",
            ) == performance["standard_framebuffer"][1] and
            parse_define(
                header_text, "GAME_PERFORMANCE_SCHEDULE_TICKS",
                r"([0-9]+)",
            ) == performance["schedule_ticks"] and
            parse_define(
                header_text, "GAME_PERFORMANCE_FRAME_COUNT",
                r"([0-9]+)",
            ) == performance["scheduled_frames"] and
            parse_define(
                header_text, "GAME_PERFORMANCE_SCENE_COUNT",
                r"([0-9]+)",
            ) == performance["audit"]["scene_count"] and
            parse_define(
                header_text,
                "GAME_PERFORMANCE_GRAPHICS_BUDGET_BYTES",
                r"([0-9]+)u",
            ) == budgets["graphics_bytes"] and
            parse_define(
                header_text, "GAME_PERFORMANCE_INIT_BUDGET_NS",
                r"UINT64_C\(([0-9]+)\)",
            ) == budgets["initialization_ns"] and
            parse_define(
                header_text, "GAME_PERFORMANCE_FRAME_BUDGET_NS",
                r"UINT64_C\(([0-9]+)\)",
            ) == budgets["single_frame_ns"] and
            parse_define(
                header_text, "GAME_PERFORMANCE_TOTAL_BUDGET_NS",
                r"UINT64_C\(([0-9]+)\)",
            ) == budgets["total_audit_ns"],
            "performance runtime constants differ",
        )

    npc_presentation = require_keys(
        document["npc_presentation"],
        {
            "field_rows", "roster_form_rows", "reusable_rows",
            "named_speakers", "portrait_identities",
            "portrait_expressions", "field_pose_columns",
            "field_pose_labels", "field_cell", "battle_form_rows",
            "battle_pose_columns", "battle_pose_labels", "battle_cell",
            "foot_anchor", "sheets_separately_authored",
            "reusable_start_row", "named_start_row",
            "named_portrait_start_column", "selection",
        },
        "NPC presentation contract",
    )
    reusable_rows = require_keys(
        npc_presentation["reusable_rows"],
        {"civilian", "civic", "hostile"},
        "reusable NPC rows",
    )
    require(
        npc_presentation["field_rows"] == 68 and
        npc_presentation["roster_form_rows"] == 16 and
        reusable_rows == {
            "civilian": 24,
            "civic": 8,
            "hostile": 8,
        } and
        npc_presentation["named_speakers"] == 12 and
        npc_presentation["portrait_identities"] == 27 and
        npc_presentation["portrait_expressions"] == [
            "neutral", "concern", "resolve", "injured",
        ] and
        npc_presentation["field_pose_columns"] == 24 and
        npc_presentation["reusable_start_row"] == 16 and
        npc_presentation["named_start_row"] == 56 and
        npc_presentation["named_portrait_start_column"] == 15 and
        npc_presentation["selection"] ==
        "named-event-then-role-stable",
        "NPC presentation breadth differs from the frozen contract",
    )
    require(
        sum(reusable_rows.values()) == 40 and
        npc_presentation["reusable_start_row"] +
        sum(reusable_rows.values()) ==
        npc_presentation["named_start_row"] and
        npc_presentation["named_start_row"] +
        npc_presentation["named_speakers"] ==
        npc_presentation["field_rows"] and
        npc_presentation["named_portrait_start_column"] +
        npc_presentation["named_speakers"] ==
        npc_presentation["portrait_identities"],
        "NPC presentation row ranges are not contiguous",
    )
    field_pose_labels = npc_presentation["field_pose_labels"]
    battle_pose_labels = npc_presentation["battle_pose_labels"]
    require(
        isinstance(field_pose_labels, list) and
        len(field_pose_labels) == npc_presentation["field_pose_columns"] and
        len(set(field_pose_labels)) == len(field_pose_labels) and
        field_pose_labels[:4] == [
            "idle-down", "idle-left", "idle-right", "idle-up",
        ] and
        field_pose_labels[4:16] == [
            f"walk-{direction}-{frame}"
            for direction in ("down", "left", "right", "up")
            for frame in ("a", "b", "c")
        ] and
        {
            "turn-attention", "talk-gesture", "surprise", "kneel-hurt",
            "celebrate", "signature-work",
        }.issubset(set(field_pose_labels[16:])),
        "field pose vocabulary does not carry the spec 8.6 reads",
    )
    require(
        isinstance(battle_pose_labels, list) and
        battle_pose_labels == [
            "idle-a", "idle-b-ready", "step-lunge", "attack-contact",
            "cast-anticipation", "cast-release", "hit-recoil",
            "critical-low-hp", "defend-brace", "ko", "victory",
            "signature-command",
        ] and
        npc_presentation["battle_pose_columns"] == len(battle_pose_labels) and
        npc_presentation["battle_form_rows"] ==
        npc_presentation["roster_form_rows"],
        "battle pose vocabulary does not carry the spec 9.4 twelve poses",
    )
    require(
        npc_presentation["field_cell"] == [16, 24] and
        npc_presentation["battle_cell"] == [24, 32] and
        npc_presentation["foot_anchor"] == "bottom-center" and
        npc_presentation["sheets_separately_authored"] is True and
        set(field_pose_labels).isdisjoint(set(battle_pose_labels)),
        "field and battle sheets are not declared as separate authoring",
    )
    if campaign is not None:
        campaign_speakers = campaign.get("speakers")
        require(
            isinstance(campaign_speakers, list) and
            len(campaign_speakers) ==
            npc_presentation["named_speakers"] and
            [
                speaker.get("sprite")
                for speaker in campaign_speakers
                if isinstance(speaker, dict)
            ] == list(range(
                npc_presentation["named_start_row"],
                npc_presentation["field_rows"],
            )) and
            [
                speaker.get("portrait")
                for speaker in campaign_speakers
                if isinstance(speaker, dict)
            ] == list(range(
                npc_presentation["named_portrait_start_column"],
                npc_presentation["portrait_identities"],
            )),
            "campaign supporting cast differs from the NPC presentation "
            "contract",
        )
    if header_text is not None:
        require(
            parse_define(
                header_text, "GAME_FIELD_CHARACTER_ROW_COUNT",
                r"([0-9]+)",
            ) == npc_presentation["field_rows"] and
            parse_define(
                header_text, "GAME_FIELD_ROSTER_ROW_COUNT",
                r"([0-9]+)",
            ) == npc_presentation["roster_form_rows"] and
            parse_define(
                header_text, "GAME_FIELD_POSE_COLUMN_COUNT",
                r"([0-9]+)",
            ) == npc_presentation["field_pose_columns"] and
            parse_define(
                header_text, "GAME_FIELD_CELL_WIDTH", r"([0-9]+)",
            ) == npc_presentation["field_cell"][0] and
            parse_define(
                header_text, "GAME_FIELD_CELL_HEIGHT", r"([0-9]+)",
            ) == npc_presentation["field_cell"][1] and
            parse_define(
                header_text, "GAME_FIELD_FOOT_ANCHOR_Y", r"([0-9]+)",
            ) == npc_presentation["field_cell"][1] - 1 and
            parse_define(
                header_text, "GAME_BATTLE_POSE_COLUMN_COUNT", r"([0-9]+)",
            ) == npc_presentation["battle_pose_columns"] and
            parse_define(
                header_text, "GAME_BATTLE_CELL_WIDTH", r"([0-9]+)",
            ) == npc_presentation["battle_cell"][0] and
            parse_define(
                header_text, "GAME_BATTLE_CELL_HEIGHT", r"([0-9]+)",
            ) == npc_presentation["battle_cell"][1] and
            parse_define(
                header_text, "GAME_BATTLE_FOOT_ANCHOR_Y", r"([0-9]+)",
            ) == npc_presentation["battle_cell"][1] - 1 and
            parse_define(
                header_text, "GAME_REUSABLE_NPC_COUNT",
                r"([0-9]+)",
            ) == sum(reusable_rows.values()) and
            parse_define(
                header_text, "GAME_FIELD_NPC_ROW_START",
                r"([0-9]+)",
            ) == npc_presentation["reusable_start_row"] and
            parse_define(
                header_text, "GAME_FIELD_NPC_CIVILIAN_COUNT",
                r"([0-9]+)",
            ) == reusable_rows["civilian"] and
            parse_define(
                header_text, "GAME_FIELD_NPC_CIVIC_COUNT",
                r"([0-9]+)",
            ) == reusable_rows["civic"] and
            parse_define(
                header_text, "GAME_FIELD_NPC_HOSTILE_COUNT",
                r"([0-9]+)",
            ) == reusable_rows["hostile"] and
            parse_define(
                header_text, "GAME_FIELD_NAMED_ROW_START",
                r"([0-9]+)",
            ) == npc_presentation["named_start_row"] and
            parse_define(
                header_text, "GAME_NAMED_SPEAKER_COUNT",
                r"([0-9]+)",
            ) == npc_presentation["named_speakers"] and
            parse_define(
                header_text, "GAME_PORTRAIT_IDENTITY_COUNT",
                r"([0-9]+)",
            ) == npc_presentation["portrait_identities"] and
            parse_define(
                header_text, "GAME_PORTRAIT_NAMED_COLUMN_START",
                r"([0-9]+)",
            ) == npc_presentation["named_portrait_start_column"] and
            parse_define(
                header_text, "GAME_PORTRAIT_EXPRESSION_COUNT",
                r"([0-9]+)",
            ) == len(npc_presentation["portrait_expressions"]) and
            parse_define(
                header_text, "GAME_NPC_PRESENTATION_REPORT_BYTES",
                r"([0-9]+)",
            ) == 128,
            "NPC presentation runtime constants differ",
        )
    if source_text is not None:
        require(
            "game_field_npc_style" in source_text and
            "game_dialogue_speaker_npc" in source_text and
            "game_dialogue_portrait" in source_text and
            "game_npc_presentation_selftest" in source_text,
            "NPC presentation runtime selection is absent",
        )

    production = require_keys(
        document["production"],
        {
            "runtime_mode", "report_bytes", "writable_paths",
            "diagnostic_log", "crash_recovery", "soak", "platform",
            "qualification", "audit",
        },
        "production contract",
    )
    require(
        production["runtime_mode"] == "production-test" and
        production["report_bytes"] == 128,
        "production runtime audit differs",
    )
    require(
        production["writable_paths"] == {
            "resolution": ["xdg-data-home", "home-local-share"],
            "directory_mode": "0700",
            "file_mode": "0600",
            "linked_data_home": "trusted-target",
            "reject": [
                "relative-root", "untrusted-root", "symlinked-game-directory"
            ],
            "install_tree": "read-only",
        },
        "production writable-path contract differs",
    )
    require(
        production["diagnostic_log"] == {
            "schema_version": 1,
            "filename": "session.log",
            "capacity_bytes": 16384,
            "format": "ordered-event-status-lines",
            "rotation": "reset-with-marker",
            "timestamps": False,
            "free_text": False,
            "paths": False,
            "identity_fields": False,
        },
        "production diagnostic-log contract differs",
    )
    require_exact_list(
        production["crash_recovery"],
        [
            "abrupt-process-termination",
            "durable-current-save",
            "current-autosave-corruption",
            "recovery-fallback",
            "autosave-healing",
        ],
        "production crash-recovery steps",
    )
    require(
        production["soak"] == {
            "smoke_runtime_mode": "soak-test",
            "qualification_runtime_mode": "soak-qualification-test",
            "report_bytes": 128,
            "fixed_step_hz": 60,
            "ticks_per_logical_hour": 216000,
            "qualification_logical_hours": 24,
            "qualification_ticks": 5184000,
            "campaign_replays_per_hour": 1,
            "save_checkpoints_per_hour": 1,
            "wall_runner": "tools/run_soak.py",
            "wall_qualification_seconds": 43200,
        },
        "production soak contract differs",
    )
    require(
        production["platform"] == {
            "declared_target": "linux-x86_64",
            "package_root": "read-only",
            "user_data_root": "writable",
            "keyboard_walk": "automated",
            "controller_walk": "automated-synthetic",
            "physical_device_evidence_required": True,
        },
        "production platform contract differs",
    )
    require(
        production["qualification"] == {
            "wall_report_required": True,
            "physical_device_report_required": True,
            "checked_in_results": False,
        },
        "production external qualification contract differs",
    )
    require(
        production["audit"] == {
            "golden": "crc32",
            "fresh_install_layouts": 2,
            "path_rejections": 2,
            "package_runtime_modes": 2,
        },
        "production audit matrix differs",
    )
    require(
        production["soak"]["fixed_step_hz"] ==
        document["clock"]["fixed_step_hz"] and
        production["soak"]["qualification_ticks"] ==
        production["soak"]["ticks_per_logical_hour"] *
        production["soak"]["qualification_logical_hours"],
        "production soak timing differs from the fixed clock",
    )
    if header_text is not None:
        require(
            parse_define(
                header_text, "GAME_PRODUCTION_REPORT_BYTES",
                r"([0-9]+)u",
            ) == production["report_bytes"] and
            parse_define(
                header_text, "GAME_RUNTIME_LOG_SCHEMA_VERSION",
                r"([0-9]+)u",
            ) == production["diagnostic_log"]["schema_version"] and
            parse_define(
                header_text, "GAME_RUNTIME_LOG_CAPACITY",
                r"([0-9]+)u",
            ) == production["diagnostic_log"]["capacity_bytes"] and
            parse_define(
                header_text, "GAME_SOAK_REPORT_BYTES",
                r"([0-9]+)u",
            ) == production["soak"]["report_bytes"] and
            parse_define(
                header_text, "GAME_SOAK_TICKS_PER_HOUR",
                r"([0-9]+)u",
            ) == production["soak"]["ticks_per_logical_hour"] and
            parse_define(
                header_text, "GAME_SOAK_QUALIFICATION_HOURS",
                r"([0-9]+)u",
            ) == production["soak"]["qualification_logical_hours"],
            "production runtime constants differ",
        )

    stable = require_keys(
        document["stable_ids"],
        {"pattern", "collections", "legacy_index_bindings"},
        "stable ID contract",
    )
    require(stable["pattern"] == ID_PATTERN, "stable ID pattern differs")
    collections = stable["collections"]
    require(isinstance(collections, dict) and
            set(collections) == set(COLLECTION_COUNTS),
            "stable ID collections differ from the frozen contract")
    matcher = re.compile(ID_PATTERN)
    all_ids: list[str] = []
    for collection, count in COLLECTION_COUNTS.items():
        identifiers = collections[collection]
        require(isinstance(identifiers, list),
                f"{collection} IDs must be an array")
        require(len(identifiers) == count,
                f"{collection} IDs must contain exactly {count} entries")
        for identifier in identifiers:
            require(isinstance(identifier, str) and
                    matcher.fullmatch(identifier) is not None,
                    f"invalid stable ID in {collection}: {identifier!r}")
            require(
                collection == "story_flag" or
                identifier.startswith(f"{collection}."),
                    f"stable ID uses the wrong namespace: {identifier}")
        all_ids.extend(identifiers)
    require(len(all_ids) == len(set(all_ids)),
            "stable IDs must be globally unique")
    require(collections["effect"] ==
            [f"effect.{kind}" for kind in effects["kinds"]],
            "stable effect IDs differ from the effect vocabulary")
    require(stable["legacy_index_bindings"] == LEGACY_BINDINGS,
            "legacy index bindings differ from the frozen contract")
    for collection, count in LEGACY_BINDINGS.items():
        require(count <= len(collections[collection]),
                f"{collection} legacy binding exceeds its stable ID collection")
    if campaign is not None:
        validate_campaign_bindings(campaign, collections)

    save = require_keys(
        document["save"],
        {
            "version", "payload_bytes", "serialized_fields_bytes", "byte_order",
            "zero_reserved_bytes", "atomic_write_required",
            "slot_system",
            "legacy_payload_bytes", "stable_boundaries", "reserved_domains",
            "boundary_matrix",
        },
        "save contract",
    )
    require(save["version"] == 12, "current save version must be 12")
    require(save["payload_bytes"] == 8192,
            "current save payload must be 8192 bytes")
    require(save["serialized_fields_bytes"] == 4441,
            "serialized save fields must occupy 4441 bytes")
    require(save["byte_order"] == "little", "save byte order must be little")
    require(save["zero_reserved_bytes"] is True,
            "reserved save bytes must be zero")
    require(save["atomic_write_required"] is True,
            "save writes must remain atomic")
    require(
        save["slot_system"] == SAVE_SLOT_SYSTEM,
        "save slot system differs from the frozen contract",
    )
    require(save["legacy_payload_bytes"] ==
            {
                "1": 40, "2": 160, "3": 512, "4": 512,
                "5": 4096, "6": 4096, "7": 4096, "8": 4096,
                "9": 4096, "10": 4096, "11": 4096,
            },
            "legacy save sizes differ from the frozen contract")
    require_exact_list(save["stable_boundaries"], SAVE_BOUNDARIES,
                       "stable save boundaries")
    require_exact_list(save["reserved_domains"], SAVE_DOMAINS,
                       "reserved save domains")
    boundary_matrix = require_keys(
        save["boundary_matrix"],
        {
            "game_modes", "action_phases", "event_resume_modes",
            "round_trip", "continuation", "required_domains", "case_count",
        },
        "save boundary matrix",
    )
    require_exact_list(
        boundary_matrix["game_modes"], SAVE_GAME_MODES,
        "save boundary game modes",
    )
    require_exact_list(
        boundary_matrix["action_phases"], ACTION_PHASES,
        "save boundary action phases",
    )
    require_exact_list(
        boundary_matrix["event_resume_modes"], SAVE_EVENT_RESUME_MODES,
        "save boundary event resume modes",
    )
    require(
        boundary_matrix["round_trip"] ==
        "encode-decode-reencode-byte-identical",
        "save boundary round-trip policy differs",
    )
    require(
        boundary_matrix["continuation"] ==
        "source-and-restored-lockstep",
        "save boundary continuation policy differs",
    )
    require(
        boundary_matrix["required_domains"] == len(SAVE_DOMAINS),
        "save boundary domain count differs",
    )
    require(
        boundary_matrix["case_count"] == 20,
        "save boundary case count differs",
    )
    require(save["serialized_fields_bytes"] < save["payload_bytes"],
            "save envelope has no reserved expansion space")

    if header_text is not None:
        header_bytes = parse_define(header_text, "GAME_SAVE_BYTES", r"([0-9]+)u")
        require(header_bytes == save["payload_bytes"],
                "GAME_SAVE_BYTES differs from the save contract")
        manual_slots = parse_define(
            header_text, "GAME_MANUAL_SAVE_SLOT_COUNT", r"([0-9]+)"
        )
        save_entries = parse_define(
            header_text, "GAME_SAVE_ENTRY_COUNT", r"([0-9]+)"
        )
        require(
            manual_slots == save["slot_system"]["manual_slots"],
            "manual save slot count differs from the runtime constant",
        )
        require(
            save_entries == len(save["slot_system"]["entries"]),
            "save entry count differs from the runtime constant",
        )
        reaction_depth = parse_define(
            header_text, "FANTASY_REACTION_DEPTH_LIMIT", r"([0-9]+)"
        )
        effect_budget = parse_define(
            header_text, "FANTASY_EFFECT_BUDGET", r"([0-9]+)"
        )
        require(reaction_depth == actions["reaction_depth_limit"],
                "reaction depth differs from the runtime constant")
        require(effect_budget == actions["effect_budget_per_action"],
                "effect budget differs from the runtime constant")
        battle_log_capacity = parse_define(
            header_text, "FANTASY_BATTLE_LOG_CAPACITY", r"([0-9]+)"
        )
        current_outcome_shift = parse_define(
            header_text, "FANTASY_LOG_ELEMENT_OUTCOME_SHIFT", r"([0-9]+)u"
        )
        legacy_outcome_shift = parse_define(
            header_text,
            "FANTASY_LOG_LEGACY_ELEMENT_OUTCOME_SHIFT",
            r"([0-9]+)u",
        )
        status_result_shift = parse_define(
            header_text, "FANTASY_LOG_STATUS_RESULT_SHIFT", r"([0-9]+)u"
        )
        require(
            battle_log_capacity == explanations["log_capacity"],
            "battle log capacity differs from the explanation contract",
        )
        require(
            current_outcome_shift ==
            current_encoding["element_outcome_shift"],
            "current log outcome shift differs from the explanation contract",
        )
        require(
            legacy_outcome_shift ==
            legacy_encoding["element_outcome_shift"],
            "legacy log outcome shift differs from the explanation contract",
        )
        require(
            status_result_shift == current_encoding["status_result_shift"],
            "status-result shift differs from the explanation contract",
        )
        event_variable_count = parse_define(
            header_text, "FANTASY_EVENT_VARIABLE_COUNT", r"([0-9]+)"
        )
        event_operation_count = parse_enum_value(
            header_text, "FANTASY_EVENT_OP_COUNT"
        )
        event_state_count = parse_enum_value(
            header_text, "FANTASY_EVENT_STATE_COUNT"
        )
        require(event_variable_count == events["local_variable_count"],
                "event variable count differs from the runtime constant")
        require(event_operation_count == len(events["operation_types"]),
                "event operation count differs from the runtime constant")
        require(event_state_count == len(events["state_inspection_types"]),
                "event inspection count differs from the runtime constant")
    if source_text is not None:
        source_version = parse_define(
            source_text, "GAME_SAVE_VERSION", r"UINT32_C\(([0-9]+)\)"
        )
        legacy_bytes = parse_define(source_text, "GAME_V5_BYTES", r"([0-9]+)u")
        fields_bytes = parse_define(
            source_text, "GAME_V12_FIELDS_BYTES", r"([0-9]+)u"
        )
        require(source_version == save["version"],
                "GAME_SAVE_VERSION differs from the save contract")
        require(legacy_bytes == save["legacy_payload_bytes"]["5"],
                "GAME_V5_BYTES differs from the save contract")
        require(fields_bytes == save["serialized_fields_bytes"],
                "GAME_V12_FIELDS_BYTES differs from the save contract")
    return len(all_ids)


def validate_contracts(profiles: Any, rules: Any, root: Path | None = None,
                       campaign: Any | None = None,
                       header_text: str | None = None,
                       source_text: str | None = None) -> dict[str, Any]:
    profile_report = validate_profiles(profiles, root)
    stable_id_count = validate_rules(
        rules,
        campaign=campaign,
        header_text=header_text,
        source_text=source_text,
    )
    return {
        "requirements": sum(profile_report["counts"].values()),
        "primary": profile_report["primary"],
        "secondary": profile_report["secondary"],
        "presentation": profile_report["presentation"],
        "contract_version": rules["contract_version"],
        "save_version": rules["save"]["version"],
        "save_bytes": rules["save"]["payload_bytes"],
        "stable_ids": stable_id_count,
    }


def load_json(path: Path) -> Any:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except OSError as exc:
        raise ContractError(f"cannot read {path}: {exc}") from exc
    except json.JSONDecodeError as exc:
        raise ContractError(f"invalid JSON in {path}: {exc}") from exc


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("profiles", type=Path)
    parser.add_argument("rules", type=Path)
    parser.add_argument("--campaign", type=Path)
    parser.add_argument("--game-header", type=Path)
    parser.add_argument("--game-source", type=Path, nargs="+",
                        help="runtime source modules to inspect together")
    args = parser.parse_args()
    root = args.profiles.resolve().parent.parent
    try:
        report = validate_contracts(
            load_json(args.profiles),
            load_json(args.rules),
            root=root,
            campaign=load_json(args.campaign) if args.campaign else None,
            header_text=args.game_header.read_text(encoding="utf-8")
            if args.game_header else None,
            source_text="\n".join(path.read_text(encoding="utf-8")
                                  for path in args.game_source)
            if args.game_source else None,
        )
    except (ContractError, OSError) as exc:
        print(f"profile validation failed: {exc}", file=sys.stderr)
        return 1
    primary = report["primary"]
    secondary = report["secondary"]
    presentation = report["presentation"]
    print(
        "PASS "
        f"profile requirements={report['requirements']} "
        f"primary={primary['done']}/{primary['partial']}/{primary['missing']} "
        f"secondary={secondary['done']}/{secondary['partial']}/"
        f"{secondary['missing']} "
        f"presentation={presentation['done']}/"
        f"{presentation['partial']}/{presentation['missing']} "
        f"rules=v{report['contract_version']} "
        f"save=v{report['save_version']}/{report['save_bytes']} "
        f"ids={report['stable_ids']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
