#include "game.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static const int PERFORMANCE_RENDER_RATES[4] = {15, 30, 60, 120};

static bool performance_fail(
    char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static bool performance_budget_fail(
    char *error, size_t error_size, const char *phase,
    uint64_t elapsed, uint64_t budget)
{
    if (error && error_size > 0u)
        (void)snprintf(
            error, error_size,
            "%s budget exceeded: elapsed=%" PRIu64 " ns budget=%" PRIu64 " ns",
            phase, elapsed, budget);
    return false;
}

static void performance_store_word(uint8_t bytes[4], uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static bool performance_append_word(
    uint8_t *report, size_t capacity, size_t *offset, uint32_t value)
{
    if (!report || !offset || *offset > capacity ||
        capacity - *offset < 4u)
        return false;
    performance_store_word(report + *offset, value);
    *offset += 4u;
    return true;
}

/* Budgets measure process CPU time rather than wall time so that a busy
 * shared build host cannot fail the audit through scheduler contention. */
static int64_t performance_now_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &now) != 0)
        return kilix_game_monotonic_ns();
    return (int64_t)now.tv_sec * INT64_C(1000000000) + (int64_t)now.tv_nsec;
}

static bool performance_elapsed(
    int64_t started, uint64_t *elapsed)
{
    int64_t finished = performance_now_ns();
    if (!elapsed || started < 0 || finished < started) return false;
    *elapsed = (uint64_t)(finished - started);
    return true;
}

static bool performance_render(
    ki_td_soft_renderer *renderer, const game_state *game,
    const game_graphics *graphics, game_performance_result *result,
    uint32_t *hash, char *error, size_t error_size)
{
    int64_t started;
    uint64_t elapsed;
    if (!renderer || !game || !result || !hash)
        return performance_fail(
            error, error_size, "render audit arguments are absent");
    started = performance_now_ns();
    if (!game_render(renderer, game, graphics) ||
        !performance_elapsed(started, &elapsed))
        return performance_fail(
            error, error_size, "render audit failed");
    if (elapsed > GAME_PERFORMANCE_FRAME_BUDGET_NS)
        return performance_budget_fail(
            error, error_size, "single-frame", elapsed,
            GAME_PERFORMANCE_FRAME_BUDGET_NS);
    if (UINT64_MAX - result->render_ns < elapsed)
        return performance_fail(
            error, error_size, "render timing counter overflowed");
    result->render_ns += elapsed;
    if (elapsed > result->maximum_frame_ns)
        result->maximum_frame_ns = elapsed;
    *hash = kilixstate_crc32(renderer->rgba, renderer->rgba_size);
    return true;
}

static bool performance_apply_low_resource_settings(game_state *game)
{
    uint32_t packed;
    if (!game) return false;
    game->accessibility_mode = 2;
    packed =
        ((uint32_t)GAME_FLASH_OFF << GAME_SETTING_FLASH_SHIFT) |
        ((uint32_t)GAME_ENCOUNTERS_OFF <<
         GAME_SETTING_ENCOUNTERS_SHIFT) |
        ((uint32_t)GAME_DISPLAY_SCALE_1X <<
         GAME_SETTING_DISPLAY_SCALE_SHIFT) |
        ((uint32_t)GAME_SETTING_AUDIO_LEVEL_MAX <<
         GAME_SETTING_MUSIC_VOLUME_SHIFT) |
        ((uint32_t)GAME_SETTING_AUDIO_LEVEL_MAX <<
         GAME_SETTING_EFFECTS_VOLUME_SHIFT) |
        ((uint32_t)GAME_SETTING_AUDIO_LEVEL_MAX <<
         GAME_SETTING_AMBIENCE_VOLUME_SHIFT);
    game->presentation_settings = (uint16_t)packed;
    return
        game_setting_value(game, GAME_SETTING_PRESENTATION) == 2 &&
        game_setting_value(game, GAME_SETTING_FLASH) ==
            GAME_FLASH_OFF &&
        game_setting_value(game, GAME_SETTING_ENCOUNTERS) ==
            GAME_ENCOUNTERS_OFF &&
        game_setting_value(game, GAME_SETTING_DISPLAY_SCALE) ==
            GAME_DISPLAY_SCALE_1X &&
        game_setting_value(game, GAME_SETTING_COLOR_CUES) ==
            GAME_COLOR_CUES_TEXT &&
        game_setting_value(game, GAME_SETTING_MUSIC_VOLUME) ==
            GAME_SETTING_AUDIO_LEVEL_MAX &&
        game_setting_value(game, GAME_SETTING_EFFECTS_VOLUME) ==
            GAME_SETTING_AUDIO_LEVEL_MAX &&
        game_setting_value(game, GAME_SETTING_AMBIENCE_VOLUME) ==
            GAME_SETTING_AUDIO_LEVEL_MAX;
}

static bool performance_prepare_world(
    game_state *game, char *error, size_t error_size)
{
    game_init(game);
    if (!game_set_world_state(
            game, FANTASY_WORLD_MANYROAD, 8, 8, 7) ||
        !performance_apply_low_resource_settings(game) ||
        !game_validate(game, error, error_size))
        return performance_fail(
            error, error_size, "low-resource overworld fixture diverged");
    game->tick = UINT32_C(42);
    return true;
}

static bool performance_prepare_event(
    game_state *game, char *error, size_t error_size)
{
    int story_index;
    int index;
    game_init(game);
    story_index = game_story_flag_find("story.overprint-decision");
    if (story_index < 0 || story_index >= 32)
        return performance_fail(
            error, error_size, "authored event story flag is absent");
    game->world_flags |=
        (UINT32_C(1) << (unsigned int)story_index) |
        GAME_WORLD_FLAG_FORMATION;
    game->event_flags = game->world_flags;
    if (!game_roster_set_condition(
            game, FANTASY_ROSTER_NERAL_QUOIN,
            FANTASY_ROSTER_GUEST) ||
        !game_set_world_state(
            game, FANTASY_WORLD_CROWNED, 9, 17, 8) ||
        game_action(game) != GAME_EVENT_CONFIRM ||
        game->mode != GAME_MODE_EVENT)
        return performance_fail(
            error, error_size, "authored event fixture did not start");
    for (index = 0; index < FANTASY_EVENT_ACTOR_COUNT; ++index) {
        game->event_actors[index].x = 13 + index;
        game->event_actors[index].y = 7 + index % 2;
        game->event_actors[index].pose = index;
        game->event_actors[index].visible = 1;
    }
    game->flash_ticks = 8;
    if (!game_validate(game, error, error_size))
        return performance_fail(
            error, error_size, "maximum event-actor state is invalid");
    return true;
}

static void performance_add_battle_visuals(game_state *game)
{
    game->standard_attack_ticks = FANTASY_ENEMY_ATTACK_TICKS;
    game->standard_attack_actor = FANTASY_JOB_ROAD_WARDEN;
    game->standard_attack_target = 0;
    game->enemy_attack_ticks = FANTASY_ENEMY_ATTACK_TICKS;
    game->enemy_attack_actor = 0;
    game->enemy_attack_target = -2;
    game->enemy_attack_damage = 17;
    game->flash_ticks = 8;
    game->battle_action = (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_PARTY,
        .actor = FANTASY_JOB_STORM_READER,
        .command = FANTASY_COMMAND_SKILL,
        .target_enemy = 0,
        .target_party = -1,
        .target_enemy_id = game->enemies[0].actor_id,
        .target_party_id = 0u,
        .spell = FANTASY_SPELL_FIRE,
        .summon = -1,
        .unique_command = -1,
        .phase = FANTASY_ACTION_EXECUTING,
        .phase_ticks = 2u
    };
    game->party_atb[FANTASY_JOB_STORM_READER].phase =
        FANTASY_ATB_EXECUTING;
}

static bool performance_render_cinematics(
    ki_td_soft_renderer *renderer, const game_graphics *graphics,
    game_performance_result *result, uint32_t *digest,
    char *error, size_t error_size)
{
    uint8_t hashes[GAME_CINEMATIC_CAPACITY * 4u] = {0};
    int count = game_cinematic_count();
    int index;
    if (!digest || count < 1 || count > GAME_CINEMATIC_CAPACITY)
        return performance_fail(
            error, error_size, "cinematic workload count is invalid");
    for (index = 0; index < count; ++index) {
        const fantasy_cinematic_data *cinematic =
            game_cinematic_at(index);
        game_state game;
        uint32_t hash;
        if (!cinematic)
            return performance_fail(
                error, error_size, "cinematic workload entry is absent");
        game_init(&game);
        game.world_flags = cinematic->requires_world_flags;
        game.event_flags = cinematic->requires_world_flags;
        if (!performance_apply_low_resource_settings(&game) ||
            game_begin_cinematic_id(&game, cinematic->id) !=
                GAME_EVENT_CINEMATIC_START ||
            !performance_render(
                renderer, &game, graphics, result, &hash,
                error, error_size))
            return false;
        performance_store_word(
            hashes + (size_t)index * 4u, hash);
    }
    *digest = kilixstate_crc32(
        hashes, (size_t)count * 4u);
    return true;
}

static bool performance_render_rates(
    ki_td_soft_renderer *renderer, const game_graphics *graphics,
    game_performance_result *result, uint32_t *frame_digest,
    uint32_t *state_digest, char *error, size_t error_size)
{
    uint8_t frame_hashes[GAME_PERFORMANCE_FRAME_COUNT * 4u] = {0};
    uint8_t state_hashes[sizeof PERFORMANCE_RENDER_RATES /
                         sizeof PERFORMANCE_RENDER_RATES[0] * 4u] = {0};
    uint8_t reference[GAME_SAVE_BYTES];
    size_t frame_offset = 0u;
    int rate_index;
    for (rate_index = 0;
         rate_index <
             (int)(sizeof PERFORMANCE_RENDER_RATES /
                   sizeof PERFORMANCE_RENDER_RATES[0]);
         ++rate_index) {
        uint8_t before[GAME_SAVE_BYTES];
        uint8_t after[GAME_SAVE_BYTES];
        uint8_t final[GAME_SAVE_BYTES];
        game_state game;
        int rate = PERFORMANCE_RENDER_RATES[rate_index];
        int steps = 0;
        int frame;
        if (!game_prepare_performance_battle(
                &game, error, error_size) ||
            !performance_apply_low_resource_settings(&game) ||
            !game_validate(&game, error, error_size))
            return false;
        for (frame = 0; frame < rate; ++frame) {
            int target_steps =
                (frame + 1) * GAME_PERFORMANCE_SCHEDULE_TICKS / rate;
            uint32_t hash;
            while (steps < target_steps) {
                game_update(&game);
                ++steps;
            }
            if (game_save_encode(&game, before) != GAME_SAVE_BYTES ||
                !performance_render(
                    renderer, &game, graphics, result, &hash,
                    error, error_size) ||
                game_save_encode(&game, after) != GAME_SAVE_BYTES ||
                memcmp(before, after, sizeof before) != 0)
                return performance_fail(
                    error, error_size,
                    "rendering changed fixed-step state");
            if (frame_offset + 4u > sizeof frame_hashes)
                return performance_fail(
                    error, error_size,
                    "render-rate frame report overflowed");
            performance_store_word(
                frame_hashes + frame_offset, hash);
            frame_offset += 4u;
        }
        if (steps != GAME_PERFORMANCE_SCHEDULE_TICKS ||
            game.mode != GAME_MODE_ENCOUNTER ||
            !game_validate(&game, error, error_size) ||
            game_save_encode(&game, final) != GAME_SAVE_BYTES)
            return performance_fail(
                error, error_size,
                "fixed-step render-rate workload diverged");
        if (rate_index == 0)
            (void)memcpy(reference, final, sizeof reference);
        else if (memcmp(reference, final, sizeof reference) != 0)
            return performance_fail(
                error, error_size,
                "supported render rates changed ATB state");
        performance_store_word(
            state_hashes + (size_t)rate_index * 4u,
            kilixstate_crc32(final, sizeof final));
    }
    if (frame_offset != sizeof frame_hashes)
        return performance_fail(
            error, error_size, "render-rate frame count diverged");
    *frame_digest = kilixstate_crc32(
        frame_hashes, sizeof frame_hashes);
    *state_digest = kilixstate_crc32(
        state_hashes, sizeof state_hashes);
    return true;
}

bool game_performance_selftest(
    const char *asset_root, game_performance_result *result,
    char *error, size_t error_size)
{
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    game_performance_result measured = {0};
    game_state battle;
    game_state event;
    game_state world;
    uint8_t report[GAME_PERFORMANCE_REPORT_BYTES] = {0};
    size_t report_offset = 0u;
    size_t loaded_resources;
    uint32_t world_hash;
    uint32_t battle_hash;
    uint32_t event_hash;
    uint32_t cinematic_digest;
    uint32_t frame_digest;
    uint32_t state_digest;
    int64_t started;
    int64_t phase_started;
    bool complete = false;
    if (result) *result = (game_performance_result){0};
    if (error && error_size > 0u) error[0] = '\0';
    if (!result)
        return performance_fail(
            error, error_size, "performance result is absent");
    started = performance_now_ns();
    phase_started = started;
    if (started < 0 ||
        !game_graphics_init(
            &graphics,
            asset_root && asset_root[0] != '\0' ? asset_root : ".") ||
        !ki_td_soft_renderer_init(
            &renderer, GAME_PERFORMANCE_LOW_WIDTH,
            GAME_PERFORMANCE_LOW_HEIGHT) ||
        !performance_elapsed(phase_started, &measured.initialization_ns))
        goto finished;
    if (measured.initialization_ns > GAME_PERFORMANCE_INIT_BUDGET_NS) {
        (void)performance_budget_fail(
            error, error_size, "graphics initialization",
            measured.initialization_ns, GAME_PERFORMANCE_INIT_BUDGET_NS);
        goto finished;
    }
    loaded_resources = game_graphics_loaded_count(&graphics);
    measured.graphics_bytes = game_graphics_runtime_bytes(&graphics);
    if (loaded_resources !=
            (size_t)GAME_GRAPHICS_RESIDENT_ATLAS_COUNT ||
        measured.graphics_bytes == 0u ||
        measured.graphics_bytes >
            GAME_PERFORMANCE_GRAPHICS_BUDGET_BYTES ||
        renderer.rgba_size !=
            (size_t)GAME_PERFORMANCE_LOW_WIDTH *
            (size_t)GAME_PERFORMANCE_LOW_HEIGHT * 4u) {
        (void)performance_fail(
            error, error_size, "graphics resource budget diverged");
        goto finished;
    }

    phase_started = performance_now_ns();
    if (!game_prepare_performance_battle(
            &battle, error, error_size) ||
        !performance_elapsed(phase_started, &measured.effect_ns))
        goto finished;
    if (measured.effect_ns > GAME_PERFORMANCE_FRAME_BUDGET_NS) {
        (void)performance_budget_fail(
            error, error_size, "maximum-effect", measured.effect_ns,
            GAME_PERFORMANCE_FRAME_BUDGET_NS);
        goto finished;
    }

    if (!performance_prepare_world(&world, error, error_size) ||
        !performance_render(
            &renderer, &world, &graphics, &measured, &world_hash,
            error, error_size) ||
        !performance_render_cinematics(
            &renderer, &graphics, &measured, &cinematic_digest,
            error, error_size) ||
        !performance_render_rates(
            &renderer, &graphics, &measured, &frame_digest,
            &state_digest, error, error_size))
        goto finished;

    if (!ki_td_soft_renderer_resize(
            &renderer, GAME_PERFORMANCE_STANDARD_WIDTH,
            GAME_PERFORMANCE_STANDARD_HEIGHT) ||
        renderer.rgba_size !=
            (size_t)GAME_PERFORMANCE_STANDARD_WIDTH *
            (size_t)GAME_PERFORMANCE_STANDARD_HEIGHT * 4u)
        goto finished;
    performance_add_battle_visuals(&battle);
    if (!performance_render(
            &renderer, &battle, &graphics, &measured, &battle_hash,
            error, error_size) ||
        !performance_prepare_event(&event, error, error_size) ||
        !performance_render(
            &renderer, &event, &graphics, &measured, &event_hash,
            error, error_size))
        goto finished;

    measured.frames = GAME_PERFORMANCE_FRAME_COUNT;
    measured.scenes =
        (uint32_t)game_cinematic_count() + UINT32_C(3);
    if (measured.scenes != GAME_PERFORMANCE_SCENE_COUNT ||
        !performance_elapsed(started, &measured.total_ns))
        goto finished;
    if (measured.total_ns > GAME_PERFORMANCE_TOTAL_BUDGET_NS) {
        (void)performance_budget_fail(
            error, error_size, "total", measured.total_ns,
            GAME_PERFORMANCE_TOTAL_BUDGET_NS);
        goto finished;
    }

    measured.graphics_bytes = game_graphics_peak_bytes(&graphics);
    if (measured.graphics_bytes > GAME_PERFORMANCE_GRAPHICS_BUDGET_BYTES) {
        (void)performance_fail(
            error, error_size, "scene residency exceeded graphics budget");
        goto finished;
    }

#define APPEND_PERFORMANCE_WORD(value) \
    performance_append_word( \
        report, sizeof report, &report_offset, (uint32_t)(value))
    if (!APPEND_PERFORMANCE_WORD(UINT32_C(0x50455246)) ||
        !APPEND_PERFORMANCE_WORD(1u) ||
        !APPEND_PERFORMANCE_WORD(GAME_PERFORMANCE_LOW_WIDTH) ||
        !APPEND_PERFORMANCE_WORD(GAME_PERFORMANCE_LOW_HEIGHT) ||
        !APPEND_PERFORMANCE_WORD(GAME_PERFORMANCE_STANDARD_WIDTH) ||
        !APPEND_PERFORMANCE_WORD(GAME_PERFORMANCE_STANDARD_HEIGHT) ||
        !APPEND_PERFORMANCE_WORD(FANTASY_PARTY_COUNT) ||
        !APPEND_PERFORMANCE_WORD(FANTASY_ENEMY_COUNT) ||
        !APPEND_PERFORMANCE_WORD(
            FANTASY_PARTY_COUNT + FANTASY_ENEMY_COUNT) ||
        !APPEND_PERFORMANCE_WORD(FANTASY_EFFECT_BUDGET) ||
        !APPEND_PERFORMANCE_WORD(FANTASY_BATTLE_LOG_CAPACITY) ||
        !APPEND_PERFORMANCE_WORD(FANTASY_EVENT_ACTOR_COUNT) ||
        !APPEND_PERFORMANCE_WORD(
            sizeof PERFORMANCE_RENDER_RATES /
            sizeof PERFORMANCE_RENDER_RATES[0]) ||
        !APPEND_PERFORMANCE_WORD(PERFORMANCE_RENDER_RATES[0]) ||
        !APPEND_PERFORMANCE_WORD(PERFORMANCE_RENDER_RATES[1]) ||
        !APPEND_PERFORMANCE_WORD(PERFORMANCE_RENDER_RATES[2]) ||
        !APPEND_PERFORMANCE_WORD(PERFORMANCE_RENDER_RATES[3]) ||
        !APPEND_PERFORMANCE_WORD(GAME_PERFORMANCE_SCHEDULE_TICKS) ||
        !APPEND_PERFORMANCE_WORD(GAME_PERFORMANCE_FRAME_COUNT) ||
        !APPEND_PERFORMANCE_WORD(game_cinematic_count()) ||
        !APPEND_PERFORMANCE_WORD(loaded_resources) ||
        measured.graphics_bytes > UINT32_MAX ||
        !APPEND_PERFORMANCE_WORD(measured.graphics_bytes) ||
        !APPEND_PERFORMANCE_WORD(
            GAME_PERFORMANCE_GRAPHICS_BUDGET_BYTES) ||
        !APPEND_PERFORMANCE_WORD(
            GAME_PERFORMANCE_LOW_WIDTH *
            GAME_PERFORMANCE_LOW_HEIGHT * 4) ||
        !APPEND_PERFORMANCE_WORD(
            GAME_PERFORMANCE_STANDARD_WIDTH *
            GAME_PERFORMANCE_STANDARD_HEIGHT * 4) ||
        !APPEND_PERFORMANCE_WORD(world_hash) ||
        !APPEND_PERFORMANCE_WORD(battle_hash) ||
        !APPEND_PERFORMANCE_WORD(event_hash) ||
        !APPEND_PERFORMANCE_WORD(cinematic_digest) ||
        !APPEND_PERFORMANCE_WORD(frame_digest) ||
        !APPEND_PERFORMANCE_WORD(state_digest) ||
        !APPEND_PERFORMANCE_WORD(UINT32_C(0xff)) ||
        report_offset != sizeof report) {
        (void)performance_fail(
            error, error_size, "performance report length diverged");
        goto finished;
    }
#undef APPEND_PERFORMANCE_WORD
    measured.hash = kilixstate_crc32(report, sizeof report);
    complete = true;

finished:
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    if (!complete) {
        if (error && error_size > 0u && error[0] == '\0')
            (void)performance_fail(
                error, error_size, "performance audit failed");
        return false;
    }
    if (error && error_size > 0u) error[0] = '\0';
    *result = measured;
    return true;
}
