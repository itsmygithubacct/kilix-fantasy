#include "game.h"
#include "input.h"
#include "localization.h"
#include "production.h"

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static kittyts_session terminal_session;

static const char *const SAVE_ENTRY_FILENAMES[GAME_SAVE_ENTRY_COUNT] = {
    "slot-1.save", "slot-2.save", "slot-3.save",
    "autosave.save", "recovery.save"
};

typedef struct game_save_system {
    kilixstate_store entries[GAME_SAVE_ENTRY_COUNT];
    bool entry_ready[GAME_SAVE_ENTRY_COUNT];
    kilixstate_store legacy;
    bool legacy_ready;
    bool ready;
} game_save_system;

static void play_event(game_audio *audio, const game_state *game,
                       game_event event)
{
    game_audio_notify_event(audio, game, event);
}

static void play_authored_audio(game_audio *audio, game_state *game)
{
    int cue = game_take_event_audio_cue(game);
    if (cue >= 0 && cue < (int)GAME_AUDIO_CUE_COUNT)
        game_audio_play(audio, (game_audio_cue)cue);
}

static bool init_state_store_named(
    kilixstate_store *store, const char *base, const char *filename)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = filename;
    options.max_payload = GAME_SAVE_BYTES;
    options.base_directory = base;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

static bool init_state_store(kilixstate_store *store, const char *base)
{
    return init_state_store_named(store, base, "campaign.save");
}

static void game_save_system_close(game_save_system *system)
{
    int index;
    if (!system) return;
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        if (system->entry_ready[index])
            kilixstate_store_close(&system->entries[index]);
        system->entry_ready[index] = false;
    }
    if (system->legacy_ready)
        kilixstate_store_close(&system->legacy);
    system->legacy_ready = false;
    system->ready = false;
}

static bool game_save_system_init(
    game_save_system *system, const char *base_directory)
{
    int index;
    if (!system) return false;
    (void)memset(system, 0, sizeof *system);
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        if (!init_state_store_named(
                &system->entries[index], base_directory,
                SAVE_ENTRY_FILENAMES[index])) {
            game_save_system_close(system);
            return false;
        }
        system->entry_ready[index] = true;
    }
    if (!init_state_store(&system->legacy, base_directory)) {
        game_save_system_close(system);
        return false;
    }
    system->legacy_ready = true;
    system->ready = true;
    return true;
}

static void game_save_preview_set(
    game_save_preview *preview, game_save_preview_status status)
{
    if (!preview) return;
    (void)memset(preview, 0, sizeof *preview);
    preview->status = status;
}

static void game_save_system_refresh(
    game_save_system *system, game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    int index;
    if (!game) return;
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        game_save_preview *preview = &game->save_previews[index];
        game_state loaded;
        kilixstate_result result;
        if (!system || !system->ready ||
            !system->entry_ready[index]) {
            game_save_preview_set(
                preview, GAME_SAVE_PREVIEW_UNAVAILABLE);
            continue;
        }
        game_init(&loaded);
        result = game_load_store(&system->entries[index], &loaded);
        if (result == KILIXSTATE_NOT_FOUND) {
            game_save_preview_set(preview, GAME_SAVE_PREVIEW_EMPTY);
            continue;
        }
        if (result != KILIXSTATE_OK) {
            game_save_preview_set(
                preview, result == KILIXSTATE_CORRUPT ?
                GAME_SAVE_PREVIEW_CORRUPT :
                GAME_SAVE_PREVIEW_UNAVAILABLE);
            continue;
        }
        game_save_preview_set(preview, GAME_SAVE_PREVIEW_VALID);
        preview->tick = loaded.tick;
        preview->steps = loaded.steps;
        preview->quest_stage = loaded.quest_stage;
        preview->leader_roster_id = loaded.party[0].roster_id;
        preview->leader_level = loaded.party[0].level;
        preview->world_state = loaded.world_state;
        (void)snprintf(
            preview->location, sizeof preview->location, "%s",
            game_zone_name(&loaded));
        if (game_save_encode(&loaded, payload) != GAME_SAVE_BYTES) {
            game_save_preview_set(
                preview, GAME_SAVE_PREVIEW_CORRUPT);
            continue;
        }
        preview->payload_crc =
            kilixstate_crc32(payload, sizeof payload);
    }
}

static kilixstate_result game_save_system_manual_save(
    game_save_system *system, int entry, const game_state *game)
{
    if (!system || !system->ready)
        return KILIXSTATE_NOT_INITIALIZED;
    if (!game || entry < 0 ||
        entry >= GAME_MANUAL_SAVE_SLOT_COUNT)
        return KILIXSTATE_INVALID;
    return game_save_store(&system->entries[entry], game);
}

static kilixstate_result game_save_system_load(
    game_save_system *system, int entry, game_state *game)
{
    if (!system || !system->ready)
        return KILIXSTATE_NOT_INITIALIZED;
    if (!game || entry < 0 || entry >= GAME_SAVE_ENTRY_COUNT)
        return KILIXSTATE_INVALID;
    return game_load_store(&system->entries[entry], game);
}

static bool game_save_snapshot(
    const game_state *game, game_state *snapshot)
{
    if (!game || !snapshot) return false;
    *snapshot = *game;
    if (snapshot->input_system_open ==
        GAME_INPUT_OVERLAY_FIELD_GUIDE) {
        (void)game_close_field_guide(snapshot);
    }
    if (snapshot->input_system_open ==
        GAME_INPUT_OVERLAY_SAVE_BROWSER) {
        (void)game_close_save_browser(snapshot);
    }
    if (snapshot->input_system_open == GAME_INPUT_OVERLAY_SYSTEM) {
        (void)game_close_system_menu(snapshot);
    } else if (snapshot->input_system_open ==
               GAME_INPUT_OVERLAY_BATTLE_SETTINGS) {
        (void)game_close_battle_settings(snapshot);
    } else if (snapshot->input_system_open ==
               GAME_INPUT_OVERLAY_SETTINGS) {
        (void)game_close_settings(snapshot);
    } else if (snapshot->input_system_open ==
               GAME_INPUT_OVERLAY_AIR_DESTINATIONS) {
        (void)game_close_air_destinations(snapshot);
    }
    return snapshot->input_system_open == GAME_INPUT_OVERLAY_NONE &&
           game_validate(snapshot, NULL, 0u);
}

static kilixstate_result game_save_system_autosave(
    game_save_system *system, const game_state *game)
{
    game_state previous;
    game_state snapshot;
    kilixstate_result loaded;
    kilixstate_result saved;
    if (!system || !system->ready)
        return KILIXSTATE_NOT_INITIALIZED;
    if (!game_save_snapshot(game, &snapshot))
        return KILIXSTATE_INVALID;
    game_init(&previous);
    loaded = game_load_store(
        &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], &previous);
    if (loaded == KILIXSTATE_OK) {
        saved = game_save_store(
            &system->entries[GAME_SAVE_ENTRY_RECOVERY], &previous);
        if (saved != KILIXSTATE_OK) return saved;
    }
    return game_save_store(
        &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], &snapshot);
}

static kilixstate_result game_save_system_startup_load(
    game_save_system *system, game_state *game)
{
    kilixstate_result autosave_result;
    kilixstate_result recovery_result;
    kilixstate_result legacy_result;
    if (!system || !system->ready || !game)
        return KILIXSTATE_NOT_INITIALIZED;
    autosave_result = game_load_store(
        &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], game);
    if (autosave_result == KILIXSTATE_OK) {
        game_save_system_refresh(system, game);
        return KILIXSTATE_OK;
    }
    recovery_result = game_load_store(
        &system->entries[GAME_SAVE_ENTRY_RECOVERY], game);
    if (recovery_result == KILIXSTATE_OK) {
        (void)game_save_store(
            &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], game);
        game_save_system_refresh(system, game);
        return KILIXSTATE_OK;
    }
    legacy_result = game_load_store(&system->legacy, game);
    if (legacy_result == KILIXSTATE_OK) {
        (void)game_save_store(
            &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], game);
        game_save_system_refresh(system, game);
        return KILIXSTATE_OK;
    }
    game_save_system_refresh(system, game);
    if (autosave_result != KILIXSTATE_NOT_FOUND)
        return autosave_result;
    if (recovery_result != KILIXSTATE_NOT_FOUND)
        return recovery_result;
    return legacy_result;
}

static bool game_save_system_remove_all(game_save_system *system)
{
    kilixstate_result result;
    bool success = true;
    int index;
    if (!system || !system->ready) return false;
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        result = kilixstate_remove(&system->entries[index]);
        if (result != KILIXSTATE_OK &&
            result != KILIXSTATE_NOT_FOUND)
            success = false;
    }
    result = kilixstate_remove(&system->legacy);
    if (result != KILIXSTATE_OK &&
        result != KILIXSTATE_NOT_FOUND)
        success = false;
    return success;
}

static int selftest(void)
{
    game_state game;
    uint8_t payload[GAME_SAVE_BYTES];
    char error[160];
    uint32_t hash;
    int tick;
    if (!game_genre_selftest(error, sizeof error)) {
        (void)fprintf(stderr, "FAIL genre: %s\n", error);
        return EXIT_FAILURE;
    }
    game_init(&game);
    for (tick = 0; tick < 1200; ++tick) {
        game_autopilot(&game);
        game_update(&game);
        if (!game_validate(&game, error, sizeof error)) {
            (void)fprintf(stderr, "FAIL tick=%d: %s\n", tick, error);
            return EXIT_FAILURE;
        }
    }
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES) {
        (void)fprintf(stderr, "FAIL: save encoding\n");
        return EXIT_FAILURE;
    }
    hash = kilixstate_crc32(payload, sizeof payload);
    if (hash != GAME_EXPECTED_SELFTEST_CRC) {
        (void)fprintf(stderr,
                      "FAIL selftest hash game=%s expected=%08x actual=%08x\n",
                      GAME_PROFILE.id, GAME_EXPECTED_SELFTEST_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf("PASS selftest game=%s ticks=%u steps=%u quest=%d hash=%08x\n",
                 GAME_PROFILE.id, game.tick, game.steps,
                 game.quest_stage, hash);
    return EXIT_SUCCESS;
}

static int campaign_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_campaign_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL campaign: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_CAMPAIGN_CRC) {
        (void)fprintf(stderr,
                      "FAIL campaign hash expected=%08x actual=%08x\n",
                      GAME_EXPECTED_CAMPAIGN_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf("PASS campaign game=%s path=complete ticks=24000 hash=%08x\n",
                 GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int campaign_route_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_campaign_route_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL campaign-route: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_CAMPAIGN_ROUTE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL campaign-route hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_CAMPAIGN_ROUTE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS campaign-route game=%s profiles=%u worlds=%u endings=3 "
        "saves=%u finale-trials=5 rosters=10/11/12 parties=3-4 "
        "availability=covered convergence=durable-v12 hash=%08x\n",
        GAME_PROFILE.id,
        (unsigned int)GAME_CAMPAIGN_ROUTE_PROFILE_COUNT,
        (unsigned int)FANTASY_WORLD_STATE_COUNT,
        (unsigned int)(
            GAME_CAMPAIGN_ROUTE_PROFILE_COUNT *
            GAME_CAMPAIGN_ROUTE_SAVE_COUNT),
        hash);
    return EXIT_SUCCESS;
}

static int field_guide_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_field_guide_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL field-guide: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_FIELD_GUIDE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL field-guide hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_FIELD_GUIDE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS field-guide game=%s pages=4 leads=45 critical=32 "
        "optional=13 tutorials=12 enemies=100 privacy=scan-gated "
        "routes=nonlinear hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int special_sequence_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_special_sequence_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL special-sequence: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_SPECIAL_SEQUENCE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL special-sequence hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_SPECIAL_SEQUENCE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS special-sequence game=%s sequences=5 replay=deterministic "
        "hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int battle_reward_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_battle_reward_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL battle-reward: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_BATTLE_REWARD_CRC) {
        (void)fprintf(
            stderr,
            "FAIL battle-reward hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_BATTLE_REWARD_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS battle-reward game=%s domains=5 eligibility=5 "
        "enemy-credit=defeated-only defeat=checkpoint hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int battle_explanation_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_battle_explanation_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL battle-explanation: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_BATTLE_EXPLANATION_CRC) {
        (void)fprintf(
            stderr,
            "FAIL battle-explanation hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_BATTLE_EXPLANATION_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS battle-explanation game=%s categories=9 "
        "visibility=scan-observed legacy=v11 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int protected_goods_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_protected_goods_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL protected-goods: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_PROTECTED_GOODS_CRC) {
        (void)fprintf(
            stderr,
            "FAIL protected-goods hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_PROTECTED_GOODS_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS protected-goods game=%s keys=%d covenants=%d "
        "capacity=separate disposal=blocked hash=%08x\n",
        GAME_PROFILE.id, FANTASY_KEY_GOOD_COUNT,
        FANTASY_COVENANT_RECORD_COUNT, hash);
    return EXIT_SUCCESS;
}

static int row_rules_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_row_rules_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL row-rules: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_ROW_RULES_CRC) {
        (void)fprintf(
            stderr,
            "FAIL row-rules hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_ROW_RULES_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS row-rules game=%s melee=scaled ranged=full "
        "magic=stable targeting=filtered changes=2 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int equipment_eligibility_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_equipment_eligibility_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL equipment-eligibility: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_EQUIPMENT_ELIGIBILITY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL equipment-eligibility hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_EQUIPMENT_ELIGIBILITY_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS equipment-eligibility game=%s members=%d gear=%d "
        "styles=%d preview=exact hash=%08x\n",
        GAME_PROFILE.id, FANTASY_ROSTER_COUNT, FANTASY_GEAR_COUNT,
        FANTASY_WEAPON_STYLE_COUNT, hash);
    return EXIT_SUCCESS;
}

static int action_lifecycle_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_action_lifecycle_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL action-lifecycle: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_ACTION_LIFECYCLE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL action-lifecycle hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_ACTION_LIFECYCLE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS action-lifecycle game=%s phases=%d interruption=cancel "
        "retarget=stable empty=fizzle hash=%08x\n",
        GAME_PROFILE.id, FANTASY_ACTION_CANCELLED + 1, hash);
    return EXIT_SUCCESS;
}

static int resolution_priority_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_resolution_priority_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL resolution-priority: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_RESOLUTION_PRIORITY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL resolution-priority hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_RESOLUTION_PRIORITY_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS resolution-priority game=%s vectors=6 "
        "redirect=intercept-cover-reflect reactions=counter-final "
        "terminal=defeat-first hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int enemy_ai_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_enemy_ai_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL enemy-ai: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_ENEMY_AI_CRC) {
        (void)fprintf(
            stderr,
            "FAIL enemy-ai hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_ENEMY_AI_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS enemy-ai game=%s patterns=5 weighted=3 features=9 "
        "catalog=%d soak=stable hash=%08x\n",
        GAME_PROFILE.id, game_enemy_catalog_count(), hash);
    return EXIT_SUCCESS;
}

static int cadence_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_cadence_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL cadence: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_CADENCE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL cadence hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_CADENCE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS cadence game=%s rates=4 pauses=5 messages=5 "
        "presentation=3 actions=8 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int battle_speed_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_battle_speed_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL battle-speed: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_BATTLE_SPEED_CRC) {
        (void)fprintf(
            stderr,
            "FAIL battle-speed hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_BATTLE_SPEED_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS battle-speed game=%s profiles=5 pressure=ordered "
        "access=slow-pause actions=legal rewards=stable hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int battle_settings_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_battle_settings_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL battle-settings: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_BATTLE_SETTINGS_CRC) {
        (void)fprintf(
            stderr,
            "FAIL battle-settings hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_BATTLE_SETTINGS_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS battle-settings game=%s settings=5 persistence=v12 "
        "controller=full memory=command-cursor confirm=optional "
        "auto=not-offered hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int settings_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_settings_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL settings: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_SETTINGS_CRC) {
        (void)fprintf(
            stderr,
            "FAIL settings hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_SETTINGS_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS settings game=%s settings=10 persistence=v12 "
        "encounters=3 scale=4 cues=text-shapes flash=3 "
        "timing=active-wait-slow-pause audio=3x5 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int save_boundary_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_save_boundary_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL save-boundary: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_SAVE_BOUNDARY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL save-boundary hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_SAVE_BOUNDARY_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS save-boundary game=%s boundaries=12 phases=7 "
        "domains=26 event-resume=7 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int event_boundary_test(const char *base_directory)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_event_boundary_selftest(
            base_directory, &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL event-boundary: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_EVENT_BOUNDARY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL event-boundary hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_EVENT_BOUNDARY_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS event-boundary game=%s authored=9 storage=3 "
        "recovery=last-commit hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int magic_contract_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_magic_contract_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL magic-contract: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_MAGIC_CONTRACT_CRC) {
        (void)fprintf(
            stderr,
            "FAIL magic-contract hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_MAGIC_CONTRACT_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS magic-contract game=%s spells=%d categories=12x2 fields=16 "
        "field-actions=5 persistence=v12-tail animation=authored audio=authored "
        "ai=ranked hash=%08x\n",
        GAME_PROFILE.id, FANTASY_SPELL_COUNT, hash);
    return EXIT_SUCCESS;
}

static int event_state_contract_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_event_state_contract_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL event-state: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_EVENT_STATE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL event-state hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_EVENT_STATE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS event-state game=%s conditions=8 inspections=6 "
        "operations=%u roundtrip=v12 hash=%08x\n",
        GAME_PROFILE.id, (unsigned int)FANTASY_EVENT_OP_COUNT, hash);
    return EXIT_SUCCESS;
}

static int world_transform_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_world_transform_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL world-transform: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_WORLD_TRANSFORM_CRC) {
        (void)fprintf(
            stderr,
            "FAIL world-transform hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_WORLD_TRANSFORM_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS world-transform game=%s states=3 variants=291 "
        "domains=6 retention=8 migrations=v9-v12 music=8 "
        "hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int interior_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_interior_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL interior: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_INTERIOR_CRC) {
        (void)fprintf(
            stderr,
            "FAIL interior hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_INTERIOR_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS interior game=%s maps=80 variants=240 routes=160 "
        "roles=30/11/6/33 persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static bool write_bytes(const char *path, const char *bytes, size_t size)
{
    FILE *stream;
    bool written;
    if (!path || !bytes || size == 0u) return false;
    stream = fopen(path, "wb");
    if (!stream) return false;
    written = fwrite(bytes, 1u, size, stream) == size;
    if (fclose(stream) != 0) written = false;
    return written;
}

static int telemetry_test(const char *path)
{
    game_state game;
    char report[GAME_TELEMETRY_REPORT_CAPACITY];
    char error[160];
    size_t report_size;
    uint32_t hash;
    if (!path ||
        !game_telemetry_selftest(&game, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL telemetry: %s\n",
            path ? error : "report path is absent");
        return EXIT_FAILURE;
    }
    report_size =
        game_telemetry_format(&game, report, sizeof report);
    if (report_size == 0u || !write_bytes(path, report, report_size)) {
        (void)fprintf(stderr, "FAIL telemetry: report write failed\n");
        return EXIT_FAILURE;
    }
    hash = kilixstate_crc32(
        (const uint8_t *)report, report_size);
    if (hash != GAME_EXPECTED_TELEMETRY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL telemetry hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_TELEMETRY_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS telemetry game=%s schema=%u bytes=%zu hash=%08x\n",
        GAME_PROFILE.id, GAME_TELEMETRY_SCHEMA_VERSION,
        report_size, hash);
    return EXIT_SUCCESS;
}

static int render_test(const char *path)
{
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    game_state game;
    uint8_t *rgba;
    uint32_t hash;
    uint32_t enemy_attack_hash;
    uint32_t defeated_hash;
    uint32_t loadout_hash;
    uint32_t inventory_hash;
    int tick;
    if (!path || !game_graphics_init(&graphics, "."))
        return EXIT_FAILURE;
    if (!ki_td_soft_renderer_init(&renderer, 960, 540)) {
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    game_init(&game);
    game.world_flags = UINT32_C(0xfff);
    game.event_flags = UINT32_C(0x7ff);
    game.zone = 4;
    game.player_x = 8;
    game.player_y = 8;
    game.accessibility_mode = 1;
    for (tick = 0; tick < 24; ++tick) game_update(&game);
    (void)game_begin_encounter_id(&game, 7);
    if (!game_render(&renderer, &game, &graphics)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (!sr_write_ppm(ki_td_soft_canvas(&renderer), path)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_RENDER_CRC) {
        (void)fprintf(stderr,
                      "FAIL render hash game=%s expected=%08x actual=%08x\n",
                      GAME_PROFILE.id, GAME_EXPECTED_RENDER_CRC, hash);
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    game.enemy_attack_ticks = FANTASY_ENEMY_ATTACK_TICKS;
    game.enemy_attack_actor = 0;
    game.enemy_attack_target = 0;
    game.enemy_attack_damage = 7;
    if (!game_render(&renderer, &game, &graphics)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    enemy_attack_hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (enemy_attack_hash == hash) {
        (void)fprintf(stderr,
                      "FAIL render: enemy attack has no visible frame\n");
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    game.enemy_attack_ticks = 0;
    game.enemy_attack_actor = -1;
    game.enemy_attack_target = -1;
    game.party[FANTASY_JOB_KNIGHT].hp = 0;
    if (!game_render(&renderer, &game, &graphics)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    defeated_hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (defeated_hash == hash || defeated_hash == enemy_attack_hash) {
        (void)fprintf(stderr,
                      "FAIL render: defeated party pose is not visible\n");
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    game.mode = GAME_MODE_MENU;
    game.menu_index = FANTASY_JOB_BLACK_MAGE;
    game.menu_slot = 4;
    game.menu_spell = FANTASY_SPELL_FIRE;
    (void)snprintf(
        game.message, sizeof game.message,
        "Review equipment, spell sources, and summon growth.");
    if (!game_render(&renderer, &game, &graphics)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    loadout_hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (loadout_hash != GAME_EXPECTED_LOADOUT_RENDER_CRC) {
        (void)fprintf(
            stderr,
            "FAIL loadout render expected=%08x actual=%08x\n",
            GAME_EXPECTED_LOADOUT_RENDER_CRC, loadout_hash);
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    game_init(&game);
    (void)memset(game.inventory, 0, sizeof game.inventory);
    game.inventory[6] = 2;
    game.selected_item = 6;
    game.party[0].hp -= 24;
    if (game_open_inventory(&game) != GAME_EVENT_MENU ||
        !game_render(&renderer, &game, &graphics)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    inventory_hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (inventory_hash != GAME_EXPECTED_INVENTORY_RENDER_CRC) {
        (void)fprintf(
            stderr,
            "FAIL inventory render expected=%08x actual=%08x\n",
            GAME_EXPECTED_INVENTORY_RENDER_CRC, inventory_hash);
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS render game=%s size=%dx%d crc=%08x enemy-attack=%08x "
        "defeated=%08x loadout=%08x inventory=%08x file=%s\n",
        GAME_PROFILE.id, renderer.width, renderer.height, hash,
        enemy_attack_hash, defeated_hash, loadout_hash,
        inventory_hash, path);
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return EXIT_SUCCESS;
}

static int cinematic_render_test(const char *path)
{
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    game_state game;
    uint8_t *rgba;
    uint32_t hash;
    if (!path || !game_graphics_init(&graphics, "."))
        return EXIT_FAILURE;
    if (!ki_td_soft_renderer_init(&renderer, 960, 720)) {
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    game_init(&game);
    game.zone = 4;
    game.player_x = 17;
    game.player_y = 10;
    game.world_flags = UINT32_C(4096);
    game.event_flags = UINT32_C(4096);
    game.quest_stage = 8;
    if (game_begin_cinematic_id(&game, "cin.crown-unbound") !=
            GAME_EVENT_CINEMATIC_START ||
        !game_render(&renderer, &game, &graphics)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (!sr_write_ppm(ki_td_soft_canvas(&renderer), path)) {
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_CINEMATIC_RENDER_CRC) {
        (void)fprintf(
            stderr,
            "FAIL cinematic render expected=%08x actual=%08x\n",
            GAME_EXPECTED_CINEMATIC_RENDER_CRC, hash);
        ki_td_soft_renderer_destroy(&renderer);
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS cinematic render scene=cin.crown-unbound size=%dx%d "
        "crc=%08x file=%s\n",
        renderer.width, renderer.height, hash, path);
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return EXIT_SUCCESS;
}

static int save_test(const char *base_directory)
{
    kilixstate_store store;
    game_state expected;
    game_state loaded;
    uint8_t expected_bytes[GAME_SAVE_BYTES];
    uint8_t loaded_bytes[GAME_SAVE_BYTES];
    if (!base_directory || base_directory[0] != '/' ||
        !init_state_store(&store, base_directory)) {
        (void)fprintf(stderr, "FAIL: state store initialization\n");
        return EXIT_FAILURE;
    }
    game_init(&expected);
    expected.gil = 314;
    expected.quest_stage = 7;
    expected.world_flags = UINT32_C(0x255);
    expected.event_flags = UINT32_C(0x155);
    expected.steps = 42u;
    expected.inventory[FANTASY_ITEM_POTION] = 6;
    expected.inventory[FANTASY_ITEM_ETHER] = 4;
    expected.gear_owned[0] |= UINT32_C(1) << 7;
    expected.party[FANTASY_JOB_BLACK_MAGE].hp = 61;
    expected.party[FANTASY_JOB_BLACK_MAGE].mp = 11;
    expected.party[FANTASY_JOB_BLACK_MAGE].learned_spells |=
        UINT32_C(1) << FANTASY_SPELL_THUNDER;
    if (game_save_store(&store, &expected) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    game_init(&loaded);
    loaded.gil = 0;
    if (game_load_store(&store, &loaded) != KILIXSTATE_OK ||
        game_save_encode(&expected, expected_bytes) != GAME_SAVE_BYTES ||
        game_save_encode(&loaded, loaded_bytes) != GAME_SAVE_BYTES ||
        memcmp(expected_bytes, loaded_bytes, GAME_SAVE_BYTES) != 0) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    if (kilixstate_remove(&store) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    kilixstate_store_close(&store);
    (void)printf("PASS save game=%s bytes=%u\n",
                 GAME_PROFILE.id, (unsigned int)GAME_SAVE_BYTES);
    return EXIT_SUCCESS;
}

static int hex_value(int character)
{
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

static bool load_hex_fixture(const char *path, uint8_t *bytes,
                             size_t capacity, size_t *size)
{
    FILE *stream;
    int high = -1;
    int character;
    size_t length = 0u;
    if (!path || !bytes || !size) return false;
    stream = fopen(path, "rb");
    if (!stream) return false;
    while ((character = fgetc(stream)) != EOF) {
        int value = hex_value(character);
        if (value < 0) continue;
        if (high < 0) high = value;
        else {
            if (length >= capacity) {
                (void)fclose(stream);
                return false;
            }
            bytes[length++] = (uint8_t)(high * 16 + value);
            high = -1;
        }
    }
    if (ferror(stream) || fclose(stream) != 0 || high >= 0) return false;
    *size = length;
    return true;
}

static int fixture_test(const char *directory)
{
    static const char *const names[] = {"v1.hex", "v2.hex"};
    static const size_t expected_sizes[] = {40u, 160u};
    game_state loaded;
    uint8_t bytes[GAME_SAVE_BYTES];
    char path[PATH_MAX];
    size_t index;
    if (!directory) return EXIT_FAILURE;
    for (index = 0u; index < sizeof names / sizeof names[0]; ++index) {
        size_t size = 0u;
        int written = snprintf(path, sizeof path, "%s/%s", directory,
                               names[index]);
        if (written < 0 || (size_t)written >= sizeof path ||
            !load_hex_fixture(path, bytes, sizeof bytes, &size) ||
            size != expected_sizes[index] ||
            !game_save_decode(&loaded, bytes, size)) {
            (void)fprintf(stderr, "FAIL fixture %s\n", names[index]);
            return EXIT_FAILURE;
        }
    }
    if (loaded.gil != 314 ||
        loaded.inventory[FANTASY_ITEM_POTION] != 6) {
        (void)fprintf(stderr, "FAIL fixture migration semantics\n");
        return EXIT_FAILURE;
    }
    (void)printf("PASS fixtures game=%s versions=1,2\n", GAME_PROFILE.id);
    return EXIT_SUCCESS;
}

static int audio_test(void)
{
    size_t loaded_cues = 0u;
    if (!game_audio_selftest() ||
        !game_audio_assets_selftest(&loaded_cues)) {
        (void)fprintf(stderr, "FAIL: offline PCM mixer integration\n");
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS audio game=%s mixer=offline bank=variant "
        "assets=%zu music=%u\n",
        GAME_PROFILE.id, loaded_cues,
        (unsigned int)GAME_MUSIC_TRACK_COUNT);
    return EXIT_SUCCESS;
}

static int audio_state_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_audio_state_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL audio-state: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_AUDIO_STATE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL audio-state hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_AUDIO_STATE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS audio-state game=%s states=10 tracks=8 loops=8 "
        "fades=scene-crossfade ducking=3 transients=2 "
        "persistence=derived-v12 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static bool render_scene_hash(ki_td_soft_renderer *renderer,
                              const game_state *game,
                              const game_graphics *graphics,
                              uint32_t *hash)
{
    if (!renderer || !game || !hash ||
        !game_render(renderer, game, graphics))
        return false;
    *hash = kilixstate_crc32(renderer->rgba, renderer->rgba_size);
    return true;
}

static void store_hash(uint8_t bytes[4], uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static int localization_render_test(const char *path)
{
    ki_td_soft_renderer renderer = {0};
    uint8_t frame_hashes[GAME_LOCALIZATION_DOMAIN_COUNT * 4u] = {0};
    uint32_t hash;
    int domain;
    if (!path || !ki_td_soft_renderer_init(&renderer, 640, 480))
        return EXIT_FAILURE;
    for (domain = 0;
         domain < GAME_LOCALIZATION_DOMAIN_COUNT; ++domain) {
        uint32_t frame_hash;
        if (!game_render_localization_stress(
                &renderer, (game_localization_domain)domain)) {
            ki_td_soft_renderer_destroy(&renderer);
            return EXIT_FAILURE;
        }
        frame_hash = kilixstate_crc32(
            renderer.rgba, renderer.rgba_size);
        store_hash(frame_hashes + (size_t)domain * 4u, frame_hash);
    }
    hash = kilixstate_crc32(frame_hashes, sizeof frame_hashes);
    if (!sr_write_ppm(ki_td_soft_canvas(&renderer), path)) {
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }
    if (hash != GAME_LOCALIZATION_RENDER_EXPECTED_CRC) {
        (void)fprintf(
            stderr,
            "FAIL localization-render hash expected=%08x actual=%08x\n",
            GAME_LOCALIZATION_RENDER_EXPECTED_CRC, hash);
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS localization-render game=%s size=%dx%d domains=4 "
        "pseudo=longest-complete hash=%08x file=%s\n",
        GAME_PROFILE.id, renderer.width, renderer.height, hash, path);
    ki_td_soft_renderer_destroy(&renderer);
    return EXIT_SUCCESS;
}

static bool append_report_word(
    uint8_t *report, size_t capacity, size_t *offset, uint32_t value)
{
    if (!report || !offset || *offset > capacity ||
        capacity - *offset < 4u)
        return false;
    store_hash(report + *offset, value);
    *offset += 4u;
    return true;
}

static bool corrupt_save_entry(
    game_save_system *system, game_save_entry entry)
{
    char path[KILIXSTATE_PATH_CAPACITY];
    FILE *stream;
    int byte;
    bool success = true;
    if (!system || !system->ready ||
        entry < GAME_SAVE_ENTRY_MANUAL_1 ||
        entry > GAME_SAVE_ENTRY_RECOVERY ||
        kilixstate_store_path(
            &system->entries[entry], path, sizeof path) != KILIXSTATE_OK)
        return false;
    stream = fopen(path, "r+b");
    if (!stream) return false;
    if (fseek(stream, -1L, SEEK_END) != 0 ||
        (byte = fgetc(stream)) == EOF ||
        fseek(stream, -1L, SEEK_END) != 0 ||
        fputc(byte ^ 0x80, stream) == EOF ||
        fflush(stream) != 0 ||
        fsync(fileno(stream)) != 0)
        success = false;
    if (fclose(stream) != 0) success = false;
    return success;
}

static bool simulate_storage_exhaustion(
    game_save_system *system, const game_state *candidate)
{
    pid_t child;
    pid_t waited;
    int status;
    if (!system || !candidate) return false;
    child = fork();
    if (child < 0) return false;
    if (child == 0) {
        struct rlimit limit = {0, 0};
        kilixstate_result result;
        if (signal(SIGXFSZ, SIG_IGN) == SIG_ERR ||
            setrlimit(RLIMIT_FSIZE, &limit) != 0)
            _exit(2);
        result = game_save_system_autosave(system, candidate);
        _exit(result == KILIXSTATE_IO_ERROR ? 0 : 3);
    }
    do {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);
    return waited == child &&
           WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static int save_system_test(const char *base_directory)
{
    game_save_system system;
    game_state manual[GAME_MANUAL_SAVE_SLOT_COUNT];
    game_state autosave_a;
    game_state autosave_b;
    game_state capacity_candidate;
    game_state legacy;
    game_state loaded;
    game_state ui;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t report[GAME_SAVE_SYSTEM_REPORT_BYTES] = {0};
    size_t report_offset = 0u;
    kilixstate_result result;
    const char *failure = NULL;
    uint32_t hash;
    uint32_t version;
    int index;

    if (!base_directory || base_directory[0] != '/' ||
        !game_save_system_init(&system, base_directory)) {
        (void)fprintf(
            stderr, "FAIL save-system: state store initialization\n");
        return EXIT_FAILURE;
    }
    if (!game_save_system_remove_all(&system)) {
        failure = "initial cleanup failed";
        goto failed;
    }
    for (index = 0; index < GAME_MANUAL_SAVE_SLOT_COUNT; ++index) {
        game_init(&manual[index]);
        manual[index].gil = 110 + index;
        manual[index].quest_stage = index + 1;
        manual[index].tick =
            (uint32_t)(index + 1) * UINT32_C(3600);
        manual[index].steps = (uint32_t)(20 + index);
        if (!game_validate(&manual[index], NULL, 0u) ||
            game_save_system_manual_save(
                &system, index, &manual[index]) != KILIXSTATE_OK) {
            failure = "manual slot write failed";
            goto failed;
        }
    }
    game_init(&ui);
    game_save_system_refresh(&system, &ui);
    if (!game_validate(&ui, NULL, 0u) ||
        game_save_encode(&manual[0], payload) != GAME_SAVE_BYTES) {
        failure = "manual preview state was invalid";
        goto failed;
    }
    version = (uint32_t)payload[4] |
              (uint32_t)payload[5] << 8u |
              (uint32_t)payload[6] << 16u |
              (uint32_t)payload[7] << 24u;
    if (!append_report_word(
            report, sizeof report, &report_offset,
            GAME_MANUAL_SAVE_SLOT_COUNT) ||
        !append_report_word(
            report, sizeof report, &report_offset,
            GAME_SAVE_ENTRY_COUNT) ||
        !append_report_word(
            report, sizeof report, &report_offset,
            GAME_SAVE_BYTES) ||
        !append_report_word(
            report, sizeof report, &report_offset, version)) {
        failure = "manual report header overflowed";
        goto failed;
    }
    for (index = 0; index < GAME_MANUAL_SAVE_SLOT_COUNT; ++index) {
        const game_save_preview *preview =
            &ui.save_previews[index];
        game_init(&loaded);
        if (preview->status != GAME_SAVE_PREVIEW_VALID ||
            preview->tick != manual[index].tick ||
            preview->steps != manual[index].steps ||
            preview->quest_stage != manual[index].quest_stage ||
            preview->leader_roster_id !=
                manual[index].party[0].roster_id ||
            preview->leader_level != manual[index].party[0].level ||
            preview->world_state != manual[index].world_state ||
            strcmp(
                preview->location,
                game_zone_name(&manual[index])) != 0 ||
            game_save_system_load(
                &system, index, &loaded) != KILIXSTATE_OK ||
            loaded.gil != manual[index].gil ||
            loaded.tick != manual[index].tick ||
            loaded.quest_stage != manual[index].quest_stage) {
            failure = "manual slot isolation or preview diverged";
            goto failed;
        }
        if (!append_report_word(
                report, sizeof report, &report_offset,
                (uint32_t)preview->status) ||
            !append_report_word(
                report, sizeof report, &report_offset,
                preview->tick) ||
            !append_report_word(
                report, sizeof report, &report_offset,
                preview->steps) ||
            !append_report_word(
                report, sizeof report, &report_offset,
                (uint32_t)preview->quest_stage) ||
            !append_report_word(
                report, sizeof report, &report_offset,
                preview->payload_crc) ||
            !append_report_word(
                report, sizeof report, &report_offset,
                (uint32_t)loaded.gil)) {
            failure = "manual report overflowed";
            goto failed;
        }
    }
    if (game_open_system_menu(&ui) != GAME_EVENT_MENU ||
        game_open_save_browser(&ui, true) != GAME_EVENT_MENU ||
        game_move_save_browser(&ui, -1) != GAME_EVENT_CONFIRM ||
        ui.save_entry_cursor != GAME_SAVE_ENTRY_RECOVERY ||
        game_close_save_browser(&ui) != GAME_EVENT_MENU ||
        ui.input_system_open != GAME_INPUT_OVERLAY_SYSTEM ||
        game_close_system_menu(&ui) != GAME_EVENT_MENU ||
        game_open_system_menu(&ui) != GAME_EVENT_MENU ||
        game_open_save_browser(&ui, false) != GAME_EVENT_MENU ||
        game_move_save_browser(&ui, -1) != GAME_EVENT_CONFIRM ||
        ui.save_entry_cursor != GAME_SAVE_ENTRY_MANUAL_3 ||
        !game_accept_save_browser(&ui) ||
        ui.input_system_open != GAME_INPUT_OVERLAY_NONE) {
        failure = "save browser policy diverged";
        goto failed;
    }

    game_init(&autosave_a);
    autosave_a.gil = 701;
    autosave_a.quest_stage = 7;
    autosave_a.tick = UINT32_C(7200);
    game_init(&autosave_b);
    autosave_b.gil = 702;
    autosave_b.quest_stage = 8;
    autosave_b.tick = UINT32_C(14400);
    if (game_save_system_autosave(
            &system, &autosave_a) != KILIXSTATE_OK ||
        game_save_system_autosave(
            &system, &autosave_b) != KILIXSTATE_OK) {
        failure = "autosave rotation failed";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_AUTOSAVE,
            &loaded) != KILIXSTATE_OK ||
        loaded.gil != autosave_b.gil ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.gil)) {
        failure = "autosave did not retain the newest state";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_RECOVERY,
            &loaded) != KILIXSTATE_OK ||
        loaded.gil != autosave_a.gil ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.gil)) {
        failure = "recovery did not retain the prior autosave";
        goto failed;
    }
    if (!corrupt_save_entry(
            &system, GAME_SAVE_ENTRY_AUTOSAVE)) {
        failure = "autosave corruption fixture failed";
        goto failed;
    }
    game_save_system_refresh(&system, &ui);
    if (ui.save_previews[GAME_SAVE_ENTRY_AUTOSAVE].status !=
            GAME_SAVE_PREVIEW_CORRUPT ||
        ui.save_previews[GAME_SAVE_ENTRY_RECOVERY].status !=
            GAME_SAVE_PREVIEW_VALID ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)ui.save_previews[
                GAME_SAVE_ENTRY_AUTOSAVE].status)) {
        failure = "corrupt autosave preview was not isolated";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_startup_load(
            &system, &loaded) != KILIXSTATE_OK ||
        loaded.gil != autosave_a.gil ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.gil)) {
        failure = "startup recovery fallback failed";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_AUTOSAVE,
            &loaded) != KILIXSTATE_OK ||
        loaded.gil != autosave_a.gil ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.gil)) {
        failure = "recovery did not heal autosave";
        goto failed;
    }

    game_init(&capacity_candidate);
    capacity_candidate.gil = 703;
    capacity_candidate.quest_stage = 9;
    capacity_candidate.tick = UINT32_C(21600);
    if (!simulate_storage_exhaustion(
            &system, &capacity_candidate) ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)KILIXSTATE_IO_ERROR)) {
        failure = "capacity failure simulation diverged";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_AUTOSAVE,
            &loaded) != KILIXSTATE_OK ||
        loaded.gil != autosave_a.gil ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.gil)) {
        failure = "capacity failure replaced committed autosave";
        goto failed;
    }

    result = kilixstate_remove(
        &system.entries[GAME_SAVE_ENTRY_AUTOSAVE]);
    if (result != KILIXSTATE_OK &&
        result != KILIXSTATE_NOT_FOUND) {
        failure = "autosave reset failed";
        goto failed;
    }
    result = kilixstate_remove(
        &system.entries[GAME_SAVE_ENTRY_RECOVERY]);
    if (result != KILIXSTATE_OK &&
        result != KILIXSTATE_NOT_FOUND) {
        failure = "recovery reset failed";
        goto failed;
    }
    result = kilixstate_remove(&system.legacy);
    if (result != KILIXSTATE_OK &&
        result != KILIXSTATE_NOT_FOUND) {
        failure = "legacy reset failed";
        goto failed;
    }
    game_init(&legacy);
    legacy.gil = 904;
    legacy.quest_stage = 10;
    legacy.tick = UINT32_C(28800);
    if (game_save_store(&system.legacy, &legacy) != KILIXSTATE_OK) {
        failure = "legacy campaign write failed";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_startup_load(
            &system, &loaded) != KILIXSTATE_OK ||
        loaded.gil != legacy.gil ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.gil)) {
        failure = "legacy campaign migration failed";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_AUTOSAVE,
            &loaded) != KILIXSTATE_OK ||
        loaded.gil != legacy.gil ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.gil) ||
        !append_report_word(
            report, sizeof report, &report_offset,
            UINT32_C(0xff)) ||
        report_offset != sizeof report) {
        failure = "legacy autosave migration or report diverged";
        goto failed;
    }
    hash = kilixstate_crc32(report, sizeof report);
    if (hash != GAME_EXPECTED_SAVE_SYSTEM_CRC) {
        (void)fprintf(
            stderr,
            "FAIL save-system hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_SAVE_SYSTEM_CRC, hash);
        failure = NULL;
        goto failed;
    }
    if (!game_save_system_remove_all(&system)) {
        failure = "final cleanup failed";
        goto failed;
    }
    game_save_system_close(&system);
    (void)printf(
        "PASS save-system game=%s manual=3 entries=5 "
        "autosave=rotate recovery=fallback legacy=migrated "
        "capacity=preserved hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;

failed:
    (void)game_save_system_remove_all(&system);
    game_save_system_close(&system);
    if (failure)
        (void)fprintf(stderr, "FAIL save-system: %s\n", failure);
    return EXIT_FAILURE;
}

static bool production_path(
    char *path, size_t path_size, const char *root, const char *suffix)
{
    int length;
    if (!path || path_size == 0u || !root || !suffix) return false;
    length = snprintf(path, path_size, "%s/%s", root, suffix);
    return length >= 0 && (size_t)length < path_size;
}

static bool production_path_mode(
    const char *path, mode_t mode, bool directory)
{
    struct stat status;
    if (!path || stat(path, &status) != 0) return false;
    return (directory ? S_ISDIR(status.st_mode) : S_ISREG(status.st_mode)) &&
           (status.st_mode & (mode_t)0777) == mode;
}

static uint32_t production_log_lines(const char *bytes, size_t byte_count)
{
    uint32_t lines = 0u;
    size_t index;
    if (!bytes) return 0u;
    for (index = 0u; index < byte_count; ++index)
        if (bytes[index] == '\n') lines++;
    return lines > 0u ? lines - 1u : 0u;
}

static bool production_little_endian(void)
{
    const uint16_t value = UINT16_C(1);
    uint8_t bytes[sizeof value];
    (void)memcpy(bytes, &value, sizeof bytes);
    return bytes[0] == UINT8_C(1);
}

static int production_test(const char *base_directory)
{
    game_save_system xdg_system = {0};
    game_save_system home_system = {0};
    game_runtime_log xdg_log = {0};
    game_runtime_log home_log = {0};
    game_state autosave_a;
    game_state autosave_b;
    game_state crash_commit;
    game_state loaded;
    uint8_t report[GAME_PRODUCTION_REPORT_BYTES] = {0};
    uint32_t fields[GAME_PRODUCTION_REPORT_BYTES / 4u] = {0};
    char home[KILIXSTATE_PATH_CAPACITY];
    char app_directory[KILIXSTATE_PATH_CAPACITY];
    char autosave_path[KILIXSTATE_PATH_CAPACITY];
    char recovery_path[KILIXSTATE_PATH_CAPACITY];
    char log_path[KILIXSTATE_PATH_CAPACITY];
    char actual_directory[KILIXSTATE_PATH_CAPACITY];
    char link_directory[KILIXSTATE_PATH_CAPACITY];
    char log_bytes[GAME_RUNTIME_LOG_CAPACITY + 1u];
    size_t log_size = 0u;
    uint32_t crash_log_crc = 0u;
    uint32_t rotated_log_crc = 0u;
    uint32_t rotated_log_lines = 0u;
    const char *failure = NULL;
    pid_t child;
    pid_t waited;
    int child_status = 0;
    int index;
    uint32_t hash;

    if (!base_directory || base_directory[0] != '/' ||
        !production_path(
            home, sizeof home, base_directory, "home") ||
        !production_path(
            app_directory, sizeof app_directory,
            base_directory, GAME_PROFILE.id) ||
        !production_path(
            actual_directory, sizeof actual_directory,
            base_directory, "actual") ||
        !production_path(
            link_directory, sizeof link_directory,
            base_directory, "linked")) {
        (void)fprintf(
            stderr, "FAIL production: absolute test root is required\n");
        return EXIT_FAILURE;
    }
    if (setenv("XDG_DATA_HOME", base_directory, 1) != 0 ||
        setenv("HOME", home, 1) != 0 ||
        !game_save_system_init(&xdg_system, NULL) ||
        !game_runtime_log_init(&xdg_log, NULL)) {
        failure = "fresh XDG initialization failed";
        goto failed;
    }
    if (!game_save_system_remove_all(&xdg_system) ||
        !game_runtime_log_remove(&xdg_log)) {
        failure = "fresh XDG cleanup failed";
        goto failed;
    }
    game_init(&autosave_a);
    autosave_a.gil = 111;
    autosave_a.tick = UINT32_C(3600);
    game_init(&autosave_b);
    autosave_b.gil = 222;
    autosave_b.tick = UINT32_C(7200);
    game_init(&crash_commit);
    crash_commit.gil = 333;
    crash_commit.tick = UINT32_C(10800);
    if (!game_runtime_log_record(
            &xdg_log, GAME_RUNTIME_LOG_STARTUP, GAME_RUNTIME_LOG_OK) ||
        game_save_system_autosave(
            &xdg_system, &autosave_a) != KILIXSTATE_OK ||
        game_save_system_autosave(
            &xdg_system, &autosave_b) != KILIXSTATE_OK ||
        !game_runtime_log_record(
            &xdg_log, GAME_RUNTIME_LOG_STORAGE, GAME_RUNTIME_LOG_OK) ||
        kilixstate_store_path(
            &xdg_system.entries[GAME_SAVE_ENTRY_AUTOSAVE],
            autosave_path, sizeof autosave_path) != KILIXSTATE_OK ||
        kilixstate_store_path(
            &xdg_system.entries[GAME_SAVE_ENTRY_RECOVERY],
            recovery_path, sizeof recovery_path) != KILIXSTATE_OK ||
        kilixstate_store_path(
            &xdg_log.store, log_path, sizeof log_path) != KILIXSTATE_OK ||
        !production_path_mode(
            app_directory, (mode_t)0700, true) ||
        !production_path_mode(
            autosave_path, (mode_t)0600, false) ||
        !production_path_mode(
            recovery_path, (mode_t)0600, false) ||
        !production_path_mode(log_path, (mode_t)0600, false)) {
        failure = "private XDG path or permissions diverged";
        goto failed;
    }

    child = fork();
    if (child < 0) {
        failure = "crash child could not start";
        goto failed;
    }
    if (child == 0) {
        game_save_system child_system;
        game_runtime_log child_log;
        bool success =
            game_save_system_init(&child_system, NULL) &&
            game_runtime_log_init(&child_log, NULL) &&
            game_runtime_log_record(
                &child_log, GAME_RUNTIME_LOG_STARTUP,
                GAME_RUNTIME_LOG_OK) &&
            game_save_system_autosave(
                &child_system, &crash_commit) == KILIXSTATE_OK &&
            game_runtime_log_record(
                &child_log, GAME_RUNTIME_LOG_STORAGE,
                GAME_RUNTIME_LOG_OK);
        if (!success) _exit(2);
        game_runtime_log_close(&child_log);
        game_save_system_close(&child_system);
        (void)kill(getpid(), SIGKILL);
        _exit(3);
    }
    do {
        waited = waitpid(child, &child_status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited != child || !WIFSIGNALED(child_status) ||
        WTERMSIG(child_status) != SIGKILL) {
        failure = "crash child did not terminate abruptly";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &xdg_system, GAME_SAVE_ENTRY_AUTOSAVE,
            &loaded) != KILIXSTATE_OK ||
        loaded.gil != crash_commit.gil ||
        !corrupt_save_entry(
            &xdg_system, GAME_SAVE_ENTRY_AUTOSAVE)) {
        failure = "crash commit was not durable";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_startup_load(
            &xdg_system, &loaded) != KILIXSTATE_OK ||
        loaded.gil != autosave_b.gil ||
        !game_runtime_log_record(
            &xdg_log, GAME_RUNTIME_LOG_RECOVERY,
            GAME_RUNTIME_LOG_RECOVERED) ||
        !game_runtime_log_snapshot(
            &xdg_log, log_bytes, sizeof log_bytes, &log_size) ||
        strstr(log_bytes, "startup ok\n") == NULL ||
        strstr(log_bytes, "storage ok\n") == NULL ||
        strstr(log_bytes, "recovery recovered\n") == NULL ||
        strstr(log_bytes, base_directory) != NULL) {
        failure = "crash recovery or privacy-safe log diverged";
        goto failed;
    }
    crash_log_crc = kilixstate_crc32(log_bytes, log_size);

    for (index = 0; index < 900; ++index)
        if (!game_runtime_log_record(
                &xdg_log, GAME_RUNTIME_LOG_TERMINAL,
                GAME_RUNTIME_LOG_OK)) {
            failure = "bounded log append failed";
            goto failed;
        }
    if (!game_runtime_log_snapshot(
            &xdg_log, log_bytes, sizeof log_bytes, &log_size) ||
        log_size > GAME_RUNTIME_LOG_CAPACITY ||
        strstr(log_bytes, "log-rotate ok\n") == NULL ||
        strstr(log_bytes, base_directory) != NULL) {
        failure = "bounded log rotation or privacy diverged";
        goto failed;
    }
    rotated_log_crc = kilixstate_crc32(log_bytes, log_size);
    rotated_log_lines = production_log_lines(log_bytes, log_size);

    game_runtime_log_close(&xdg_log);
    game_save_system_close(&xdg_system);
    if (unsetenv("XDG_DATA_HOME") != 0 ||
        setenv("HOME", home, 1) != 0 ||
        !game_save_system_init(&home_system, NULL) ||
        !game_runtime_log_init(&home_log, NULL) ||
        !game_save_system_remove_all(&home_system) ||
        !game_runtime_log_remove(&home_log) ||
        game_save_system_autosave(
            &home_system, &autosave_a) != KILIXSTATE_OK ||
        !game_runtime_log_record(
            &home_log, GAME_RUNTIME_LOG_STARTUP,
            GAME_RUNTIME_LOG_OK) ||
        kilixstate_store_path(
            &home_system.entries[GAME_SAVE_ENTRY_AUTOSAVE],
            autosave_path, sizeof autosave_path) != KILIXSTATE_OK ||
        kilixstate_store_path(
            &home_log.store, log_path, sizeof log_path) != KILIXSTATE_OK ||
        !production_path_mode(
            home_system.entries[
                GAME_SAVE_ENTRY_AUTOSAVE].directory_path,
            (mode_t)0700, true) ||
        !production_path_mode(
            autosave_path, (mode_t)0600, false) ||
        !production_path_mode(log_path, (mode_t)0600, false)) {
        failure = "HOME fallback path or permissions diverged";
        goto failed;
    }
    (void)game_save_system_remove_all(&home_system);
    (void)game_runtime_log_remove(&home_log);
    game_runtime_log_close(&home_log);
    game_save_system_close(&home_system);

    if (setenv("XDG_DATA_HOME", "relative/not-accepted", 1) != 0) {
        failure = "relative-path rejection setup failed";
        goto failed;
    } else {
        game_save_system rejected_system = {0};
        game_runtime_log rejected_log = {0};
        if (game_save_system_init(&rejected_system, NULL) ||
            game_runtime_log_init(&rejected_log, NULL)) {
            game_runtime_log_close(&rejected_log);
            game_save_system_close(&rejected_system);
            failure = "relative writable path was accepted";
            goto failed;
        }
    }

    (void)unlink(link_directory);
    if ((mkdir(actual_directory, 0700) != 0 && errno != EEXIST) ||
        symlink(actual_directory, link_directory) != 0 ||
        setenv("XDG_DATA_HOME", link_directory, 1) != 0) {
        failure = "symlink-path rejection setup failed";
        goto failed;
    } else {
        game_save_system rejected_system = {0};
        game_runtime_log rejected_log = {0};
        if (game_save_system_init(&rejected_system, NULL) ||
            game_runtime_log_init(&rejected_log, NULL)) {
            game_runtime_log_close(&rejected_log);
            game_save_system_close(&rejected_system);
            failure = "symlink writable path was accepted";
            goto failed;
        }
    }
    (void)unlink(link_directory);
    (void)rmdir(actual_directory);

    fields[0] = UINT32_C(0x50524f44);
    fields[1] = GAME_RUNTIME_LOG_SCHEMA_VERSION;
    fields[2] = GAME_SAVE_ENTRY_COUNT;
    fields[3] = GAME_SAVE_BYTES;
    fields[4] = UINT32_C(0700);
    fields[5] = UINT32_C(0600);
    fields[6] = GAME_RUNTIME_LOG_CAPACITY;
    fields[7] = (uint32_t)log_size;
    fields[8] = (uint32_t)SIGKILL;
    fields[9] = (uint32_t)crash_commit.gil;
    fields[10] = (uint32_t)autosave_b.gil;
    fields[11] = crash_log_crc;
    fields[12] = rotated_log_crc;
    fields[13] = rotated_log_lines;
    fields[14] = UINT32_C(1);
    fields[15] = UINT32_C(1);
    fields[16] = UINT32_C(1);
    fields[17] = UINT32_C(1);
    fields[18] = (uint32_t)(sizeof(void *) * CHAR_BIT);
    fields[19] = production_little_endian() ? UINT32_C(1) : UINT32_C(0);
    fields[20] = GAME_SOAK_TICKS_PER_HOUR;
    fields[21] = GAME_SOAK_QUALIFICATION_HOURS;
    fields[22] = GAME_SOAK_QUALIFICATION_TICKS;
    fields[23] = GAME_RUNTIME_LOG_EVENT_COUNT;
    fields[24] = GAME_RUNTIME_LOG_STATUS_COUNT;
    fields[25] = kilixstate_crc32(
        GAME_PROFILE.id, strlen(GAME_PROFILE.id));
    fields[26] = UINT32_C(60);
    fields[27] = UINT32_C(2);
    fields[28] = UINT32_C(4);
    fields[29] = UINT32_C(1);
    fields[30] = UINT32_C(0x58444731);
    fields[31] = UINT32_C(0x484f4d45);
    for (index = 0; index < (int)(sizeof fields / sizeof fields[0]);
         ++index)
        store_hash(report + (size_t)index * 4u, fields[index]);
    hash = kilixstate_crc32(report, sizeof report);
    if (hash != GAME_EXPECTED_PRODUCTION_CRC) {
        (void)fprintf(
            stderr,
            "FAIL production hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_PRODUCTION_CRC, hash);
        goto failed_without_message;
    }
    (void)printf(
        "PASS production game=%s paths=xdg-home-private "
        "logs=bounded-%u crash=sigkill-recovery "
        "platform=%u-bit-le package=read-only-ready hash=%08x\n",
        GAME_PROFILE.id, GAME_RUNTIME_LOG_CAPACITY,
        (unsigned int)(sizeof(void *) * CHAR_BIT), hash);
    return EXIT_SUCCESS;

failed:
    if (failure)
        (void)fprintf(stderr, "FAIL production: %s\n", failure);
failed_without_message:
    if (xdg_system.ready)
        (void)game_save_system_remove_all(&xdg_system);
    if (xdg_log.ready) (void)game_runtime_log_remove(&xdg_log);
    if (home_system.ready)
        (void)game_save_system_remove_all(&home_system);
    if (home_log.ready) (void)game_runtime_log_remove(&home_log);
    game_runtime_log_close(&xdg_log);
    game_runtime_log_close(&home_log);
    game_save_system_close(&xdg_system);
    game_save_system_close(&home_system);
    (void)unlink(link_directory);
    (void)rmdir(actual_directory);
    return EXIT_FAILURE;
}

static int soak_test(
    unsigned int hours, uint32_t expected_hash, const char *kind)
{
    game_soak_result result = {0};
    char error[160];
    if (!game_soak_selftest(hours, &result, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL soak: %s\n", error);
        return EXIT_FAILURE;
    }
    if (result.hash != expected_hash) {
        (void)fprintf(
            stderr,
            "FAIL soak hash expected=%08x actual=%08x hours=%u\n",
            expected_hash, result.hash, hours);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS soak game=%s kind=%s logical-hours=%u ticks=%u "
        "encounters=%u victories=%u defeats=%u commands=%u campaigns=%u "
        "battle-ticks=%llu "
        "checkpoints=%u hash=%08x\n",
        GAME_PROFILE.id, kind, result.hours, result.ticks,
        result.encounters, result.victories, result.defeats,
        result.commands, result.campaigns,
        (unsigned long long)result.battle_ticks,
        result.checkpoints, result.hash);
    return EXIT_SUCCESS;
}

static int graphics_test(void)
{
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    game_state game;
    uint8_t scene_hashes[104];
    uint32_t hash;
    uint32_t asset_world_hash;
    uint32_t cinematic_hash;
    uint32_t event_hash;
    uint32_t scripted_cinematic_hash;
    size_t loaded_resources = 0u;
    int story_index;
    int page;
    int tick;
    if (!game_graphics_selftest(&loaded_resources)) {
        (void)fprintf(stderr,
                      "FAIL: manifest-driven PNG graphics integration assets=%zu\n",
                      loaded_resources);
        return EXIT_FAILURE;
    }
    if (!game_graphics_init(&graphics, ".") ||
        !ki_td_soft_renderer_init(&renderer, 640, 480)) {
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    game_init(&game);
    game.tick = UINT32_C(18);
    if (!render_scene_hash(&renderer, &game, &graphics, &asset_world_hash))
        goto failed;
    store_hash(scene_hashes, asset_world_hash);

    (void)game_menu_action(&game, 0);
    if (!render_scene_hash(&renderer, &game, &graphics, &hash)) goto failed;
    store_hash(scene_hashes + 4u, hash);

    (void)game_back(&game);
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY) ||
        game_open_formation(&game) != GAME_EVENT_MENU)
        goto failed;
    game.formation_cursor = FANTASY_ROSTER_NYRA;
    if (!render_scene_hash(&renderer, &game, &graphics, &hash)) goto failed;
    store_hash(scene_hashes + 8u, hash);

    game_init(&game);
    game.player_x = 3;
    game.player_y = 2;
    (void)game_action(&game);
    if (game.mode != GAME_MODE_DIALOGUE ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 12u, hash);

    game_init(&game);
    game.zone = 1;
    game.player_x = 5;
    game.player_y = 4;
    (void)game_action(&game);
    if (game.mode != GAME_MODE_SHOP ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 16u, hash);

    game_init(&game);
    game.zone = 4;
    (void)game_begin_encounter_id(&game, 7);
    if (game.mode != GAME_MODE_ENCOUNTER ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 20u, hash);

    game.battle_action = (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_PARTY,
        .actor = FANTASY_JOB_BLACK_MAGE,
        .command = FANTASY_COMMAND_SKILL,
        .target_enemy = 0,
        .target_party = -1,
        .target_enemy_id = game.enemies[0].actor_id,
        .spell = FANTASY_SPELL_FIRE,
        .summon = -1,
        .unique_command = -1,
        .phase = FANTASY_ACTION_EXECUTING,
        .phase_ticks = 2u
    };
    game.party_atb[FANTASY_JOB_BLACK_MAGE].phase =
        FANTASY_ATB_EXECUTING;
    if (!render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 24u, hash);
    {
        uint32_t fire_hash = hash;
        game.battle_action.spell = FANTASY_SPELL_BLIZZARD;
        if (!render_scene_hash(&renderer, &game, &graphics, &hash) ||
            hash == fire_hash)
            goto failed;
    }
    store_hash(scene_hashes + 28u, hash);

    game_init(&game);
    game.tick = UINT32_C(18);
    if (!render_scene_hash(&renderer, &game, NULL, &hash) ||
        hash == asset_world_hash)
        goto failed;
    store_hash(scene_hashes + 32u, hash);

    game_init(&game);
    game.world_flags = UINT32_C(4096);
    game.event_flags = UINT32_C(4096);
    game.quest_stage = 8;
    if (game_begin_cinematic_id(&game, "cin.crown-unbound") !=
            GAME_EVENT_CINEMATIC_START ||
        !render_scene_hash(&renderer, &game, &graphics, &cinematic_hash))
        goto failed;
    store_hash(scene_hashes + 36u, cinematic_hash);
    {
        game_graphics missing = graphics;
        missing.cinematics[0] = NULL;
        if (!render_scene_hash(&renderer, &game, &missing, &hash) ||
            hash == cinematic_hash)
            goto failed;
    }
    store_hash(scene_hashes + 40u, hash);

    game.accessibility_mode = 2;
    if (!render_scene_hash(&renderer, &game, &graphics, &hash) ||
        hash == cinematic_hash)
        goto failed;
    store_hash(scene_hashes + 44u, hash);
    (void)game_back(&game);
    if (game_open_chronicle(&game) != GAME_EVENT_MENU ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 48u, hash);

    game_init(&game);
    story_index = game_story_flag_find("story.overprint-decision");
    if (story_index < 0 || story_index >= 32)
        goto failed;
    game.world_flags |=
        (UINT32_C(1) << (unsigned int)story_index) |
        GAME_WORLD_FLAG_FORMATION;
    game.event_flags = game.world_flags;
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_NERAL_QUOIN,
            FANTASY_ROSTER_GUEST))
        goto failed;
    if (!game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 9, 17, 8) ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_EVENT ||
        game.event_wait != 16 ||
        game.event_actors[0].visible == 0 ||
        !render_scene_hash(&renderer, &game, &graphics, &event_hash))
        goto failed;
    store_hash(scene_hashes + 52u, event_hash);

    for (tick = 0;
         tick < 64 && game.mode != GAME_MODE_CINEMATIC;
         ++tick) {
        if (game.mode == GAME_MODE_EVENT && game.event_wait > 0)
            game_update(&game);
        else
            (void)game_action(&game);
    }
    if (game.mode != GAME_MODE_CINEMATIC ||
        !render_scene_hash(
            &renderer, &game, &graphics, &scripted_cinematic_hash) ||
        scripted_cinematic_hash == event_hash)
        goto failed;
    store_hash(scene_hashes + 56u, scripted_cinematic_hash);

    if (game_back(&game) != GAME_EVENT_CINEMATIC_COMPLETE ||
        game.mode != GAME_MODE_EVENT ||
        game_action(&game) != GAME_EVENT_QUEST ||
        game.mode != GAME_MODE_WORLD ||
        game.world_state != FANTASY_WORLD_OVERPRINT ||
        (game.vehicle_unlocked & UINT32_C(1)) == 0u ||
        !render_scene_hash(&renderer, &game, &graphics, &hash) ||
        hash == asset_world_hash ||
        hash == scripted_cinematic_hash)
        goto failed;
    store_hash(scene_hashes + 60u, hash);

    game_init(&game);
    if (!game_protected_record_grant(
            &game, FANTASY_PROTECTED_KEY_GOOD, 0) ||
        !game_protected_record_grant(
            &game, FANTASY_PROTECTED_COVENANT, 0) ||
        !game_protected_record_grant(
            &game, FANTASY_PROTECTED_COVENANT, 9) ||
        game_open_protected_ledger(&game) != GAME_EVENT_MENU ||
        game_move(&game, 1, 0) != GAME_EVENT_CONFIRM ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 64u, hash);

    game_init(&game);
    if (!game_set_world_state(
            &game, FANTASY_WORLD_MANYROAD, 3, 14, 8))
        goto failed;
    game.vehicle_unlocked |= UINT32_C(1) << 3;
    if (game_vehicle_action(&game) != GAME_EVENT_QUEST ||
        game_vehicle_action(&game) != GAME_EVENT_MENU ||
        game_move_air_destination(&game, -1) != GAME_EVENT_CONFIRM ||
        game.input_system_open !=
            GAME_INPUT_OVERLAY_AIR_DESTINATIONS ||
        game.input_system_cursor != 4 ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 68u, hash);

    game_init(&game);
    if (game_menu_action(&game, 0) != GAME_EVENT_MENU)
        goto failed;
    game.menu_index = FANTASY_JOB_BLACK_MAGE;
    game.menu_slot = 4;
    for (page = FANTASY_PARTY_INFORMATION_STATUS;
         page < FANTASY_PARTY_INFORMATION_PAGE_COUNT; ++page) {
        uint32_t previous = page ==
            FANTASY_PARTY_INFORMATION_STATUS ? 0u : hash;
        game.menu_spell =
            page * FANTASY_SPELL_COUNT + FANTASY_SPELL_FIRE;
        if (!render_scene_hash(
                &renderer, &game, &graphics, &hash) ||
            hash == previous)
            goto failed;
        store_hash(
            scene_hashes + 72u +
            (size_t)(page - FANTASY_PARTY_INFORMATION_STATUS) * 4u,
            hash);
    }

    game_init(&game);
    if (
        !game_set_world_state(
            &game, FANTASY_WORLD_MANYROAD, 8, 8, 7) ||
        game_begin_encounter_id(&game, 46) !=
            GAME_EVENT_ENCOUNTER ||
        !render_scene_hash(&renderer, &game, &graphics, &hash)
    )
        goto failed;
    store_hash(scene_hashes + 92u, hash);

    game_init(&game);
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].status =
        GAME_SAVE_PREVIEW_VALID;
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].tick =
        UINT32_C(216000);
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].steps =
        UINT32_C(1842);
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].payload_crc =
        UINT32_C(0x3eeace86);
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].quest_stage = 7;
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].leader_roster_id =
        FANTASY_ROSTER_ARDEN;
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].leader_level = 18;
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].world_state =
        FANTASY_WORLD_OVERPRINT;
    (void)snprintf(
        game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].location,
        sizeof game.save_previews[GAME_SAVE_ENTRY_MANUAL_1].location,
        "Lumen Hearth");
    game.save_previews[GAME_SAVE_ENTRY_MANUAL_3].status =
        GAME_SAVE_PREVIEW_CORRUPT;
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_save_browser(&game, true) != GAME_EVENT_MENU ||
        !game_validate(&game, NULL, 0u) ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 96u, hash);

    game_init(&game);
    game.bestiary_seen[0] =
        (UINT32_C(1) << 4u) | (UINT32_C(1) << 5u);
    game.bestiary_scanned[0] = UINT32_C(1) << 4u;
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_field_guide(&game) != GAME_EVENT_MENU ||
        game_move_field_guide(&game, 1, 0) != GAME_EVENT_CONFIRM ||
        game_move_field_guide(&game, 1, 0) != GAME_EVENT_CONFIRM ||
        game.field_guide_page != GAME_FIELD_GUIDE_BESTIARY ||
        !game_validate(&game, NULL, 0u) ||
        !render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 100u, hash);

    hash = kilixstate_crc32(scene_hashes, sizeof scene_hashes);
    if (hash != GAME_EXPECTED_GRAPHICS_SCENES_CRC) {
        (void)fprintf(stderr,
                      "FAIL graphics scenes expected=%08x actual=%08x\n",
                      GAME_EXPECTED_GRAPHICS_SCENES_CRC, hash);
        goto failed;
    }
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    (void)printf("PASS graphics game=%s atlases=%u backdrops=%u assets=%zu "
                 "cinematics=%d scenes=26 enemy-mappings=%d "
                 "fallback-scenes=2 crc=%08x\n",
                 GAME_PROFILE.id, (unsigned int)GAME_GRAPHICS_ATLAS_COUNT,
                 (unsigned int)GAME_GRAPHICS_BACKDROP_COUNT,
                 loaded_resources, game_cinematic_count(),
                 game_enemy_catalog_count(), hash);
    return EXIT_SUCCESS;
failed:
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return EXIT_FAILURE;
}

static void set_status(game_state *game, const char *prefix,
                       kilixstate_result result)
{
    (void)snprintf(game->message, sizeof game->message, "%s: %s",
                   prefix, kilixstate_result_name(result));
}

static void handle_input_action(const kittyin_action_event *action,
                                game_state *game, game_audio *audio,
                                game_save_system *save_system)
{
    char status_prefix[48];
    bool save_browser_was_open =
        game->input_system_open ==
            GAME_INPUT_OVERLAY_SAVE_BROWSER;
    bool explicit_save = false;
    game_input_outcome outcome = game_input_apply(game, action);
    game_event result = outcome.event;

    if (save_system && !save_browser_was_open &&
        game->input_system_open ==
            GAME_INPUT_OVERLAY_SAVE_BROWSER)
        game_save_system_refresh(save_system, game);
    if (outcome.request == GAME_INPUT_REQUEST_QUIT) {
        game->quit = true;
        return;
    }
    if (outcome.request == GAME_INPUT_REQUEST_SAVE) {
        int entry = game->save_entry_cursor;
        kilixstate_result saved = game_save_system_manual_save(
            save_system, entry, game);
        explicit_save = true;
        if (save_system && save_system->ready)
            game_save_system_refresh(save_system, game);
        (void)snprintf(
            status_prefix, sizeof status_prefix, "Save %s",
            game_save_entry_name(entry));
        set_status(game, status_prefix, saved);
        result = saved == KILIXSTATE_OK ? GAME_EVENT_SAVE : GAME_EVENT_ERROR;
    } else if (outcome.request == GAME_INPUT_REQUEST_LOAD) {
        int entry = game->save_entry_cursor;
        kilixstate_result loaded = game_save_system_load(
            save_system, entry, game);
        if (loaded != KILIXSTATE_OK) {
            (void)snprintf(
                status_prefix, sizeof status_prefix, "Load %s",
                game_save_entry_name(entry));
            set_status(game, status_prefix, loaded);
            result = GAME_EVENT_ERROR;
        } else {
            game->save_browser_load = 1;
            game->save_entry_cursor = entry;
            game_set_prompt_device(
                game, action->device == KITTYIN_DEVICE_GAMEPAD ?
                GAME_PROMPT_CONTROLLER : GAME_PROMPT_KEYBOARD);
            game_save_system_refresh(save_system, game);
            (void)snprintf(
                game->message, sizeof game->message, "Loaded %s.",
                game_save_entry_name(entry));
            result = GAME_EVENT_CONFIRM;
        }
    }
    if ((result == GAME_EVENT_SAVE || result == GAME_EVENT_REST ||
         result == GAME_EVENT_CINEMATIC_START ||
         result == GAME_EVENT_CINEMATIC_COMPLETE) &&
        !explicit_save) {
        kilixstate_result saved =
            game_save_system_autosave(save_system, game);
        if (save_system && save_system->ready)
            game_save_system_refresh(save_system, game);
        if (saved != KILIXSTATE_OK) {
            set_status(game, "Autosave", saved);
            result = GAME_EVENT_ERROR;
        }
    }
    play_event(audio, game, result);
    play_authored_audio(audio, game);
}

static void handle_input_actions(const kittyin_action_event *actions,
                                 size_t count, game_state *game,
                                 game_audio *audio,
                                 game_save_system *save_system)
{
    size_t index;

    for (index = 0u; index < count && !game->quit; ++index)
        handle_input_action(
            actions + index, game, audio, save_system);
}

static bool store_prompt_pair(ki_td_soft_renderer *renderer,
                              game_state *game, uint8_t hashes[8])
{
    uint32_t keyboard_hash;
    uint32_t controller_hash;

    game_set_prompt_device(game, GAME_PROMPT_KEYBOARD);
    if (!render_scene_hash(
            renderer, game, NULL, &keyboard_hash))
        return false;
    game_set_prompt_device(game, GAME_PROMPT_CONTROLLER);
    if (!render_scene_hash(
            renderer, game, NULL, &controller_hash) ||
        keyboard_hash == controller_hash)
        return false;
    store_hash(hashes, keyboard_hash);
    store_hash(hashes + 4u, controller_hash);
    return true;
}

static bool input_prompt_render_test(uint32_t *hash)
{
    ki_td_soft_renderer renderer = {0};
    game_state game;
    uint8_t hashes[80];
    size_t offset = 0u;

    if (hash == NULL ||
        !ki_td_soft_renderer_init(&renderer, 640, 480))
        return false;
    game_init(&game);
    if (!store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_menu_action(&game, 0) != GAME_EVENT_MENU ||
        !store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    game.party[0].learned_spells |=
        UINT32_C(1) << FANTASY_SPELL_CURE;
    game.party[0].spell_progress[FANTASY_SPELL_FIRE] = 45u;
    if (game_menu_action(&game, 0) != GAME_EVENT_MENU)
        goto failed;
    for (int page = 0;
         page < FANTASY_PARTY_INFORMATION_MAGIC; ++page)
        if (game_menu_cycle_information_page(&game, 1) !=
                GAME_EVENT_CONFIRM)
            goto failed;
    if (game_menu_cycle_ability_sort(&game, 1) != GAME_EVENT_CONFIRM ||
        game_menu_cycle_ability_filter(&game, 1) != GAME_EVENT_CONFIRM ||
        !store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    if (game_open_formation(&game) != GAME_EVENT_MENU ||
        !store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    game.mode = GAME_MODE_SHOP;
    game.shop_id = 0;
    game.menu_index = 1;
    if (!store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_begin_encounter(&game) != GAME_EVENT_ENCOUNTER ||
        !store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        !store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_open_settings(&game) != GAME_EVENT_MENU)
        goto failed;
    game.accessibility_mode = 1;
    game.presentation_settings = UINT16_C(0x6555);
    game.battle_speed = 3;
    game.message_speed = 3;
    game.input_system_cursor = GAME_SETTING_AMBIENCE_VOLUME;
    if (!store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_open_battle_settings(&game) != GAME_EVENT_MENU)
        goto failed;
    game.atb_mode = FANTASY_ATB_ACTIVE;
    game.battle_settings = FANTASY_BATTLE_SETTING_MASK_ALL;
    game.input_system_cursor =
        FANTASY_BATTLE_SETTING_TURN_CONFIRMATION;
    if (!store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;

    game_init(&game);
    game.bestiary_seen[0] = UINT32_C(1) << 4u;
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_field_guide(&game) != GAME_EVENT_MENU ||
        game_move_field_guide(&game, -1, 0) != GAME_EVENT_CONFIRM ||
        !store_prompt_pair(&renderer, &game, hashes + offset))
        goto failed;
    offset += 8u;
    if (offset != sizeof hashes) goto failed;
    *hash = kilixstate_crc32(hashes, sizeof hashes);
    ki_td_soft_renderer_destroy(&renderer);
    return true;
failed:
    ki_td_soft_renderer_destroy(&renderer);
    return false;
}

static int input_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    uint32_t prompt_hash = 0u;

    if (!game_input_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL input: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_INPUT_CRC) {
        (void)fprintf(
            stderr, "FAIL input hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_INPUT_CRC, hash);
        return EXIT_FAILURE;
    }
    if (!input_prompt_render_test(&prompt_hash)) {
        (void)fprintf(stderr, "FAIL input prompt rendering\n");
        return EXIT_FAILURE;
    }
    if (prompt_hash != GAME_EXPECTED_INPUT_PROMPT_CRC) {
        (void)fprintf(
            stderr, "FAIL input prompt hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_INPUT_PROMPT_CRC, prompt_hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS input game=%s actions=%d devices=2 walks=2 prompts=10 "
        "hotplug=1 hash=%08x prompt=%08x\n",
        GAME_PROFILE.id, GAME_INPUT_ACTION_COUNT, hash, prompt_hash);
    return EXIT_SUCCESS;
}

static int dungeon_kit_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_dungeon_kit_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL dungeon-kit: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_DUNGEON_KIT_CRC) {
        (void)fprintf(
            stderr,
            "FAIL dungeon-kit hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_DUNGEON_KIT_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS dungeon-kit game=%s templates=1 template-interactions=8 "
        "interior-routes=160 boss=resumable "
        "recovery=checkpoint-shortcut hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int town_service_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_town_service_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL town-service: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_TOWN_SERVICE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL town-service hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_TOWN_SERVICE_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS town-service game=%s templates=1 roles=5 services=41 "
        "shops=30 listings=239 trade=buy-sell preview=exact "
        "persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int encounter_kit_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_encounter_kit_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL encounter-kit: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_ENCOUNTER_KIT_CRC) {
        (void)fprintf(
            stderr,
            "FAIL encounter-kit hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_ENCOUNTER_KIT_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS encounter-kit game=%s templates=1 roles=5 formations=5 "
        "boss=resumable optional=independent enemy-mappings=%d "
        "persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, game_enemy_catalog_count(), hash);
    return EXIT_SUCCESS;
}

static int boss_catalog_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_boss_catalog_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL boss-catalog: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_BOSS_CATALOG_CRC) {
        (void)fprintf(
            stderr,
            "FAIL boss-catalog hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_BOSS_CATALOG_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS boss-catalog game=%s bosses=24 new=7 multipart=23 "
        "formations=167 bindings=7 persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int character_story_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_character_story_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL character-story: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_CHARACTER_STORY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL character-story hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_CHARACTER_STORY_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS character-story game=%s stories=12 roster=complete "
        "choices=equivalent skip=equivalent optional=independent "
        "arts=12 unlock=story persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int optional_world_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_optional_world_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL optional-world: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_OPTIONAL_WORLD_CRC) {
        (void)fprintf(
            stderr,
            "FAIL optional-world hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_OPTIONAL_WORLD_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS optional-world game=%s clues=8 recruitments=2 "
        "dungeons=1 bosses=2 secrets=10 civic=7 consequences=1 "
        "stories=12 critical=skippable persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int air_travel_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_air_travel_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL air-travel: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_AIR_TRAVEL_CRC) {
        (void)fprintf(
            stderr,
            "FAIL air-travel hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_AIR_TRAVEL_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS air-travel game=%s destinations=4 optional=1 "
        "landing=safe persistence=v12 free-flight=retained hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int localization_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_localization_selftest(&hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL localization: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_LOCALIZATION_EXPECTED_CRC) {
        (void)fprintf(
            stderr,
            "FAIL localization hash expected=%08x actual=%08x\n",
            GAME_LOCALIZATION_EXPECTED_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS localization game=%s locale=en-US domains=4 "
        "templates=4 plurals=2 glyphs=ascii pseudo=complete "
        "overflow=reject hash=%08x\n",
        GAME_PROFILE.id, hash);
    return EXIT_SUCCESS;
}

static int performance_test(void)
{
    game_performance_result result;
    char error[160];
    if (!game_performance_selftest(
            ".", &result, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL performance: %s\n", error);
        return EXIT_FAILURE;
    }
    if (result.hash != GAME_EXPECTED_PERFORMANCE_CRC) {
        (void)fprintf(
            stderr,
            "FAIL performance hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_PERFORMANCE_CRC, result.hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS performance game=%s actors=%d effects=%d "
        "rates=15/30/60/120 ticks=%d frames=%u scenes=%u "
        "low=%dx%d graphics=%zu/%u budgets=pass hash=%08x\n",
        GAME_PROFILE.id, FANTASY_TARGET_CAPACITY,
        FANTASY_EFFECT_BUDGET, GAME_PERFORMANCE_SCHEDULE_TICKS,
        result.frames, result.scenes,
        GAME_PERFORMANCE_LOW_WIDTH, GAME_PERFORMANCE_LOW_HEIGHT,
        result.graphics_bytes,
        GAME_PERFORMANCE_GRAPHICS_BUDGET_BYTES, result.hash);
    return EXIT_SUCCESS;
}

static int party_information_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_party_information_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL party-information: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_PARTY_INFORMATION_CRC) {
        (void)fprintf(
            stderr,
            "FAIL party-information hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_PARTY_INFORMATION_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS party-information game=%s pages=6 lines=8 "
        "gear=168 spells=%d summons=18 commands=29 sorts=4 filters=3 "
        "pseudo=complete-wrap persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, FANTASY_SPELL_COUNT, hash);
    return EXIT_SUCCESS;
}

static int loadout_safety_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    if (!game_loadout_safety_selftest(
            &hash, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL loadout-safety: %s\n", error);
        return EXIT_FAILURE;
    }
    if (hash != GAME_EXPECTED_LOADOUT_SAFETY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL loadout-safety hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_LOADOUT_SAFETY_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS loadout-safety game=%s operations=6 focuses=%d strategies=%d "
        "cases=%d inventory=conserved rosters=active-reserve-scenario "
        "persistence=v12 hash=%08x\n",
        GAME_PROFILE.id, FANTASY_LOADOUT_FOCUS_COUNT,
        FANTASY_LOADOUT_STRATEGY_COUNT,
        FANTASY_LOADOUT_PROPERTY_CASE_COUNT, hash);
    return EXIT_SUCCESS;
}

static int controls_check(const char *path)
{
    game_input input;
    char error[160];

    if (!game_input_init(&input)) {
        (void)fprintf(stderr, "FAIL controls: default bindings overflow\n");
        return EXIT_FAILURE;
    }
    if (!game_input_load_config(
            &input, path, true, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL controls: %s\n", error);
        game_input_shutdown(&input);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS controls game=%s schema=%d bindings=%zu\n",
        GAME_PROFILE.id, GAME_INPUT_CONFIG_VERSION,
        input.actions.binding_count);
    game_input_shutdown(&input);
    return EXIT_SUCCESS;
}

static int run_interactive(const char *telemetry_path,
                           const char *controls_path,
                           bool controls_required)
{
    kittyts_options terminal_options;
    kilix_game_clock clock;
    kilix_game_signal_scope signals = {0};
    game_save_system save_system;
    game_runtime_log runtime_log = {0};
    ki_td_soft_renderer renderer = {0};
    game_audio audio;
    game_graphics graphics = {0};
    game_input input;
    game_state game;
    char input_error[160];
    bool save_system_ready;
    bool runtime_log_ready;
    bool signal_requested;
    bool failed = false;
    int width;
    int height;
    int64_t next_frame;

    game_init(&game);
    runtime_log_ready = game_runtime_log_init(&runtime_log, NULL);
    if (runtime_log_ready)
        (void)game_runtime_log_record(
            &runtime_log, GAME_RUNTIME_LOG_STARTUP,
            GAME_RUNTIME_LOG_OK);
    if (!game_input_init(&input)) {
        (void)fprintf(stderr, "%s: default controls overflow\n",
                      GAME_PROFILE.id);
        if (runtime_log_ready) {
            (void)game_runtime_log_record(
                &runtime_log, GAME_RUNTIME_LOG_SHUTDOWN,
                GAME_RUNTIME_LOG_ERROR);
            game_runtime_log_close(&runtime_log);
        }
        return EXIT_FAILURE;
    }
    if (!game_input_load_config(
            &input, controls_path != NULL ? controls_path : "controls.cfg",
            controls_required, input_error, sizeof input_error)) {
        (void)fprintf(stderr, "%s: %s\n", GAME_PROFILE.id, input_error);
        game_input_shutdown(&input);
        if (runtime_log_ready) {
            (void)game_runtime_log_record(
                &runtime_log, GAME_RUNTIME_LOG_SHUTDOWN,
                GAME_RUNTIME_LOG_ERROR);
            game_runtime_log_close(&runtime_log);
        }
        return EXIT_FAILURE;
    }
    save_system_ready = game_save_system_init(&save_system, NULL);
    if (runtime_log_ready)
        (void)game_runtime_log_record(
            &runtime_log, GAME_RUNTIME_LOG_STORAGE,
            save_system_ready ? GAME_RUNTIME_LOG_OK :
            GAME_RUNTIME_LOG_UNAVAILABLE);
    if (save_system_ready)
        (void)game_save_system_startup_load(&save_system, &game);
    else
        game_save_system_refresh(&save_system, &game);
    (void)game_audio_init(&audio, true);
    (void)game_audio_sync_world(&audio, &game);
    (void)game_graphics_init(&graphics, ".");

    kittyts_session_init(&terminal_session);
    kittyts_options_init(&terminal_options);
    terminal_options.framebuffer.min_width = 640;
    terminal_options.framebuffer.min_height = 400;
    terminal_options.framebuffer.max_width = 1280;
    terminal_options.framebuffer.max_height = 800;
    terminal_options.focus_events = true;
    if (kittyts_start(&terminal_session, STDIN_FILENO, STDOUT_FILENO,
                      &terminal_options) != 0) {
        (void)fprintf(stderr, "%s: terminal start failed: %s\n",
                      GAME_PROFILE.id, strerror(errno));
        game_audio_shutdown(&audio);
        game_graphics_shutdown(&graphics);
        if (save_system_ready) game_save_system_close(&save_system);
        game_input_shutdown(&input);
        if (runtime_log_ready) {
            (void)game_runtime_log_record(
                &runtime_log, GAME_RUNTIME_LOG_TERMINAL,
                GAME_RUNTIME_LOG_ERROR);
            game_runtime_log_close(&runtime_log);
        }
        return EXIT_FAILURE;
    }
    if (runtime_log_ready)
        (void)game_runtime_log_record(
            &runtime_log, GAME_RUNTIME_LOG_TERMINAL,
            GAME_RUNTIME_LOG_OK);
    if (!kilix_game_signals_install(&signals)) {
        (void)fprintf(stderr, "%s: signal scope failed\n", GAME_PROFILE.id);
        kittyts_stop(&terminal_session);
        game_audio_shutdown(&audio);
        game_graphics_shutdown(&graphics);
        if (save_system_ready) game_save_system_close(&save_system);
        game_input_shutdown(&input);
        if (runtime_log_ready) {
            (void)game_runtime_log_record(
                &runtime_log, GAME_RUNTIME_LOG_SHUTDOWN,
                GAME_RUNTIME_LOG_ERROR);
            game_runtime_log_close(&runtime_log);
        }
        return EXIT_FAILURE;
    }
    width = kittyts_width(&terminal_session);
    height = kittyts_height(&terminal_session);
    if (!ki_td_soft_renderer_init(&renderer, width, height)) {
        failed = true;
        game.quit = true;
    }
    if (!failed && !kilix_game_clock_init(&clock, NULL)) {
        failed = true;
        game.quit = true;
    }
    next_frame = kilix_game_monotonic_ns();
    if (!failed) kilix_game_clock_reset(&clock, next_frame);

    while (!game.quit && !kilix_game_signals_requested(&signals)) {
        int resized_width;
        int resized_height;
        int64_t now;
        kilix_game_frame frame;
        uint32_t step;
        kittyin_event input_event;
        kittyin_action_event actions[GAME_INPUT_EVENT_CAPACITY];

        if (kittyts_check_resize(&terminal_session, &resized_width,
                                 &resized_height) &&
            !ki_td_soft_renderer_resize(&renderer, resized_width,
                                        resized_height)) {
            failed = true;
            break;
        }
        if (kittyts_read_input(&terminal_session) < 0) {
            if (errno == EINTR &&
                kilix_game_signals_requested(&signals)) break;
            failed = true;
            break;
        }
        while (kittyts_next_event(&terminal_session, &input_event)) {
            if (input_event.kind == KITTYIN_EVENT_KEY) {
                size_t action_count = game_input_key(
                    &input, &input_event.data.key, actions,
                    GAME_INPUT_EVENT_CAPACITY);
                handle_input_actions(
                    actions, action_count, &game, &audio,
                    &save_system);
            } else if (input_event.kind == KITTYIN_EVENT_FOCUS) {
                game_set_focus(&game, input_event.data.focus.focused);
                if (!input_event.data.focus.focused) {
                    size_t action_count = game_input_release_all(
                        &input, actions, GAME_INPUT_EVENT_CAPACITY);
                    handle_input_actions(
                        actions, action_count, &game, &audio,
                        &save_system);
                }
            }
        }

        now = kilix_game_monotonic_ns();
        frame = kilix_game_clock_advance(&clock, now);
        {
            int64_t frame_ms =
                frame.frame_ns > 0 ? frame.frame_ns / INT64_C(1000000) :
                INT64_C(0);
            uint32_t elapsed_ms =
                frame_ms > (int64_t)UINT32_MAX ?
                UINT32_MAX : (uint32_t)frame_ms;
            size_t action_count = game_input_poll(
                &input, now / INT64_C(1000000), elapsed_ms,
                actions, GAME_INPUT_EVENT_CAPACITY);

            game_set_prompt_device(
                &game, game_input_prompt_device(&input));
            handle_input_actions(
                actions, action_count, &game, &audio,
                &save_system);
        }
        for (step = 0u; step < frame.steps; ++step) {
            game_event pending;
            game_update(&game);
            pending = game_take_pending_event(&game);
            if (pending != GAME_EVENT_NONE)
                play_event(&audio, &game, pending);
            play_authored_audio(&audio, &game);
            (void)game_audio_sync_world(&audio, &game);
            game_audio_update(
                &audio, (float)kilix_game_clock_step_seconds(&clock));
        }
        if (now >= next_frame) {
            if (!game_render(&renderer, &game, &graphics) ||
                !kittyts_present(&terminal_session, renderer.rgba,
                                 renderer.width, renderer.height)) {
                failed = true;
                break;
            }
            next_frame += KILIX_GAME_NANOSECONDS_PER_SECOND / INT64_C(30);
            if (next_frame < now)
                next_frame = now + KILIX_GAME_NANOSECONDS_PER_SECOND /
                                   INT64_C(30);
        }
        (void)kilix_game_sleep_until_ns(
            kilix_game_monotonic_ns() + INT64_C(2000000));
    }

    if (save_system_ready)
        (void)game_save_system_autosave(&save_system, &game);
    if (telemetry_path) {
        char report[GAME_TELEMETRY_REPORT_CAPACITY];
        size_t report_size =
            game_telemetry_format(&game, report, sizeof report);
        if (report_size == 0u ||
            !write_bytes(telemetry_path, report, report_size)) {
            (void)fprintf(
                stderr, "%s: telemetry report write failed\n",
                GAME_PROFILE.id);
            failed = true;
        }
    }
    kittyts_stop(&terminal_session);
    signal_requested = kilix_game_signals_requested(&signals);
    kilix_game_signals_restore(&signals);
    ki_td_soft_renderer_destroy(&renderer);
    game_audio_shutdown(&audio);
    game_graphics_shutdown(&graphics);
    if (save_system_ready) game_save_system_close(&save_system);
    game_input_shutdown(&input);
    if (runtime_log_ready) {
        (void)game_runtime_log_record(
            &runtime_log, GAME_RUNTIME_LOG_SHUTDOWN,
            signal_requested ?
            GAME_RUNTIME_LOG_SIGNAL :
            (failed ? GAME_RUNTIME_LOG_ERROR : GAME_RUNTIME_LOG_OK));
        game_runtime_log_close(&runtime_log);
    }
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

static void usage(const char *program)
{
    (void)fprintf(stderr,
        "usage: %s [--selftest | --campaign-test | --campaign-route-test | "
        "--field-guide-test | "
        "--special-sequence-test | --battle-reward-test | "
        "--battle-explanation-test | "
        "--protected-goods-test | "
        "--row-rules-test | --equipment-eligibility-test | "
        "--action-lifecycle-test | --resolution-priority-test | "
        "--enemy-ai-test | --cadence-test | "
        "--battle-speed-test | --battle-settings-test | --settings-test | "
        "--save-boundary-test | --save-system-test DIR | "
        "--event-boundary-test DIR | "
        "--magic-contract-test | "
        "--event-state-test | --world-transform-test | "
        "--interior-test | "
        "--dungeon-kit-test | --town-service-test | "
        "--encounter-kit-test | --boss-catalog-test | "
        "--character-story-test | --optional-world-test | "
        "--air-travel-test | --localization-test | --performance-test | "
        "--production-test DIR | --soak-test | "
        "--soak-qualification-test | "
        "--party-information-test | --loadout-safety-test | --input-test | "
        "--controls FILE | --controls-check FILE | --render-test FILE | "
        "--localization-render-test FILE | "
        "--cinematic-render-test FILE | "
        "--telemetry-test FILE | --telemetry-report FILE | "
        "--save-test DIR | --fixture-test DIR | --audio-test | "
        "--audio-state-test | "
        "--graphics-test | --version]\n",
        program);
}

int main(int argc, char **argv)
{
    if (argc == 1) return run_interactive(NULL, NULL, false);
    if (argc == 2 && strcmp(argv[1], "--selftest") == 0) return selftest();
    if (argc == 2 && strcmp(argv[1], "--campaign-test") == 0)
        return campaign_test();
    if (argc == 2 && strcmp(argv[1], "--campaign-route-test") == 0)
        return campaign_route_test();
    if (argc == 2 && strcmp(argv[1], "--field-guide-test") == 0)
        return field_guide_test();
    if (argc == 2 && strcmp(argv[1], "--special-sequence-test") == 0)
        return special_sequence_test();
    if (argc == 2 && strcmp(argv[1], "--battle-reward-test") == 0)
        return battle_reward_test();
    if (argc == 2 && strcmp(argv[1], "--battle-explanation-test") == 0)
        return battle_explanation_test();
    if (argc == 2 && strcmp(argv[1], "--protected-goods-test") == 0)
        return protected_goods_test();
    if (argc == 2 && strcmp(argv[1], "--row-rules-test") == 0)
        return row_rules_test();
    if (argc == 2 &&
        strcmp(argv[1], "--equipment-eligibility-test") == 0)
        return equipment_eligibility_test();
    if (argc == 2 &&
        strcmp(argv[1], "--action-lifecycle-test") == 0)
        return action_lifecycle_test();
    if (argc == 2 &&
        strcmp(argv[1], "--resolution-priority-test") == 0)
        return resolution_priority_test();
    if (argc == 2 && strcmp(argv[1], "--enemy-ai-test") == 0)
        return enemy_ai_test();
    if (argc == 2 && strcmp(argv[1], "--cadence-test") == 0)
        return cadence_test();
    if (argc == 2 && strcmp(argv[1], "--battle-speed-test") == 0)
        return battle_speed_test();
    if (argc == 2 && strcmp(argv[1], "--battle-settings-test") == 0)
        return battle_settings_test();
    if (argc == 2 && strcmp(argv[1], "--settings-test") == 0)
        return settings_test();
    if (argc == 2 && strcmp(argv[1], "--save-boundary-test") == 0)
        return save_boundary_test();
    if (argc == 3 && strcmp(argv[1], "--save-system-test") == 0)
        return save_system_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--event-boundary-test") == 0)
        return event_boundary_test(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--magic-contract-test") == 0)
        return magic_contract_test();
    if (argc == 2 && strcmp(argv[1], "--event-state-test") == 0)
        return event_state_contract_test();
    if (argc == 2 && strcmp(argv[1], "--world-transform-test") == 0)
        return world_transform_test();
    if (argc == 2 && strcmp(argv[1], "--interior-test") == 0)
        return interior_test();
    if (argc == 2 && strcmp(argv[1], "--dungeon-kit-test") == 0)
        return dungeon_kit_test();
    if (argc == 2 && strcmp(argv[1], "--town-service-test") == 0)
        return town_service_test();
    if (argc == 2 && strcmp(argv[1], "--encounter-kit-test") == 0)
        return encounter_kit_test();
    if (argc == 2 && strcmp(argv[1], "--boss-catalog-test") == 0)
        return boss_catalog_test();
    if (argc == 2 && strcmp(argv[1], "--character-story-test") == 0)
        return character_story_test();
    if (argc == 2 && strcmp(argv[1], "--optional-world-test") == 0)
        return optional_world_test();
    if (argc == 2 && strcmp(argv[1], "--air-travel-test") == 0)
        return air_travel_test();
    if (argc == 2 && strcmp(argv[1], "--localization-test") == 0)
        return localization_test();
    if (argc == 2 && strcmp(argv[1], "--performance-test") == 0)
        return performance_test();
    if (argc == 3 && strcmp(argv[1], "--production-test") == 0)
        return production_test(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--soak-test") == 0)
        return soak_test(
            1u, GAME_EXPECTED_SOAK_SMOKE_CRC, "smoke");
    if (argc == 2 &&
        strcmp(argv[1], "--soak-qualification-test") == 0)
        return soak_test(
            GAME_SOAK_QUALIFICATION_HOURS,
            GAME_EXPECTED_SOAK_QUALIFICATION_CRC,
            "qualification");
    if (argc == 2 && strcmp(argv[1], "--party-information-test") == 0)
        return party_information_test();
    if (argc == 2 && strcmp(argv[1], "--loadout-safety-test") == 0)
        return loadout_safety_test();
    if (argc == 2 && strcmp(argv[1], "--input-test") == 0)
        return input_test();
    if (argc == 3 && strcmp(argv[1], "--controls") == 0)
        return run_interactive(NULL, argv[2], true);
    if (argc == 3 && strcmp(argv[1], "--controls-check") == 0)
        return controls_check(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--render-test") == 0)
        return render_test(argv[2]);
    if (argc == 3 &&
        strcmp(argv[1], "--localization-render-test") == 0)
        return localization_render_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--cinematic-render-test") == 0)
        return cinematic_render_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--telemetry-test") == 0)
        return telemetry_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--telemetry-report") == 0)
        return run_interactive(argv[2], NULL, false);
    if (argc == 3 && strcmp(argv[1], "--save-test") == 0)
        return save_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--fixture-test") == 0)
        return fixture_test(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--audio-test") == 0)
        return audio_test();
    if (argc == 2 && strcmp(argv[1], "--audio-state-test") == 0)
        return audio_state_test();
    if (argc == 2 && strcmp(argv[1], "--graphics-test") == 0)
        return graphics_test();
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        (void)printf("%s 0.8.0\n", GAME_PROFILE.id);
        return EXIT_SUCCESS;
    }
    usage(argv[0]);
    return 2;
}
