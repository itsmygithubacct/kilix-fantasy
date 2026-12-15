#include "game.h"
#include "input.h"
#include "localization.h"
#include "production.h"
#include "save_system.h"
#include "title.h"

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

/* A terminal that is still opening its tab can answer the graphics probe
 * late: give it longer, then probe once more, so a late reply still counts
 * instead of ending the game before it starts. */
static int start_terminal(kittyts_session *session, int input_fd,
                          int output_fd, const kittyts_options *options)
{
    kittyts_options patient = *options;
    if (patient.framebuffer.probe_timeout_ms < 3000)
        patient.framebuffer.probe_timeout_ms = 3000;
    if (kittyts_start(session, input_fd, output_fd, &patient) == 0) return 0;
    if (errno != ENOTSUP) return -1;
    return kittyts_start(session, input_fd, output_fd, &patient);
}

static void init_terminal_options(kittyts_options *options)
{
    kittyts_options_init(options);
    /* The terminal reserves one text row. Let the renderer fit a single
     * canvas into a small window before switching to integer multiples. */
    options->framebuffer.min_width = GAME_LOGICAL_WIDTH;
    options->framebuffer.min_height = GAME_LOGICAL_HEIGHT;
    options->framebuffer.max_width = GAME_LOGICAL_WIDTH * 4;
    options->framebuffer.max_height = GAME_LOGICAL_HEIGHT * 4;
    options->focus_events = true;
    options->mouse_tracking = KITTYIN_MOUSE_TRACKING_MOTION;
    options->pixel_mouse = true;
}

static kittyts_session terminal_session;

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
        "presentation=4 actions=8 hash=%08x\n",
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
        "PASS settings game=%s settings=11 persistence=v12 "
        "presentation=4 encounters=3 scale=4 cues=text-shapes flash=3 "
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
    bool valid = true;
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
        valid = false;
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
        valid = false;
    }
    game.enemy_attack_ticks = 0;
    game.enemy_attack_actor = -1;
    game.enemy_attack_target = -1;
    game.party[FANTASY_JOB_ROAD_WARDEN].hp = 0;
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
        valid = false;
    }
    game.mode = GAME_MODE_MENU;
    game.menu_index = FANTASY_JOB_STORM_READER;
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
        valid = false;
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
        valid = false;
    }
    if (!valid) {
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

static bool write_presentation_scene(
    ki_td_soft_renderer *renderer, const game_state *game,
    const game_graphics *graphics, const char *directory,
    const char *filename, uint32_t *hash)
{
    char path[PATH_MAX];
    uint8_t *rgba;
    int length;
    if (!renderer || !game || !directory || !filename || !hash)
        return false;
    length = snprintf(path, sizeof path, "%s/%s", directory, filename);
    if (length < 0 || (size_t)length >= sizeof path ||
        !game_render(renderer, game, graphics))
        return false;
    rgba = ki_td_soft_pack_rgba(renderer);
    if (!rgba ||
        !sr_write_ppm(ki_td_soft_canvas(renderer), path))
        return false;
    *hash = kilixstate_crc32(rgba, renderer->rgba_size);
    return true;
}

static bool write_large_presentation_scene(
    ki_td_soft_renderer *renderer, const game_state *game,
    const game_graphics *graphics, const char *directory,
    const char *filename, uint32_t *hash)
{
    game_state large;
    if (!game) return false;
    large = *game;
    large.accessibility_mode = GAME_ACCESSIBILITY_LARGE_TEXT;
    large.accessibility_page = 0;
    return write_presentation_scene(
        renderer, &large, graphics, directory, filename, hash);
}

static int presentation_render_test(const char *directory)
{
    enum {
        PRESENTATION_NORMAL_SCENE_COUNT = 17,
        PRESENTATION_SCENE_COUNT =
            PRESENTATION_NORMAL_SCENE_COUNT * 2 + 3
    };
    static const char *const filenames[PRESENTATION_SCENE_COUNT] = {
        "field.ppm", "battle.ppm", "battle-magic.ppm",
        "menu.ppm", "dialogue.ppm", "inventory.ppm",
        "formation.ppm", "shop.ppm", "save.ppm",
        "field-guide.ppm", "settings.ppm", "choice.ppm",
        "cinematic.ppm", "ledger.ppm", "battle-settings.ppm",
        "air-routes.ppm", "help.ppm",
        "large-field.ppm", "large-battle.ppm",
        "large-battle-magic.ppm", "large-menu.ppm",
        "large-dialogue.ppm", "large-inventory.ppm",
        "large-formation.ppm", "large-shop.ppm",
        "large-save.ppm", "large-field-guide.ppm",
        "large-settings.ppm", "large-choice.ppm",
        "large-cinematic.ppm", "large-ledger.ppm",
        "large-battle-settings.ppm", "large-air-routes.ppm",
        "large-help.ppm", "large-party-information.ppm",
        "large-chronicle.ppm", "large-event.ppm"
    };
    /* Each fingerprint belongs to the corresponding filename above. Review
     * changed captures before updating their expectations; unrelated scenes
     * must stay stable. The layout audit separately checks bounds, formations
     * and render state purity. These are technical snapshots, not goldens. */
    static const uint32_t expected_hashes[PRESENTATION_SCENE_COUNT] = {
        UINT32_C(0x28ee287d), UINT32_C(0x8102e44d),
        UINT32_C(0x662954bf), UINT32_C(0x4b6f10b7),
        UINT32_C(0xe7708cc0), UINT32_C(0x9b1d8d8e),
        UINT32_C(0xed0f30de), UINT32_C(0x2536705d),
        UINT32_C(0x7bbecb18), UINT32_C(0x48e069b6),
        UINT32_C(0xdd30d3e6), UINT32_C(0x24fc4e7c),
        UINT32_C(0x4a98ca1a), UINT32_C(0x9a0c4c3a),
        UINT32_C(0xc51e033a), UINT32_C(0x566da238),
        UINT32_C(0xc4bd7c97), UINT32_C(0xb5d31346),
        UINT32_C(0x1ed0b59d), UINT32_C(0xfacfffb9),
        UINT32_C(0x2ac1ec30), UINT32_C(0x8b306762),
        UINT32_C(0x19bb79e7), UINT32_C(0xbaaa390c),
        UINT32_C(0xf2ba279a), UINT32_C(0x01a06f79),
        UINT32_C(0xb6228d79), UINT32_C(0x9fa96a92),
        UINT32_C(0xb5541fd9), UINT32_C(0xc441955e),
        UINT32_C(0x1fa56cef), UINT32_C(0xb4a11542),
        UINT32_C(0xe0288328), UINT32_C(0x45ce51b3),
        UINT32_C(0xc87f6fb8), UINT32_C(0x6683ee49),
        UINT32_C(0x157e56f0)
    };
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    game_state game;
    uint32_t hashes[PRESENTATION_SCENE_COUNT] = {0};
    uint32_t aggregate = UINT32_C(2166136261);
    bool scene_mismatch = false;
    int index;
    int tick;
    if (!directory ||
        (mkdir(directory, 0700) != 0 && errno != EEXIST) ||
        !game_graphics_init(&graphics, "."))
        return EXIT_FAILURE;
    if (!ki_td_soft_renderer_init(
            &renderer, GAME_LOGICAL_WIDTH * 2, GAME_LOGICAL_HEIGHT * 2)) {
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }

    game_init(&game);
    game.world_flags = UINT32_C(0xfff);
    game.event_flags = UINT32_C(0x7ff);
    game.zone = 0;
    game.player_x = 9;
    game.player_y = 7;
    game.vehicle_unlocked = UINT32_C(0xf);
    game.tick = UINT32_C(72);
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[0], &hashes[0]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT]))
        goto failure;

    game_init(&game);
    game.world_flags = UINT32_C(0xfff);
    game.event_flags = UINT32_C(0x7ff);
    game.zone = 4;
    game.player_x = 8;
    game.player_y = 8;
    for (tick = 0; tick < 24; ++tick) game_update(&game);
    if (game_begin_encounter_id(&game, 7) == GAME_EVENT_NONE ||
        !write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[1], &hashes[1]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 1],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 1]))
        goto failure;
    game.active_member = FANTASY_JOB_STORM_READER;
    game.party_atb[game.active_member].phase = FANTASY_ATB_SELECTING;
    game.atb_context = FANTASY_ATB_CONTEXT_ABILITY_LIST;
    game.input_command_cursor = FANTASY_COMMAND_MAGIC;
    game.selected_spell = FANTASY_SPELL_FIRE;
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[2], &hashes[2]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 2],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 2]))
        goto failure;

    game_init(&game);
    game.world_flags = UINT32_C(0xfff);
    game.event_flags = UINT32_C(0x7ff);
    game.zone = 1;
    game.player_x = 9;
    game.player_y = 7;
    game.tick = UINT32_C(180);
    game.input_system_open = GAME_INPUT_OVERLAY_SYSTEM;
    game.input_system_cursor = 3;
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[3], &hashes[3]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 3],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 3]))
        goto failure;

    game_init(&game);
    game.zone = 1;
    game.player_x = 9;
    game.player_y = 7;
    game.tick = UINT32_C(180);
    game.mode = GAME_MODE_DIALOGUE;
    game.dialogue_event = 1;
    game.dialogue_line = 0;
    (void)snprintf(
        game.message, sizeof game.message,
        "Arden: The crown remembers every road we refused to take. "
        "Tonight, we choose our own.");
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[4], &hashes[4]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 4],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 4]))
        goto failure;

    game_init(&game);
    (void)memset(game.inventory, 0, sizeof game.inventory);
    game.inventory[0] = 6;
    game.inventory[3] = 2;
    game.inventory[6] = 4;
    game.party[0].hp -= 36;
    if (game_open_inventory(&game) != GAME_EVENT_MENU ||
        !write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[5], &hashes[5]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 5],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 5]))
        goto failure;

    game_init(&game);
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    (void)game_roster_set_condition(
        &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY);
    if (game_open_formation(&game) != GAME_EVENT_MENU)
        goto failure;
    game.formation_cursor = FANTASY_ROSTER_NYRA;
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[6], &hashes[6]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 6],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 6]))
        goto failure;

    game_init(&game);
    game.mode = GAME_MODE_SHOP;
    game.shop_id = 0;
    game.marks = 840;
    game.menu_index = 1;
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[7], &hashes[7]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 7],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 7]))
        goto failure;

    game_init(&game);
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_save_browser(&game, true) != GAME_EVENT_MENU)
        goto failure;
    game.save_previews[0] = (game_save_preview){
        .status = GAME_SAVE_PREVIEW_VALID,
        .tick = UINT32_C(127440),
        .steps = UINT32_C(1842),
        .quest_stage = 8,
        .leader_roster_id = FANTASY_ROSTER_ARDEN,
        .leader_level = 19,
        .world_state = FANTASY_WORLD_OVERPRINT
    };
    (void)snprintf(
        game.save_previews[0].location,
        sizeof game.save_previews[0].location,
        "Census of Rain");
    game.save_previews[1].status = GAME_SAVE_PREVIEW_EMPTY;
    game.save_previews[2].status = GAME_SAVE_PREVIEW_CORRUPT;
    game.save_previews[3].status = GAME_SAVE_PREVIEW_VALID;
    game.save_previews[3].tick = UINT32_C(109200);
    game.save_previews[3].steps = UINT32_C(1540);
    game.save_previews[3].quest_stage = 7;
    game.save_previews[3].leader_roster_id = FANTASY_ROSTER_MIRA;
    game.save_previews[3].leader_level = 17;
    game.save_previews[3].world_state = FANTASY_WORLD_OVERPRINT;
    (void)snprintf(
        game.save_previews[3].location,
        sizeof game.save_previews[3].location,
        "Rootglass Relay");
    game.save_previews[4].status = GAME_SAVE_PREVIEW_UNAVAILABLE;
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[8], &hashes[8]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 8],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 8]))
        goto failure;

    game_init(&game);
    game.world_flags = UINT32_C(0xfff);
    game.event_flags = UINT32_C(0x7ff);
    game.bestiary_seen[0] = UINT32_C(0x7f);
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_field_guide(&game) != GAME_EVENT_MENU ||
        !write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[9], &hashes[9]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 9],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 9]))
        goto failure;

    game_init(&game);
    if (game_open_settings(&game) != GAME_EVENT_MENU)
        goto failure;
    game.input_system_cursor = GAME_SETTING_FLASH;
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[10], &hashes[10]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 10],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 10]))
        goto failure;

    game_init(&game);
    game.zone = 1;
    game.player_x = 9;
    game.player_y = 7;
    game.tick = UINT32_C(180);
    game.mode = GAME_MODE_CHOICE;
    game.event_choice = 1;
    (void)snprintf(
        game.message, sizeof game.message,
        "Keep the Crowned road|Open the Manyroad");
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[11], &hashes[11]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 11],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 11]))
        goto failure;

    game_init(&game);
    game.world_flags = UINT32_C(0xfff);
    game.event_flags = UINT32_C(0x7ff);
    if (game_begin_cinematic_id(
            &game, "cin.lantern-cut-rescue") == GAME_EVENT_ERROR ||
        !write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[12], &hashes[12]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 12],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 12]))
        goto failure;

    game_init(&game);
    (void)game_protected_record_grant(
        &game, FANTASY_PROTECTED_KEY_GOOD, 0);
    (void)game_protected_record_grant(
        &game, FANTASY_PROTECTED_KEY_GOOD, 1);
    if (game_open_protected_ledger(&game) != GAME_EVENT_MENU ||
        !write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[13], &hashes[13]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 13],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 13]))
        goto failure;

    game_init(&game);
    if (game_open_battle_settings(&game) != GAME_EVENT_MENU)
        goto failure;
    game.input_system_cursor = FANTASY_BATTLE_SETTING_COMMAND_MEMORY;
    if (!write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[14], &hashes[14]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 14],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 14]))
        goto failure;

    game_init(&game);
    game.world_state = FANTASY_WORLD_MANYROAD;
    game.world_flags = UINT32_C(0xfff);
    game.event_flags = UINT32_C(0x7ff);
    game.vehicle_unlocked = UINT32_C(0xf);
    game.vehicle_mode = 4;
    if (game_open_air_destinations(&game) != GAME_EVENT_MENU ||
        !write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[15], &hashes[15]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 15],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 15]))
        goto failure;

    game_init(&game);
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_help(&game) != GAME_EVENT_MENU ||
        !write_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[16], &hashes[16]) ||
        !write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT + 16],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT + 16]))
        goto failure;

    game_init(&game);
    game.mode = GAME_MODE_MENU;
    game.menu_index = 0;
    if (!write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT * 2],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT * 2]))
        goto failure;

    game_init(&game);
    game.mode = GAME_MODE_CHRONICLE;
    game.cinematic_seen = UINT32_C(1);
    game.chronicle_cursor = 0;
    game.chronicle_page = 0;
    if (!write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT * 2 + 1],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT * 2 + 1]))
        goto failure;

    game_init(&game);
    game.mode = GAME_MODE_EVENT;
    if (!write_large_presentation_scene(
            &renderer, &game, &graphics, directory,
            filenames[PRESENTATION_NORMAL_SCENE_COUNT * 2 + 2],
            &hashes[PRESENTATION_NORMAL_SCENE_COUNT * 2 + 2]))
        goto failure;

    for (index = 0; index < PRESENTATION_SCENE_COUNT; ++index) {
        aggregate ^= hashes[index];
        aggregate *= UINT32_C(16777619);
        if (hashes[index] != expected_hashes[index])
            scene_mismatch = true;
    }
    if (scene_mismatch ||
        aggregate != GAME_EXPECTED_PRESENTATION_RENDER_CRC) {
        (void)fprintf(
            stderr,
            "FAIL presentation render expected=%08x actual=%08x\n",
            GAME_EXPECTED_PRESENTATION_RENDER_CRC, aggregate);
        for (index = 0; index < PRESENTATION_SCENE_COUNT; ++index)
            (void)fprintf(
                stderr, "  %s expected=%08x actual=%08x%s\n",
                filenames[index], expected_hashes[index], hashes[index],
                expected_hashes[index] == hashes[index] ? "" : " MISMATCH");
        goto failure;
    }
    (void)printf(
        "PASS presentation render aggregate=%08x scenes=%d dir=%s\n",
        aggregate, PRESENTATION_SCENE_COUNT, directory);
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return EXIT_SUCCESS;

failure:
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return EXIT_FAILURE;
}

/* Proving-slice candidate capture (contract section 19.1). The captures are
 * candidate evidence for review, never goldens: nothing here is compared to a
 * GAME_EXPECTED_* constant, and candidates.json records observed CRCs as
 * informational output only. Freezing unapproved pixels is prohibited by
 * contract section 7.4. */
typedef struct proving_slice_context {
    ki_td_soft_renderer exact;
    ki_td_soft_renderer scaled;
    ki_td_soft_renderer large;
    game_graphics graphics;
    const char *directory;
    FILE *manifest;
    int rows;
    const game_title *title;
} proving_slice_context;

static bool write_candidate_frame(
    ki_td_soft_renderer *renderer, const game_state *game,
    const game_graphics *graphics, const char *directory,
    const char *filename, const game_title *title, bool grayscale,
    uint32_t *hash)
{
    char path[PATH_MAX];
    FILE *stream;
    uint8_t *rgba;
    uint8_t *gray;
    size_t pixels;
    size_t index;
    int length;
    bool written;
    if (!renderer || !game || !directory || !filename || !hash)
        return false;
    length = snprintf(path, sizeof path, "%s/%s", directory, filename);
    if (length < 0 || (size_t)length >= sizeof path ||
        !(title ? game_render_title(renderer, game, graphics, title, NULL) :
                  game_render(renderer, game, graphics)))
        return false;
    rgba = ki_td_soft_pack_rgba(renderer);
    pixels = (size_t)renderer->width * (size_t)renderer->height;
    if (!rgba || pixels == 0u) return false;
    if (!grayscale) {
        *hash = kilixstate_crc32(rgba, renderer->rgba_size);
        return sr_write_ppm(ki_td_soft_canvas(renderer), path);
    }
    gray = malloc(pixels * 3u);
    if (!gray) return false;
    for (index = 0u; index < pixels; ++index) {
        /* 54/183/19 sum to 256, so the shift keeps the luma in range. */
        unsigned int luma =
            (54u * rgba[index * 4u] +
             183u * rgba[index * 4u + 1u] +
             19u * rgba[index * 4u + 2u]) >> 8;
        gray[index * 3u] = (uint8_t)luma;
        gray[index * 3u + 1u] = (uint8_t)luma;
        gray[index * 3u + 2u] = (uint8_t)luma;
    }
    *hash = kilixstate_crc32(gray, pixels * 3u);
    stream = fopen(path, "wb");
    if (!stream) {
        free(gray);
        return false;
    }
    (void)fprintf(
        stream, "P6\n%d %d\n255\n", renderer->width, renderer->height);
    written = fwrite(gray, 1u, pixels * 3u, stream) == pixels * 3u;
    if (fclose(stream) != 0) written = false;
    free(gray);
    return written;
}

static bool write_candidate_variant(
    ki_td_soft_renderer *renderer, const game_state *game,
    const game_graphics *graphics, const char *directory,
    const char *filename, int accessibility, int flash, bool grayscale,
    uint32_t tick_advance, const game_title *title, uint32_t *hash)
{
    game_state variant;
    if (!game) return false;
    variant = *game;
    variant.accessibility_mode = accessibility;
    variant.accessibility_page = 0;
    /*
     * Spec 10.5 text reveal is derived from game->tick - game->message_tick,
     * so advancing the presentation clock alone renders a later moment of
     * the same authored state. No message_speed setting is touched.
     */
    variant.tick += tick_advance;
    variant.presentation_settings = (uint16_t)(
        (variant.presentation_settings &
         (uint16_t)~(UINT32_C(3) << GAME_SETTING_FLASH_SHIFT)) |
        (uint16_t)((uint32_t)flash << GAME_SETTING_FLASH_SHIFT));
    return write_candidate_frame(renderer, &variant, graphics, directory,
                                 filename, title, grayscale, hash);
}

static bool write_candidate_scene(
    proving_slice_context *context, const char *id, const char *slug,
    const char *must_prove, const game_state *game, bool reduced_flash,
    bool text_reveal)
{
    struct candidate_variant {
        const char *name;
        const char *suffix;
        ki_td_soft_renderer *renderer;
        int accessibility;
        int flash;
        bool grayscale;
        uint32_t tick_advance;
    };
    const struct candidate_variant variants[7] = {
        {"exact-1x", "", &context->exact,
         GAME_ACCESSIBILITY_STANDARD, GAME_FLASH_STANDARD, false, 0u},
        {"integer-4x", "-x4", &context->scaled,
         GAME_ACCESSIBILITY_STANDARD, GAME_FLASH_STANDARD, false, 0u},
        {"grayscale", "-gray", &context->exact,
         GAME_ACCESSIBILITY_STANDARD, GAME_FLASH_STANDARD, true, 0u},
        {"large-text", "-large", &context->large,
         GAME_ACCESSIBILITY_LARGE_TEXT, GAME_FLASH_STANDARD, false, 0u},
        {"high-contrast", "-contrast", &context->exact,
         GAME_ACCESSIBILITY_HIGH_CONTRAST, GAME_FLASH_STANDARD, false, 0u},
        {"reduced-flash", "-reduced-flash", &context->exact,
         GAME_ACCESSIBILITY_STANDARD, GAME_FLASH_REDUCED, false, 0u},
        /*
         * The base capture of a dialogue scene is deliberately mid-reveal;
         * this pair member is the same authored state one second of game
         * time later, so the spec 10.5 reveal is visible as a difference
         * between two captures rather than only asserted in prose.
         */
        {"text-revealed", "-revealed", &context->exact,
         GAME_ACCESSIBILITY_STANDARD, GAME_FLASH_STANDARD, false,
         UINT32_C(60)}
    };
    size_t index;
    if (!context || !context->manifest || !id || !slug || !game)
        return false;
    for (index = 0u;
         index < sizeof variants / sizeof variants[0]; ++index) {
        const struct candidate_variant *variant = &variants[index];
        char filename[128];
        uint32_t hash = 0;
        int length;
        if (index == 5u && !reduced_flash) continue;
        if (index == 6u && !text_reveal) continue;
        length = snprintf(
            filename, sizeof filename, "%s-%s%s.ppm",
            id, slug, variant->suffix);
        if (length < 0 || (size_t)length >= sizeof filename ||
            !write_candidate_variant(
                variant->renderer, game, &context->graphics,
                context->directory, filename, variant->accessibility,
                variant->flash, variant->grayscale,
                variant->tick_advance, context->title, &hash))
            return false;
        (void)fprintf(
            context->manifest,
            "%s    {\n"
            "      \"id\": \"%s\",\n"
            "      \"slug\": \"%s\",\n"
            "      \"must_prove\": \"%s\",\n"
            "      \"variant\": \"%s\",\n"
            "      \"file\": \"%s\",\n"
            "      \"width\": %d,\n"
            "      \"height\": %d,\n"
            "      \"approval_state\": \"candidate\",\n"
            "      \"human_approved\": false,\n"
            "      \"observed_crc32\": \"%08x\"\n"
            "    }",
            context->rows == 0 ? "\n" : ",\n",
            id, slug, must_prove, variant->name, filename,
            variant->renderer->width, variant->renderer->height, hash);
        context->rows++;
    }
    return true;
}

/* Advances the encounter until a party actor holds the command prompt.
 * Returns false when the bound is exhausted or the battle ends first. */
static bool proving_ready_actor(game_state *game, int actor, int limit)
{
    int tick;
    int attempt;
    if (!game) return false;
    for (tick = 0; tick < limit; ++tick) {
        for (attempt = 0; attempt < FANTASY_PARTY_COUNT; ++attempt) {
            int member = game->active_member;
            if (member >= 0 && member < FANTASY_PARTY_COUNT &&
                (actor < 0 || member == actor) &&
                game->party_atb[member].phase == FANTASY_ATB_SELECTING)
                return true;
            (void)game_cycle_ready_actor(game, 1);
        }
        if (game->mode != GAME_MODE_ENCOUNTER) return false;
        game_update(game);
    }
    return false;
}

static bool build_candidate_state(int index, game_state *game)
{
    int tick;
    if (!game) return false;
    game_init(game);
    switch (index) {
    case 0:  /* G-V1-01 Lumen exterior */
        /* Keep the two speakers present for the field scale comparison. */
        game->world_flags = UINT32_C(1);
        game->zone = 1;
        game->player_x = 9;
        game->player_y = 7;
        game->tick = UINT32_C(180);
        return true;
    case 1:  /* G-V1-02 Lumen shop interior */
        game->zone = 27;
        game->player_x = 6;
        game->player_y = 4;
        game->marks = 840;
        game->tick = UINT32_C(180);
        return true;
    case 2:  /* G-V1-03 Crowned overworld */
        game->world_flags = UINT32_C(0xfff);
        game->event_flags = UINT32_C(0x7ff);
        game->zone = 0;
        game->player_x = 9;
        game->player_y = 5;
        game->vehicle_unlocked = UINT32_C(0xf);
        game->tick = UINT32_C(180);
        return true;
    case 3:  /* G-V1-04 Rootglass Hollow */
        game->world_flags = UINT32_C(0xfff);
        game->event_flags = UINT32_C(0x7ff);
        game->zone = 2;
        /* The Overprint route has a live hazard and a threshold on
         * the same screen. The Crowned Hollow has no hazard tile. */
        game->world_state = FANTASY_WORLD_OVERPRINT;
        game->player_x = 14;
        game->player_y = 5;
        game->tick = UINT32_C(180);
        return true;
    case 4:  /* G-V1-05 Ordinary battle */
        return game_begin_encounter_id(game, 58) != GAME_EVENT_NONE &&
               proving_ready_actor(game, -1, 600);
    case 5:  /* G-V1-06 Wyrm battle */
        game->world_flags = UINT32_C(0xfff);
        game->event_flags = UINT32_C(0x7ff);
        game->zone = 4;
        game->player_x = 8;
        game->player_y = 8;
        for (tick = 0; tick < 24; ++tick) game_update(game);
        return game_begin_encounter_id(game, 7) != GAME_EVENT_NONE &&
               proving_ready_actor(game, -1, 600);
    case 6:  /* G-V1-07 Physical attack */
        if (game_begin_encounter_id(game, 58) == GAME_EVENT_NONE ||
            !proving_ready_actor(game, -1, 600) ||
            game_standard_attack(game) != GAME_EVENT_ATTACK)
            return false;
        /* Stop on the contact frame the attack presentation drives. */
        for (tick = 0; tick < 240 &&
             game->mode == GAME_MODE_ENCOUNTER &&
             game->standard_attack_ticks == 0; ++tick)
            game_update(game);
        return game->standard_attack_ticks > 0;
    case 7:  /* G-V1-08 Fire spell */
        if (game_begin_encounter_id(game, 58) == GAME_EVENT_NONE ||
            !proving_ready_actor(game, FANTASY_JOB_STORM_READER, 600))
            return false;
        for (tick = 0; tick < FANTASY_SPELL_COUNT &&
             game->selected_spell != FANTASY_SPELL_FIRE; ++tick)
            (void)game_cycle_spell(game, 1);
        if (game->selected_spell != FANTASY_SPELL_FIRE ||
            game_battle_command(game, FANTASY_COMMAND_MAGIC) !=
                GAME_EVENT_MAGIC)
            return false;
        /* Stop on a flashing frame so the reduced-flash variant differs. */
        for (tick = 0; tick < 240 &&
             game->mode == GAME_MODE_ENCOUNTER &&
             game->flash_ticks == 0; ++tick)
            game_update(game);
        return game->flash_ticks > 0;
    case 8:  /* G-V1-09 Main menu */
        /*
         * Spec 10.3 is the system menu overlay (draw_system_menu); the
         * loadout screen game_menu_action opens is a 10.4 submenu, so it
         * never proved this scene's composition.
         */
        game->zone = 1;
        game->player_x = 9;
        game->player_y = 7;
        game->marks = 1840;
        game->tick = UINT32_C(342000);
        if (game_open_system_menu(game) != GAME_EVENT_MENU) return false;
        /* Settle the 6-10 frame open transition so the capture is the
         * deterministic settled frame, not a mid-expand one. */
        for (tick = 0; tick < 16; ++tick) game_update(game);
        return game->input_system_open == GAME_INPUT_OVERLAY_SYSTEM;
    case 9:  /* G-V1-10 Items */
        /*
         * Spec 10.4 asks this scene to prove a DENSE list. Three rows
         * proved neither the page density, the scroll indicator, nor the
         * unavailable-row treatment, so the bag is a plausible mid-route
         * load: fifteen carried goods across every role family, which
         * overflows the ten-row page, plus the damaged leader that makes
         * the restoratives usable while battle-only, escape, teaching,
         * scripted, and key goods correctly read as unavailable here.
         */
        (void)memset(game->inventory, 0, sizeof game->inventory);
        game->inventory[0] = 6;    /* Potion          - recovery */
        game->inventory[1] = 3;    /* Mana Draught           - recovery */
        game->inventory[2] = 2;    /* Antidote        - cure     */
        game->inventory[3] = 2;    /* Phoenix Feather - revive   */
        game->inventory[4] = 4;    /* Greater Potion       - recovery */
        game->inventory[6] = 4;    /* Rainwater Vial  - recovery */
        game->inventory[17] = 2;   /* Remedy          - cure     */
        game->inventory[28] = 3;   /* Ember Bomb      - attack   */
        game->inventory[36] = 1;   /* Flare Urn       - attack   */
        game->inventory[48] = 2;   /* Haste Clock     - support  */
        game->inventory[56] = 3;   /* Smoke Seed      - escape   */
        game->inventory[62] = 1;   /* Cure Primer     - teaching */
        game->inventory[71] = 1;   /* Crown Fragment  - scripted */
        game->inventory[75] = 1;   /* Consent Seal    - key      */
        game->inventory[79] = 1;   /* Open Margin Key - key      */
        game->party[0].hp -= 36;
        return game_open_inventory(game) == GAME_EVENT_MENU;
    case 10:  /* G-V1-11 Field dialogue */
        game->world_flags = UINT32_C(1);
        game->zone = 1;
        game->player_x = 5;
        game->player_y = 6;
        if (game_action(game) != GAME_EVENT_CONFIRM ||
            game->mode != GAME_MODE_DIALOGUE)
            return false;
        /*
         * One update stamps game->message_tick on the line that was just
         * opened; the tick nudge then parks the capture part-way through
         * the spec 10.5 reveal, so the paired "-revealed" variant has
         * something to differ from.
         */
        game_update(game);
        game->tick += UINT32_C(26);
        return game->mode == GAME_MODE_DIALOGUE;
    case 11:  /* G-V1-12 Crown Unbound */
        game->world_flags = UINT32_C(0xfff);
        game->event_flags = UINT32_C(0x7ff);
        game->zone = 4;
        game->player_x = 8;
        game->player_y = 8;
        if (game_begin_encounter_id(game, 7) == GAME_EVENT_NONE)
            return false;
        for (tick = 0; tick < 20000 &&
             game->mode == GAME_MODE_ENCOUNTER; ++tick) {
            game_autopilot(game);
            game_update(game);
        }
        return game->mode == GAME_MODE_CINEMATIC;
    default:
        break;
    }
    return false;
}

static int proving_slice_capture(const char *directory)
{
    enum { PROVING_SLICE_SCENE_COUNT = 12 };
    static const struct {
        const char *id;
        const char *slug;
        const char *must_prove;
        bool reduced_flash;
        bool text_reveal;
    } scenes[PROVING_SLICE_SCENE_COUNT] = {
        {"G-V1-01", "lumen-exterior",
         "quiet ground, clear paths, local architecture, "
         "player/NPC scale", false, false},
        {"G-V1-02", "lumen-shop-interior",
         "compact room, service identity, readable counter and door",
         false, false},
        {"G-V1-03", "crowned-overworld",
         "terrain scale, landmark, route, party/vehicle relation",
         false, false},
        {"G-V1-04", "rootglass-hollow",
         "stone/rootglass material contrast, occlusion, hazard",
         false, false},
        {"G-V1-05", "ordinary-battle",
         "full composition, three enemies, four party actors, "
         "command-ready state", false, false},
        /* The slug must match content/rules.json presentation.proving_slice
         * scenes[5] and the content/render-goldens.json row, because the
         * ledger names its capture artifacts "<id>-<scene>.png". It read
         * "wyrm-battle", so every G-V1-06 capture landed under a filename
         * no ledger row referred to. */
        {"G-V1-06", "crowned-wyrm-battle",
         "multipart boss, unique stage, target points, boss scale",
         false, false},
        {"G-V1-07", "physical-attack",
         "anticipation/contact/recoil/number/sound", false, false},
        {"G-V1-08", "fire-spell",
         "cast/release/effect/target/status and reduced-flash version",
         true, false},
        {"G-V1-09", "main-menu",
         "compact font, window, four-member information hierarchy",
         false, false},
        {"G-V1-10", "items",
         "dense list, quantity, description, target, no icon-grid feel",
         false, false},
        {"G-V1-11", "field-dialogue",
         "sprite acting, compact text-led window, choice/prompt",
         false, true},
        {"G-V1-12", "crown-unbound",
         "seamless battle-to-story staging and Cairn emergence",
         false, false}
    };
    proving_slice_context context = {0};
    char manifest_path[PATH_MAX];
    game_state game;
    int index;
    int length;
    bool complete = false;
    if (!directory ||
        (mkdir(directory, 0700) != 0 && errno != EEXIST) ||
        !game_graphics_init(&context.graphics, "."))
        return EXIT_FAILURE;
    context.directory = directory;
    length = snprintf(
        manifest_path, sizeof manifest_path, "%s/candidates.json",
        directory);
    if (length < 0 || (size_t)length >= sizeof manifest_path ||
        !ki_td_soft_renderer_init(
            &context.exact, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT) ||
        !ki_td_soft_renderer_init(
            &context.scaled, GAME_LOGICAL_WIDTH * 4,
            GAME_LOGICAL_HEIGHT * 4) ||
        !ki_td_soft_renderer_init(
            &context.large, GAME_ACCESSIBILITY_LOGICAL_WIDTH,
            GAME_ACCESSIBILITY_LOGICAL_HEIGHT))
        goto done;
    context.manifest = fopen(manifest_path, "wb");
    if (!context.manifest) goto done;
    (void)fprintf(
        context.manifest,
        "{\n"
        "  \"schema_version\": 1,\n"
        "  \"kind\": \"proving-slice-candidates\",\n"
        "  \"contract_section\": \"19.1\",\n"
        "  \"note\": \"observed_crc32 is informational only; these "
        "captures are candidates, not approved goldens, and no checksum "
        "here may be frozen into a ledger or a build-time constant\",\n"
        "  \"captures\": [");
    for (index = 0; index < PROVING_SLICE_SCENE_COUNT; ++index) {
        if (!build_candidate_state(index, &game)) {
            (void)fprintf(
                stderr, "FAIL proving-slice state %s\n",
                scenes[index].id);
            goto done;
        }
        if (!write_candidate_scene(
                &context, scenes[index].id, scenes[index].slug,
                scenes[index].must_prove, &game,
                scenes[index].reduced_flash,
                scenes[index].text_reveal)) {
            (void)fprintf(
                stderr, "FAIL proving-slice capture %s\n",
                scenes[index].id);
            goto done;
        }
    }
    (void)fprintf(context.manifest, "\n  ]\n}\n");
    complete = !ferror(context.manifest);

done:
    if (context.manifest && fclose(context.manifest) != 0)
        complete = false;
    ki_td_soft_renderer_destroy(&context.large);
    ki_td_soft_renderer_destroy(&context.scaled);
    ki_td_soft_renderer_destroy(&context.exact);
    game_graphics_shutdown(&context.graphics);
    if (!complete) return EXIT_FAILURE;
    (void)printf(
        "OK proving-slice candidates scenes=%d captures=%d size=%dx%d "
        "dir=%s state=candidate (no checksum frozen)\n",
        PROVING_SLICE_SCENE_COUNT, context.rows,
        GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT, directory);
    return EXIT_SUCCESS;
}

static void store_hash(uint8_t bytes[4], uint32_t value);

static bool campaign_cast_fixture(game_state *game, int group, int pose)
{
    static const int groups[4][FANTASY_PARTY_COUNT] = {
        {FANTASY_ROSTER_ARDEN, FANTASY_ROSTER_MIRA,
         FANTASY_ROSTER_SOL, FANTASY_ROSTER_TAMSIN},
        {FANTASY_ROSTER_NYRA, FANTASY_ROSTER_ILEX,
         FANTASY_ROSTER_ORU, FANTASY_ROSTER_FEN},
        {FANTASY_ROSTER_KIVA, FANTASY_ROSTER_RUE,
         FANTASY_ROSTER_IONE, FANTASY_ROSTER_EDDA},
        {FANTASY_ROSTER_CAIRN, FANTASY_ROSTER_MIRA,
         FANTASY_ROSTER_NERAL_QUOIN, FANTASY_ROSTER_ARDEN}
    };
    int slot;
    if (group < 0 || group >= 4 || pose < 0 || pose >= 4) return false;
    game_init(game);
    game->party_required[game->active_party_group] = 0u;
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot) {
        int roster = groups[group][slot];
        fantasy_roster_condition condition =
            roster == FANTASY_ROSTER_CAIRN || roster == FANTASY_ROSTER_NERAL_QUOIN ?
            FANTASY_ROSTER_GUEST : FANTASY_ROSTER_READY;
        if (!game_roster_set_condition(game, roster, condition) ||
            !game_formation_assign(game, slot, roster))
            return false;
    }
    if (group == 3 && !game_apply_form(game, FANTASY_ROSTER_MIRA, 0))
        return false;
    if (game_begin_encounter_id(game, 58) != GAME_EVENT_ENCOUNTER)
        return false;
    game->encounter_intro_ticks = 0;
    game->active_member = 0;
    game->atb_context = FANTASY_ATB_CONTEXT_COMMAND_ROOT;
    game->tick = UINT32_C(180);
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot)
        game->party_atb[slot].phase = FANTASY_ATB_READY;
    game->party_atb[0].phase = FANTASY_ATB_SELECTING;
    if (pose == 1) {
        game->standard_attack_actor = 0;
        game->standard_attack_ticks = 5;
        game->battle_action.active = true;
        game->battle_action.side = FANTASY_ACTOR_PARTY;
        game->battle_action.actor = 1;
        game->battle_action.command = FANTASY_COMMAND_MAGIC;
        game->battle_action.phase = FANTASY_ACTION_EXECUTING;
        game->enemy_attack_target = 2;
        game->enemy_attack_damage = 10;
        game->enemy_attack_ticks = 5;
        game->defend_mask = UINT32_C(1) << 3;
    } else if (pose == 2) {
        for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot)
            game->party[slot].hp = game->party[slot].max_hp / 8;
        game->party[2].hp = 0;
    } else if (pose == 3) {
        for (slot = 0; slot < game->enemy_count; ++slot)
            game->enemies[slot].hp = 0;
    }
    return true;
}

static bool campaign_npc_captures(proving_slice_context *context,
                                  int *scene_count, int *npc_count)
{
    bool seen[GAME_FIELD_CHARACTER_ROW_COUNT] = {false};
    game_state game;
    ki_td_rgba8 image;
    int pass;
    int row;
    /* Prefer a painted location, then cover any remaining identity in its
     * actual campaign map. Keep the NPC's authored tile and role binding. */
    for (pass = 0; pass < 2; ++pass) {
        int zone;
        for (zone = 0; zone < game_zone_count(); ++zone) {
            int world;
            for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world) {
                int y;
                if (pass == 0 && !game_graphics_painted_field(
                        &context->graphics, zone, world, &image))
                    continue;
                game_init(&game);
                game.zone = zone;
                game.world_state = (fantasy_world_state)world;
                game.tick = UINT32_C(180);
                for (y = 0; y < GAME_WORLD_ROWS; ++y) {
                    int x;
                    for (x = 0; x < GAME_WORLD_COLUMNS; ++x) {
                        char id[32];
                        char slug[32];
                        int nearest = INT_MAX;
                        int py;
                        if (game_zone_tile(&game, x, y) != 'N') continue;
                        row = game_field_npc_style(&game, x, y);
                        if (row < GAME_FIELD_NPC_ROW_START ||
                            row >= GAME_FIELD_CHARACTER_ROW_COUNT || seen[row] ||
                            !game_graphics_cell(&context->graphics,
                                GAME_ATLAS_PAINTED_CHARACTERS, 0, row, &image))
                            continue;
                        for (py = 0; py < GAME_WORLD_ROWS; ++py) {
                            int px;
                            for (px = 0; px < GAME_WORLD_COLUMNS; ++px) {
                                int distance = abs(px - x) + abs(py - y);
                                if (game_zone_tile(&game, px, py) == '.' && distance < nearest) {
                                    nearest = distance;
                                    game.player_x = px;
                                    game.player_y = py;
                                }
                            }
                        }
                        if (nearest == INT_MAX) return false;
                        (void)snprintf(id, sizeof id, "NPC-%02d", row);
                        (void)snprintf(slug, sizeof slug, "field-npc-%02d", row);
                        if (!write_candidate_scene(context, id, slug,
                                "resident identity, readable silhouette and grounded scale in the campaign",
                                &game, false, false))
                            return false;
                        seen[row] = true;
                        ++*scene_count;
                        ++*npc_count;
                    }
                }
            }
        }
    }
    for (row = GAME_FIELD_NPC_ROW_START; row < GAME_FIELD_CHARACTER_ROW_COUNT; ++row)
        if (game_graphics_cell(&context->graphics,
                GAME_ATLAS_PAINTED_CHARACTERS, 0, row, &image) && !seen[row])
            return false;
    return true;
}

static bool campaign_enemy_captures(proving_slice_context *context,
                                    int *scene_count, int *enemy_count)
{
    int encounters[GAME_ENEMY_VISUAL_IDENTITY_COUNT];
    int slots[GAME_ENEMY_VISUAL_IDENTITY_COUNT];
    bool standalone[GAME_ENEMY_VISUAL_IDENTITY_COUNT] = {false};
    game_state game;
    int identity;
    int encounter;
    for (identity = 0; identity < GAME_ENEMY_VISUAL_IDENTITY_COUNT; ++identity) {
        encounters[identity] = -1;
        slots[identity] = 0;
    }
    /* Find each creature in the authored encounter roster, including all
     * twenty-four boss visuals. Prefer its actual runtime placement. */
    for (encounter = 0; encounter < game_encounter_count(); ++encounter) {
        int slot;
        game_init(&game);
        if (game_begin_encounter_id(&game, encounter) != GAME_EVENT_ENCOUNTER)
            return false;
        for (slot = 0; slot < game.enemy_count; ++slot) {
            int visual = game_enemy_battle_visual(&game, slot);
            int ordinary = game_enemy_sprite(game.enemies[slot].kind);
            if (visual < 0 || visual >= GAME_ENEMY_FALLBACK_VISUAL)
                return false;
            if (encounters[visual] < 0 || standalone[visual]) {
                encounters[visual] = encounter;
                slots[visual] = slot;
                standalone[visual] = false;
            }
            /* Some ordinary catalog forms only lead a boss encounter. Show
             * those forms separately on their own location's battle stage. */
            if (ordinary >= 0 && ordinary < GAME_ENEMY_BOSS_VISUAL_START &&
                encounters[ordinary] < 0) {
                encounters[ordinary] = encounter;
                slots[ordinary] = slot;
                standalone[ordinary] = visual != ordinary;
            }
        }
    }
    encounters[GAME_ENEMY_FALLBACK_VISUAL] = 0;
    standalone[GAME_ENEMY_FALLBACK_VISUAL] = true;
    for (identity = 0; identity < GAME_ENEMY_VISUAL_IDENTITY_COUNT; ++identity) {
        static const char *const poses[] = {"idle", "attack", "defeated"};
        int pose;
        int slot = slots[identity];
        if (encounters[identity] < 0) return false;
        for (pose = 0; pose < GAME_ENEMY_POSE_COUNT; ++pose) {
            char id[32];
            char slug[64];
            int other;
            game_init(&game);
            if (game_begin_encounter_id(&game, encounters[identity]) !=
                    GAME_EVENT_ENCOUNTER)
                return false;
            if (standalone[identity]) game.encounter_id = -1;
            if (identity == GAME_ENEMY_FALLBACK_VISUAL)
                game.enemies[slot].kind = -1;
            if (game_enemy_battle_visual(&game, slot) != identity)
                return false;
            game.encounter_intro_ticks = 0;
            game.active_member = 0;
            game.party_atb[0].phase = FANTASY_ATB_SELECTING;
            game.atb_context = FANTASY_ATB_CONTEXT_COMMAND_ROOT;
            game.tick = (uint32_t)((3 - slot % 3) % 3 * 18);
            for (other = 0; other < game.enemy_count; ++other)
                game.enemies[other].phase = 0;
            if (pose == 1) game.enemies[slot].phase = 1;
            if (pose == 2) game.enemies[slot].hp = 0;
            (void)snprintf(id, sizeof id, "ENEMY-%03d-%d", identity, pose);
            (void)snprintf(slug, sizeof slug, "enemy-%03d-%s", identity, poses[pose]);
            if (!write_candidate_scene(context, id, slug,
                    "recognizable creature, complete pose, consistent body scale and grounded battle staging",
                    &game, false, false))
                return false;
            ++*scene_count;
        }
        ++*enemy_count;
    }
    return true;
}

/* Supplement the campaign centres with edge framing and boarding. Keep
 * these fixtures separate so a campaign capture retains its stable IDs. */
static bool detail_ground(game_state *game, int at_x, int at_y)
{
    int best = INT_MAX;
    int x;
    int y;
    for (y = 1; y < GAME_WORLD_ROWS - 1; ++y) {
        for (x = 1; x < GAME_WORLD_COLUMNS - 1; ++x) {
            int distance = abs(x - at_x) + abs(y - at_y);
            if (distance < best && game_zone_tile(game, x, y) == '.') {
                best = distance;
                game->player_x = x;
                game->player_y = y;
            }
        }
    }
    return best != INT_MAX;
}

static bool detail_field_captures(proving_slice_context *context, int *count)
{
    static const int points[][2] = {
        {1, 2}, {GAME_WORLD_COLUMNS - 2, 2},
        {1, GAME_WORLD_ROWS - 2}, {GAME_WORLD_COLUMNS - 2, GAME_WORLD_ROWS - 2},
        {GAME_WORLD_COLUMNS / 2 - 1, GAME_WORLD_ROWS / 2}
    };
    bool seen[GAME_ENVIRONMENT_KIT_COUNT] = {false};
    int zone;
    int world;
    for (zone = 0; zone < game_zone_count(); ++zone) {
        for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world) {
            game_state game;
            bool edges;
            int kit;
            size_t index;
            game_init(&game);
            game.zone = zone;
            game.world_state = (fantasy_world_state)world;
            game.tick = UINT32_C(180);
            kit = game_environment_kit(&game);
            if (kit < 0 || kit >= GAME_ENVIRONMENT_KIT_COUNT) return false;
            edges = game_uses_crossings(&game) || zone == 0 ||
                    (zone == 2 && world == FANTASY_WORLD_OVERPRINT);
            if (!edges) {
                char field_id[48];
                (void)snprintf(field_id, sizeof field_id, "painted.field.z%02d.w%d",
                               zone, world);
                if (game_field_cave_layout(&game) != GAME_CAVE_NONE || seen[kit] ||
                    kilix_asset_manifest_find_bitmap(
                        &context->graphics.manifest, field_id))
                    continue;
                seen[kit] = true;
            }
            for (index = edges ? 0u : 4u; index < sizeof points / sizeof points[0];
                 ++index) {
                char id[64];
                if (!detail_ground(&game, points[index][0], points[index][1]))
                    return false;
                (void)snprintf(id, sizeof id, "%s-%02d-%d-%zu-K%02d",
                               edges ? "EDGE" : "TILE", zone, world, index, kit);
                if (!write_candidate_scene(context, id, "position",
                        "routes and landmarks across the camera range",
                        &game, false, false)) return false;
                ++*count;
            }
        }
    }
    return true;
}

static bool detail_vehicle_captures(proving_slice_context *context, int *count)
{
    static const fantasy_world_state worlds[FANTASY_VEHICLE_COUNT] = {
        FANTASY_WORLD_CROWNED, FANTASY_WORLD_CROWNED,
        FANTASY_WORLD_OVERPRINT, FANTASY_WORLD_MANYROAD
    };
    static const int offsets[][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
    int vehicle;
    for (vehicle = 0; vehicle < FANTASY_VEHICLE_COUNT; ++vehicle) {
        game_state game;
        size_t i;
        int boarded;
        game_init(&game);
        game.world_state = worlds[vehicle];
        game.vehicle_unlocked = UINT32_C(1) << (unsigned int)vehicle;
        game.zone = game.vehicle_zone[vehicle];
        for (i = 0; i < sizeof offsets / sizeof offsets[0]; ++i) {
            int x = game.vehicle_x[vehicle] + offsets[i][0];
            int y = game.vehicle_y[vehicle] + offsets[i][1];
            char tile = game_zone_tile(&game, x, y);
            if (tile == '.' || tile == 'V' || tile == 'A') {
                game.player_x = x;
                game.player_y = y;
                break;
            }
        }
        if (i == sizeof offsets / sizeof offsets[0]) return false;
        for (boarded = 0; boarded <= 1; ++boarded) {
            int phase;
            if (boarded) {
                if (game_vehicle_action(&game) != GAME_EVENT_QUEST ||
                    game.vehicle_mode != vehicle + 1) return false;
                game.message[0] = 0;
            }
            for (phase = 0; phase <= 1; ++phase) {
                char id[48];
                game.tick = (uint32_t)(boarded ? 200 + phase * 10 : 180 + phase * 18);
                (void)snprintf(id, sizeof id, "CRAFT-%d-%s-%d", vehicle,
                               boarded ? "helm" : "dock", phase);
                if (!write_candidate_scene(context, id, "position",
                        "both poses at the dock and after boarding",
                        &game, false, false)) return false;
                ++*count;
            }
        }
    }
    return true;
}

static bool detail_title_captures(proving_slice_context *context, int *count)
{
    game_state game;
    game_title title;
    unsigned int tick;
    game_init(&game);
    game_title_init(&title, false);
    context->title = &title;
    for (tick = 1u; tick <= GAME_TITLE_INTRO_TICKS + 30u; ++tick) {
        bool ok;
        (void)game_title_update(&title);
        if (tick != 40u && tick != 100u && tick != GAME_TITLE_INTRO_TICKS + 30u)
            continue;
        ok = write_candidate_scene(context,
            tick == 40u ? "TITLE-01" : tick == 100u ? "TITLE-02" : "TITLE-03",
            "front-end", "crest, lettering and command focus", &game, false, false);
        if (!ok) {
            context->title = NULL;
            return false;
        }
        ++*count;
    }
    context->title = NULL;
    return true;
}

typedef enum campaign_capture_kind {
    CAMPAIGN_CAPTURE_ALL,
    CAMPAIGN_CAPTURE_CINEMATIC,
    CAMPAIGN_CAPTURE_BATTLE,
    CAMPAIGN_CAPTURE_CAST,
    CAMPAIGN_CAPTURE_FIELD,
    CAMPAIGN_CAPTURE_NPC,
    CAMPAIGN_CAPTURE_DETAILS
} campaign_capture_kind;

/* Capture the full catalog, one battle stage, or every page of one cinematic.
 * These are review fixtures; no save, golden or approval is written. */
static int campaign_presentation_capture(
    const char *directory, campaign_capture_kind kind, const char *selected_id)
{
    proving_slice_context context = {0};
    bool seen_backdrops[GAME_GRAPHICS_BACKDROP_COUNT] = {false};
    char manifest_path[PATH_MAX];
    char id[64];
    char slug[64];
    game_state game;
    ki_td_rgba8 image;
    int zone;
    int world;
    int encounter;
    int cinematic;
    int group;
    int scene_count = 0;
    int field_count = 0;
    int battle_count = 0;
    int npc_count = 0;
    int enemy_count = 0;
    int selected = -1;
    int length;
    bool requires_selection = kind == CAMPAIGN_CAPTURE_CINEMATIC ||
        kind == CAMPAIGN_CAPTURE_BATTLE;
    bool complete = false;
    if (selected_id && kind == CAMPAIGN_CAPTURE_CINEMATIC)
        selected = game_cinematic_find(selected_id);
    else if (selected_id && kind == CAMPAIGN_CAPTURE_BATTLE) {
        int backdrop;
        for (backdrop = 0; backdrop < GAME_GRAPHICS_BACKDROP_COUNT; ++backdrop) {
            char asset_id[96];
            if (game_backdrop_asset_id(backdrop, asset_id, sizeof asset_id) &&
                strcmp(asset_id, selected_id) == 0) {
                selected = backdrop;
                break;
            }
        }
    }
    if (!directory || (requires_selection && selected < 0) ||
        (mkdir(directory, 0700) != 0 && errno != EEXIST) ||
        !game_graphics_init(&context.graphics, "."))
        goto done;
    context.directory = directory;
    length = snprintf(manifest_path, sizeof manifest_path,
                      "%s/candidates.json", directory);
    if (length < 0 || (size_t)length >= sizeof manifest_path ||
        !ki_td_soft_renderer_init(&context.exact,
            GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT) ||
        !ki_td_soft_renderer_init(&context.scaled,
            GAME_LOGICAL_WIDTH * 4, GAME_LOGICAL_HEIGHT * 4) ||
        !ki_td_soft_renderer_init(&context.large,
            GAME_ACCESSIBILITY_LOGICAL_WIDTH,
            GAME_ACCESSIBILITY_LOGICAL_HEIGHT))
        goto done;
    context.manifest = fopen(manifest_path, "wb");
    if (!context.manifest) goto done;
    (void)fprintf(context.manifest,
        "{\n  \"schema_version\": 1,\n"
        "  \"kind\": \"campaign-presentation-candidates\",\n"
        "  \"captures\": [");
    for (zone = 0;
         (kind == CAMPAIGN_CAPTURE_ALL || kind == CAMPAIGN_CAPTURE_FIELD) &&
         zone < game_zone_count(); ++zone) {
        for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world) {
            char field_id[48];
            int x;
            int y;
            int best_distance = INT_MAX;
            (void)snprintf(field_id, sizeof field_id,
                           "painted.field.z%02d.w%d", zone, world);
            game_init(&game);
            game.zone = zone;
            game.world_state = (fantasy_world_state)world;
            if (game_field_cave_layout(&game) == GAME_CAVE_PAINTED_TILES) {
                if (!game_graphics_cave_materials(&context.graphics, &image))
                    goto done;
            } else {
                if (!kilix_asset_manifest_find_bitmap(&context.graphics.manifest, field_id))
                    continue;
                if (!game_graphics_painted_field(&context.graphics, zone, world, &image))
                    goto done;
            }
            game.tick = UINT32_C(180);
            /* Place the leader on plain ground nearest the board centre. */
            for (y = 1; y < GAME_WORLD_ROWS - 1; ++y) {
                for (x = 1; x < GAME_WORLD_COLUMNS - 1; ++x) {
                    int distance = abs(x - GAME_WORLD_COLUMNS / 2) +
                                   abs(y - GAME_WORLD_ROWS / 2);
                    if (game_zone_tile(&game, x, y) == '.' &&
                        distance < best_distance) {
                        best_distance = distance;
                        game.player_x = x;
                        game.player_y = y;
                    }
                }
            }
            if (best_distance == INT_MAX) goto done;
            (void)snprintf(id, sizeof id, "FIELD-%02d-%d", zone, world);
            (void)snprintf(slug, sizeof slug, "field-z%02d-w%d", zone, world);
            if (!write_candidate_scene(&context, id, slug,
                    "painted materials, clear routes, local identity and character scale",
                    &game, false, false))
                goto done;
            ++scene_count;
            ++field_count;
        }
    }
    for (encounter = 0;
         (kind == CAMPAIGN_CAPTURE_ALL || kind == CAMPAIGN_CAPTURE_BATTLE) &&
         encounter < game_zone_count() * FANTASY_WORLD_STATE_COUNT + game_encounter_count();
         ++encounter) {
        int backdrop;
        int variants = game_zone_count() * FANTASY_WORLD_STATE_COUNT;
        int fixture_encounter = encounter < variants ? 58 : encounter - variants;
        game_init(&game);
        if (encounter < variants) {
            game.zone = encounter / FANTASY_WORLD_STATE_COUNT;
            game.world_state = (fantasy_world_state)(encounter % FANTASY_WORLD_STATE_COUNT);
        }
        if (game_begin_encounter_id(&game, fixture_encounter) != GAME_EVENT_ENCOUNTER)
            goto done;
        backdrop = game_encounter_backdrop(&game);
        if (backdrop < 0 || backdrop >= GAME_GRAPHICS_BACKDROP_COUNT)
            goto done;
        if (kind == CAMPAIGN_CAPTURE_BATTLE && backdrop != selected) continue;
        if (seen_backdrops[backdrop]) continue;
        if (!game_graphics_painted_backdrop(&context.graphics, backdrop, &image))
            goto done;
        seen_backdrops[backdrop] = true;
        /* A settled command-selection fixture, matching the renderer's
         * formation tests without running an under-level party into a boss. */
        game.encounter_intro_ticks = 0;
        game.active_member = 0;
        game.party_atb[0].phase = FANTASY_ATB_SELECTING;
        game.atb_context = FANTASY_ATB_CONTEXT_COMMAND_ROOT;
        game.tick = UINT32_C(180);
        (void)snprintf(id, sizeof id, "BATTLE-%02d", backdrop);
        (void)snprintf(slug, sizeof slug, "battle-stage-%02d", backdrop);
        if (!write_candidate_scene(&context, id, slug,
                "stage identity, grounded actors, enemy silhouettes and readable targets",
                &game, false, false))
            goto done;
        ++scene_count;
        ++battle_count;
    }
    for (cinematic = 0;
         (kind == CAMPAIGN_CAPTURE_ALL || kind == CAMPAIGN_CAPTURE_CINEMATIC) &&
         cinematic < game_cinematic_count();
         ++cinematic) {
        const fantasy_cinematic_data *scene = game_cinematic_at(cinematic);
        int page;
        if (kind == CAMPAIGN_CAPTURE_CINEMATIC && cinematic != selected) continue;
        game_init(&game);
        if (!scene) goto done;
        game.world_flags = scene->requires_world_flags;
        game.zone = scene->fallback_zone;
        if (game_begin_cinematic_id(&game, scene->id) !=
                          GAME_EVENT_CINEMATIC_START)
            goto done;
        for (page = 0; page < scene->page_count; ++page) {
            game.cinematic_page = page;
            game.tick = UINT32_C(180);
            (void)snprintf(id, sizeof id, "STORY-%02d-%d", cinematic, page);
            (void)snprintf(slug, sizeof slug, "cinematic-%02d-page-%d",
                           cinematic, page + 1);
            if (!write_candidate_scene(&context, id, slug,
                    "story blocking, visible cast, physical landmarks and readable dialogue",
                    &game, false, false))
                goto done;
            ++scene_count;
        }
    }
    for (group = 0;
         (kind == CAMPAIGN_CAPTURE_ALL || kind == CAMPAIGN_CAPTURE_CAST) && group < 4;
         ++group) {
        static const char *const poses[] = {"ready", "actions", "critical", "victory"};
        int pose;
        for (pose = 0; pose < 4; ++pose) {
            if (!campaign_cast_fixture(&game, group, pose)) goto done;
            (void)snprintf(id, sizeof id, "CAST-%d-%d", group + 1, pose);
            (void)snprintf(slug, sizeof slug, "cast-group-%d-%s", group + 1, poses[pose]);
            if (!write_candidate_scene(&context, id, slug,
                    "cast identity, consistent body scale, grounded poses and readable silhouettes",
                    &game, false, false))
                goto done;
            ++scene_count;
        }
    }
    if (kind == CAMPAIGN_CAPTURE_DETAILS &&
        (!detail_title_captures(&context, &scene_count) ||
         !detail_vehicle_captures(&context, &scene_count) ||
         !detail_field_captures(&context, &scene_count))) goto done;
    if ((kind == CAMPAIGN_CAPTURE_ALL || kind == CAMPAIGN_CAPTURE_NPC) &&
        !campaign_npc_captures(&context, &scene_count, &npc_count)) goto done;
    if (kind == CAMPAIGN_CAPTURE_ALL &&
        !campaign_enemy_captures(&context, &scene_count, &enemy_count)) goto done;
    (void)fprintf(context.manifest,
        "\n  ],\n  \"scene_count\": %d,\n  \"painted_fields\": %d,\n"
        "  \"painted_battle_stages\": %d,\n  \"painted_npcs\": %d,\n"
        "  \"painted_enemies\": %d\n}\n",
        scene_count, field_count, battle_count, npc_count, enemy_count);
    complete = !ferror(context.manifest) && scene_count > 0;
done:
    if (context.manifest) {
        if (fclose(context.manifest) != 0) complete = false;
        if (!complete) (void)remove(manifest_path);
    }
    ki_td_soft_renderer_destroy(&context.large);
    ki_td_soft_renderer_destroy(&context.scaled);
    ki_td_soft_renderer_destroy(&context.exact);
    game_graphics_shutdown(&context.graphics);
    if (!complete) {
        (void)fprintf(stderr, "FAIL campaign-presentation capture\n");
        return EXIT_FAILURE;
    }
    (void)printf("PASS campaign-presentation scenes=%d fields=%d battles=%d npcs=%d enemies=%d "
                 "captures=%d dir=%s\n",
                 scene_count, field_count, battle_count, npc_count, enemy_count, context.rows, directory);
    return EXIT_SUCCESS;
}

/* Script inputs into the real 60 Hz simulation and pull its offline mixer.
 * The review builder encodes these temporary streams; no save or approval
 * record is written. The first 15 seconds show field-to-battle play, followed
 * by eight seconds of the separately staged Crown Unbound scene. */
static int review_motion_capture(const char *directory, const char *cinematic_id)
{
    enum { REVIEW_TICKS = 23 * 60, REVIEW_SAMPLES_PER_TICK = 735 };
    static const int action_ticks[3] = {240, 390, 540};
    static const int actors[3] = {0, FANTASY_JOB_STORM_READER, FANTASY_JOB_NAMEKEEPER};
    game_graphics graphics = {0};
    ki_td_soft_renderer renderer = {0};
    game_audio audio = {0};
    game_state game;
    FILE *video = NULL;
    FILE *sound = NULL;
    FILE *report = NULL;
    char path[PATH_MAX];
    int16_t samples[REVIEW_SAMPLES_PER_TICK];
    uint8_t little_endian[REVIEW_SAMPLES_PER_TICK * 2];
    int issued_ticks[3] = {0};
    int issued = 0;
    int frames = 0;
    int peak = 0;
    int tick;
    int review_ticks = REVIEW_TICKS;
    const fantasy_cinematic_data *cinematic = NULL;
    bool complete = false;
    if (!directory ||
        (mkdir(directory, 0700) != 0 && errno != EEXIST) ||
        !build_candidate_state(0, &game) ||
        !game_graphics_init(&graphics, ".") ||
        !ki_td_soft_renderer_init(&renderer, 960, 540) ||
        !game_audio_init(&audio, false) ||
        audio.runtime.mixer.sample_rate != 44100u)
        goto done;
    if (cinematic_id) {
        cinematic = game_cinematic_at(game_cinematic_find(cinematic_id));
        if (!cinematic) goto done;
        game_init(&game);
        game.world_flags = cinematic->requires_world_flags;
        game.zone = cinematic->fallback_zone;
        if (game_begin_cinematic_id(&game, cinematic->id) !=
            GAME_EVENT_CINEMATIC_START) goto done;
        review_ticks = cinematic->page_count * 180;
    }
#define OPEN_REVIEW_STREAM(target, filename) do { \
    int length = snprintf(path, sizeof path, "%s/%s", directory, filename); \
    if (length < 0 || (size_t)length >= sizeof path || \
        ((target) = fopen(path, "wb")) == NULL) goto done; \
} while (0)
    OPEN_REVIEW_STREAM(video, "motion-rgba.raw");
    OPEN_REVIEW_STREAM(sound, "motion-s16le.raw");
    OPEN_REVIEW_STREAM(report, "motion.json");
#undef OPEN_REVIEW_STREAM
    for (tick = 0; tick < review_ticks; ++tick) {
        game_event event = GAME_EVENT_NONE;
        int enemy_attack_before;
        int sample;
        if (cinematic) {
            if (tick == 0) event = GAME_EVENT_CINEMATIC_START;
            else if (tick % 180 == 0) event = game_action(&game);
        } else {
            if (tick < 150 && tick % 18 == 0)
                event = game_move(&game, tick < 72 ? 1 : -1, 0);
            if (tick == 150) {
                event = game_begin_encounter_id(&game, 58);
                if (event == GAME_EVENT_NONE) goto done;
            }
            if (tick >= 150 && tick < 900 && issued < 3 &&
                tick >= action_ticks[issued] && game.mode == GAME_MODE_ENCOUNTER) {
                int attempt;
                for (attempt = 0; attempt < FANTASY_PARTY_COUNT; ++attempt) {
                    int member = game.active_member;
                    if (member == actors[issued] &&
                        game.party_atb[member].phase == FANTASY_ATB_SELECTING) {
                        if (issued == 0)
                            event = game_standard_attack(&game);
                        else {
                            game.selected_spell = issued == 1 ? FANTASY_SPELL_FIRE : FANTASY_SPELL_CURE;
                            game.selected_party = 0;
                            event = game_battle_command(&game, FANTASY_COMMAND_MAGIC);
                        }
                        if (event != GAME_EVENT_ATTACK && event != GAME_EVENT_MAGIC)
                            goto done;
                        issued_ticks[issued++] = tick;
                        break;
                    }
                    (void)game_cycle_ready_actor(&game, 1);
                }
            }
            if (tick == 900) {
                if (issued != 3 || !build_candidate_state(11, &game)) goto done;
                game_audio_shutdown(&audio);
                if (!game_audio_init(&audio, false)) goto done;
                event = GAME_EVENT_CINEMATIC_START;
            } else if (tick > 900 && (tick - 900) % 120 == 0) {
                event = game_action(&game);
            }
        }
        if (event != GAME_EVENT_NONE) play_event(&audio, &game, event);
        enemy_attack_before = game.enemy_attack_ticks;
        game_update(&game);
        if (enemy_attack_before <= 0 && game.enemy_attack_ticks > 0)
            game_audio_play(&audio, GAME_AUDIO_ENEMY_ATTACK);
        event = game_take_pending_event(&game);
        if (event != GAME_EVENT_NONE) play_event(&audio, &game, event);
        play_authored_audio(&audio, &game);
        (void)game_audio_sync_world(&audio, &game);
        game_audio_update(&audio, 1.0f / 60.0f);
        pcmmix_mix_block(&audio.runtime.mixer, samples, REVIEW_SAMPLES_PER_TICK);
        for (sample = 0; sample < REVIEW_SAMPLES_PER_TICK; ++sample) {
            uint16_t word = (uint16_t)samples[sample];
            int magnitude = abs((int)samples[sample]);
            if (magnitude > peak) peak = magnitude;
            little_endian[sample * 2] = (uint8_t)(word & UINT16_C(255));
            little_endian[sample * 2 + 1] = (uint8_t)(word >> 8u);
        }
        if (fwrite(little_endian, 1u, sizeof little_endian, sound) != sizeof little_endian)
            goto done;
        if (tick % 2 == 0) {
            if (!game_render(&renderer, &game, &graphics) ||
                !ki_td_soft_pack_rgba(&renderer) ||
                fwrite(renderer.rgba, 1u, renderer.rgba_size, video) != renderer.rgba_size)
                goto done;
            ++frames;
        }
    }
    if (peak == 0 || frames != review_ticks / 2 ||
        (!cinematic && issued != 3)) goto done;
    if (fprintf(report,
        "{\"width\":960,\"height\":540,\"fps\":30,\"frames\":%d,"
        "\"simulation_hz\":60,\"ticks\":%d,\"sample_rate\":44100,"
        "\"audio_frames\":%d,\"audio_peak\":%d,"
        "\"audio_source\":\"game offline mixer\","
        "\"cinematic_id\":\"%s\","
        "\"action_ticks\":{\"attack\":%d,\"fire\":%d,\"cure\":%d},"
        "\"human_approved\":false}\n",
        frames, review_ticks, review_ticks * REVIEW_SAMPLES_PER_TICK, peak,
        cinematic ? cinematic->id : "",
        issued_ticks[0], issued_ticks[1], issued_ticks[2]) < 0) goto done;
    complete = true;
done:
    if (video && fclose(video) != 0) complete = false;
    if (sound && fclose(sound) != 0) complete = false;
    if (report && fclose(report) != 0) complete = false;
    game_audio_shutdown(&audio);
    game_graphics_shutdown(&graphics);
    ki_td_soft_renderer_destroy(&renderer);
    if (!complete) {
        (void)fprintf(stderr, "FAIL review-motion frames=%d actions=%d\n", frames, issued);
        return EXIT_FAILURE;
    }
    (void)printf("PASS review-motion seconds=%d frames=%d actions=%d audio=game-mixer approval=pending\n",
                 review_ticks / 60, frames, issued);
    return EXIT_SUCCESS;
}

static int native_cinematic_render_test(const char *directory)
{
    enum {
        NATIVE_CINEMATIC_PHASE_COUNT = 4,
        NATIVE_CINEMATIC_CAPTURE_COUNT =
            11 * NATIVE_CINEMATIC_PHASE_COUNT
    };
    static const char *const phase_names[
        NATIVE_CINEMATIC_PHASE_COUNT] = {
        "open", "mid", "close", "reduced"
    };
    static const uint32_t phase_ticks[
        NATIVE_CINEMATIC_PHASE_COUNT] = {
        UINT32_C(0), UINT32_C(60),
        UINT32_C(119), UINT32_C(60)
    };
    /* Scene-major fingerprints cover opening, middle, closing and reduced
     * motion phases. Review changes against the native staging source and
     * inspect the affected pages in the presentation gallery before updating.
     * Whole-scene approval remains separate from these regression snapshots. */
    static const uint32_t expected_hashes[
        NATIVE_CINEMATIC_CAPTURE_COUNT] = {
        UINT32_C(0x91365ba6), UINT32_C(0xb567975d),
        UINT32_C(0x68a26835), UINT32_C(0x94426dfb),
        UINT32_C(0x58447fbe), UINT32_C(0xb0e018e4),
        UINT32_C(0x18e308af), UINT32_C(0x15e1fb8c),
        UINT32_C(0x7c589e38), UINT32_C(0x3097ac68),
        UINT32_C(0xe6ffc7ca), UINT32_C(0xc0a465fb),
        UINT32_C(0x84ef8a8f), UINT32_C(0xacd756da),
        UINT32_C(0xff77acf3), UINT32_C(0xb06cdd92),
        UINT32_C(0x31fc73ad), UINT32_C(0xf95fe2a9),
        UINT32_C(0x706e92a4), UINT32_C(0xddcebcda),
        UINT32_C(0x305325b4), UINT32_C(0x78d37d13),
        UINT32_C(0x5d3d4673), UINT32_C(0xa2fdaa3a),
        UINT32_C(0x525bd948), UINT32_C(0x27c5ad7c),
        UINT32_C(0x4ae402c9), UINT32_C(0xd141ad46),
        UINT32_C(0x12e3fe8e), UINT32_C(0x3d9b65e6),
        UINT32_C(0x1165b856), UINT32_C(0xa12b4ff0),
        UINT32_C(0x4d358e80), UINT32_C(0xd52ad422),
        UINT32_C(0x037e0906), UINT32_C(0x9a235767),
        UINT32_C(0x3c4d9454), UINT32_C(0xa25c41f4),
        UINT32_C(0x63367240), UINT32_C(0x64eb7c07),
        UINT32_C(0xf569aa53), UINT32_C(0x78e7ff55),
        UINT32_C(0x33bf48b4), UINT32_C(0xfa5deef9)
    };
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    uint8_t hashes[NATIVE_CINEMATIC_CAPTURE_COUNT * 4u] = {0};
    uint32_t aggregate;
    bool capture_mismatch = false;
    int capture = 0;
    int scene_index;
    if (!directory ||
        game_cinematic_count() != 11 ||
        (mkdir(directory, 0700) != 0 && errno != EEXIST) ||
        !game_graphics_init(&graphics, ".") ||
        !ki_td_soft_renderer_init(
            &renderer, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT)) {
        game_graphics_shutdown(&graphics);
        return EXIT_FAILURE;
    }
    for (scene_index = 0; scene_index < game_cinematic_count();
         ++scene_index) {
        const fantasy_cinematic_data *cinematic =
            game_cinematic_at(scene_index);
        int phase;
        if (!cinematic) goto failure;
        for (phase = 0; phase < NATIVE_CINEMATIC_PHASE_COUNT;
             ++phase) {
            game_state game;
            char filename[96];
            uint32_t frame_hash;
            int page =
                phase == 0 ? 0 :
                (phase == 1 ? cinematic->page_count / 2 :
                 cinematic->page_count - 1);
            int length;
            game_init(&game);
            game.world_flags = UINT32_MAX;
            game.event_flags = UINT32_MAX;
            game.quest_stage = 99;
            game.tick = phase_ticks[phase];
            if (game_begin_cinematic_id(&game, cinematic->id) !=
                    GAME_EVENT_CINEMATIC_START)
                goto failure;
            game.cinematic_page = page;
            game.accessibility_mode =
                phase == NATIVE_CINEMATIC_PHASE_COUNT - 1 ? 2 : 0;
            length = snprintf(
                filename, sizeof filename, "%02d-%s-%s.ppm",
                scene_index + 1,
                strncmp(cinematic->id, "cin.", 4u) == 0 ?
                cinematic->id + 4 : cinematic->id,
                phase_names[phase]);
            if (length < 0 || (size_t)length >= sizeof filename ||
                !write_presentation_scene(
                    &renderer, &game, &graphics, directory,
                    filename, &frame_hash))
                goto failure;
            store_hash(
                hashes + (size_t)capture * 4u, frame_hash);
            if (frame_hash != expected_hashes[capture]) {
                capture_mismatch = true;
                (void)fprintf(
                    stderr,
                    "  %s expected=%08x actual=%08x MISMATCH\n",
                    filename, expected_hashes[capture], frame_hash);
            }
            ++capture;
        }
    }
    aggregate = kilixstate_crc32(hashes, sizeof hashes);
    if (capture_mismatch ||
        capture != NATIVE_CINEMATIC_CAPTURE_COUNT ||
        aggregate != GAME_EXPECTED_NATIVE_CINEMATIC_RENDER_CRC) {
        (void)fprintf(
            stderr,
            "FAIL native-cinematic render expected=%08x actual=%08x "
            "captures=%d\n",
            GAME_EXPECTED_NATIVE_CINEMATIC_RENDER_CRC,
            aggregate, capture);
        goto failure;
    }
    (void)printf(
        "PASS native-cinematic render scenes=%d captures=%d "
        "size=%dx%d crc=%08x dir=%s\n",
        game_cinematic_count(), capture,
        GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT, aggregate, directory);
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return EXIT_SUCCESS;

failure:
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return EXIT_FAILURE;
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
        !game_save_legacy_store_init(&store, base_directory)) {
        (void)fprintf(stderr, "FAIL: state store initialization\n");
        return EXIT_FAILURE;
    }
    game_init(&expected);
    expected.marks = 314;
    expected.quest_stage = 7;
    expected.world_flags = UINT32_C(0x255);
    expected.event_flags = UINT32_C(0x155);
    expected.steps = 42u;
    expected.inventory[FANTASY_ITEM_POTION] = 6;
    expected.inventory[FANTASY_ITEM_MANA_DRAUGHT] = 4;
    expected.gear_owned[0] |= UINT32_C(1) << 7;
    expected.party[FANTASY_JOB_STORM_READER].hp = 61;
    expected.party[FANTASY_JOB_STORM_READER].mp = 11;
    expected.party[FANTASY_JOB_STORM_READER].learned_spells |=
        UINT32_C(1) << FANTASY_SPELL_THUNDER;
    if (game_save_store(&store, &expected) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    game_init(&loaded);
    loaded.marks = 0;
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
    if (loaded.marks != 314 ||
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
    if (!path || !ki_td_soft_renderer_init(
            &renderer, GAME_LOGICAL_WIDTH * 2, GAME_LOGICAL_HEIGHT * 2))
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
        manual[index].marks = 110 + index;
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
            loaded.marks != manual[index].marks ||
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
                (uint32_t)loaded.marks)) {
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
    autosave_a.marks = 701;
    autosave_a.quest_stage = 7;
    autosave_a.tick = UINT32_C(7200);
    game_init(&autosave_b);
    autosave_b.marks = 702;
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
        loaded.marks != autosave_b.marks ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.marks)) {
        failure = "autosave did not retain the newest state";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_RECOVERY,
            &loaded) != KILIXSTATE_OK ||
        loaded.marks != autosave_a.marks ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.marks)) {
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
        loaded.marks != autosave_a.marks ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.marks)) {
        failure = "startup recovery fallback failed";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_AUTOSAVE,
            &loaded) != KILIXSTATE_OK ||
        loaded.marks != autosave_a.marks ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.marks)) {
        failure = "recovery did not heal autosave";
        goto failed;
    }

    game_init(&capacity_candidate);
    capacity_candidate.marks = 703;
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
        loaded.marks != autosave_a.marks ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.marks)) {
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
    legacy.marks = 904;
    legacy.quest_stage = 10;
    legacy.tick = UINT32_C(28800);
    if (game_save_store(&system.legacy, &legacy) != KILIXSTATE_OK) {
        failure = "legacy campaign write failed";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_startup_load(
            &system, &loaded) != KILIXSTATE_OK ||
        loaded.marks != legacy.marks ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.marks)) {
        failure = "legacy campaign migration failed";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_load(
            &system, GAME_SAVE_ENTRY_AUTOSAVE,
            &loaded) != KILIXSTATE_OK ||
        loaded.marks != legacy.marks ||
        !append_report_word(
            report, sizeof report, &report_offset,
            (uint32_t)loaded.marks) ||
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

static bool production_rejects_root(const char *root)
{
    game_save_system system = {0};
    game_runtime_log log = {0};
    bool saves;
    bool logs;
    if (setenv("XDG_DATA_HOME", root, 1) != 0) return false;
    saves = game_save_system_init(&system, NULL);
    logs = game_runtime_log_init(&log, NULL);
    game_runtime_log_close(&log);
    game_save_system_close(&system);
    return !saves && !logs;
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
    char fixture[KILIXSTATE_PATH_CAPACITY];
    char link_directory[KILIXSTATE_PATH_CAPACITY];
    bool fixture_created = false;
    bool link_created = false;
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
            fixture, sizeof fixture, base_directory, "links-XXXXXX")) {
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
    autosave_a.marks = 111;
    autosave_a.tick = UINT32_C(3600);
    game_init(&autosave_b);
    autosave_b.marks = 222;
    autosave_b.tick = UINT32_C(7200);
    game_init(&crash_commit);
    crash_commit.marks = 333;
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
        loaded.marks != crash_commit.marks ||
        !corrupt_save_entry(
            &xdg_system, GAME_SAVE_ENTRY_AUTOSAVE)) {
        failure = "crash commit was not durable";
        goto failed;
    }
    game_init(&loaded);
    if (game_save_system_startup_load(
            &xdg_system, &loaded) != KILIXSTATE_OK ||
        loaded.marks != autosave_b.marks ||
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

    if (!production_rejects_root("relative/not-accepted")) {
        failure = "relative writable path was accepted";
        goto failed;
    }

    /* A linked data home must reach the same saves and log. A link at
     * the game directory itself must still be rejected by both stores. */
    if (!mkdtemp(fixture)) {
        failure = "linked data home fixture could not be created";
        goto failed;
    }
    fixture_created = true;
    if (!production_path(
            link_directory, sizeof link_directory, fixture, GAME_PROFILE.id) ||
        symlink(base_directory, link_directory) != 0) {
        failure = "data home link could not be created";
        goto failed;
    }
    link_created = true;
    game_init(&loaded);
    if (setenv("XDG_DATA_HOME", link_directory, 1) != 0 ||
        !game_save_system_init(&xdg_system, NULL) ||
        !game_runtime_log_init(&xdg_log, NULL) ||
        game_save_system_load(
            &xdg_system, GAME_SAVE_ENTRY_AUTOSAVE, &loaded) != KILIXSTATE_OK ||
        loaded.marks != autosave_b.marks ||
        game_save_system_autosave(&xdg_system, &autosave_a) != KILIXSTATE_OK ||
        !game_runtime_log_record(
            &xdg_log, GAME_RUNTIME_LOG_STORAGE, GAME_RUNTIME_LOG_OK)) {
        failure = "trusted linked data home was not usable";
        goto failed;
    }
    game_runtime_log_close(&xdg_log);
    game_save_system_close(&xdg_system);
    if (!production_rejects_root(fixture)) {
        failure = "linked game directory was accepted";
        goto failed;
    }
    if (unlink(link_directory) != 0 || chmod(fixture, 0770) != 0 ||
        !production_rejects_root(fixture)) {
        failure = "group-writable data home was accepted";
        goto failed;
    }
    link_created = false;
    if (rmdir(fixture) != 0) {
        failure = "linked data home fixture cleanup failed";
        goto failed;
    }
    fixture_created = false;

    fields[0] = UINT32_C(0x50524f44);
    fields[1] = GAME_RUNTIME_LOG_SCHEMA_VERSION;
    fields[2] = GAME_SAVE_ENTRY_COUNT;
    fields[3] = GAME_SAVE_BYTES;
    fields[4] = UINT32_C(0700);
    fields[5] = UINT32_C(0600);
    fields[6] = GAME_RUNTIME_LOG_CAPACITY;
    fields[7] = (uint32_t)log_size;
    fields[8] = (uint32_t)SIGKILL;
    fields[9] = (uint32_t)crash_commit.marks;
    fields[10] = (uint32_t)autosave_b.marks;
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
    if (link_created) (void)unlink(link_directory);
    if (fixture_created) (void)rmdir(fixture);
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
    uint8_t scene_hashes[112];
    uint32_t hash;
    uint32_t npc_hash = 0u;
    uint32_t enemy_hash = 0u;
    uint32_t asset_world_hash;
    uint32_t cinematic_hash;
    uint32_t event_hash;
    uint32_t scripted_cinematic_hash;
    size_t loaded_resources = 0u;
    int story_index;
    int page;
    int tick;
    char npc_error[160];
    char enemy_error[160];
    if (!game_enemy_presentation_selftest(
            &enemy_hash, enemy_error, sizeof enemy_error)) {
        (void)fprintf(
            stderr, "FAIL enemy presentation: %s\n", enemy_error);
        return EXIT_FAILURE;
    }
    if (enemy_hash != GAME_EXPECTED_ENEMY_PRESENTATION_CRC) {
        (void)fprintf(
            stderr,
            "FAIL enemy presentation expected=%08x actual=%08x\n",
            GAME_EXPECTED_ENEMY_PRESENTATION_CRC, enemy_hash);
        return EXIT_FAILURE;
    }
    if (!game_npc_presentation_selftest(
            &npc_hash, npc_error, sizeof npc_error)) {
        (void)fprintf(
            stderr, "FAIL NPC presentation: %s\n", npc_error);
        return EXIT_FAILURE;
    }
    if (npc_hash != GAME_EXPECTED_NPC_PRESENTATION_CRC) {
        (void)fprintf(
            stderr,
            "FAIL NPC presentation expected=%08x actual=%08x\n",
            GAME_EXPECTED_NPC_PRESENTATION_CRC, npc_hash);
        return EXIT_FAILURE;
    }
    if (!game_graphics_selftest(&loaded_resources)) {
        (void)fprintf(stderr,
                      "FAIL: manifest-driven PNG graphics integration assets=%zu\n",
                      loaded_resources);
        return EXIT_FAILURE;
    }
    if (!game_graphics_init(&graphics, ".") ||
        !ki_td_soft_renderer_init(
            &renderer, GAME_LOGICAL_WIDTH * 2, GAME_LOGICAL_HEIGHT * 2)) {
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
        .actor = FANTASY_JOB_STORM_READER,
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
    game.party_atb[FANTASY_JOB_STORM_READER].phase =
        FANTASY_ATB_EXECUTING;
    if (!render_scene_hash(&renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 24u, hash);
    {
        uint32_t fire_hash = hash;
        game.battle_action.spell = FANTASY_SPELL_FROST;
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
        game_state probe = game;
        missing.painted = NULL;
        if (game_render(&renderer, &probe, &missing))
            goto failed;
        probe.mode = GAME_MODE_CHRONICLE;
        probe.chronicle_cursor = game.cinematic_id;
        probe.chronicle_page = game.cinematic_page;
        if (game_render(&renderer, &probe, &missing))
            goto failed;
        game_init(&probe);
        if (game_begin_encounter_id(&probe, 58) != GAME_EVENT_ENCOUNTER ||
            game_render(&renderer, &probe, &missing))
            goto failed;
        if (!render_scene_hash(&renderer, &game, NULL, &hash) ||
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
    game.menu_index = FANTASY_JOB_STORM_READER;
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

    game_init(&game);
    game.zone = 74;
    game.player_x = 8;
    game.player_y = 5;
    if (!render_scene_hash(
            &renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 104u, hash);
    game.player_x = 10;
    if (game_action(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_DIALOGUE ||
        game_dialogue_speaker_npc(&game) != 3 ||
        game_dialogue_portrait(&game) != 18 ||
        strcmp(
            game_dialogue_speaker_name(&game),
            "Surveyor Aven") != 0 ||
        !render_scene_hash(
            &renderer, &game, &graphics, &hash))
        goto failed;
    store_hash(scene_hashes + 108u, hash);

    hash = kilixstate_crc32(scene_hashes, sizeof scene_hashes);
    if (hash != GAME_EXPECTED_GRAPHICS_SCENES_CRC) {
        (void)fprintf(stderr,
                      "FAIL graphics scenes expected=%08x actual=%08x\n",
                      GAME_EXPECTED_GRAPHICS_SCENES_CRC, hash);
        goto failed;
    }
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    (void)printf("PASS graphics game=%s resident-atlases=%zu painted-backdrops=%u "
                 "cinematics=%d scenes=28 enemy-mappings=%d "
                 "enemy-identities=%u enemy-families=%u bosses=%u "
                 "npcs=40 speakers=12 portraits=4 "
                 "asset-free-scenes=2 missing-stage-rejections=3 "
                 "enemy-crc=%08x npc-crc=%08x crc=%08x\n",
                 GAME_PROFILE.id, loaded_resources,
                 (unsigned int)GAME_GRAPHICS_BACKDROP_COUNT,
                 game_cinematic_count(),
                 game_enemy_catalog_count(),
                 (unsigned int)GAME_ENEMY_VISUAL_IDENTITY_COUNT,
                 (unsigned int)GAME_ENEMY_FAMILY_COUNT,
                 (unsigned int)GAME_ENEMY_BOSS_VISUAL_COUNT,
                 enemy_hash, npc_hash, hash);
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

static bool handle_input_action(const kittyin_action_event *action,
                                game_state *game, game_audio *audio,
                                game_save_system *save_system)
{
    char status_prefix[48];
    bool loaded_save = false;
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
        return false;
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
            loaded_save = true;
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
    return loaded_save;
}

static void handle_input_actions(const kittyin_action_event *actions,
                                 size_t count, game_state *game,
                                 game_audio *audio,
                                 game_save_system *save_system)
{
    size_t index;

    for (index = 0u; index < count && !game->quit; ++index)
        (void)handle_input_action(
            actions + index, game, audio, save_system);
}

/* ---- Title front end ------------------------------------------------ */

typedef struct front_end {
    game_title title;
    game_state demo;
    uint32_t demo_tick;
    bool active;
} front_end;

/* A new journey keeps the player's display, audio, accessibility and battle
 * preferences: they belong to the player, not to the abandoned campaign. */
static void front_end_new_game(game_state *game, int difficulty)
{
    int accessibility = game->accessibility_mode;
    uint32_t battle_settings = game->battle_settings;
    uint16_t presentation = game->presentation_settings;
    int battle_speed = game->battle_speed;
    int message_speed = game->message_speed;
    game_prompt_device device = game->prompt_device;
    game_init(game);
    game->accessibility_mode = accessibility;
    game->battle_settings = battle_settings;
    game->presentation_settings = presentation;
    game->battle_speed = battle_speed;
    game->message_speed = message_speed;
    game_set_prompt_device(game, device);
    game_set_difficulty(game, difficulty);
    game->zone_entry_tick = game->tick;
}

static void front_end_leave(front_end *front, game_state *game,
                            game_audio *audio)
{
    front->active = false;
    game->input_system_open = GAME_INPUT_OVERLAY_NONE;
    (void)game_audio_sync_world(audio, game);
}

static void front_end_command(front_end *front, game_title_command command,
                              game_state *game, game_audio *audio,
                              game_save_system *save_system)
{
    switch (command) {
    case GAME_TITLE_COMMAND_MOVE:
        play_event(audio, game, GAME_EVENT_MENU);
        break;
    case GAME_TITLE_COMMAND_CONFIRM:
    case GAME_TITLE_COMMAND_CANCEL:
        play_event(audio, game, GAME_EVENT_CONFIRM);
        break;
    case GAME_TITLE_COMMAND_DENIED:
        play_event(audio, game, GAME_EVENT_ERROR);
        break;
    case GAME_TITLE_COMMAND_CONTINUE:
        play_event(audio, game, GAME_EVENT_CONFIRM);
        front_end_leave(front, game, audio);
        break;
    case GAME_TITLE_COMMAND_NEW_GAME:
        front_end_new_game(
            game, game_title_difficulty_at(front->title.difficulty_cursor));
        play_event(audio, game, GAME_EVENT_CONFIRM);
        front_end_leave(front, game, audio);
        break;
    case GAME_TITLE_COMMAND_OPEN_LOAD:
        (void)game_open_save_browser(game, true);
        if (save_system) game_save_system_refresh(save_system, game);
        play_event(audio, game, GAME_EVENT_MENU);
        break;
    case GAME_TITLE_COMMAND_OPEN_SETTINGS:
        (void)game_open_settings(game);
        play_event(audio, game, GAME_EVENT_MENU);
        break;
    case GAME_TITLE_COMMAND_OPEN_CONTROLS:
        game->input_system_open = GAME_INPUT_OVERLAY_SYSTEM;
        if (game_open_help(game) == GAME_EVENT_NONE)
            game->input_system_open = GAME_INPUT_OVERLAY_NONE;
        play_event(audio, game, GAME_EVENT_MENU);
        break;
    case GAME_TITLE_COMMAND_QUIT:
        game->quit = true;
        break;
    case GAME_TITLE_COMMAND_START_ATTRACT:
        front->demo_tick = 0u;
        (void)game_title_demo_begin(&front->demo);
        front->demo.accessibility_mode = game->accessibility_mode;
        front->demo.presentation_settings = (uint16_t)(
            (front->demo.presentation_settings &
             (UINT32_C(3) << GAME_SETTING_ENCOUNTERS_SHIFT)) |
            (game->presentation_settings &
             ~(UINT32_C(3) << GAME_SETTING_ENCOUNTERS_SHIFT)));
        break;
    case GAME_TITLE_COMMAND_END_ATTRACT:
        (void)game_audio_sync_world(audio, game);
        break;
    default:
        break;
    }
}

static void front_end_action(front_end *front,
                             const kittyin_action_event *action,
                             game_state *game, game_audio *audio,
                             game_save_system *save_system)
{
    if (front->title.phase == GAME_TITLE_PHASE_OVERLAY) {
        bool loaded = handle_input_action(action, game, audio, save_system);
        /* Help on the title opens straight from the menu, so closing it
         * returns to the title rather than to the in-game system menu. */
        if (game->input_system_open == GAME_INPUT_OVERLAY_SYSTEM)
            game->input_system_open = GAME_INPUT_OVERLAY_NONE;
        if (loaded) {
            front_end_leave(front, game, audio);
        } else if (game->input_system_open == GAME_INPUT_OVERLAY_NONE) {
            game_title_overlay_closed(&front->title);
        }
        return;
    }
    if (action->phase == KITTYIN_ACTION_RELEASE ||
        action->action >= GAME_INPUT_ACTION_COUNT)
        return;
    game_set_prompt_device(
        game, action->device == KITTYIN_DEVICE_GAMEPAD ?
        GAME_PROMPT_CONTROLLER : GAME_PROMPT_KEYBOARD);
    if (action->action == GAME_INPUT_ACCESSIBILITY &&
        front->title.phase != GAME_TITLE_PHASE_ATTRACT) {
        play_event(audio, game, game_toggle_accessibility(game));
        return;
    }
    if (action->phase == KITTYIN_ACTION_REPEAT &&
        action->action != GAME_INPUT_UP && action->action != GAME_INPUT_DOWN)
        return;
    front_end_command(
        front, game_title_input(&front->title,
                                (game_input_action)action->action),
        game, audio, save_system);
}

static void front_end_step(front_end *front, game_state *game,
                           game_audio *audio, game_save_system *save_system)
{
    game_title_command command = game_title_update(&front->title);
    front_end_command(front, command, game, audio, save_system);
    if (front->title.phase == GAME_TITLE_PHASE_ATTRACT) {
        game_event event =
            game_title_demo_step(&front->demo, front->demo_tick++);
        if (event != GAME_EVENT_NONE)
            play_event(audio, &front->demo, event);
        game_update(&front->demo);
        event = game_take_pending_event(&front->demo);
        if (event != GAME_EVENT_NONE)
            play_event(audio, &front->demo, event);
        (void)game_audio_sync_world(audio, &front->demo);
    }
}

/* Reports start at the terminal's upper left. The frame may be
 * centered inside it, independently of the game's own letterboxing. */
static bool frame_axis(int coordinate, bool pixels, int cell_size,
                       int origin, int extent, int *result)
{
    int64_t offset = coordinate;
    if (!pixels) offset = offset * cell_size + cell_size / 2;
    offset -= origin;
    if (offset < 0 || offset >= extent) return false;
    *result = (int)offset;
    return true;
}

/* Mouse: map the terminal pointer onto the logical canvas. The title uses
 * exact row hit-testing; in play, left click confirms, right click backs
 * out and the wheel scrolls any open list or menu. */
static bool pointer_logical(const game_state *game,
                            const kittyin_mouse_event *mouse,
                            int framebuffer_width, int framebuffer_height,
                            int *x, int *y)
{
    ki_td_view view;
    int px;
    int py;
    int cell_width = kittyts_cell_width(&terminal_session);
    int cell_height = kittyts_cell_height(&terminal_session);
    if (!frame_axis(mouse->x, mouse->pixel_coordinates,
                    cell_width > 0 ? cell_width : 8,
                    kittyts_origin_x(&terminal_session), framebuffer_width, &px) ||
        !frame_axis(mouse->y, mouse->pixel_coordinates,
                    cell_height > 0 ? cell_height : 16,
                    kittyts_origin_y(&terminal_session), framebuffer_height, &py) ||
        !game_fit_view(game, framebuffer_width, framebuffer_height, &view) ||
        view.scale <= 0.0f)
        return false;
    *x = (int)((float)(px - view.origin_x) / view.scale);
    *y = (int)((float)(py - view.origin_y) / view.scale);
    return true;
}

static void handle_mouse(front_end *front, const kittyin_mouse_event *mouse,
                         game_state *game, game_audio *audio,
                         game_save_system *save_system,
                         int framebuffer_width, int framebuffer_height)
{
    kittyin_action_event action = {0};
    bool menu_open =
        game->mode != GAME_MODE_WORLD ||
        game->input_system_open != GAME_INPUT_OVERLAY_NONE;
    action.phase = KITTYIN_ACTION_PRESS;
    action.device = KITTYIN_DEVICE_KEYBOARD;
    if (front->active && front->title.phase != GAME_TITLE_PHASE_OVERLAY &&
        (mouse->action == KITTYIN_MOUSE_MOVE ||
         (mouse->action == KITTYIN_MOUSE_PRESS && mouse->button == 1u))) {
        int x;
        int y;
        if (!pointer_logical(game, mouse, framebuffer_width,
                             framebuffer_height, &x, &y))
            return;
        game_title_layout(game, &front->title);
        front_end_command(
            front, game_title_pointer(&front->title, x, y,
                                      mouse->action == KITTYIN_MOUSE_PRESS),
            game, audio, save_system);
        return;
    }
    if (mouse->action == KITTYIN_MOUSE_WHEEL) {
        if (mouse->wheel_y == 0 || (!front->active && !menu_open)) return;
        action.action = mouse->wheel_y < 0 ? GAME_INPUT_UP : GAME_INPUT_DOWN;
    } else if (mouse->action == KITTYIN_MOUSE_PRESS) {
        if (mouse->button == 1u) action.action = GAME_INPUT_CONFIRM;
        else if (mouse->button == 3u) action.action = GAME_INPUT_CANCEL;
        else return;
    } else {
        return;
    }
    if (front->active) front_end_action(front, &action, game, audio,
                                        save_system);
    else (void)handle_input_action(&action, game, audio, save_system);
}

static bool store_prompt_pair(ki_td_soft_renderer *renderer,
                              game_state *game, uint8_t hashes[8],
                              bool device_specific)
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
        (device_specific ?
         keyboard_hash == controller_hash :
         keyboard_hash != controller_hash))
        return false;
    store_hash(hashes, keyboard_hash);
    store_hash(hashes + 4u, controller_hash);
    return true;
}

static bool input_prompt_render_test(uint32_t *hash)
{
    ki_td_soft_renderer renderer = {0};
    game_state game;
    uint8_t hashes[96];
    size_t offset = 0u;

    if (hash == NULL ||
        !ki_td_soft_renderer_init(
            &renderer, GAME_LOGICAL_WIDTH * 2, GAME_LOGICAL_HEIGHT * 2))
        return false;
    game_init(&game);
    if (!store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_menu_action(&game, 0) != GAME_EVENT_MENU ||
        !store_prompt_pair(
            &renderer, &game, hashes + offset, true))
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
        !store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    if (game_open_formation(&game) != GAME_EVENT_MENU ||
        !store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    game.mode = GAME_MODE_SHOP;
    game.shop_id = 0;
    game.menu_index = 1;
    if (!store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_begin_encounter(&game) != GAME_EVENT_ENCOUNTER ||
        !store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    /*
     * Device agnostic on purpose, and for a narrower reason than "the main
     * menu has no device pixel". The menu is captured on its first frame,
     * inside the spec 10.3 6-10 frame open, where draw_system_menu draws
     * three expanding window frames and nothing else -- no command rows, no
     * cursor, so no prompt to specialise. The settled screen below does
     * carry the spec 15.4 confirm mark on the focused command row.
     */
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        !store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    /*
     * The settled main menu. Past the open transition the focused command
     * row carries the spec 15.4 confirm mark, which is the screen's device
     * prompt now that the control legend is gone, so this pair must differ.
     */
    game_init(&game);
    if (game_open_system_menu(&game) != GAME_EVENT_MENU)
        goto failed;
    game.tick += 60u;
    if (!store_prompt_pair(
            &renderer, &game, hashes + offset, true))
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
    if (!store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_open_battle_settings(&game) != GAME_EVENT_MENU)
        goto failed;
    game.atb_mode = FANTASY_ATB_ACTIVE;
    game.battle_settings = FANTASY_BATTLE_SETTING_MASK_ALL;
    game.input_system_cursor =
        FANTASY_BATTLE_SETTING_TURN_CONFIRMATION;
    if (!store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    game.bestiary_seen[0] = UINT32_C(1) << 4u;
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_field_guide(&game) != GAME_EVENT_MENU ||
        game_move_field_guide(&game, -1, 0) != GAME_EVENT_CONFIRM ||
        !store_prompt_pair(
            &renderer, &game, hashes + offset, false))
        goto failed;
    offset += 8u;

    game_init(&game);
    if (game_open_system_menu(&game) != GAME_EVENT_MENU ||
        game_open_help(&game) != GAME_EVENT_MENU ||
        !store_prompt_pair(
            &renderer, &game, hashes + offset, true))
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

static bool terminal_view_test(void)
{
    /* A 640 by 400 terminal with 8 by 16 cells, after reserving the
     * bottom row, followed by two full-size rendering surfaces. */
    static const int sizes[][2] = { {640, 384}, {960, 540}, {1920, 1080} };
    kittyts_options options;
    game_state game;
    size_t index;
    int point;
    if (!frame_axis(1280, true, 8, 320, 1920, &point) || point != 960 ||
        !frame_axis(40, false, 8, 320, 1920, &point) || point != 4 ||
        frame_axis(319, true, 8, 320, 1920, &point) ||
        frame_axis(2240, true, 8, 320, 1920, &point) ||
        frame_axis(INT_MAX, false, 8, 320, 1920, &point))
        return false;
    init_terminal_options(&options);
    game_init(&game);
    for (index = 0; index < sizeof sizes / sizeof sizes[0]; ++index) {
        ki_td_view view;
        int width = sizes[index][0];
        int height = sizes[index][1];
        if (width < options.framebuffer.min_width ||
            height < options.framebuffer.min_height ||
            width > options.framebuffer.max_width ||
            height > options.framebuffer.max_height ||
            !game_fit_view(&game, width, height, &view) ||
            view.scale < 1.0f || view.origin_x < 0 || view.origin_y < 0 ||
            (float)view.origin_x + GAME_LOGICAL_WIDTH * view.scale > (float)width ||
            (float)view.origin_y + GAME_LOGICAL_HEIGHT * view.scale > (float)height)
            return false;
    }
    return true;
}

static int input_test(void)
{
    char error[160];
    uint32_t hash = 0u;
    uint32_t prompt_hash = 0u;

    if (!terminal_view_test()) {
        (void)fprintf(stderr, "FAIL input terminal viewport\n");
        return EXIT_FAILURE;
    }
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
        "PASS input game=%s actions=%d devices=2 walks=2 prompts=12 "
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

static bool interactive_skip_title = false;

static int title_test(void)
{
    char error[160] = {0};
    uint32_t hash = 0u;
    if (!game_title_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL title: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf("PASS title game=%s items=%d difficulties=%d attract=%us "
                 "demo=field-battle-cinematic pointer=hit-test hash=%08x\n",
                 GAME_PROFILE.id, GAME_TITLE_ITEM_COUNT,
                 GAME_DIFFICULTY_COUNT,
                 GAME_TITLE_DEMO_TICKS / GAME_TITLE_TICKS_PER_SECOND, hash);
    return EXIT_SUCCESS;
}

static int difficulty_test(void)
{
    char error[160] = {0};
    uint32_t hash = 0u;
    if (!game_difficulty_selftest(&hash, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL difficulty: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf("PASS difficulty game=%s levels=%d standard=identity "
                 "persistence=v12 hash=%08x\n",
                 GAME_PROFILE.id, GAME_DIFFICULTY_COUNT, hash);
    return EXIT_SUCCESS;
}

static bool title_capture_frame(ki_td_soft_renderer *renderer,
                                const game_state *game,
                                const game_graphics *graphics,
                                const game_title *title,
                                const game_state *demo,
                                const char *directory, const char *name)
{
    char path[PATH_MAX];
    int length = snprintf(path, sizeof path, "%s/%s.ppm", directory, name);
    return length > 0 && (size_t)length < sizeof path &&
           game_render_title(renderer, game, graphics, title, demo) &&
           sr_write_ppm(ki_td_soft_canvas(renderer), path);
}

/* Headless evidence for the front end: every phase, two accessibility
 * variants and attract-mode frames from the real demo script. */
static int title_capture(const char *directory)
{
    static game_state game;
    static game_state demo;
    game_graphics graphics = {0};
    ki_td_soft_renderer renderer = {0};
    game_title title;
    uint32_t tick;
    int frames = 0;
    bool complete = false;
    if (!directory || (mkdir(directory, 0700) != 0 && errno != EEXIST) ||
        !game_graphics_init(&graphics, ".") ||
        !ki_td_soft_renderer_init(&renderer, GAME_LOGICAL_WIDTH * 2,
                                  GAME_LOGICAL_HEIGHT * 2))
        goto done;
#define CAPTURE(name) do { \
    if (!title_capture_frame(&renderer, &game, &graphics, &title, &demo, \
                             directory, name)) goto done; \
    ++frames; \
} while (0)
    game_init(&game);
    game_title_init(&title, false);
    for (tick = 0u; tick < 40u; ++tick) (void)game_title_update(&title);
    CAPTURE("title-01-intro-reveal");
    for (; tick < 100u; ++tick) (void)game_title_update(&title);
    CAPTURE("title-02-intro-prompt");
    for (; tick < GAME_TITLE_INTRO_TICKS + 30u; ++tick)
        (void)game_title_update(&title);
    CAPTURE("title-03-menu-new");
    game.party[0].level = 23;
    game_title_init(&title, true);
    (void)game_title_input(&title, GAME_INPUT_CONFIRM);
    for (tick = 0u; tick < 400u; ++tick) (void)game_title_update(&title);
    CAPTURE("title-04-menu-continue");
    title.cursor = GAME_TITLE_NEW_GAME;
    (void)game_title_input(&title, GAME_INPUT_CONFIRM);
    CAPTURE("title-05-difficulty");
    (void)game_title_input(&title, GAME_INPUT_DOWN);
    CAPTURE("title-06-difficulty-veteran");
    (void)game_title_input(&title, GAME_INPUT_CANCEL);
    title.cursor = GAME_TITLE_SETTINGS;
    (void)game_title_input(&title, GAME_INPUT_CONFIRM);
    (void)game_open_settings(&game);
    CAPTURE("title-07-settings");
    (void)game_close_settings(&game);
    game_title_overlay_closed(&title);
    title.cursor = GAME_TITLE_CONTROLS;
    (void)game_title_input(&title, GAME_INPUT_CONFIRM);
    game.input_system_open = GAME_INPUT_OVERLAY_SYSTEM;
    (void)game_open_help(&game);
    CAPTURE("title-08-controls");
    game.input_system_open = GAME_INPUT_OVERLAY_NONE;
    game_title_overlay_closed(&title);
    game.accessibility_mode = GAME_ACCESSIBILITY_LARGE_TEXT;
    CAPTURE("title-09-menu-large");
    game.accessibility_mode = GAME_ACCESSIBILITY_HIGH_CONTRAST;
    CAPTURE("title-10-menu-contrast");
    game.accessibility_mode = GAME_ACCESSIBILITY_STANDARD;
    title.phase = GAME_TITLE_PHASE_ATTRACT;
    title.phase_tick = 0u;
    if (!game_title_demo_begin(&demo)) goto done;
    for (tick = 0u; tick < GAME_TITLE_DEMO_TICKS; ++tick) {
        (void)game_title_demo_step(&demo, tick);
        game_update(&demo);
        (void)game_take_pending_event(&demo);
        ++title.tick;
        if (tick == 4u * 60u) CAPTURE("title-11-attract-village");
        if (tick == 10u * 60u) CAPTURE("title-12-attract-field");
        if (tick == 18u * 60u) CAPTURE("title-13-attract-battle");
        if (tick == 22u * 60u) CAPTURE("title-14-attract-battle-late");
        if (tick == 31u * 60u) CAPTURE("title-15-attract-story");
    }
#undef CAPTURE
    complete = frames == 15;
done:
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    if (!complete) {
        (void)fprintf(stderr, "FAIL title-capture frames=%d\n", frames);
        return EXIT_FAILURE;
    }
    (void)printf("PASS title-capture frames=%d size=%dx%d dir=%s\n", frames,
                 GAME_LOGICAL_WIDTH * 2, GAME_LOGICAL_HEIGHT * 2, directory);
    return EXIT_SUCCESS;
}

static int run_interactive(const char *telemetry_path,
                           const char *controls_path,
                           bool controls_required)
{
    static front_end front;
    bool resumed = false;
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
        resumed = game_save_system_startup_load(&save_system, &game) ==
                  KILIXSTATE_OK;
    else
        game_save_system_refresh(&save_system, &game);
    game_title_init(&front.title, resumed);
    front.active = !interactive_skip_title;
    (void)game_audio_init(&audio, true);
    (void)game_audio_sync_world(&audio, &game);
    if (!game_graphics_init(&graphics, ".")) {
        (void)fprintf(stderr, "%s: could not load required graphics assets\n",
                      GAME_PROFILE.id);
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

    kittyts_session_init(&terminal_session);
    init_terminal_options(&terminal_options);
    if (start_terminal(&terminal_session, STDIN_FILENO, STDOUT_FILENO,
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
                if (front.active) {
                    size_t index;
                    for (index = 0u; index < action_count &&
                         front.active && !game.quit; ++index)
                        front_end_action(&front, actions + index, &game,
                                         &audio, &save_system);
                } else {
                    handle_input_actions(
                        actions, action_count, &game, &audio,
                        &save_system);
                }
            } else if (input_event.kind == KITTYIN_EVENT_MOUSE) {
                handle_mouse(&front, &input_event.data.mouse, &game,
                             &audio, &save_system, renderer.width,
                             renderer.height);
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
            if (front.active) {
                size_t index;
                for (index = 0u; index < action_count && front.active &&
                     !game.quit; ++index)
                    front_end_action(&front, actions + index, &game,
                                     &audio, &save_system);
            } else {
                handle_input_actions(
                    actions, action_count, &game, &audio,
                    &save_system);
            }
        }
        for (step = 0u; front.active && step < frame.steps; ++step) {
            front_end_step(&front, &game, &audio, &save_system);
            game_audio_update(
                &audio, (float)kilix_game_clock_step_seconds(&clock));
        }
        for (step = 0u; !front.active && step < frame.steps; ++step) {
            int enemy_attack_ticks_before =
                game.enemy_attack_ticks;
            game_event pending;
            game_update(&game);
            if (enemy_attack_ticks_before <= 0 &&
                game.enemy_attack_ticks > 0)
                game_audio_play(
                    &audio, GAME_AUDIO_ENEMY_ATTACK);
            pending = game_take_pending_event(&game);
            if (pending != GAME_EVENT_NONE)
                play_event(&audio, &game, pending);
            play_authored_audio(&audio, &game);
            (void)game_audio_sync_world(&audio, &game);
            game_audio_update(
                &audio, (float)kilix_game_clock_step_seconds(&clock));
        }
        if (now >= next_frame) {
            if (!(front.active ?
                  game_render_title(&renderer, &game, &graphics,
                                    &front.title, &front.demo) :
                  game_render(&renderer, &game, &graphics)) ||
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

    /* Quitting from the title before any play must not invent a save. */
    if (save_system_ready && (!front.active || resumed))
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
        "usage: %s [--skip-title | --title-test | --title-capture DIR | "
        "--difficulty-test | --selftest | --campaign-test | --campaign-route-test | "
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
        "--presentation-render-test DIR | "
        "--proving-slice-capture DIR | "
        "--review-motion-capture DIR | "
        "--campaign-presentation-capture DIR | "
        "--cinematic-presentation-capture SCENE_ID DIR | "
        "--battle-presentation-capture BACKDROP_ID DIR | "
        "--cast-presentation-capture DIR | "
        "--detail-presentation-capture DIR | "
        "--field-presentation-capture DIR | --npc-presentation-capture DIR | "
        "--localization-render-test FILE | "
        "--native-cinematic-render-test DIR | "
        "--cinematic-motion-capture SCENE_ID DIR | "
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
    if (argc == 2 && strcmp(argv[1], "--skip-title") == 0) {
        interactive_skip_title = true;
        return run_interactive(NULL, NULL, false);
    }
    if (argc == 2 && strcmp(argv[1], "--title-test") == 0)
        return title_test();
    if (argc == 3 && strcmp(argv[1], "--title-capture") == 0)
        return title_capture(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--difficulty-test") == 0)
        return difficulty_test();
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
        strcmp(argv[1], "--presentation-render-test") == 0)
        return presentation_render_test(argv[2]);
    if (argc == 3 &&
        strcmp(argv[1], "--proving-slice-capture") == 0)
        return proving_slice_capture(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--review-motion-capture") == 0)
        return review_motion_capture(argv[2], NULL);
    if (argc == 4 && strcmp(argv[1], "--cinematic-motion-capture") == 0)
        return review_motion_capture(argv[3], argv[2]);
    if (argc == 3 && strcmp(argv[1], "--campaign-presentation-capture") == 0)
        return campaign_presentation_capture(argv[2], CAMPAIGN_CAPTURE_ALL, NULL);
    if (argc == 4 && strcmp(argv[1], "--cinematic-presentation-capture") == 0)
        return campaign_presentation_capture(argv[3], CAMPAIGN_CAPTURE_CINEMATIC, argv[2]);
    if (argc == 4 && strcmp(argv[1], "--battle-presentation-capture") == 0)
        return campaign_presentation_capture(argv[3], CAMPAIGN_CAPTURE_BATTLE, argv[2]);
    if (argc == 3 && strcmp(argv[1], "--cast-presentation-capture") == 0)
        return campaign_presentation_capture(argv[2], CAMPAIGN_CAPTURE_CAST, NULL);
    if (argc == 3 && strcmp(argv[1], "--npc-presentation-capture") == 0)
        return campaign_presentation_capture(argv[2], CAMPAIGN_CAPTURE_NPC, NULL);
    if (argc == 3 && strcmp(argv[1], "--detail-presentation-capture") == 0)
        return campaign_presentation_capture(argv[2], CAMPAIGN_CAPTURE_DETAILS, NULL);
    if (argc == 3 && strcmp(argv[1], "--field-presentation-capture") == 0)
        return campaign_presentation_capture(argv[2], CAMPAIGN_CAPTURE_FIELD, NULL);
    if (argc == 3 &&
        strcmp(argv[1], "--localization-render-test") == 0)
        return localization_render_test(argv[2]);
    if (argc == 3 &&
        strcmp(argv[1], "--native-cinematic-render-test") == 0)
        return native_cinematic_render_test(argv[2]);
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
        (void)printf("%s %s\n", GAME_PROFILE.id, GAME_VERSION_STRING);
        return EXIT_SUCCESS;
    }
    usage(argv[0]);
    return 2;
}
