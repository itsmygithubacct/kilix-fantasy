#ifndef KILIX_FANTASY_GAME_H
#define KILIX_FANTASY_GAME_H

#include "kilix_game_kit.h"
#include "kilix_assets.h"
#include "kilix_story.h"
#include "kilix_top_down.h"
#include "kilix_world.h"
#include "kilix_world_top_down.h"
#include "localization.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Painted presentation canvas.
 *
 * The retired SNES parity contract fixed a 256x224 hardware canvas so the
 * shipped art could be a 16-bit sprite reduction. The owner's painted target
 * replaces that premise: the art is high-resolution painted work, drawn at the
 * scale the sibling Kilix Land project already authored this cast for --
 * a 480x270 (16:9) logical canvas with 92x92 actors. Only the RESOLUTION
 * changes; the Final Fantasy grammar (side-view battle, compact blue windows,
 * ATB gauges, text-led dialogue, tile field maps) is unchanged.
 *
 * 480x270 is one sixteenth of 1920x1080, so every common display lands on an
 * exact integer scale (2x = 960x540, 4x = 1920x1080).
 */
#define GAME_LOGICAL_WIDTH 480
#define GAME_LOGICAL_HEIGHT 270
/*
 * The large-text profile stays a genuinely alternate LAYOUT rather than a
 * zoom: 384x216 is exactly 0.8x of 480x270, so it keeps the 16:9 frame and the
 * same fit maths, while the 8px face drawn at scale 2 covers 16/216 = 7.4% of
 * the canvas height against 8/270 = 3.0% at base. That is the same ~2.5x
 * relative gain the retired 320x240 profile bought against 256x224.
 */
#define GAME_ACCESSIBILITY_LOGICAL_WIDTH 384
#define GAME_ACCESSIBILITY_LOGICAL_HEIGHT 216
/*
 * Battle split. 270 divides exactly 2:1 into a 480x180 battlefield over a
 * 480x90 interface band -- the owner's "~180 over ~90" stated as an exact
 * partition with no leftover row. 180 rows carry a 92-tall actor column with
 * headroom over a declared ground line; 90 rows carry the 8px face at the
 * 14px row pitch the command window and the four-member status block use
 * (4 rows + frame = 62px) with the frame and a divider still inside the band.
 *
 * The large-text canvas takes the same 2:1 grammar at its own size, so the
 * battle reads identically in both profiles instead of inventing a split.
 */
#define GAME_BATTLEFIELD_HEIGHT 180
#define GAME_BATTLE_UI_HEIGHT 90
#define GAME_ACCESSIBILITY_BATTLEFIELD_HEIGHT 144
#define GAME_ACCESSIBILITY_BATTLE_UI_HEIGHT 72
/*
 * Authored actor size. Kilix Land draws this same cast at 92x92 on this same
 * 480x270 canvas, so 92 is the authored intent rather than a number chosen
 * here. Battle staging bands, clamps and the ground line are all sized from
 * it. NOTE: GAME_BATTLE_CELL_WIDTH/HEIGHT below still describe the 24x32
 * atlas the abandoned small-sprite import left behind -- the atlases are a
 * later item -- so battlers currently DRAW small inside correctly sized
 * staging.
 */
#define GAME_BATTLE_ACTOR_SIZE 92
#define GAME_WORLD_COLUMNS 20
#define GAME_WORLD_ROWS 12
#define GAME_SAVE_BYTES 8192u
#define GAME_LEGACY_SAVE_BYTES 4096u
#define GAME_AUDIO_CUE_COUNT 17u
#define GAME_MUSIC_TRACK_COUNT 8u
#define GAME_AUDIO_BANK_COUNT \
    (GAME_AUDIO_CUE_COUNT + GAME_MUSIC_TRACK_COUNT)
#define GAME_GRAPHICS_ATLAS_COUNT 12
#define GAME_GRAPHICS_CORE_BACKDROP_COUNT 4
#define GAME_GRAPHICS_REGION_BACKDROP_START 4
#define GAME_GRAPHICS_REGION_BACKDROP_COUNT 32
#define GAME_GRAPHICS_BOSS_BACKDROP_START 36
#define GAME_GRAPHICS_BOSS_BACKDROP_COUNT 24
#define GAME_GRAPHICS_BACKDROP_COUNT 60
#define GAME_GRAPHICS_RESOURCE_COUNT \
    (GAME_GRAPHICS_ATLAS_COUNT + GAME_GRAPHICS_BACKDROP_COUNT)
/*
 * Backdrop source size. Every shipped backdrop is still the 256x152 raster the
 * retired contract authored, so the loader validates against these rather than
 * against the canvas, and the renderer upscales the plate to fill the 480x180
 * battlefield. That keeps the build runnable across the canvas move; the
 * plates are visibly soft until painted 480x180 backdrops are imported.
 */
#define GAME_BACKDROP_SOURCE_WIDTH 256
#define GAME_BACKDROP_SOURCE_HEIGHT 152
/* Spec 9.3/9.6: the backdrop -- not the actor tables -- declares where the
 * foreground contact plane sits, in battlefield rows from the top of the
 * 480x180 battle scene.  Every backdrop currently shares this one default
 * so the number is explicit and reviewable instead of implicit; it is the
 * contact row a lone enemy is already staged on.  104 of 152 rows carried
 * onto 180 rows is 104 * 180 / 152 = 123, so the existing plates keep their
 * own horizon while they are upscaled.  Individual anchor surfaces get
 * declared per record once each backdrop is repainted at 480x180, and this
 * value is provisional until that review.                              */
#define GAME_BACKDROP_DEFAULT_GROUND_Y 123
#define GAME_CINEMATIC_CAPACITY 32
#define GAME_CINEMATIC_PAGE_CAPACITY 5
#define GAME_TELEMETRY_SCHEMA_VERSION 1u
#define GAME_TELEMETRY_REPORT_CAPACITY 16384u
#define GAME_SYSTEM_MENU_COUNT 9
#define GAME_BATTLE_SETTING_COUNT 5
#define GAME_SETTING_COUNT 10
#define GAME_MANUAL_SAVE_SLOT_COUNT 3
#define GAME_SAVE_ENTRY_COUNT 5
#define GAME_SAVE_PREVIEW_LOCATION_CAPACITY 40
#define GAME_SAVE_SYSTEM_REPORT_BYTES 128
#define GAME_FIELD_GUIDE_REPORT_BYTES 128
#define GAME_OPTIONAL_WORLD_REPORT_BYTES 128u
#define GAME_PARTY_INFORMATION_REPORT_BYTES 96
#define GAME_NPC_PRESENTATION_REPORT_BYTES 128
#define GAME_ENEMY_PRESENTATION_REPORT_BYTES 128
#define GAME_SETTINGS_REPORT_BYTES 96
#define GAME_AUTO_BATTLE_OFFERED 0
#define GAME_WORLD_FLAG_FORMATION UINT32_C(64)
#define FANTASY_PARTY_COUNT 4
#define FANTASY_PERMANENT_ROSTER_COUNT 12
#define FANTASY_ROSTER_COUNT 15
#define GAME_FIELD_CHARACTER_ROW_COUNT 68
/* Spec 8.6 field pose vocabulary: four-direction idle, a three-frame walk
 * cycle per direction, and the turn, talk, surprise, kneel, celebrate,
 * signature-work, sit, and carry reads. */
#define GAME_FIELD_POSE_COLUMN_COUNT 24
#define GAME_FIELD_TILE_SIZE 16
#define GAME_FIELD_CELL_WIDTH 16
#define GAME_FIELD_CELL_HEIGHT 24
#define GAME_FIELD_FOOT_ANCHOR_X 8
#define GAME_FIELD_FOOT_ANCHOR_Y 23
/*
 * FF_AUTHENTIC_PRESENTATION.md painted field actors: 92x92 cells authored
 * at the PAINTED contract foot anchor, pre-anchored by
 * tools/painted_cast_pipeline.py so the runtime never rescans pixels. The
 * painted-characters atlas carries one row per imported identity as a
 * strict prefix of the characters row order; identities without a painted
 * row fall back to the 16x24 native cells, which remain the deterministic
 * missing-asset fallback.
 */
#define GAME_PAINTED_FIELD_CELL_SIZE 92
#define GAME_PAINTED_BATTLE_CELL_SIZE 92
#define GAME_PAINTED_BATTLE_FOOT_ANCHOR_X 46
#define GAME_PAINTED_BATTLE_FOOT_ANCHOR_Y 91
#define GAME_PAINTED_FIELD_FOOT_ANCHOR_X 46
#define GAME_PAINTED_FIELD_FOOT_ANCHOR_Y 91
/* Field collision is authored independently from the 16x24 sprite. The box
 * spans three quarters of its visual width and one quarter of its height,
 * centered on the spine and ending at the cell's ground-contact line. */
#define GAME_FIELD_FEET_WIDTH 12
#define GAME_FIELD_FEET_HEIGHT 6
#define GAME_FIELD_FEET_OFFSET_X 2
#define GAME_FIELD_FEET_OFFSET_Y 10
/* Spec 9.4 battle sheet: separately authored from the field sheet, twelve
 * poses on the same foot line. The reviewer selected the spec 9.4 24x32
 * allowance ("allow 24x32 only for a silhouette that needs it") so the cast's
 * hats, cloaks and raised props survive the reduction onto the native grid. */
#define GAME_BATTLE_POSE_COLUMN_COUNT 12
#define GAME_BATTLE_CELL_WIDTH 24
#define GAME_BATTLE_CELL_HEIGHT 32
#define GAME_BATTLE_FOOT_ANCHOR_X 12
#define GAME_BATTLE_FOOT_ANCHOR_Y 31
#define GAME_FIELD_ROSTER_ROW_COUNT 16
#define GAME_REUSABLE_NPC_COUNT 40
#define GAME_FIELD_NPC_ROW_START 16
#define GAME_FIELD_NPC_CIVILIAN_COUNT 24
#define GAME_FIELD_NPC_CIVIC_COUNT 8
#define GAME_FIELD_NPC_HOSTILE_COUNT 8
#define GAME_FIELD_NAMED_ROW_START 56
#define GAME_NAMED_SPEAKER_COUNT 12
#define GAME_ENVIRONMENT_KIT_COUNT 38
#define GAME_ENVIRONMENT_TILE_COUNT 128
#define GAME_ENVIRONMENT_GROUND_START 0
#define GAME_ENVIRONMENT_STRUCTURE_START 16
#define GAME_ENVIRONMENT_ANIMATED_START 32
#define GAME_ENVIRONMENT_ENTRANCE_START 48
#define GAME_ENVIRONMENT_DECORATION_START 64
#define GAME_ENVIRONMENT_INTERACTION_START 80
#define GAME_ENVIRONMENT_OVERHEAD_START 96
#define GAME_ENVIRONMENT_WEATHER_START 112
#define GAME_PORTRAIT_ROSTER_COLUMN_COUNT 15
#define GAME_PORTRAIT_NAMED_COLUMN_START 15
#define GAME_PORTRAIT_IDENTITY_COUNT 27
#define GAME_PORTRAIT_EXPRESSION_COUNT 4
#define FANTASY_PARTY_GROUP_COUNT 3
#define FANTASY_WORLD_STATE_COUNT 3
#define FANTASY_VEHICLE_COUNT 4
#define FANTASY_EVENT_ACTOR_COUNT 4
#define FANTASY_EVENT_VARIABLE_COUNT 4
#define FANTASY_STORY_FLAG_WORD_COUNT 3
#define FANTASY_STORY_FLAG_CAPACITY \
    (FANTASY_STORY_FLAG_WORD_COUNT * 32)
#define FANTASY_COMMAND_KIT_CAPACITY 3
#define FANTASY_RUNTIME_COMMAND_CAPACITY 5
#define FANTASY_COMMAND_SEQUENCE_CAPACITY 4
#define FANTASY_ENEMY_COUNT 3
#define FANTASY_LEGACY_INVENTORY_COUNT 4
#define FANTASY_INVENTORY_COUNT 80
#define FANTASY_KEY_GOOD_COUNT 3
#define FANTASY_COVENANT_RECORD_COUNT 10
#define FANTASY_LEGACY_SPELL_COUNT 24
#define FANTASY_SPELL_COUNT 32
#define FANTASY_LEGACY_SPELL_MASK \
    ((UINT32_C(1) << FANTASY_LEGACY_SPELL_COUNT) - UINT32_C(1))
#define FANTASY_LEGACY_GEAR_COUNT 24
#define FANTASY_GEAR_COUNT 168
#define FANTASY_GEAR_WORD_COUNT \
    ((FANTASY_GEAR_COUNT + 31) / 32)
#define FANTASY_GEAR_NONE (-1)
#define FANTASY_GEAR_FINAL_WORD_BITS \
    (FANTASY_GEAR_COUNT - \
     (FANTASY_GEAR_WORD_COUNT - 1) * 32)
#define FANTASY_GEAR_FINAL_WORD_MASK \
    ((UINT32_C(1) << FANTASY_GEAR_FINAL_WORD_BITS) - UINT32_C(1))
#define FANTASY_SUMMON_COUNT 18
#define FANTASY_SUMMON_SPELL_CAPACITY 4
#define FANTASY_SPELL_PROGRESS_MAX 100
#define FANTASY_LOADOUT_SLOT_COUNT 6
#define FANTASY_LOADOUT_PROPERTY_CASE_COUNT 384
#define FANTASY_LOADOUT_SAFETY_REPORT_BYTES 96
#define GAME_CAMPAIGN_ROUTE_PROFILE_COUNT 5
#define GAME_CAMPAIGN_ROUTE_SAVE_COUNT 5
#define GAME_CAMPAIGN_ROUTE_REPORT_BYTES 256
#define GAME_PERFORMANCE_REPORT_BYTES 128u
/* The performance harness measures the shipped canvas: exact 1x and the 2x
 * integer multiple of the painted 480x270 canvas. Spelled as literals because
 * content/rules.json declares the same two framebuffers and
 * tools/validate_profiles.py matches the two documents on the number. */
#define GAME_PERFORMANCE_LOW_WIDTH 480
#define GAME_PERFORMANCE_LOW_HEIGHT 270
#define GAME_PERFORMANCE_STANDARD_WIDTH 960
#define GAME_PERFORMANCE_STANDARD_HEIGHT 540
#define GAME_PERFORMANCE_SCHEDULE_TICKS 60
#define GAME_PERFORMANCE_FRAME_COUNT 225
#define GAME_PERFORMANCE_SCENE_COUNT 14
#define GAME_PERFORMANCE_GRAPHICS_BUDGET_BYTES 134217728u
#define GAME_PERFORMANCE_INIT_BUDGET_NS UINT64_C(10000000000)
#define GAME_PERFORMANCE_FRAME_BUDGET_NS UINT64_C(2000000000)
#define GAME_PERFORMANCE_TOTAL_BUDGET_NS UINT64_C(60000000000)
#define GAME_RUNTIME_LOG_SCHEMA_VERSION 1u
#define GAME_RUNTIME_LOG_CAPACITY 16384u
#define GAME_PRODUCTION_REPORT_BYTES 128u
#define GAME_SOAK_REPORT_BYTES 128u
#define GAME_SOAK_TICKS_PER_HOUR 216000u
#define GAME_SOAK_QUALIFICATION_HOURS 24u
#define GAME_SOAK_QUALIFICATION_TICKS \
    (GAME_SOAK_TICKS_PER_HOUR * GAME_SOAK_QUALIFICATION_HOURS)
#define FANTASY_ATB_GAUGE_MAX UINT32_C(65535)
#define FANTASY_BATTLE_SPEED_COUNT 5
#define FANTASY_ENEMY_ATTACK_TICKS 14
/* Lifetime of the spec 9.2 compact battle-opening message, in 60 Hz ticks. */
#define FANTASY_ENCOUNTER_INTRO_TICKS 90
/* Widest damage numeral a spec 9.10 callout ever has to draw. */
#define FANTASY_DAMAGE_CAP 9999
#define FANTASY_TARGET_CAPACITY \
    (FANTASY_PARTY_COUNT + FANTASY_ENEMY_COUNT)
#define FANTASY_TARGET_RECORD_COUNT_LIMIT 16
#define FANTASY_REACTION_DEPTH_LIMIT 4
#define FANTASY_EFFECT_BUDGET 64
#define FANTASY_BATTLE_LOG_CAPACITY 16
#define FANTASY_BESTIARY_WORDS 4
#define FANTASY_ENEMY_CATALOG_CAPACITY 128
#define FANTASY_REGION_ENCOUNTER_CAPACITY 8
#define FANTASY_COMMAND_MEMORY_SHIFT 29u
#define FANTASY_COMMAND_MEMORY_MASK \
    (UINT32_C(7) << FANTASY_COMMAND_MEMORY_SHIFT)
#define FANTASY_COMMAND_RUNTIME_STATE_MASK UINT32_C(0x3ff)

/*
 * Updated by the deterministic tests after an intentional simulation change.
 *
 * These constants are REGRESSION TRIPWIRES, NOT APPROVAL RECORDS. Re-deriving
 * one records "the output changed on purpose and must not change again by
 * accident". It says nothing whatsoever about whether the pixels or strings
 * behind it are visually correct, spec-conformant, or fit to ship. Visual
 * approval lives only in the render-golden ledger and the presentation
 * requirement states, and neither is advanced by editing this block.
 *
 * Re-pin one ONLY after the test that owns it has been shown to fail for a
 * deliberate reason. Never re-pin to silence a test whose failure has not
 * been explained: a CRC re-derived over an unexplained diff converts a real
 * defect into a permanent false green.
 *
 * Spec 7.4: no G-V1 proving-slice capture may ever acquire a constant here.
 * Those captures are review material and must stay outside every gate.
 *
 * CAST-1 re-pinned seven of these together. The party rows of both character
 * sheets were replaced by the section 7.3 reduction of the authored Kilix
 * Land cast, and the battle cell moved from 24x24 to the section 9.4 24x32
 * allowance. Every constant below whose test renders a party actor therefore
 * had to move; every constant whose test does not (--selftest, --campaign-*,
 * the loadout/inventory/NPC/enemy reports, the whole simulation block) is
 * unchanged, which is the evidence that the diff is the art and nothing else.
 * The pixels are still only 'scaffold' in the graphics manifest: these
 * constants record that the change was deliberate, not that it was approved.
 *
 * CAST-2 re-pinned four more. Twelve enemy visual identities and the four
 * party portrait columns were replaced by the same section 7.3 reduction of
 * the authored Kilix Land cast, so every test that rasterises an enemy moved:
 * --render-test and --graphics-test stage battles, and both cinematic render
 * tests compose `enemy` layers on rows 5-8, three of which are imported.
 * --selftest, --presentation-render-test, --localization-render-test, the
 * NPC/enemy data reports and the whole simulation block are unchanged, which
 * is the evidence that this diff is the enemy and portrait art and nothing
 * else. These pixels are 'scaffold' too.
 *
 * BACKDROP-1 re-pinned the battle/cinematic owners after the reviewed
 * generated backdrop pack replaced the prior plates at commit 824f126; that
 * asset commit intentionally changed those pixels but did not move its runtime
 * tripwires. BOUNDARY-1 then moved only the field-bearing scene owners,
 * input-prompt raster, and performance scene digest for the unified depth pass,
 * complete eave coverage, and target-anchored field tags. Simulation hashes
 * remain unchanged.
 */
#define GAME_EXPECTED_SELFTEST_CRC UINT32_C(0x88896d16)
#define GAME_EXPECTED_CAMPAIGN_CRC UINT32_C(0x2d7f31fe)
#define GAME_EXPECTED_RENDER_CRC UINT32_C(0x39e38568)
#define GAME_EXPECTED_PRESENTATION_RENDER_CRC UINT32_C(0xcd22d4c4)
#define GAME_EXPECTED_LOADOUT_RENDER_CRC UINT32_C(0xaf0755bd)
#define GAME_EXPECTED_INVENTORY_RENDER_CRC UINT32_C(0x407190a0)
#define GAME_EXPECTED_CINEMATIC_RENDER_CRC UINT32_C(0x1ae1014b)
#define GAME_EXPECTED_NATIVE_CINEMATIC_RENDER_CRC UINT32_C(0x792e3403)
#define GAME_EXPECTED_GRAPHICS_SCENES_CRC UINT32_C(0x5a2d2896)
#define GAME_EXPECTED_NPC_PRESENTATION_CRC UINT32_C(0x35924c25)
#define GAME_EXPECTED_ENEMY_PRESENTATION_CRC UINT32_C(0xd3b43c51)
#define GAME_EXPECTED_TELEMETRY_CRC UINT32_C(0xff6e98be)
#define GAME_EXPECTED_SPECIAL_SEQUENCE_CRC UINT32_C(0x80a0543f)
#define GAME_EXPECTED_BATTLE_REWARD_CRC UINT32_C(0xe5545aa9)
#define GAME_EXPECTED_BATTLE_EXPLANATION_CRC UINT32_C(0xad0eaf4e)
#define GAME_EXPECTED_INPUT_CRC UINT32_C(0x4cd07379)
/* 12 keyboard/controller scene pairs. Re-pinned when the spec 15.4 confirm
 * mark replaced the retired "X Help" / "R Help" legend as the device prompt
 * on the loadout and main-menu screens, and a settled main-menu pair was
 * added to cover it. BOUNDARY-1 moved its field pair to target-anchored tags. */
#define GAME_EXPECTED_INPUT_PROMPT_CRC UINT32_C(0x57ba8c8e)
#define GAME_EXPECTED_PROTECTED_GOODS_CRC UINT32_C(0x74e4f6ed)
#define GAME_EXPECTED_ROW_RULES_CRC UINT32_C(0x915b6adc)
#define GAME_EXPECTED_EQUIPMENT_ELIGIBILITY_CRC UINT32_C(0x995dac31)
#define GAME_EXPECTED_ACTION_LIFECYCLE_CRC UINT32_C(0x4a3f1cea)
#define GAME_EXPECTED_RESOLUTION_PRIORITY_CRC UINT32_C(0xabe96612)
#define GAME_EXPECTED_ENEMY_AI_CRC UINT32_C(0xabaa5620)
#define GAME_EXPECTED_CADENCE_CRC UINT32_C(0x41376810)
#define GAME_EXPECTED_BATTLE_SPEED_CRC UINT32_C(0xd0c86d0d)
#define GAME_EXPECTED_BATTLE_SETTINGS_CRC UINT32_C(0x8d210e7c)
#define GAME_EXPECTED_SETTINGS_CRC UINT32_C(0xeb28ed95)
#define GAME_EXPECTED_SAVE_BOUNDARY_CRC UINT32_C(0xdf7e689a)
#define GAME_EXPECTED_EVENT_BOUNDARY_CRC UINT32_C(0x038159f8)
#define GAME_EXPECTED_SAVE_SYSTEM_CRC UINT32_C(0x3eeace86)
#define GAME_EXPECTED_FIELD_GUIDE_CRC UINT32_C(0x16269890)
#define GAME_EXPECTED_MAGIC_CONTRACT_CRC UINT32_C(0xd659a0f4)
#define GAME_EXPECTED_EVENT_STATE_CRC UINT32_C(0xa52be7a6)
#define GAME_EXPECTED_WORLD_TRANSFORM_CRC UINT32_C(0x35696beb)
#define GAME_EXPECTED_INTERIOR_CRC UINT32_C(0x74d6176b)
#define GAME_EXPECTED_DUNGEON_KIT_CRC UINT32_C(0x80af7015)
#define GAME_EXPECTED_TOWN_SERVICE_CRC UINT32_C(0xef67b625)
/*
 * Re-derived when the enemy atlas moved from nine shared sprite rows to one
 * native row per catalog record (FANTASY_ENEMY_SPRITE_ROW_COUNT 9 -> 100).
 * The encounter-kit report now carries the covered-row count instead of a
 * 32-bit row bitmask, and the sprite digest packs (index, row) with a stride
 * of 128 so the two fields stay disjoint.
 */
#define GAME_EXPECTED_ENCOUNTER_KIT_CRC UINT32_C(0xcccbd63d)
#define GAME_EXPECTED_BOSS_CATALOG_CRC UINT32_C(0x28e8147a)
#define GAME_EXPECTED_CHARACTER_STORY_CRC UINT32_C(0x2d16c908)
/* Folds GAME_EXPECTED_ENCOUNTER_KIT_CRC; re-derived alongside it. */
#define GAME_EXPECTED_OPTIONAL_WORLD_CRC UINT32_C(0x83d39c5e)
#define GAME_EXPECTED_AIR_TRAVEL_CRC UINT32_C(0xc4ea9074)
#define GAME_EXPECTED_PARTY_INFORMATION_CRC UINT32_C(0x2e5595fb)
#define GAME_EXPECTED_LOADOUT_SAFETY_CRC UINT32_C(0x2ed167bd)
#define GAME_EXPECTED_AUDIO_STATE_CRC UINT32_C(0x4df74201)
#define GAME_EXPECTED_CAMPAIGN_ROUTE_CRC UINT32_C(0x835da8b9)
/*
 * Folds the runtime graphics byte total and the CRC of three rendered
 * scenes, so it moves whenever a shipped atlas changes. Re-derived after the
 * enemy and portrait atlases took the authored Kilix Land cast; the budget
 * assertions above the hash are what actually gate performance, and they
 * still pass unchanged.
 */
#define GAME_EXPECTED_PERFORMANCE_CRC UINT32_C(0x5efd2954)
#define GAME_EXPECTED_PRODUCTION_CRC UINT32_C(0xb54abe1e)
#define GAME_EXPECTED_SOAK_SMOKE_CRC UINT32_C(0xf1ddf7f5)
#define GAME_EXPECTED_SOAK_QUALIFICATION_CRC UINT32_C(0xaae6635d)

typedef enum game_mode {
    GAME_MODE_WORLD = 0,
    GAME_MODE_ENCOUNTER = 1,
    GAME_MODE_DIALOGUE = 2,
    GAME_MODE_SHOP = 3,
    GAME_MODE_MENU = 4,
    GAME_MODE_CINEMATIC = 5,
    GAME_MODE_CHRONICLE = 6,
    GAME_MODE_FORMATION = 7,
    GAME_MODE_EVENT = 8,
    GAME_MODE_CHOICE = 9,
    GAME_MODE_PROTECTED_LEDGER = 10,
    GAME_MODE_INVENTORY = 11
} game_mode;

typedef enum game_prompt_device {
    GAME_PROMPT_KEYBOARD = 0,
    GAME_PROMPT_CONTROLLER = 1
} game_prompt_device;

typedef enum game_input_overlay {
    GAME_INPUT_OVERLAY_NONE = 0,
    GAME_INPUT_OVERLAY_SYSTEM = 1,
    GAME_INPUT_OVERLAY_BATTLE_SETTINGS = 2,
    GAME_INPUT_OVERLAY_AIR_DESTINATIONS = 3,
    GAME_INPUT_OVERLAY_SETTINGS = 4,
    GAME_INPUT_OVERLAY_SAVE_BROWSER = 5,
    GAME_INPUT_OVERLAY_FIELD_GUIDE = 6,
    GAME_INPUT_OVERLAY_HELP = 7
} game_input_overlay;

typedef enum game_field_guide_page {
    GAME_FIELD_GUIDE_LEADS = 0,
    GAME_FIELD_GUIDE_HISTORY = 1,
    GAME_FIELD_GUIDE_BESTIARY = 2,
    GAME_FIELD_GUIDE_TUTORIALS = 3,
    GAME_FIELD_GUIDE_PAGE_COUNT = 4
} game_field_guide_page;

typedef enum fantasy_field_guide_unlock {
    FANTASY_GUIDE_UNLOCK_ALWAYS = 0,
    FANTASY_GUIDE_UNLOCK_BESTIARY_SEEN = 1,
    FANTASY_GUIDE_UNLOCK_BESTIARY_SCANNED = 2,
    FANTASY_GUIDE_UNLOCK_STORY_FLAG = 3
} fantasy_field_guide_unlock;

typedef enum game_save_entry {
    GAME_SAVE_ENTRY_MANUAL_1 = 0,
    GAME_SAVE_ENTRY_MANUAL_2 = 1,
    GAME_SAVE_ENTRY_MANUAL_3 = 2,
    GAME_SAVE_ENTRY_AUTOSAVE = 3,
    GAME_SAVE_ENTRY_RECOVERY = 4
} game_save_entry;

typedef enum game_save_preview_status {
    GAME_SAVE_PREVIEW_EMPTY = 0,
    GAME_SAVE_PREVIEW_VALID = 1,
    GAME_SAVE_PREVIEW_CORRUPT = 2,
    GAME_SAVE_PREVIEW_UNAVAILABLE = 3
} game_save_preview_status;

typedef enum fantasy_battle_setting {
    FANTASY_BATTLE_SETTING_TIME_MODE = 0,
    FANTASY_BATTLE_SETTING_PAUSE_ON_READY = 1,
    FANTASY_BATTLE_SETTING_COMMAND_MEMORY = 2,
    FANTASY_BATTLE_SETTING_CURSOR_MEMORY = 3,
    FANTASY_BATTLE_SETTING_TURN_CONFIRMATION = 4
} fantasy_battle_setting;

#define FANTASY_BATTLE_SETTING_PAUSE_ON_READY_BIT UINT32_C(1)
#define FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT UINT32_C(2)
#define FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT UINT32_C(4)
#define FANTASY_BATTLE_SETTING_TURN_CONFIRMATION_BIT UINT32_C(8)
#define FANTASY_BATTLE_SETTING_MASK_ALL UINT32_C(15)

typedef enum game_setting {
    GAME_SETTING_PRESENTATION = 0,
    GAME_SETTING_FLASH = 1,
    GAME_SETTING_ENCOUNTERS = 2,
    GAME_SETTING_DISPLAY_SCALE = 3,
    GAME_SETTING_COLOR_CUES = 4,
    GAME_SETTING_BATTLE_SPEED = 5,
    GAME_SETTING_MESSAGE_SPEED = 6,
    GAME_SETTING_MUSIC_VOLUME = 7,
    GAME_SETTING_EFFECTS_VOLUME = 8,
    GAME_SETTING_AMBIENCE_VOLUME = 9
} game_setting;

typedef enum game_flash_mode {
    GAME_FLASH_STANDARD = 0,
    GAME_FLASH_REDUCED = 1,
    GAME_FLASH_OFF = 2
} game_flash_mode;

typedef enum game_encounter_mode {
    GAME_ENCOUNTERS_STANDARD = 0,
    GAME_ENCOUNTERS_REDUCED = 1,
    GAME_ENCOUNTERS_OFF = 2
} game_encounter_mode;

typedef enum game_display_scale {
    GAME_DISPLAY_SCALE_AUTO = 0,
    GAME_DISPLAY_SCALE_1X = 1,
    GAME_DISPLAY_SCALE_2X = 2,
    GAME_DISPLAY_SCALE_3X = 3
} game_display_scale;

typedef enum game_color_cues {
    GAME_COLOR_CUES_TEXT = 0,
    GAME_COLOR_CUES_SHAPES_AND_TEXT = 1
} game_color_cues;

typedef enum game_accessibility_mode {
    GAME_ACCESSIBILITY_STANDARD = 0,
    GAME_ACCESSIBILITY_HIGH_CONTRAST = 1,
    GAME_ACCESSIBILITY_REDUCED_MOTION = 2,
    GAME_ACCESSIBILITY_LARGE_TEXT = 3,
    GAME_ACCESSIBILITY_MODE_COUNT = 4
} game_accessibility_mode;

#define GAME_SETTING_FLASH_SHIFT 0u
#define GAME_SETTING_ENCOUNTERS_SHIFT 2u
#define GAME_SETTING_DISPLAY_SCALE_SHIFT 4u
#define GAME_SETTING_COLOR_CUES_SHIFT 6u
#define GAME_SETTING_MUSIC_VOLUME_SHIFT 7u
#define GAME_SETTING_EFFECTS_VOLUME_SHIFT 10u
#define GAME_SETTING_AMBIENCE_VOLUME_SHIFT 13u
#define GAME_SETTING_AUDIO_LEVEL_MAX 4

typedef enum game_player_facing {
    GAME_PLAYER_DOWN = 0,
    GAME_PLAYER_LEFT = 1,
    GAME_PLAYER_RIGHT = 2,
    GAME_PLAYER_UP = 3
} game_player_facing;

typedef enum game_event {
    GAME_EVENT_NONE = 0,
    GAME_EVENT_CONFIRM = 1,
    GAME_EVENT_ENCOUNTER = 2,
    GAME_EVENT_SAVE = 3,
    GAME_EVENT_PURCHASE = 4,
    GAME_EVENT_QUEST = 5,
    GAME_EVENT_REST = 6,
    GAME_EVENT_EQUIP = 7,
    GAME_EVENT_ERROR = 8,
    GAME_EVENT_MENU = 9,
    GAME_EVENT_ATTACK = 10,
    GAME_EVENT_MAGIC = 11,
    GAME_EVENT_ITEM = 12,
    GAME_EVENT_DEFEND = 13,
    GAME_EVENT_ROW = 14,
    GAME_EVENT_VICTORY = 15,
    GAME_EVENT_DEFEAT = 16,
    GAME_EVENT_CINEMATIC_START = 17,
    GAME_EVENT_CINEMATIC_COMPLETE = 18
} game_event;

typedef enum game_audio_cue {
    GAME_AUDIO_CONFIRM = 0,
    GAME_AUDIO_ENCOUNTER = 1,
    GAME_AUDIO_SAVE = 2,
    GAME_AUDIO_PURCHASE = 3,
    GAME_AUDIO_QUEST = 4,
    GAME_AUDIO_REST = 5,
    GAME_AUDIO_EQUIP = 6,
    GAME_AUDIO_MENU = 7,
    GAME_AUDIO_ERROR = 8,
    GAME_AUDIO_ATTACK = 9,
    GAME_AUDIO_MAGIC = 10,
    GAME_AUDIO_ITEM = 11,
    GAME_AUDIO_DEFEND = 12,
    GAME_AUDIO_ROW = 13,
    GAME_AUDIO_VICTORY = 14,
    GAME_AUDIO_DEFEAT = 15,
    GAME_AUDIO_ENEMY_ATTACK = 16
} game_audio_cue;

typedef enum game_music_scene {
    GAME_MUSIC_CRYSTAL_ROAD = 0,
    GAME_MUSIC_LUMEN_HEARTH = 1,
    GAME_MUSIC_ROOTGLASS_DEPTHS = 2,
    GAME_MUSIC_SKY_LEDGER = 3,
    GAME_MUSIC_CROWN_CRATER = 4,
    GAME_MUSIC_LANTERN_CURRENT = 5,
    GAME_MUSIC_OVERPRINT = 6,
    GAME_MUSIC_MANYROAD = 7
} game_music_scene;

typedef enum game_audio_state {
    GAME_AUDIO_STATE_FIELD = 0,
    GAME_AUDIO_STATE_TOWN = 1,
    GAME_AUDIO_STATE_DUNGEON = 2,
    GAME_AUDIO_STATE_VEHICLE = 3,
    GAME_AUDIO_STATE_BATTLE = 4,
    GAME_AUDIO_STATE_BOSS = 5,
    GAME_AUDIO_STATE_VICTORY = 6,
    GAME_AUDIO_STATE_EVENT = 7,
    GAME_AUDIO_STATE_TRANSFORMATION = 8,
    GAME_AUDIO_STATE_UI = 9,
    GAME_AUDIO_STATE_COUNT = 10
} game_audio_state;

typedef enum game_graphics_atlas {
    GAME_ATLAS_CHARACTERS = 0,
    GAME_ATLAS_ENEMIES = 1,
    GAME_ATLAS_ENVIRONMENT = 2,
    GAME_ATLAS_INTERFACE = 3,
    GAME_ATLAS_ITEMS_EFFECTS = 4,
    GAME_ATLAS_PORTRAITS = 5,
    GAME_ATLAS_VEHICLES = 6,
    GAME_ATLAS_PARTY_BATTLE = 7,
    GAME_ATLAS_PAINTED_CHARACTERS = 8,
    GAME_ATLAS_PAINTED_BATTLE = 9,
    GAME_ATLAS_PAINTED_ENEMIES = 10,
    GAME_ATLAS_PAINTED_EFFECTS = 11
} game_graphics_atlas;

typedef enum fantasy_job {
    FANTASY_JOB_KNIGHT = 0,
    FANTASY_JOB_BLACK_MAGE = 1,
    FANTASY_JOB_WHITE_MAGE = 2,
    FANTASY_JOB_RIGGER = 3
} fantasy_job;

typedef enum fantasy_command {
    FANTASY_COMMAND_ATTACK = 0,
    FANTASY_COMMAND_MAGIC = 1,
    FANTASY_COMMAND_SKILL = FANTASY_COMMAND_MAGIC,
    FANTASY_COMMAND_ITEM = 2,
    FANTASY_COMMAND_DEFEND = 3,
    FANTASY_COMMAND_ROW = 4,
    FANTASY_COMMAND_SCAN = 5,
    FANTASY_COMMAND_UNIQUE = 6,
    FANTASY_COMMAND_SUMMON = 7,
    FANTASY_COMMAND_COUNT = 8
} fantasy_command;

typedef enum fantasy_roster_id {
    FANTASY_ROSTER_ARDEN = 0,
    FANTASY_ROSTER_MIRA = 1,
    FANTASY_ROSTER_SOL = 2,
    FANTASY_ROSTER_TAMSIN = 3,
    FANTASY_ROSTER_NYRA = 4,
    FANTASY_ROSTER_ILEX = 5,
    FANTASY_ROSTER_ORU = 6,
    FANTASY_ROSTER_FEN = 7,
    FANTASY_ROSTER_KIVA = 8,
    FANTASY_ROSTER_RUE = 9,
    FANTASY_ROSTER_IONE = 10,
    FANTASY_ROSTER_EDDA = 11,
    FANTASY_ROSTER_CAIRN = 12,
    FANTASY_ROSTER_MAYOR_PELL = 13,
    FANTASY_ROSTER_NERAL_QUOIN = 14
} fantasy_roster_id;

typedef enum fantasy_roster_condition {
    FANTASY_ROSTER_UNRECRUITED = 0,
    FANTASY_ROSTER_READY = 1,
    FANTASY_ROSTER_GUEST = 2,
    FANTASY_ROSTER_UNAVAILABLE = 3,
    FANTASY_ROSTER_SEPARATED = 4,
    FANTASY_ROSTER_INJURED = 5,
    FANTASY_ROSTER_DEPARTED = 6,
    FANTASY_ROSTER_CONDITION_COUNT = 7
} fantasy_roster_condition;

typedef enum fantasy_roster_state {
    FANTASY_ROSTER_STATE_UNRECRUITED = 0,
    FANTASY_ROSTER_STATE_GUEST = 1,
    FANTASY_ROSTER_STATE_UNAVAILABLE = 2,
    FANTASY_ROSTER_STATE_SEPARATED = 3,
    FANTASY_ROSTER_STATE_ACTIVE = 4,
    FANTASY_ROSTER_STATE_RESERVE = 5,
    FANTASY_ROSTER_STATE_INJURED = 6,
    FANTASY_ROSTER_STATE_DEPARTED = 7
} fantasy_roster_state;

typedef enum fantasy_roster_role {
    FANTASY_ROSTER_ROLE_PERMANENT = 0,
    FANTASY_ROSTER_ROLE_GUEST = 1,
    FANTASY_ROSTER_ROLE_NONCOMBATANT = 2
} fantasy_roster_role;

typedef enum fantasy_control_policy {
    FANTASY_CONTROL_PLAYER = 0,
    FANTASY_CONTROL_AI = 1,
    FANTASY_CONTROL_NONE = 2
} fantasy_control_policy;

typedef enum fantasy_command_behavior {
    FANTASY_BEHAVIOR_STEAL = 0,
    FANTASY_BEHAVIOR_TOOL = 1,
    FANTASY_BEHAVIOR_CHARGE_RELEASE = 2,
    FANTASY_BEHAVIOR_INPUT_SEQUENCE = 3,
    FANTASY_BEHAVIOR_LEARNED_ART = 4,
    FANTASY_BEHAVIOR_STANCE_TERRAIN = 5,
    FANTASY_BEHAVIOR_REPEAT = 6,
    FANTASY_BEHAVIOR_CREATURE_CONTROL = 7,
    FANTASY_BEHAVIOR_JUMP_DELAY = 8,
    FANTASY_BEHAVIOR_DIRECT = 9,
    FANTASY_BEHAVIOR_COUNT = 10
} fantasy_command_behavior;

enum {
    FANTASY_COMMAND_FLAG_PHYSICAL = UINT32_C(1) << 0,
    FANTASY_COMMAND_FLAG_MAGICAL = UINT32_C(1) << 1,
    FANTASY_COMMAND_FLAG_HEAL = UINT32_C(1) << 2,
    FANTASY_COMMAND_FLAG_CLEANSE = UINT32_C(1) << 3,
    FANTASY_COMMAND_FLAG_ALL = UINT32_C(1) << 4,
    FANTASY_COMMAND_FLAG_COVER = UINT32_C(1) << 5,
    FANTASY_COMMAND_FLAG_INTERCEPT = UINT32_C(1) << 6,
    FANTASY_COMMAND_FLAG_COUNTER = UINT32_C(1) << 7,
    FANTASY_COMMAND_FLAG_GAUGE = UINT32_C(1) << 8,
    FANTASY_COMMAND_FLAG_SCAN = UINT32_C(1) << 9,
    FANTASY_COMMAND_FLAG_STATUS = UINT32_C(1) << 10,
    FANTASY_COMMAND_FLAG_RAGE = UINT32_C(1) << 11
};
#define FANTASY_COMMAND_FLAG_MASK_ALL \
    ((uint32_t)(FANTASY_COMMAND_FLAG_PHYSICAL | \
                FANTASY_COMMAND_FLAG_MAGICAL | \
                FANTASY_COMMAND_FLAG_HEAL | \
                FANTASY_COMMAND_FLAG_CLEANSE | \
                FANTASY_COMMAND_FLAG_ALL | \
                FANTASY_COMMAND_FLAG_COVER | \
                FANTASY_COMMAND_FLAG_INTERCEPT | \
                FANTASY_COMMAND_FLAG_COUNTER | \
                FANTASY_COMMAND_FLAG_GAUGE | \
                FANTASY_COMMAND_FLAG_SCAN | \
                FANTASY_COMMAND_FLAG_STATUS | \
                FANTASY_COMMAND_FLAG_RAGE))

typedef enum fantasy_status {
    FANTASY_STATUS_NONE = 0,
    FANTASY_STATUS_KO = 1,
    FANTASY_STATUS_POISON = 2,
    FANTASY_STATUS_SILENCE = 3,
    FANTASY_STATUS_BLIND = 4,
    FANTASY_STATUS_SLEEP = 5,
    FANTASY_STATUS_CONFUSION = 6,
    FANTASY_STATUS_BERSERK = 7,
    FANTASY_STATUS_CHARM = 8,
    FANTASY_STATUS_HASTE = 9,
    FANTASY_STATUS_SLOW = 10,
    FANTASY_STATUS_STOP = 11,
    FANTASY_STATUS_REFLECT = 12,
    FANTASY_STATUS_REGEN = 13,
    FANTASY_STATUS_SAP = 14,
    FANTASY_STATUS_FLOAT = 15,
    FANTASY_STATUS_DOOM = 16,
    FANTASY_STATUS_VANISH = 17,
    FANTASY_STATUS_COUNT = 18
} fantasy_status;

#define FANTASY_STATUS_BIT(status) \
    ((status) > FANTASY_STATUS_NONE && (status) < FANTASY_STATUS_COUNT ? \
     (UINT32_C(1) << ((unsigned int)(status) - 1u)) : UINT32_C(0))
#define FANTASY_STATUS_MASK_ALL \
    ((UINT32_C(1) << (FANTASY_STATUS_COUNT - 1u)) - UINT32_C(1))

typedef enum fantasy_time_status {
    FANTASY_TIME_NORMAL = 0,
    FANTASY_TIME_HASTE = 1,
    FANTASY_TIME_SLOW = 2,
    FANTASY_TIME_STOP = 3
} fantasy_time_status;

typedef enum fantasy_atb_mode {
    FANTASY_ATB_ACTIVE = 0,
    FANTASY_ATB_WAIT = 1
} fantasy_atb_mode;

typedef enum fantasy_atb_phase {
    FANTASY_ATB_FILLING = 0,
    FANTASY_ATB_READY = 1,
    FANTASY_ATB_SELECTING = 2,
    FANTASY_ATB_QUEUED = 3,
    FANTASY_ATB_PREPARING = 4,
    FANTASY_ATB_EXECUTING = 5,
    FANTASY_ATB_RECOVERY = 6,
    FANTASY_ATB_REMOVED = 7
} fantasy_atb_phase;

typedef enum fantasy_atb_context {
    FANTASY_ATB_CONTEXT_NONE = 0,
    FANTASY_ATB_CONTEXT_COMMAND_ROOT = 1,
    FANTASY_ATB_CONTEXT_ABILITY_LIST = 2,
    FANTASY_ATB_CONTEXT_ITEM_LIST = 3,
    FANTASY_ATB_CONTEXT_TARGET_SELECT = 4,
    FANTASY_ATB_CONTEXT_EXECUTION_LOCK = 5,
    FANTASY_ATB_CONTEXT_MANUAL_PAUSE = 6,
    FANTASY_ATB_CONTEXT_FOCUS_LOST = 7,
    FANTASY_ATB_CONTEXT_SETTINGS = 8
} fantasy_atb_context;

typedef enum fantasy_action_phase {
    FANTASY_ACTION_SELECTED = 0,
    FANTASY_ACTION_PREPARING = 1,
    FANTASY_ACTION_EXECUTING = 2,
    FANTASY_ACTION_RESOLVING = 3,
    FANTASY_ACTION_RECOVERING = 4,
    FANTASY_ACTION_COMPLETE = 5,
    FANTASY_ACTION_CANCELLED = 6
} fantasy_action_phase;

typedef enum fantasy_actor_side {
    FANTASY_ACTOR_PARTY = 0,
    FANTASY_ACTOR_ENEMY = 1
} fantasy_actor_side;

typedef enum fantasy_element {
    FANTASY_ELEMENT_NONE = 0,
    FANTASY_ELEMENT_FIRE = 1,
    FANTASY_ELEMENT_ICE = 2,
    FANTASY_ELEMENT_LIGHTNING = 3,
    FANTASY_ELEMENT_WATER = 4,
    FANTASY_ELEMENT_EARTH = 5,
    FANTASY_ELEMENT_WIND = 6,
    FANTASY_ELEMENT_HOLY = 7,
    FANTASY_ELEMENT_SHADOW = 8,
    FANTASY_ELEMENT_COUNT = 9
} fantasy_element;

#define FANTASY_ELEMENT_BIT(element) \
    ((element) > FANTASY_ELEMENT_NONE && (element) < FANTASY_ELEMENT_COUNT ? \
     (UINT32_C(1) << (unsigned int)(element)) : UINT32_C(0))
#define FANTASY_ELEMENT_MASK_ALL \
    (((UINT32_C(1) << FANTASY_ELEMENT_COUNT) - UINT32_C(1)) & \
     ~UINT32_C(1))

typedef enum fantasy_formation {
    FANTASY_FORMATION_NORMAL = 0,
    FANTASY_FORMATION_PREEMPTIVE = 1,
    FANTASY_FORMATION_BACK = 2,
    FANTASY_FORMATION_PINCER = 3,
    FANTASY_FORMATION_SIDE = 4,
    FANTASY_FORMATION_COUNT = 5
} fantasy_formation;

typedef enum fantasy_objective {
    FANTASY_OBJECTIVE_DEFEAT_ALL = 0,
    FANTASY_OBJECTIVE_SURVIVE = 1,
    FANTASY_OBJECTIVE_PROTECT = 2,
    FANTASY_OBJECTIVE_SCRIPTED = 3,
    FANTASY_OBJECTIVE_COUNT = 4
} fantasy_objective;

typedef enum fantasy_target_mode {
    FANTASY_TARGET_SELF = 0,
    FANTASY_TARGET_SINGLE_ALLY = 1,
    FANTASY_TARGET_ALL_ALLIES = 2,
    FANTASY_TARGET_SINGLE_ENEMY = 3,
    FANTASY_TARGET_ALL_ENEMIES = 4,
    FANTASY_TARGET_SIDE = 5,
    FANTASY_TARGET_RANDOM = 6,
    FANTASY_TARGET_DEAD_ALLY = 7,
    FANTASY_TARGET_ROW = 8,
    FANTASY_TARGET_EVERYONE = 9,
    FANTASY_TARGET_OBJECTIVE = 10,
    FANTASY_TARGET_MODE_COUNT = 11
} fantasy_target_mode;

typedef enum fantasy_target_selection {
    FANTASY_SELECTION_MANUAL = 0,
    FANTASY_SELECTION_AUTOMATIC = 1,
    FANTASY_SELECTION_RANDOM_STABLE = 2,
    FANTASY_SELECTION_LOWEST_HP = 3,
    FANTASY_SELECTION_HIGHEST_THREAT = 4,
    FANTASY_SELECTION_COUNT = 5
} fantasy_target_selection;

typedef enum fantasy_target_side {
    FANTASY_TARGET_SIDE_SOURCE = 0,
    FANTASY_TARGET_SIDE_ALLIED = 1,
    FANTASY_TARGET_SIDE_OPPOSING = 2,
    FANTASY_TARGET_SIDE_EITHER = 3
} fantasy_target_side;

typedef enum fantasy_target_row {
    FANTASY_TARGET_ROW_FRONT = 0,
    FANTASY_TARGET_ROW_BACK = 1,
    FANTASY_TARGET_ROW_EITHER = 2
} fantasy_target_row;

typedef enum fantasy_split_power {
    FANTASY_SPLIT_NONE = 0,
    FANTASY_SPLIT_DIVIDE_BY_TARGETS = 1,
    FANTASY_SPLIT_SCALED_GROUP = 2
} fantasy_split_power;

typedef enum fantasy_effect_kind {
    FANTASY_EFFECT_DAMAGE = 0,
    FANTASY_EFFECT_HEAL = 1,
    FANTASY_EFFECT_REVIVE = 2,
    FANTASY_EFFECT_ADD_STATUS = 3,
    FANTASY_EFFECT_REMOVE_STATUS = 4,
    FANTASY_EFFECT_MODIFY_GAUGE = 5,
    FANTASY_EFFECT_MODIFY_RESOURCE = 6,
    FANTASY_EFFECT_MOVE_ROW = 7,
    FANTASY_EFFECT_ESCAPE = 8,
    FANTASY_EFFECT_SCAN = 9,
    FANTASY_EFFECT_TRANSFORM = 10,
    FANTASY_EFFECT_SPAWN = 11,
    FANTASY_EFFECT_REMOVE = 12,
    FANTASY_EFFECT_SET_BATTLE_FLAG = 13,
    FANTASY_EFFECT_KIND_COUNT = 14
} fantasy_effect_kind;

enum {
    FANTASY_EFFECT_FLAG_MAGICAL = UINT32_C(1) << 0,
    FANTASY_EFFECT_FLAG_PHYSICAL = UINT32_C(1) << 1,
    FANTASY_EFFECT_FLAG_NO_REACTION = UINT32_C(1) << 2,
    FANTASY_EFFECT_FLAG_PERIODIC = UINT32_C(1) << 3,
    FANTASY_EFFECT_FLAG_ATTACK = UINT32_C(1) << 4,
    FANTASY_EFFECT_FLAG_COVERED = UINT32_C(1) << 5,
    FANTASY_EFFECT_FLAG_UNREFLECTABLE = UINT32_C(1) << 6,
    FANTASY_EFFECT_FLAG_DRAIN = UINT32_C(1) << 7,
    FANTASY_EFFECT_FLAG_PERCENTAGE = UINT32_C(1) << 8
};
#define FANTASY_EFFECT_FLAG_MASK_ALL \
    ((uint32_t)(FANTASY_EFFECT_FLAG_MAGICAL | \
                FANTASY_EFFECT_FLAG_PHYSICAL | \
                FANTASY_EFFECT_FLAG_NO_REACTION | \
                FANTASY_EFFECT_FLAG_PERIODIC | \
                FANTASY_EFFECT_FLAG_ATTACK | \
                FANTASY_EFFECT_FLAG_COVERED | \
                FANTASY_EFFECT_FLAG_UNREFLECTABLE | \
                FANTASY_EFFECT_FLAG_DRAIN | \
                FANTASY_EFFECT_FLAG_PERCENTAGE))

/*
 * Version-11 saves can contain the original byte-at-eight outcome encoding.
 * Newly emitted entries carry FANTASY_LOG_FORMAT_EXPLAINED and keep outcome
 * data clear of effect flags such as PERCENTAGE.
 */
#define FANTASY_LOG_LEGACY_ELEMENT_OUTCOME_SHIFT 8u
#define FANTASY_LOG_ELEMENT_OUTCOME_SHIFT 16u

enum {
    FANTASY_LOG_DETAIL_SOURCE_BACK = UINT32_C(1) << 24,
    FANTASY_LOG_DETAIL_TARGET_BACK = UINT32_C(1) << 25,
    FANTASY_LOG_DETAIL_SOURCE_BLIND = UINT32_C(1) << 26,
    FANTASY_LOG_DETAIL_SOURCE_BERSERK = UINT32_C(1) << 27,
    FANTASY_LOG_DETAIL_TARGET_DEFEND = UINT32_C(1) << 28,
    FANTASY_LOG_DETAIL_TARGET_VANISH = UINT32_C(1) << 29,
    FANTASY_LOG_DETAIL_TARGET_FLOAT = UINT32_C(1) << 30
};
#define FANTASY_LOG_FORMAT_EXPLAINED (UINT32_C(1) << 31)
#define FANTASY_LOG_DAMAGE_DETAIL_MASK \
    ((uint32_t)(FANTASY_LOG_DETAIL_SOURCE_BACK | \
                FANTASY_LOG_DETAIL_TARGET_BACK | \
                FANTASY_LOG_DETAIL_SOURCE_BLIND | \
                FANTASY_LOG_DETAIL_SOURCE_BERSERK | \
                FANTASY_LOG_DETAIL_TARGET_DEFEND | \
                FANTASY_LOG_DETAIL_TARGET_VANISH | \
                FANTASY_LOG_DETAIL_TARGET_FLOAT))

#define FANTASY_LOG_STATUS_RESULT_SHIFT 28u
#define FANTASY_LOG_STATUS_RESULT_MASK \
    (UINT32_C(3) << FANTASY_LOG_STATUS_RESULT_SHIFT)

typedef enum fantasy_log_status_result {
    FANTASY_LOG_STATUS_APPLIED = 0,
    FANTASY_LOG_STATUS_RESISTED = 1,
    FANTASY_LOG_STATUS_REMOVED = 2,
    FANTASY_LOG_STATUS_MISSED = 3
} fantasy_log_status_result;

typedef enum fantasy_element_outcome {
    FANTASY_ELEMENT_NORMAL = 0,
    FANTASY_ELEMENT_WEAK = 1,
    FANTASY_ELEMENT_RESIST = 2,
    FANTASY_ELEMENT_IMMUNE = 3,
    FANTASY_ELEMENT_ABSORB = 4
} fantasy_element_outcome;

/*
 * Spec 9.10 outcome callouts. FANTASY_ATTACK_OUTCOME_HIT carries a damage
 * numeral; every other non-NONE value is a compact-font word drawn instead
 * of a numeral. NONE means no attack result is currently on screen.
 */
typedef enum fantasy_attack_outcome {
    FANTASY_ATTACK_OUTCOME_NONE = 0,
    FANTASY_ATTACK_OUTCOME_HIT = 1,
    FANTASY_ATTACK_OUTCOME_MISS = 2,
    FANTASY_ATTACK_OUTCOME_BLOCK = 3,
    FANTASY_ATTACK_OUTCOME_ABSORB = 4,
    FANTASY_ATTACK_OUTCOME_IMMUNE = 5,
    FANTASY_ATTACK_OUTCOME_REFLECT = 6,
    FANTASY_ATTACK_OUTCOME_COUNT = 7
} fantasy_attack_outcome;

enum {
    FANTASY_TRAIT_NONE = 0,
    FANTASY_TRAIT_COVER = UINT32_C(1) << 0,
    FANTASY_TRAIT_COUNTER = UINT32_C(1) << 1,
    FANTASY_TRAIT_FINAL_ACTION = UINT32_C(1) << 2,
    FANTASY_TRAIT_REPLACE_ATTACK = UINT32_C(1) << 3,
    FANTASY_TRAIT_TRANSFORM = UINT32_C(1) << 4,
    FANTASY_TRAIT_SPAWN_ADD = UINT32_C(1) << 5,
    FANTASY_TRAIT_INTERCEPT = UINT32_C(1) << 6
};
#define FANTASY_TRAIT_MASK_ALL \
    ((uint32_t)(FANTASY_TRAIT_COVER | FANTASY_TRAIT_COUNTER | \
                FANTASY_TRAIT_FINAL_ACTION | \
                FANTASY_TRAIT_REPLACE_ATTACK | \
                FANTASY_TRAIT_TRANSFORM | FANTASY_TRAIT_SPAWN_ADD | \
                FANTASY_TRAIT_INTERCEPT))

typedef enum fantasy_battle_log_kind {
    FANTASY_LOG_DAMAGE = 0,
    FANTASY_LOG_HEAL = 1,
    FANTASY_LOG_STATUS = 2,
    FANTASY_LOG_REACTION = 3,
    FANTASY_LOG_SCAN = 4,
    FANTASY_LOG_TRANSFORM = 5,
    FANTASY_LOG_OBJECTIVE = 6,
    FANTASY_LOG_KIND_COUNT = 7
} fantasy_battle_log_kind;

typedef enum fantasy_spell {
    FANTASY_SPELL_CRESCENT = 0,
    FANTASY_SPELL_FIRE = 1,
    FANTASY_SPELL_BLIZZARD = 2,
    FANTASY_SPELL_CURE = 3,
    FANTASY_SPELL_ESUNA = 4,
    FANTASY_SPELL_THUNDER = 5,
    FANTASY_SPELL_TIDE = 6,
    FANTASY_SPELL_STONEWAKE = 7,
    FANTASY_SPELL_GALE = 8,
    FANTASY_SPELL_RADIANCE = 9,
    FANTASY_SPELL_UMBRAL = 10,
    FANTASY_SPELL_MEND = 11,
    FANTASY_SPELL_RETURN = 12,
    FANTASY_SPELL_HASTE = 13,
    FANTASY_SPELL_SLOW = 14,
    FANTASY_SPELL_SILENCE = 15,
    FANTASY_SPELL_SLEEP = 16,
    FANTASY_SPELL_DRAIN = 17,
    FANTASY_SPELL_GRAVITY = 18,
    FANTASY_SPELL_VANISH = 19,
    FANTASY_SPELL_SCAN = 20,
    FANTASY_SPELL_WAYSTEP = 21,
    FANTASY_SPELL_AETHERWELL = 22,
    FANTASY_SPELL_REGEN = 23,
    FANTASY_SPELL_REKINDLE = 24,
    FANTASY_SPELL_CLEARWATER = 25,
    FANTASY_SPELL_STILLPOINT = 26,
    FANTASY_SPELL_ROOTDRAW = 27,
    FANTASY_SPELL_HALF_LIGHT = 28,
    FANTASY_SPELL_APPRAISE = 29,
    FANTASY_SPELL_HEARTHPATH = 30,
    FANTASY_SPELL_DEEPWELL = 31
} fantasy_spell;

typedef enum fantasy_gear_slot {
    FANTASY_GEAR_SLOT_WEAPON = 0,
    FANTASY_GEAR_SLOT_OFFHAND = 1,
    FANTASY_GEAR_SLOT_HEAD = 2,
    FANTASY_GEAR_SLOT_BODY = 3,
    FANTASY_GEAR_SLOT_RELIC = 4,
    FANTASY_GEAR_SLOT_COUNT = 5
} fantasy_gear_slot;

enum {
    FANTASY_GEAR_HOOK_ONE_HAND = UINT32_C(1) << 0,
    FANTASY_GEAR_HOOK_TWO_HAND = UINT32_C(1) << 1,
    FANTASY_GEAR_HOOK_RANGED = UINT32_C(1) << 2,
    FANTASY_GEAR_HOOK_SHIELD = UINT32_C(1) << 3,
    FANTASY_GEAR_HOOK_DUAL_WIELD = UINT32_C(1) << 4,
    FANTASY_GEAR_HOOK_TWO_HAND_BOOST = UINT32_C(1) << 5,
    FANTASY_GEAR_HOOK_HALF_MP = UINT32_C(1) << 6,
    FANTASY_GEAR_HOOK_COVER = UINT32_C(1) << 7,
    FANTASY_GEAR_HOOK_COUNTER = UINT32_C(1) << 8,
    FANTASY_GEAR_HOOK_ENCOUNTER_HALF = UINT32_C(1) << 9,
    FANTASY_GEAR_HOOK_ENCOUNTER_NONE = UINT32_C(1) << 10,
    FANTASY_GEAR_HOOK_COMMAND_ADD = UINT32_C(1) << 11,
    FANTASY_GEAR_HOOK_COMMAND_REPLACE = UINT32_C(1) << 12
};
#define FANTASY_GEAR_HOOK_MASK_ALL \
    ((UINT32_C(1) << 13) - UINT32_C(1))

typedef enum fantasy_weapon_style {
    FANTASY_WEAPON_UNARMED = 0,
    FANTASY_WEAPON_ONE_HAND = 1,
    FANTASY_WEAPON_TWO_HAND = 2,
    FANTASY_WEAPON_DUAL_WIELD = 3,
    FANTASY_WEAPON_RANGED = 4,
    FANTASY_WEAPON_STYLE_COUNT = 5
} fantasy_weapon_style;

typedef enum fantasy_loadout_focus {
    FANTASY_LOADOUT_FOCUS_SUMMON = FANTASY_LOADOUT_SLOT_COUNT,
    FANTASY_LOADOUT_FOCUS_OPTIMIZE = 7,
    FANTASY_LOADOUT_FOCUS_REMOVE_ALL = 8,
    FANTASY_LOADOUT_FOCUS_PRESET = 9,
    FANTASY_LOADOUT_FOCUS_SWAP = 10,
    FANTASY_LOADOUT_FOCUS_SORT = 11,
    FANTASY_LOADOUT_FOCUS_COUNT = 12
} fantasy_loadout_focus;

typedef enum fantasy_loadout_strategy {
    FANTASY_LOADOUT_CATALOG = 0,
    FANTASY_LOADOUT_POWER = 1,
    FANTASY_LOADOUT_GUARD = 2,
    FANTASY_LOADOUT_STRATEGY_COUNT = 3
} fantasy_loadout_strategy;

typedef struct fantasy_gear_preview {
    int gear;
    int attack_delta;
    int defense_delta;
    int magic_delta;
    int magic_defense_delta;
    int speed_delta;
    int hit_delta;
    int evasion_delta;
    fantasy_weapon_style weapon_style;
    bool clears_offhand;
} fantasy_gear_preview;

enum {
    FANTASY_SPELL_FLAG_PHYSICAL = UINT32_C(1) << 0,
    FANTASY_SPELL_FLAG_MAGICAL = UINT32_C(1) << 1,
    FANTASY_SPELL_FLAG_REFLECTABLE = UINT32_C(1) << 2,
    FANTASY_SPELL_FLAG_FIELD = UINT32_C(1) << 3,
    FANTASY_SPELL_FLAG_DRAIN = UINT32_C(1) << 4,
    FANTASY_SPELL_FLAG_PERCENTAGE = UINT32_C(1) << 5,
    FANTASY_SPELL_FLAG_INSTANT = UINT32_C(1) << 6
};
#define FANTASY_SPELL_FLAG_MASK_ALL \
    ((UINT32_C(1) << 7) - UINT32_C(1))

enum {
    FANTASY_SPELL_SOURCE_INNATE = UINT32_C(1) << 0,
    FANTASY_SPELL_SOURCE_EQUIPMENT = UINT32_C(1) << 1,
    FANTASY_SPELL_SOURCE_COMMAND = UINT32_C(1) << 2,
    FANTASY_SPELL_SOURCE_SUMMON = UINT32_C(1) << 3,
    FANTASY_SPELL_SOURCE_LEARNING = UINT32_C(1) << 4,
    FANTASY_SPELL_SOURCE_PERMANENT = UINT32_C(1) << 5
};

typedef enum fantasy_summon_bonus_stat {
    FANTASY_SUMMON_BONUS_HP = 0,
    FANTASY_SUMMON_BONUS_MP = 1,
    FANTASY_SUMMON_BONUS_ATTACK = 2,
    FANTASY_SUMMON_BONUS_MAGIC = 3,
    FANTASY_SUMMON_BONUS_SPEED = 4,
    FANTASY_SUMMON_BONUS_STAT_COUNT = 5
} fantasy_summon_bonus_stat;

typedef enum fantasy_party_information_page {
    FANTASY_PARTY_INFORMATION_LOADOUT = 0,
    FANTASY_PARTY_INFORMATION_STATUS = 1,
    FANTASY_PARTY_INFORMATION_AFFINITIES = 2,
    FANTASY_PARTY_INFORMATION_COMMANDS = 3,
    FANTASY_PARTY_INFORMATION_MAGIC = 4,
    FANTASY_PARTY_INFORMATION_SUMMON = 5,
    FANTASY_PARTY_INFORMATION_PAGE_COUNT = 6
} fantasy_party_information_page;

typedef enum fantasy_ability_sort {
    FANTASY_ABILITY_SORT_CATALOG = 0,
    FANTASY_ABILITY_SORT_NAME = 1,
    FANTASY_ABILITY_SORT_MP_COST = 2,
    FANTASY_ABILITY_SORT_PROGRESS = 3,
    FANTASY_ABILITY_SORT_COUNT = 4
} fantasy_ability_sort;

typedef enum fantasy_ability_filter {
    FANTASY_ABILITY_FILTER_DISCOVERED = 0,
    FANTASY_ABILITY_FILTER_LEARNED = 1,
    FANTASY_ABILITY_FILTER_LEARNABLE = 2,
    FANTASY_ABILITY_FILTER_COUNT = 3
} fantasy_ability_filter;

#define FANTASY_PARTY_INFORMATION_LINE_COUNT 8
#define FANTASY_PARTY_INFORMATION_CURSOR_SPAN \
    (FANTASY_PARTY_INFORMATION_PAGE_COUNT * FANTASY_SPELL_COUNT)
#define FANTASY_PARTY_INFORMATION_BASE_CURSOR_LIMIT \
    (FANTASY_LOADOUT_STRATEGY_COUNT * \
     FANTASY_PARTY_INFORMATION_CURSOR_SPAN)
#define FANTASY_LOADOUT_MENU_CURSOR_LIMIT \
    (FANTASY_PARTY_INFORMATION_BASE_CURSOR_LIMIT * \
     FANTASY_ABILITY_SORT_COUNT * FANTASY_ABILITY_FILTER_COUNT)

typedef enum fantasy_inventory_item {
    FANTASY_ITEM_POTION = 0,
    FANTASY_ITEM_ETHER = 1,
    FANTASY_ITEM_ANTIDOTE = 2,
    FANTASY_ITEM_PHOENIX = 3
} fantasy_inventory_item;

typedef enum fantasy_item_role {
    FANTASY_ITEM_ROLE_RECOVERY = 0,
    FANTASY_ITEM_ROLE_ATTACK = 1,
    FANTASY_ITEM_ROLE_CURE = 2,
    FANTASY_ITEM_ROLE_SUPPORT = 3,
    FANTASY_ITEM_ROLE_ESCAPE = 4,
    FANTASY_ITEM_ROLE_TEACHING = 5,
    FANTASY_ITEM_ROLE_SCRIPTED = 6,
    FANTASY_ITEM_ROLE_KEY = 7,
    FANTASY_ITEM_ROLE_COUNT = 8
} fantasy_item_role;

typedef enum fantasy_item_policy {
    FANTASY_ITEM_CONSUME = 0,
    FANTASY_ITEM_REUSABLE = 1,
    FANTASY_ITEM_KEY = 2,
    FANTASY_ITEM_POLICY_COUNT = 3
} fantasy_item_policy;

enum {
    FANTASY_ITEM_USE_FIELD = UINT32_C(1) << 0,
    FANTASY_ITEM_USE_BATTLE = UINT32_C(1) << 1,
    FANTASY_ITEM_USE_SCRIPTED = UINT32_C(1) << 2
};
#define FANTASY_ITEM_USE_MASK_ALL \
    ((uint32_t)(FANTASY_ITEM_USE_FIELD | FANTASY_ITEM_USE_BATTLE | \
                FANTASY_ITEM_USE_SCRIPTED))

typedef enum fantasy_protected_record_kind {
    FANTASY_PROTECTED_KEY_GOOD = 0,
    FANTASY_PROTECTED_COVENANT = 1,
    FANTASY_PROTECTED_RECORD_KIND_COUNT = 2
} fantasy_protected_record_kind;

typedef enum fantasy_protected_disposition {
    FANTASY_PROTECTED_DROP = 0,
    FANTASY_PROTECTED_SELL = 1,
    FANTASY_PROTECTED_DISPOSITION_COUNT = 2
} fantasy_protected_disposition;

typedef enum fantasy_world_state {
    FANTASY_WORLD_CROWNED = 0,
    FANTASY_WORLD_OVERPRINT = 1,
    FANTASY_WORLD_MANYROAD = 2
} fantasy_world_state;

enum {
    FANTASY_TERRAIN_LAND = UINT32_C(1) << 0,
    FANTASY_TERRAIN_SHALLOW = UINT32_C(1) << 1,
    FANTASY_TERRAIN_DEEP = UINT32_C(1) << 2,
    FANTASY_TERRAIN_MOUNTAIN = UINT32_C(1) << 3
};
#define FANTASY_TERRAIN_MASK_ALL \
    ((uint32_t)(FANTASY_TERRAIN_LAND | FANTASY_TERRAIN_SHALLOW | \
                FANTASY_TERRAIN_DEEP | FANTASY_TERRAIN_MOUNTAIN))

typedef enum fantasy_encounter_policy {
    FANTASY_ENCOUNTERS_NORMAL = 0,
    FANTASY_ENCOUNTERS_HALF = 1,
    FANTASY_ENCOUNTERS_NONE = 2
} fantasy_encounter_policy;

typedef enum fantasy_service_kind {
    FANTASY_SERVICE_INN = 0,
    FANTASY_SERVICE_SHOP = 1,
    FANTASY_SERVICE_INFORMATION = 2,
    FANTASY_SERVICE_FORMATION = 3,
    FANTASY_SERVICE_CHECKPOINT = 4,
    FANTASY_SERVICE_KIND_COUNT = 5
} fantasy_service_kind;

typedef enum fantasy_town_service_role {
    FANTASY_TOWN_SERVICE_SHOP = 0,
    FANTASY_TOWN_SERVICE_INN = 1,
    FANTASY_TOWN_SERVICE_INFORMATION = 2,
    FANTASY_TOWN_SERVICE_FORMATION = 3,
    FANTASY_TOWN_SERVICE_CHECKPOINT = 4,
    FANTASY_TOWN_SERVICE_ROLE_COUNT = 5
} fantasy_town_service_role;

typedef enum fantasy_encounter_template_role {
    FANTASY_ENCOUNTER_ROLE_PATROL = 0,
    FANTASY_ENCOUNTER_ROLE_ADVANTAGE = 1,
    FANTASY_ENCOUNTER_ROLE_HAZARD = 2,
    FANTASY_ENCOUNTER_ROLE_CROSSFIRE = 3,
    FANTASY_ENCOUNTER_ROLE_BOSS = 4,
    FANTASY_ENCOUNTER_TEMPLATE_ROLE_COUNT = 5
} fantasy_encounter_template_role;

enum {
    FANTASY_ENEMY_SPRITE_ROW_COUNT = 100,
    GAME_ENEMY_FAMILY_COUNT = 50,
    GAME_ENEMY_BOSS_VISUAL_START = 100,
    GAME_ENEMY_BOSS_VISUAL_COUNT = 24,
    GAME_ENEMY_FALLBACK_VISUAL = 124,
    GAME_ENEMY_VISUAL_IDENTITY_COUNT = 125,
    GAME_ENEMY_POSE_COUNT = 3,
    GAME_ENEMY_IDENTITIES_PER_ATLAS_ROW = 5,
    GAME_ENEMY_ATLAS_COLUMNS = 15,
    GAME_ENEMY_ATLAS_ROWS = 25,
    GAME_ENEMY_CELL_WIDTH = 96,
    GAME_ENEMY_CELL_HEIGHT = 112
};

typedef enum fantasy_event_opcode {
    FANTASY_EVENT_OP_DIALOGUE = 0,
    FANTASY_EVENT_OP_CHOICE = 1,
    FANTASY_EVENT_OP_ACTOR_SPAWN = 2,
    FANTASY_EVENT_OP_ACTOR_MOVE = 3,
    FANTASY_EVENT_OP_ACTOR_POSE = 4,
    FANTASY_EVENT_OP_PARTY = 5,
    FANTASY_EVENT_OP_ROSTER = 6,
    FANTASY_EVENT_OP_CAMERA = 7,
    FANTASY_EVENT_OP_WAIT = 8,
    FANTASY_EVENT_OP_AUDIO = 9,
    FANTASY_EVENT_OP_EFFECT = 10,
    FANTASY_EVENT_OP_FLAG = 11,
    FANTASY_EVENT_OP_VARIABLE = 12,
    FANTASY_EVENT_OP_GOODS = 13,
    FANTASY_EVENT_OP_MONEY = 14,
    FANTASY_EVENT_OP_BATTLE = 15,
    FANTASY_EVENT_OP_TRANSITION = 16,
    FANTASY_EVENT_OP_VEHICLE = 17,
    FANTASY_EVENT_OP_BRANCH = 18,
    FANTASY_EVENT_OP_SERVICE = 19,
    FANTASY_EVENT_OP_WORLD = 20,
    FANTASY_EVENT_OP_PARTY_SWITCH = 21,
    FANTASY_EVENT_OP_CHECKPOINT = 22,
    FANTASY_EVENT_OP_END = 23,
    FANTASY_EVENT_OP_OBJECTIVE = 24,
    FANTASY_EVENT_OP_CINEMATIC = 25,
    FANTASY_EVENT_OP_FORM = 26,
    FANTASY_EVENT_OP_BRANCH_FLAG = 27,
    FANTASY_EVENT_OP_WAGER = 28,
    FANTASY_EVENT_OP_INSPECT = 29,
    FANTASY_EVENT_OP_PARTY_FLEX = 30,
    FANTASY_EVENT_OP_COUNT = 31
} fantasy_event_opcode;

typedef enum fantasy_event_state_kind {
    FANTASY_EVENT_STATE_INVENTORY = 0,
    FANTASY_EVENT_STATE_PARTY_OWNER = 1,
    FANTASY_EVENT_STATE_ROSTER_STATE = 2,
    FANTASY_EVENT_STATE_BOSS_STATE = 3,
    FANTASY_EVENT_STATE_WORLD_STATE = 4,
    FANTASY_EVENT_STATE_OBJECTIVE = 5,
    FANTASY_EVENT_STATE_COUNT = 6
} fantasy_event_state_kind;

typedef enum fantasy_event_kind {
    FANTASY_EVENT_DIALOGUE = 0,
    FANTASY_EVENT_TRANSITION = 1,
    FANTASY_EVENT_SHOP = 2,
    FANTASY_EVENT_SAVE_POINT = 3,
    FANTASY_EVENT_BOSS = 4,
    FANTASY_EVENT_VEHICLE = 5,
    FANTASY_EVENT_CHEST = 6,
    FANTASY_EVENT_CUTSCENE = 7,
    FANTASY_EVENT_SCRIPT = 8,
    FANTASY_EVENT_SERVICE = 9
} fantasy_event_kind;

typedef enum fantasy_map_interaction_kind {
    FANTASY_MAP_INTERACTION_TREASURE = 0,
    FANTASY_MAP_INTERACTION_HIDDEN = 1,
    FANTASY_MAP_INTERACTION_SWITCH = 2,
    FANTASY_MAP_INTERACTION_DOOR = 3,
    FANTASY_MAP_INTERACTION_HAZARD = 4,
    FANTASY_MAP_INTERACTION_ONE_WAY = 5,
    FANTASY_MAP_INTERACTION_PUZZLE = 6,
    FANTASY_MAP_INTERACTION_SHORTCUT = 7,
    FANTASY_MAP_INTERACTION_KIND_COUNT = 8
} fantasy_map_interaction_kind;

typedef struct game_profile {
    const char *id;
    const char *title;
    const char *tagline;
    const char *objective;
    const char *audio_paths[GAME_AUDIO_CUE_COUNT];
    const char *music_paths[GAME_MUSIC_TRACK_COUNT];
    uint32_t background;
    uint32_t panel;
    uint32_t ground;
    uint32_t wall;
    uint32_t hazard;
    uint32_t accent;
    uint32_t player;
    uint32_t enemy;
    uint32_t text;
} game_profile;

typedef struct fantasy_world_data {
    const char *id;
    const char *name;
    const char *description;
    int music;
    int backdrop;
} fantasy_world_data;

typedef struct fantasy_zone_variant_data {
    const char *name;
    int encounter_region;
    int music;
    int backdrop;
    const char *rows[GAME_WORLD_ROWS];
} fantasy_zone_variant_data;

typedef struct fantasy_zone_data {
    const char *id;
    const char *kind;
    fantasy_zone_variant_data variants[FANTASY_WORLD_STATE_COUNT];
} fantasy_zone_data;

#define GAME_FIELD_MAP_CELL_COUNT (GAME_WORLD_ROWS * GAME_WORLD_COLUMNS)

/*
 * An authored visual map document (spec 16.2), compiled from
 * content/field_maps.json by tools/compile_field_maps.py. It is presentation
 * only: the compiler checks every authored cell against the campaign grid, so
 * a structure tile always lands on a '#' and a ground tile never does, and the
 * record can never move a wall, a door or an interaction.
 *
 * Each layer holds -1 where nothing is authored. base always falls back to the
 * shared variant hash there; the fallback flags say whether the remaining
 * layers do the same (1) or stay empty (0), which is how a map declares "this
 * town is clear" instead of inheriting scattered weather.
 */
typedef struct fantasy_field_map {
    const char *zone_id;
    const char *world_id;
    const char *name;
    int zone;
    int world;
    unsigned char decoration_fallback;
    unsigned char overhead_fallback;
    unsigned char weather_fallback;
    int16_t base[GAME_FIELD_MAP_CELL_COUNT];
    unsigned char base_animated[GAME_FIELD_MAP_CELL_COUNT];
    int16_t decoration[GAME_FIELD_MAP_CELL_COUNT];
    int16_t overhead[GAME_FIELD_MAP_CELL_COUNT];
    int16_t weather[GAME_FIELD_MAP_CELL_COUNT];
    unsigned char weather_animated[GAME_FIELD_MAP_CELL_COUNT];
} fantasy_field_map;

typedef struct fantasy_field_box {
    int x;
    int y;
    int width;
    int height;
} fantasy_field_box;

typedef struct fantasy_speaker_data {
    const char *id;
    const char *name;
    const char *role;
    int region;
    int sprite;
    int portrait;
} fantasy_speaker_data;

typedef struct fantasy_event_data {
    const char *id;
    int zone;
    int x;
    int y;
    fantasy_event_kind kind;
    uint32_t world_mask;
    int arg;
    int flag;
    uint32_t requires[FANTASY_STORY_FLAG_WORD_COUNT];
    uint32_t forbids[FANTASY_STORY_FLAG_WORD_COUNT];
    int next_zone;
    int next_x;
    int next_y;
    int script_start;
    int script_count;
    int skip_start;
    int skip_count;
    int speakers[3];
    uint8_t expressions[3];
    const char *lines[3];
} fantasy_event_data;

typedef struct fantasy_map_interaction_data {
    const char *id;
    int zone;
    int x;
    int y;
    fantasy_map_interaction_kind kind;
    uint32_t world_mask;
    int flag;
    uint32_t requires[FANTASY_STORY_FLAG_WORD_COUNT];
    uint32_t forbids[FANTASY_STORY_FLAG_WORD_COUNT];
    int arg;
    int value;
    int next_zone;
    int next_x;
    int next_y;
    const char *text;
    const char *locked_text;
} fantasy_map_interaction_data;

typedef struct fantasy_dungeon_template_data {
    const char *id;
    int zone;
    fantasy_world_state world;
    int encounter_region;
    int roles[FANTASY_MAP_INTERACTION_KIND_COUNT];
    int scripted_battle_event;
    int checkpoint_event;
    int boss_flag;
    int recovery_interaction;
} fantasy_dungeon_template_data;

typedef struct fantasy_town_template_data {
    const char *id;
    int zone;
    fantasy_world_state world;
    int events[FANTASY_TOWN_SERVICE_ROLE_COUNT];
    int services[FANTASY_TOWN_SERVICE_ROLE_COUNT];
} fantasy_town_template_data;

typedef struct fantasy_encounter_template_data {
    const char *id;
    int zone;
    fantasy_world_state world;
    int encounter_region;
    int encounters[FANTASY_ENCOUNTER_TEMPLATE_ROLE_COUNT];
    int clue_event;
    int scripted_battle_event;
    int checkpoint_event;
    int clue_flag;
    int boss_flag;
} fantasy_encounter_template_data;

typedef struct fantasy_character_story_data {
    const char *id;
    int member;
    int event;
    int completion_flag;
    int art_command;
} fantasy_character_story_data;

typedef struct fantasy_field_guide_lead_data {
    const char *id;
    const char *title;
    const char *summary;
    const char *location;
    int event;
    int critical;
    uint32_t requires[FANTASY_STORY_FLAG_WORD_COUNT];
    uint32_t completes[FANTASY_STORY_FLAG_WORD_COUNT];
} fantasy_field_guide_lead_data;

typedef struct fantasy_field_guide_tutorial_data {
    const char *id;
    const char *title;
    const char *text;
    fantasy_field_guide_unlock unlock;
    int flag;
} fantasy_field_guide_tutorial_data;

typedef struct game_field_guide_view {
    char status[20];
    char title[48];
    char location[56];
    char detail[192];
    int progress;
    int progress_total;
    int source_index;
    int revealed;
} game_field_guide_view;

typedef struct fantasy_event_instruction {
    fantasy_event_opcode op;
    int a;
    int b;
    int c;
    const char *text;
} fantasy_event_instruction;

typedef struct fantasy_encounter_region_data {
    const char *id;
    int zone;
    uint32_t world_mask;
    uint32_t terrain_mask;
    int step_min;
    int step_max;
    fantasy_element terrain;
    int backdrop;
    int encounter_count;
    int encounters[FANTASY_REGION_ENCOUNTER_CAPACITY];
} fantasy_encounter_region_data;

typedef struct fantasy_vehicle_data {
    const char *id;
    const char *name;
    const char *role;
    uint32_t movement_mask;
    uint32_t landing_mask;
    int speed;
    fantasy_encounter_policy encounters;
    uint32_t world_mask;
    int start_world;
    int start_zone;
    int start_x;
    int start_y;
    int visual;
    int audio;
} fantasy_vehicle_data;

typedef struct fantasy_air_destination_data {
    const char *id;
    const char *name;
    int vehicle;
    fantasy_world_state world;
    int zone;
    int approach_x;
    int approach_y;
    int landing_x;
    int landing_y;
    uint32_t requires[FANTASY_STORY_FLAG_WORD_COUNT];
    uint32_t forbids[FANTASY_STORY_FLAG_WORD_COUNT];
    int event;
    const char *text;
    const char *locked_text;
} fantasy_air_destination_data;

typedef struct fantasy_service_data {
    const char *id;
    const char *name;
    fantasy_service_kind kind;
    int cost;
    int shop_start;
    int shop_count;
    uint32_t world_mask;
    uint32_t requires[FANTASY_STORY_FLAG_WORD_COUNT];
    uint32_t forbids[FANTASY_STORY_FLAG_WORD_COUNT];
    int buy_percent;
    int sell_percent;
    const char *message;
} fantasy_service_data;

typedef struct fantasy_enemy_data {
    const char *name;
    int sprite;
    int level;
    int hp;
    int attack;
    int defense;
    int magic_defense;
    fantasy_element element;
    uint32_t weak_elements;
    uint32_t resist_elements;
    uint32_t immune_elements;
    uint32_t absorb_elements;
    uint32_t status_immunities;
    uint32_t traits;
    int ai_pattern;
    int xp;
    int gil;
    int magic_points;
} fantasy_enemy_data;

typedef struct fantasy_encounter_data {
    int zone;
    int boss;
    fantasy_formation formation;
    fantasy_objective objective;
    int objective_value;
    int objective_target;
    int escape_allowed;
    int enemy_count;
    int enemies[FANTASY_ENEMY_COUNT];
    int party_limit;
    int rewards_allowed;
    int reward_item;
    int reward_quantity;
    const char *on_complete_cinematic;
} fantasy_encounter_data;

typedef struct fantasy_item_data {
    const char *id;
    const char *name;
    const char *description;
    fantasy_item_role role;
    fantasy_item_policy policy;
    uint32_t use_flags;
    fantasy_effect_kind effect;
    fantasy_target_mode target_mode;
    int power;
    fantasy_element element;
    fantasy_status status;
    uint16_t chance;
    uint16_t duration;
    int resource;
    int teaches_spell;
    int price;
} fantasy_item_data;

typedef struct fantasy_shop_data {
    const char *name;
    int item;
    int price;
    int gear;
} fantasy_shop_data;

typedef struct fantasy_signature_command_data {
    const char *id;
    const char *name;
    const char *description;
    fantasy_command_behavior behavior;
    fantasy_target_mode target_mode;
    fantasy_element element;
    int power;
    int resource;
    int duration;
    uint32_t flags;
    int sequence_length;
    uint8_t sequence[FANTASY_COMMAND_SEQUENCE_CAPACITY];
    int granted_spell;
} fantasy_signature_command_data;

typedef struct fantasy_spell_data {
    const char *id;
    const char *name;
    const char *description;
    const char *category;
    int cost;
    int power;
    fantasy_element element;
    fantasy_effect_kind effect;
    fantasy_target_mode target_mode;
    fantasy_status status;
    uint16_t chance;
    uint16_t duration;
    uint32_t flags;
    int animation;
    int audio;
    int ai_value;
} fantasy_spell_data;

typedef struct fantasy_gear_data {
    const char *id;
    const char *name;
    const char *description;
    fantasy_gear_slot slot;
    int attack;
    int defense;
    int magic_power;
    int magic_defense;
    int speed;
    int max_hp;
    int max_mp;
    int hit;
    int evasion;
    uint32_t resist_elements;
    uint32_t absorb_elements;
    uint32_t immune_elements;
    uint32_t status_immunities;
    fantasy_status auto_status;
    int granted_spell;
    int granted_command;
    uint32_t hooks;
} fantasy_gear_data;

typedef struct fantasy_summon_data {
    const char *id;
    const char *name;
    const char *description;
    int cost;
    int power;
    fantasy_element element;
    fantasy_effect_kind effect;
    fantasy_target_mode target_mode;
    fantasy_status status;
    uint16_t chance;
    uint16_t duration;
    int spell_count;
    int spells[FANTASY_SUMMON_SPELL_CAPACITY];
    uint8_t learning_rates[FANTASY_SUMMON_SPELL_CAPACITY];
    fantasy_summon_bonus_stat level_bonus_stat;
    int level_bonus_amount;
    int animation;
    int audio;
} fantasy_summon_data;

typedef struct fantasy_roster_data {
    const char *id;
    const char *name;
    const char *job;
    fantasy_roster_role role;
    fantasy_control_policy control;
    int base_hp;
    int hp_growth;
    int base_mp;
    int mp_growth;
    int speed;
    int attack;
    int magic_power;
    uint32_t traits;
    uint32_t equipment_mask[FANTASY_GEAR_WORD_COUNT];
    uint32_t magic_mask;
    uint32_t summon_mask;
    int sprite;
    int initial_row;
    int initial_weapon;
    int initial_offhand;
    int initial_head;
    int initial_armor;
    int initial_accessory;
    int initial_relic2;
    int initial_summon;
    fantasy_roster_condition initial_condition;
    int initial_party;
    int initial_slot;
    bool required;
    bool equipment_locked;
    bool persistent_growth;
    int command_count;
    int commands[FANTASY_COMMAND_KIT_CAPACITY];
} fantasy_roster_data;

typedef struct fantasy_form_data {
    const char *id;
    const char *name;
    int roster_id;
    fantasy_control_policy control;
    int hp_bonus;
    int mp_bonus;
    int speed_bonus;
    int attack_bonus;
    uint32_t traits;
    int sprite;
    bool equipment_locked;
    int duration;
    int command_count;
    int commands[FANTASY_COMMAND_KIT_CAPACITY];
} fantasy_form_data;

typedef struct fantasy_party_member {
    uint32_t actor_id;
    int roster_id;
    fantasy_roster_condition condition;
    int party_owner;
    int party_slot;
    int form;
    uint32_t form_ticks;
    int hp;
    int max_hp;
    int mp;
    int max_mp;
    int level;
    int xp;
    uint32_t statuses;
    uint16_t status_ticks[FANTASY_STATUS_COUNT];
    int row;
    int weapon;
    int offhand;
    int head;
    int armor;
    int accessory;
    int relic2;
    int equipped_summon;
    uint32_t learned_spells;
    uint32_t summon_learned_spells;
    uint8_t spell_progress[FANTASY_SPELL_COUNT];
    int bonus_hp;
    int bonus_mp;
    int bonus_attack;
    int bonus_magic;
    int bonus_speed;
    int speed;
    uint32_t traits;
    int command_meter;
    uint32_t command_state;
    uint32_t learned_actions;
    uint32_t delayed_target_id;
    int delayed_ticks;
    int delayed_power;
    fantasy_element delayed_element;
    uint32_t controlled_actor_id;
} fantasy_party_member;

typedef struct fantasy_enemy {
    uint32_t actor_id;
    int hp;
    int max_hp;
    int kind;
    int phase;
    uint32_t statuses;
    uint16_t status_ticks[FANTASY_STATUS_COUNT];
    int part;
    int row;
    int speed;
} fantasy_enemy;

typedef struct fantasy_actor_ref {
    fantasy_actor_side side;
    uint32_t actor_id;
} fantasy_actor_ref;

typedef struct fantasy_target_request {
    fantasy_target_mode mode;
    fantasy_target_selection selection;
    fantasy_target_side side;
    fantasy_target_row row;
    int count;
    bool include_ko;
    bool allow_empty;
    fantasy_split_power split_power;
    uint32_t selected_actor_id;
} fantasy_target_request;

typedef struct fantasy_target_set {
    int count;
    fantasy_actor_ref actors[FANTASY_TARGET_CAPACITY];
} fantasy_target_set;

typedef struct fantasy_effect {
    fantasy_effect_kind kind;
    fantasy_target_request target;
    int power;
    uint32_t elements;
    fantasy_status status;
    uint16_t chance;
    uint16_t duration_ticks;
    int resource;
    int amount;
    uint32_t flags;
} fantasy_effect;

typedef struct fantasy_battle_log_entry {
    uint32_t tick;
    fantasy_battle_log_kind kind;
    uint32_t source_actor_id;
    uint32_t target_actor_id;
    int amount;
    fantasy_element element;
    uint32_t flags;
} fantasy_battle_log_entry;

typedef struct fantasy_atb_actor {
    uint32_t gauge;
    fantasy_atb_phase phase;
    uint32_t phase_ticks;
} fantasy_atb_actor;

typedef struct fantasy_battle_action {
    bool active;
    fantasy_actor_side side;
    int actor;
    fantasy_command command;
    int target_enemy;
    int target_party;
    uint32_t target_enemy_id;
    uint32_t target_party_id;
    int spell;
    int item;
    int summon;
    int unique_command;
    int command_input;
    fantasy_action_phase phase;
    uint32_t phase_ticks;
} fantasy_battle_action;

typedef struct fantasy_battle_input {
    uint32_t tick;
    int actor;
    fantasy_command command;
    int target_enemy;
    int target_party;
    uint32_t target_enemy_id;
    uint32_t target_party_id;
    int spell;
    int item;
    int summon;
    int unique_command;
    int command_input;
} fantasy_battle_input;

typedef struct fantasy_cinematic_page {
    const char *speaker_text_id;
    const char *speaker;
    const char *body_text_id;
    const char *body;
} fantasy_cinematic_page;

typedef struct fantasy_cinematic_data {
    const char *id;
    const char *trigger_id;
    const char *replay_key;
    const char *title_text_id;
    const char *title;
    const char *chapter_text_id;
    const char *chapter;
    const char *location_text_id;
    const char *location;
    const char *alt_text_id;
    const char *alt_text;
    const char *runtime_path;
    const char *hd_path;
    uint32_t requires_world_flags;
    const char *completion_id;
    uint32_t completion_world_flags;
    int completion_quest_stage;
    const char *completion_message_text_id;
    const char *completion_message;
    int fallback_zone;
    int page_count;
    bool skippable;
    fantasy_cinematic_page pages[GAME_CINEMATIC_PAGE_CAPACITY];
} fantasy_cinematic_data;

typedef struct fantasy_event_actor {
    int x;
    int y;
    int pose;
    int visible;
} fantasy_event_actor;

typedef struct fantasy_telemetry {
    uint64_t session_ticks;
    uint64_t battle_ticks;
    uint64_t ready_wait_ticks;
    uint64_t enemy_ready_ticks;
    uint64_t low_hp_ticks;
    uint64_t xp_awarded;
    uint64_t learning_points_awarded;
    uint64_t spell_progress_gained;
    uint64_t gil_earned;
    uint64_t gil_spent;
    uint64_t defeat_gil_lost;
    uint32_t encounters_started;
    uint32_t party_commands[FANTASY_COMMAND_COUNT];
    uint32_t enemy_actions;
    uint32_t maximum_ready_queue;
    uint32_t roster_encounters[FANTASY_ROSTER_COUNT];
    uint32_t gear_encounters[FANTASY_GEAR_COUNT];
    uint32_t summon_encounters[FANTASY_SUMMON_COUNT];
    uint32_t level_ups;
    uint32_t catchup_levels;
    uint32_t spells_learned;
    uint32_t purchases;
    uint32_t inn_visits;
    uint32_t items_acquired;
    uint32_t gear_acquired;
    uint32_t events_completed;
    uint32_t story_flags_gained;
    uint32_t cinematics_completed;
    uint32_t world_changes;
    uint32_t maximum_quest_stage;
    uint32_t victories;
    uint32_t defeats;
    uint32_t escapes;
    uint32_t knockouts;
    uint32_t observed_ko_mask;
    uint32_t observed_story_flags[FANTASY_STORY_FLAG_WORD_COUNT];
} fantasy_telemetry;

typedef struct game_save_preview {
    game_save_preview_status status;
    uint32_t tick;
    uint32_t steps;
    uint32_t payload_crc;
    int quest_stage;
    int leader_roster_id;
    int leader_level;
    fantasy_world_state world_state;
    char location[GAME_SAVE_PREVIEW_LOCATION_CAPACITY];
} game_save_preview;

typedef struct game_state {
    int player_x;
    int player_y;
    int zone;
    int checkpoint_x;
    int checkpoint_y;
    int checkpoint_zone;
    fantasy_world_state checkpoint_world;
    int gil;
    int quest_stage;
    uint32_t world_flags;
    uint32_t event_flags;
    uint32_t extended_flags[FANTASY_STORY_FLAG_WORD_COUNT - 1];
    uint32_t steps;
    uint32_t tick;
    game_player_facing player_facing;
    uint32_t walk_ticks;
    uint32_t walk_phase;
    uint32_t rng;
    game_mode mode;
    fantasy_party_member party[FANTASY_ROSTER_COUNT];
    fantasy_enemy enemies[FANTASY_ENEMY_COUNT];
    int inventory[FANTASY_INVENTORY_COUNT];
    uint32_t gear_owned[FANTASY_GEAR_WORD_COUNT];
    uint8_t gear_inventory[FANTASY_GEAR_COUNT];
    int active_member;
    int enemy_count;
    int battle_round;
    uint32_t defend_mask;
    int selected_enemy;
    int selected_party;
    int selected_spell;
    int selected_item;
    int selected_summon;
    int selected_unique;
    int command_input;
    int encounter_id;
    int boss_phase;
    int dialogue_event;
    int dialogue_line;
    int shop_id;
    int menu_index;
    int menu_slot;
    int menu_spell;
    game_prompt_device prompt_device;
    int input_command_cursor;
    int input_system_open;
    int input_system_cursor;
    int input_settings_context;
    int input_turn_armed;
    int save_browser_load;
    int save_entry_cursor;
    game_save_preview save_previews[GAME_SAVE_ENTRY_COUNT];
    int field_guide_page;
    int field_guide_cursor;
    int formation_cursor;
    int formation_slot;
    int active_party_group;
    uint32_t party_required[FANTASY_PARTY_GROUP_COUNT];
    int party_minimum[FANTASY_PARTY_GROUP_COUNT];
    fantasy_world_state world_state;
    uint32_t vehicle_unlocked;
    int vehicle_mode;
    int vehicle_zone[FANTASY_VEHICLE_COUNT];
    int vehicle_x[FANTASY_VEHICLE_COUNT];
    int vehicle_y[FANTASY_VEHICLE_COUNT];
    int party_zone[FANTASY_PARTY_GROUP_COUNT];
    int party_x[FANTASY_PARTY_GROUP_COUNT];
    int party_y[FANTASY_PARTY_GROUP_COUNT];
    int party_vehicle[FANTASY_PARTY_GROUP_COUNT];
    uint32_t party_position_mask;
    int encounter_region;
    uint16_t encounter_meter;
    uint16_t encounter_target;
    int event_script;
    int event_pc;
    int event_wait;
    int event_choice;
    int event_audio_cue;
    uint32_t event_applied_mask;
    fantasy_event_actor event_actors[FANTASY_EVENT_ACTOR_COUNT];
    int event_camera_x;
    int event_camera_y;
    int event_variables[FANTASY_EVENT_VARIABLE_COUNT];
    /*
     * Spec 8.1: the location name is a transient bounded to zone entry, not a
     * banner on the first frames of a session. game_update watches these two
     * observations so the ten places that assign game->zone do not each have
     * to remember to stamp an entry time; nothing else reads them and they are
     * presentation only, so they stay out of the save format.
     */
    int observed_zone;
    int observed_world_state;
    uint32_t zone_entry_tick;
    /*
     * Spec 10.3: the main menu opens and closes over 6-10 frames. game_update
     * watches input_system_open the same way it watches the zone above, so the
     * many call sites that raise or drop an overlay do not each have to reset a
     * timer. Presentation only and out of the save format.
     */
    int observed_system_overlay;
    uint32_t system_overlay_tick;
    int accessibility_mode;
    int accessibility_page;
    uint32_t battle_settings;
    uint16_t presentation_settings;
    int flash_ticks;
    uint32_t cinematic_seen;
    int cinematic_id;
    int cinematic_page;
    game_mode cinematic_return_mode;
    int cinematic_replay;
    int chronicle_cursor;
    int chronicle_page;
    int standard_attack_ticks;
    int standard_attack_actor;
    int standard_attack_target;
    int standard_attack_damage;
    fantasy_attack_outcome standard_attack_outcome;
    int encounter_intro_ticks;
    int enemy_attack_ticks;
    int enemy_attack_actor;
    int enemy_attack_target;
    int enemy_attack_damage;
    fantasy_atb_actor party_atb[FANTASY_PARTY_COUNT];
    fantasy_atb_actor enemy_atb[FANTASY_ENEMY_COUNT];
    int ready_queue[FANTASY_PARTY_COUNT];
    int ready_count;
    fantasy_battle_action battle_action;
    fantasy_atb_mode atb_mode;
    int battle_speed;
    int message_speed;
    fantasy_atb_context atb_context;
    int manual_pause;
    int focused;
    uint32_t atb_tick;
    int escape_progress;
    fantasy_formation formation;
    fantasy_objective objective;
    int objective_value;
    int objective_target;
    int objective_progress;
    int escape_allowed;
    uint32_t next_actor_id;
    uint32_t battle_flags;
    int battle_terrain;
    int last_command_index;
    uint32_t last_command_source_id;
    uint32_t last_command_target_id;
    int last_command_power;
    fantasy_element last_command_element;
    uint32_t command_witness_mask;
    uint32_t summon_used_mask;
    uint32_t bestiary_seen[FANTASY_BESTIARY_WORDS];
    uint32_t bestiary_scanned[FANTASY_BESTIARY_WORDS];
    fantasy_battle_log_entry battle_log[FANTASY_BATTLE_LOG_CAPACITY];
    int battle_log_head;
    int battle_log_count;
    int last_effect_count;
    int last_reaction_depth;
    int resolution_capped;
    fantasy_telemetry telemetry;
    game_event pending_event;
    bool quit;
    char message[128];
    /*
     * Spec 10.5/10.2 message timing. Runtime-only and deliberately absent
     * from game_save_encode: it is a presentation clock, not save state.
     * game_update stamps message_tick with the frame the visible text last
     * changed, so the renderer can time the dialogue reveal and expire the
     * field footer instead of parking it on screen forever.
     */
    uint32_t message_tick;
    uint32_t observed_message_hash;
} game_state;

typedef struct game_audio {
    kilix_game_audio runtime;
    game_audio_state state;
    int world_music;
    int base_music;
    int observed_world;
    uint32_t observed_settings;
    float transient_seconds;
} game_audio;

typedef struct game_painted_cache game_painted_cache;

typedef struct game_graphics_enemy_pose {
    ki_td_rgba8 image;
    int anchor_x;
    int anchor_y;
} game_graphics_enemy_pose;

typedef struct game_graphics {
    kilix_asset_cache cache;
    kilix_asset_manifest manifest;
    const kilix_asset_image *atlas_images[GAME_GRAPHICS_ATLAS_COUNT];
    kilix_asset_atlas atlases[GAME_GRAPHICS_ATLAS_COUNT];
    const kilix_asset_image *backdrops[GAME_GRAPHICS_BACKDROP_COUNT];
    kilix_asset_image fallback_backdrops[GAME_GRAPHICS_BACKDROP_COUNT];
    game_graphics_enemy_pose enemies[GAME_ENEMY_VISUAL_IDENTITY_COUNT][GAME_ENEMY_POSE_COUNT];
    /* Scene residency is owned separately from the immutable atlas tables.
     * At most one field and one battle plate are decoded, regardless of the
     * number of authored world variants. Rendering may populate this cache
     * without changing campaign state or invalidating any atlas pointer. */
    game_painted_cache *painted;
    bool cache_ready;
} game_graphics;

typedef struct game_performance_result {
    uint32_t hash;
    uint32_t frames;
    uint32_t scenes;
    size_t graphics_bytes;
    uint64_t initialization_ns;
    uint64_t effect_ns;
    uint64_t render_ns;
    uint64_t maximum_frame_ns;
    uint64_t total_ns;
} game_performance_result;

extern const game_profile GAME_PROFILE;

const char *game_party_name(int index);
const char *game_job_name(int index);
const char *game_active_party_name(const game_state *game, int index);
bool game_party_member_participates(
    const game_state *game, int index);
const char *game_active_job_name(const game_state *game, int index);
int game_active_sprite(const game_state *game, int index);
const fantasy_party_member *game_roster_member(const game_state *game,
                                               int roster_id);
fantasy_party_member *game_roster_member_mut(game_state *game,
                                             int roster_id);
fantasy_roster_state game_roster_state(const game_state *game, int roster_id);
const char *game_roster_state_name(fantasy_roster_state state);
const char *game_unique_command_name(const game_state *game, int party_index);
const char *game_spell_name(int index);
const char *game_command_name(fantasy_command command);
const char *game_summon_name(int index);
const char *game_gear_slot_name(int slot);
uint32_t game_spell_sources(const fantasy_party_member *member, int spell);
int game_spell_cost(const fantasy_party_member *member, int spell);
int game_member_attack(const fantasy_party_member *member);
int game_member_magic(const fantasy_party_member *member);
int game_member_defense(const fantasy_party_member *member);
int game_member_magic_defense(const fantasy_party_member *member);
int game_member_hit(const fantasy_party_member *member);
int game_member_evasion(const fantasy_party_member *member);
uint32_t game_member_resists(const fantasy_party_member *member);
uint32_t game_member_absorbs(const fantasy_party_member *member);
uint32_t game_member_element_immunities(
    const fantasy_party_member *member);
uint32_t game_member_status_immunities(
    const fantasy_party_member *member);
uint32_t game_member_gear_hooks(const fantasy_party_member *member);
const char *game_enemy_name(int kind);
int game_enemy_catalog_count(void);
int game_zone_count(void);
int game_encounter_count(void);
int game_enemy_sprite(int kind);
int game_boss_visual_row(int encounter_id);
int game_enemy_battle_visual(const game_state *game, int enemy_index);
bool game_backdrop_asset_id(
    int index, char *identifier, size_t identifier_size);
int game_backdrop_ground_y(int backdrop_index);
bool game_enemy_presentation_selftest(
    uint32_t *hash, char *error, size_t error_size);
const char *game_status_name(fantasy_status status);
const char *game_status_mask_name(uint32_t statuses);
const char *game_formation_name(fantasy_formation formation);
const char *game_objective_name(fantasy_objective objective);
const char *game_element_name(fantasy_element element);
int game_enemy_level(int kind);
fantasy_element game_spell_element(int spell);
fantasy_target_mode game_spell_target_mode(int spell);
fantasy_target_mode game_battle_target_mode(const game_state *game);
int game_spell_animation(int spell);
int game_spell_audio(int spell);
int game_spell_ai_value(int spell);
fantasy_element_outcome game_enemy_affinity(int kind,
                                             fantasy_element element);
bool game_enemy_scanned(const game_state *game, int kind);
const fantasy_battle_log_entry *game_battle_log_recent(
    const game_state *game, int offset);
bool game_battle_log_text(
    const game_state *game, int offset, char *text, size_t text_size);
bool game_battle_forecast_text(
    const game_state *game, char *text, size_t text_size);
const char *game_item_name(int index);
const char *game_item_description(int index);
int game_item_price(int index);
/* Spec 10.4: the Items screen states the item's own target FAMILY, never
 * the currently highlighted recipient. Returns "" for an invalid index. */
const char *game_item_target_name(int index);
fantasy_item_role game_item_role(int index);
bool game_item_can_use(
    const game_state *game, int item, bool in_battle, int target);
const char *game_gear_name(int index);
int game_protected_record_count(fantasy_protected_record_kind kind);
const char *game_protected_record_name(
    fantasy_protected_record_kind kind, int index);
const char *game_protected_record_description(
    fantasy_protected_record_kind kind, int index);
bool game_protected_record_owned(
    const game_state *game, fantasy_protected_record_kind kind, int index);
int game_protected_record_owned_count(
    const game_state *game, fantasy_protected_record_kind kind);
bool game_protected_record_grant(
    game_state *game, fantasy_protected_record_kind kind, int index);
game_event game_protected_record_dispose(
    game_state *game, fantasy_protected_record_kind kind, int index,
    fantasy_protected_disposition disposition);
const char *game_world_state_name(const game_state *game);
int game_world_music(const game_state *game);
int game_world_backdrop(const game_state *game);
int game_encounter_backdrop(const game_state *game);
int game_environment_kit(const game_state *game);
const fantasy_field_map *game_field_map(const game_state *game);
bool game_field_feet_box(int cell_x, int cell_y, fantasy_field_box *box);
bool game_field_prompt_target(
    const game_state *game, int *cell_x, int *cell_y);
int game_environment_base_tile(
    const game_state *game, char tile, int x, int y);
int game_environment_decoration_tile(
    const game_state *game, char tile, int x, int y);
int game_environment_overhead_tile(
    const game_state *game, char tile, int x, int y);
int game_environment_weather_tile(
    const game_state *game, int x, int y);
const char *game_vehicle_name(const game_state *game);
const char *game_zone_name(const game_state *game);
const char *game_zone_kind(const game_state *game);
int game_dialogue_speaker_roster(const game_state *game);
int game_dialogue_speaker_npc(const game_state *game);
int game_dialogue_portrait(const game_state *game);
const char *game_dialogue_speaker_name(const game_state *game);
int game_dialogue_expression(const game_state *game);
int game_field_npc_style(const game_state *game, int x, int y);
int game_named_speaker_count(void);
char game_zone_tile(const game_state *game, int x, int y);
bool game_world_event_completed(const game_state *game, int x, int y);
bool game_world_interaction_completed(const game_state *game, int x, int y);
int game_story_flag_find(const char *id);
bool game_story_flag(const game_state *game, const char *id);
int game_shop_count(void);
const char *game_shop_name(int slot);
int game_shop_price(int slot);
int game_service_shop_count(const game_state *game);
const char *game_service_shop_name(const game_state *game, int slot);
int game_service_shop_price(const game_state *game, int slot);
bool game_shop_is_selling(const game_state *game);
int game_shop_listing_count(const game_state *game);
const char *game_shop_listing_name(const game_state *game, int slot);
int game_shop_listing_price(const game_state *game, int slot);
int game_shop_listing_owned(const game_state *game, int slot);
bool game_shop_listing_available(const game_state *game, int slot);
int game_shop_listing_item(const game_state *game, int slot);
int game_shop_listing_gear(const game_state *game, int slot);
bool game_shop_listing_preview(
    const game_state *game, int slot, int *roster_id, int *loadout_slot,
    fantasy_gear_preview *preview);
int game_cinematic_count(void);
const fantasy_cinematic_data *game_cinematic_at(int index);
int game_cinematic_find(const char *id);

void game_init(game_state *game);
void game_update(game_state *game);
game_event game_move(game_state *game, int dx, int dy);
game_event game_action(game_state *game);
game_event game_battle_command(game_state *game, fantasy_command command);
game_event game_battle_command_record(game_state *game,
                                      fantasy_command command,
                                      fantasy_battle_input *record);
bool game_battle_replay(game_state *game,
                        const fantasy_battle_input *inputs,
                        size_t input_count, uint32_t through_tick);
game_event game_standard_attack(game_state *game);
int game_standard_attack_damage(game_state *game, int party_index);
const char *game_attack_outcome_label(fantasy_attack_outcome outcome);
fantasy_attack_outcome game_standard_attack_outcome(const game_state *game);
int game_standard_attack_result(const game_state *game);
bool game_encounter_intro_active(const game_state *game);
game_event game_begin_encounter(game_state *game);
game_event game_begin_encounter_id(game_state *game, int encounter_id);
game_event game_back(game_state *game);
game_event game_cycle_target(game_state *game, int direction);
game_event game_cycle_spell(game_state *game, int direction);
game_event game_cycle_item(game_state *game, int direction);
game_event game_cycle_summon(game_state *game, int direction);
game_event game_cycle_unique_command(game_state *game, int direction);
game_event game_set_command_input(game_state *game, int input);
game_event game_select_input_command(game_state *game, int direction);
void game_set_prompt_device(game_state *game, game_prompt_device device);
const char *game_system_menu_name(int index);
game_event game_open_system_menu(game_state *game);
game_event game_close_system_menu(game_state *game);
game_event game_move_system_menu(game_state *game, int direction);
game_event game_open_help(game_state *game);
game_event game_close_help(game_state *game);
const char *game_save_entry_name(int index);
const char *game_save_preview_status_name(game_save_preview_status status);
game_event game_open_save_browser(game_state *game, bool load);
game_event game_close_save_browser(game_state *game);
game_event game_move_save_browser(game_state *game, int direction);
bool game_accept_save_browser(game_state *game);
const char *game_field_guide_page_name(int page);
int game_field_guide_entry_count(
    const game_state *game, game_field_guide_page page);
bool game_field_guide_entry_at(
    const game_state *game, game_field_guide_page page, int visible_index,
    game_field_guide_view *view);
game_event game_open_field_guide(game_state *game);
game_event game_close_field_guide(game_state *game);
game_event game_move_field_guide(game_state *game, int dx, int dy);
void game_battle_setting_label(
    const game_state *game, int index, char *text, size_t text_size);
game_event game_open_battle_settings(game_state *game);
game_event game_close_battle_settings(game_state *game);
game_event game_move_battle_settings(game_state *game, int direction);
game_event game_adjust_battle_setting(game_state *game, int direction);
int game_setting_value(const game_state *game, game_setting setting);
void game_setting_label(
    const game_state *game, int index, char *text, size_t text_size);
game_event game_open_settings(game_state *game);
game_event game_close_settings(game_state *game);
game_event game_move_settings(game_state *game, int direction);
game_event game_adjust_setting(game_state *game, int direction);
game_event game_open_protected_ledger(game_state *game);
game_event game_move_protected_ledger(game_state *game, int dx, int dy);
game_event game_open_inventory(game_state *game);
game_event game_move_inventory(game_state *game, int dx, int dy);
game_event game_use_inventory_item(game_state *game);
int game_inventory_carried_count(const game_state *game);
int game_inventory_item_at(const game_state *game, int slot);
game_event game_cycle_ready_actor(game_state *game, int direction);
game_event game_toggle_atb_mode(game_state *game);
game_event game_adjust_battle_speed(game_state *game, int direction);
game_event game_adjust_message_speed(game_state *game, int direction);
game_event game_toggle_battle_pause(game_state *game);
game_event game_confirm_battle_command(game_state *game);
game_event game_scan_target(game_state *game);
int game_take_event_audio_cue(game_state *game);
bool game_resolve_targets(game_state *game, fantasy_actor_ref source,
                          const fantasy_target_request *request,
                          fantasy_target_set *targets);
void game_set_focus(game_state *game, bool focused);
game_event game_take_pending_event(game_state *game);
int game_audio_cue_for_event(const game_state *game, game_event event);
game_event game_shop_buy(game_state *game, int slot);
game_event game_shop_sell(game_state *game, int slot);
game_event game_shop_confirm(game_state *game);
game_event game_shop_toggle_mode(game_state *game);
game_event game_shop_move(game_state *game, int direction);
game_event game_menu_action(game_state *game, int direction);
game_event game_menu_move_slot(game_state *game, int direction);
game_event game_menu_cycle_spell(game_state *game, int direction);
game_event game_menu_cycle_information_page(
    game_state *game, int direction);
game_event game_menu_cycle_loadout_target(
    game_state *game, int direction);
game_event game_menu_cycle_loadout_strategy(
    game_state *game, int direction);
game_event game_menu_cast_spell(game_state *game);
int game_menu_spell_index(const game_state *game);
fantasy_loadout_strategy game_loadout_strategy(
    const game_state *game);
const char *game_loadout_strategy_name(
    fantasy_loadout_strategy strategy);
const char *game_loadout_focus_name(int focus);
fantasy_party_information_page game_party_information_page(
    const game_state *game);
const char *game_party_information_page_name(
    fantasy_party_information_page page);
fantasy_ability_sort game_ability_browser_sort(
    const game_state *game);
const char *game_ability_browser_sort_name(
    fantasy_ability_sort sort);
fantasy_ability_filter game_ability_browser_filter(
    const game_state *game);
const char *game_ability_browser_filter_name(
    fantasy_ability_filter filter);
int game_ability_browser_count(const game_state *game);
int game_ability_browser_spell_at(
    const game_state *game, int visible_index);
int game_ability_browser_selected_index(
    const game_state *game);
const char *game_ability_browser_spell_state(
    const game_state *game, int spell);
bool game_ability_browser_row(
    const game_state *game, int visible_index,
    char *text, size_t text_size);
bool game_party_information_line(
    const game_state *game, int line, char *text, size_t text_size);
game_event game_menu_cycle_ability_sort(
    game_state *game, int direction);
game_event game_menu_cycle_ability_filter(
    game_state *game, int direction);
fantasy_weapon_style game_weapon_style(
    const fantasy_party_member *member);
const char *game_weapon_style_name(fantasy_weapon_style style);
bool game_gear_eligible(
    const game_state *game, int roster_id, int slot, int gear);
bool game_next_eligible_gear(
    const game_state *game, int roster_id, int slot, int *gear);
bool game_gear_preview(
    const game_state *game, int roster_id, int slot, int gear,
    fantasy_gear_preview *preview);
bool game_equip_gear(game_state *game, int roster_id, int slot, int gear);
bool game_equip_summon(game_state *game, int roster_id, int summon);
bool game_remove_all_gear(game_state *game, int roster_id);
bool game_optimize_gear(game_state *game, int roster_id);
bool game_apply_loadout_preset(
    game_state *game, int roster_id,
    fantasy_loadout_strategy strategy);
bool game_swap_loadouts(
    game_state *game, int first_roster_id, int second_roster_id);
game_event game_open_formation(game_state *game);
game_event game_formation_move(game_state *game, int direction);
game_event game_formation_select_slot(game_state *game, int direction);
game_event game_formation_assign_selected(game_state *game);
game_event game_formation_toggle_row(game_state *game);
bool game_formation_assign(game_state *game, int party_slot, int roster_id);
bool game_roster_set_condition(game_state *game, int roster_id,
                               fantasy_roster_condition condition);
bool game_party_assign_owner(game_state *game, int roster_id, int party_group,
                             int party_slot);
bool game_switch_party_group(game_state *game, int party_group);
game_event game_cycle_party_group(game_state *game, int direction);
game_event game_vehicle_action(game_state *game);
int game_air_destination_menu_count(const game_state *game);
const char *game_air_destination_name(int menu_index);
const char *game_air_destination_text(
    const game_state *game, int menu_index);
bool game_air_destination_available(
    const game_state *game, int menu_index);
game_event game_open_air_destinations(game_state *game);
game_event game_close_air_destinations(game_state *game);
game_event game_move_air_destination(game_state *game, int direction);
game_event game_confirm_air_destination(game_state *game);
bool game_set_world_state(game_state *game, fantasy_world_state state,
                          int zone, int x, int y);
bool game_apply_form(game_state *game, int roster_id, int form_id);
bool game_clear_form(game_state *game, int roster_id);
game_event game_begin_cinematic_id(game_state *game, const char *id);
game_event game_open_chronicle(game_state *game);
game_event game_toggle_accessibility(game_state *game);
void game_autopilot(game_state *game);
bool game_validate(const game_state *game, char *error, size_t error_size);
bool game_genre_selftest(char *error, size_t error_size);
bool game_campaign_selftest(uint32_t *hash, char *error, size_t error_size);
bool game_campaign_route_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_special_sequence_selftest(uint32_t *hash, char *error,
                                    size_t error_size);
bool game_battle_reward_selftest(uint32_t *hash, char *error,
                                 size_t error_size);
bool game_battle_explanation_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_protected_goods_selftest(uint32_t *hash, char *error,
                                   size_t error_size);
bool game_row_rules_selftest(uint32_t *hash, char *error,
                             size_t error_size);
bool game_equipment_eligibility_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_action_lifecycle_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_resolution_priority_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_enemy_ai_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_cadence_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_battle_speed_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_save_boundary_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_field_guide_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_event_boundary_selftest(
    const char *base_directory, uint32_t *hash,
    char *error, size_t error_size);
bool game_magic_contract_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_event_state_contract_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_world_transform_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_interior_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_dungeon_kit_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_town_service_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_encounter_kit_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_boss_catalog_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_character_story_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_optional_world_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_air_travel_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_npc_presentation_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_party_information_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_loadout_safety_selftest(
    uint32_t *hash, char *error, size_t error_size);

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES]);
bool game_save_decode(game_state *game, const uint8_t *payload,
                      size_t payload_size);
kilixstate_result game_save_store(kilixstate_store *store,
                                  const game_state *game);
kilixstate_result game_load_store(kilixstate_store *store,
                                  game_state *game);
size_t game_telemetry_format(const game_state *game, char *report,
                             size_t report_size);
bool game_telemetry_selftest(game_state *game, char *error,
                             size_t error_size);

bool game_fit_view(const game_state *game, int framebuffer_width,
                   int framebuffer_height, ki_td_view *view);
bool game_audio_init(game_audio *audio, bool live);
void game_audio_play(game_audio *audio, game_audio_cue cue);
bool game_audio_sync_world(game_audio *audio, const game_state *game);
bool game_audio_sync_state(game_audio *audio, const game_state *game);
void game_audio_notify_event(game_audio *audio, const game_state *game,
                             game_event event);
void game_audio_update(game_audio *audio, float seconds);
void game_audio_shutdown(game_audio *audio);
bool game_audio_selftest(void);
bool game_audio_state_selftest(uint32_t *hash, char *error,
                               size_t error_size);
bool game_audio_assets_selftest(size_t *loaded_cues);

bool game_graphics_init(game_graphics *graphics, const char *asset_root);
void game_graphics_shutdown(game_graphics *graphics);
size_t game_graphics_loaded_count(const game_graphics *graphics);
bool game_graphics_cell(const game_graphics *graphics,
                        game_graphics_atlas atlas, int column, int row,
                        ki_td_rgba8 *image);
bool game_graphics_enemy_cell(
    const game_graphics *graphics, int column, int row,
    ki_td_rgba8 *image, int *anchor_x, int *anchor_y);
bool game_graphics_painted_backdrop(const game_graphics *graphics, int index,
                                    ki_td_rgba8 *image);
bool game_graphics_painted_cinematic(const game_graphics *graphics, int index,
                                     ki_td_rgba8 *image);
bool game_graphics_painted_field(const game_graphics *graphics, int zone,
                                 int world, ki_td_rgba8 *image);
bool game_graphics_backdrop(const game_graphics *graphics, int index,
                            ki_td_rgba8 *image);
bool game_graphics_selftest(size_t *loaded_resources);
size_t game_graphics_runtime_bytes(const game_graphics *graphics);
size_t game_graphics_peak_bytes(const game_graphics *graphics);

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics);
bool game_render_localization_stress(
    ki_td_soft_renderer *renderer, game_localization_domain domain);
bool game_prepare_performance_battle(
    game_state *game, char *error, size_t error_size);
bool game_performance_selftest(
    const char *asset_root, game_performance_result *result,
    char *error, size_t error_size);

#endif
