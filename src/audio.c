#include "game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define GAME_AUDIO_STATE_FADE_SECONDS 0.20f
#define GAME_AUDIO_VICTORY_SECONDS 1.25f
#define GAME_AUDIO_TRANSFORMATION_SECONDS 1.50f

static const kilix_game_music_scene_spec GAME_MUSIC_SCENES[
    GAME_MUSIC_TRACK_COUNT] = {
    {GAME_MUSIC_CRYSTAL_ROAD, GAME_AUDIO_CUE_COUNT + GAME_MUSIC_CRYSTAL_ROAD,
     0u, 0.54f, true},
    {GAME_MUSIC_LUMEN_HEARTH, GAME_AUDIO_CUE_COUNT + GAME_MUSIC_LUMEN_HEARTH,
     0u, 0.50f, true},
    {GAME_MUSIC_ROOTGLASS_DEPTHS,
     GAME_AUDIO_CUE_COUNT + GAME_MUSIC_ROOTGLASS_DEPTHS,
     0u, 0.52f, true},
    {GAME_MUSIC_SKY_LEDGER, GAME_AUDIO_CUE_COUNT + GAME_MUSIC_SKY_LEDGER,
     0u, 0.50f, true},
    {GAME_MUSIC_CROWN_CRATER, GAME_AUDIO_CUE_COUNT + GAME_MUSIC_CROWN_CRATER,
     0u, 0.56f, true},
    {GAME_MUSIC_LANTERN_CURRENT,
     GAME_AUDIO_CUE_COUNT + GAME_MUSIC_LANTERN_CURRENT,
     0u, 0.52f, true},
    {GAME_MUSIC_OVERPRINT, GAME_AUDIO_CUE_COUNT + GAME_MUSIC_OVERPRINT,
     0u, 0.54f, true},
    {GAME_MUSIC_MANYROAD, GAME_AUDIO_CUE_COUNT + GAME_MUSIC_MANYROAD,
     0u, 0.54f, true}
};

static const float GAME_AUDIO_MUSIC_TARGETS[GAME_AUDIO_STATE_COUNT] = {
    1.00f, 1.00f, 1.00f, 1.00f, 1.00f,
    1.00f, 0.30f, 0.55f, 0.75f, 0.65f
};

static const float GAME_AUDIO_SFX_TARGETS[GAME_AUDIO_STATE_COUNT] = {
    1.00f, 1.00f, 1.00f, 1.00f, 1.00f,
    1.00f, 1.00f, 0.85f, 0.80f, 0.75f
};

static const float GAME_AUDIO_AMBIENCE_TARGETS[GAME_AUDIO_STATE_COUNT] = {
    1.00f, 0.90f, 0.85f, 1.00f, 0.35f,
    0.25f, 0.20f, 0.60f, 0.80f, 0.75f
};

static kilix_game_audio_bus cue_bus(game_audio_cue cue)
{
    return cue == GAME_AUDIO_CONFIRM || cue == GAME_AUDIO_MENU ||
           cue == GAME_AUDIO_ERROR
        ? KILIX_GAME_AUDIO_BUS_UI
        : KILIX_GAME_AUDIO_BUS_SFX;
}

static float user_audio_gain(
    const game_state *game, game_setting setting)
{
    int attenuation = game_setting_value(game, setting);
    if (attenuation < 0) attenuation = 0;
    if (attenuation > GAME_SETTING_AUDIO_LEVEL_MAX)
        attenuation = GAME_SETTING_AUDIO_LEVEL_MAX;
    return (float)(
        GAME_SETTING_AUDIO_LEVEL_MAX - attenuation) /
        (float)GAME_SETTING_AUDIO_LEVEL_MAX;
}

static uint32_t user_audio_signature(const game_state *game)
{
    return (uint32_t)game_setting_value(
               game, GAME_SETTING_MUSIC_VOLUME) |
           (uint32_t)game_setting_value(
               game, GAME_SETTING_EFFECTS_VOLUME) << 8u |
           (uint32_t)game_setting_value(
               game, GAME_SETTING_AMBIENCE_VOLUME) << 16u;
}

static void reset_semantic_audio_state(game_audio *audio)
{
    if (!audio) return;
    audio->state = GAME_AUDIO_STATE_COUNT;
    audio->world_music = -1;
    audio->base_music = -1;
    audio->observed_world = -1;
    audio->observed_settings = UINT32_MAX;
    audio->transient_seconds = 0.0f;
}

bool game_audio_init(game_audio *audio, bool live)
{
    kilix_game_audio_cue_spec cues[GAME_AUDIO_BANK_COUNT];
    kilix_game_audio_options options;
    char error[160];
    uint32_t cue;
    bool initialized;

    if (!audio) return false;
    (void)memset(audio, 0, sizeof *audio);
    reset_semantic_audio_state(audio);
    for (cue = 0u; cue < GAME_AUDIO_CUE_COUNT; ++cue) {
        cues[cue] = (kilix_game_audio_cue_spec){
            cue, 0u, GAME_PROFILE.audio_paths[cue], 1.0f, 1.0f, false
        };
    }
    for (cue = 0u; cue < GAME_MUSIC_TRACK_COUNT; ++cue) {
        uint32_t bank_cue = GAME_AUDIO_CUE_COUNT + cue;
        cues[bank_cue] = (kilix_game_audio_cue_spec){
            bank_cue, 0u, GAME_PROFILE.music_paths[cue],
            1.0f, 1.0f, false
        };
    }
    kilix_game_audio_options_init(&options);
    options.cue_count = GAME_AUDIO_BANK_COUNT;
    options.random_seed = UINT32_C(0xa710);
    options.cues = cues;
    options.cue_spec_count = GAME_AUDIO_BANK_COUNT;
    options.scenes = GAME_MUSIC_SCENES;
    options.scene_count = GAME_MUSIC_TRACK_COUNT;
    options.mixer.offline = !live;
    options.require_mixer = !live;
    initialized = kilix_game_audio_init(
        &audio->runtime, &options, error, sizeof error);
    if (!initialized) reset_semantic_audio_state(audio);
    return initialized;
}

void game_audio_play(game_audio *audio, game_audio_cue cue)
{
    if (!audio || cue < GAME_AUDIO_CONFIRM ||
        (uint32_t)cue >= GAME_AUDIO_CUE_COUNT)
        return;
    (void)kilix_game_audio_play(&audio->runtime, (uint32_t)cue,
                                cue_bus(cue), 1.0f, 1.0f);
}

static bool audio_zone_kind_is_town(const char *kind)
{
    return kind &&
           (strstr(kind, "town") != NULL ||
            strcmp(kind, "capital") == 0 ||
            strcmp(kind, "orchard-sanctuary") == 0);
}

static bool audio_zone_kind_is_dungeon(const char *kind)
{
    return kind &&
           (strstr(kind, "dungeon") != NULL ||
            strcmp(kind, "interior") == 0);
}

static game_audio_state audio_base_state(const game_state *game)
{
    const char *kind;
    int music;
    if (!game) return GAME_AUDIO_STATE_FIELD;
    if (
        game->input_system_open != GAME_INPUT_OVERLAY_NONE ||
        game->mode == GAME_MODE_SHOP ||
        game->mode == GAME_MODE_MENU ||
        game->mode == GAME_MODE_CHRONICLE ||
        game->mode == GAME_MODE_FORMATION ||
        game->mode == GAME_MODE_PROTECTED_LEDGER ||
        game->mode == GAME_MODE_INVENTORY
    )
        return GAME_AUDIO_STATE_UI;
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game->boss_phase > 0 ?
               GAME_AUDIO_STATE_BOSS : GAME_AUDIO_STATE_BATTLE;
    if (
        game->mode == GAME_MODE_DIALOGUE ||
        game->mode == GAME_MODE_CINEMATIC ||
        game->mode == GAME_MODE_EVENT ||
        game->mode == GAME_MODE_CHOICE
    )
        return GAME_AUDIO_STATE_EVENT;
    if (game->vehicle_mode > 0)
        return GAME_AUDIO_STATE_VEHICLE;
    kind = game_zone_kind(game);
    if (audio_zone_kind_is_town(kind))
        return GAME_AUDIO_STATE_TOWN;
    if (audio_zone_kind_is_dungeon(kind))
        return GAME_AUDIO_STATE_DUNGEON;
    if (kind && strcmp(kind, "minor-interior") == 0) {
        music = game_world_music(game);
        if (music == GAME_MUSIC_LUMEN_HEARTH)
            return GAME_AUDIO_STATE_TOWN;
        if (
            music == GAME_MUSIC_ROOTGLASS_DEPTHS ||
            music == GAME_MUSIC_CROWN_CRATER
        )
            return GAME_AUDIO_STATE_DUNGEON;
    }
    return GAME_AUDIO_STATE_FIELD;
}

static int audio_music_for_state(
    const game_state *game, game_audio_state state, int base_music)
{
    if (state == GAME_AUDIO_STATE_BATTLE ||
        state == GAME_AUDIO_STATE_BOSS)
        return GAME_MUSIC_CROWN_CRATER;
    if (state == GAME_AUDIO_STATE_VEHICLE)
        return game && game->vehicle_mode == 4 ?
               GAME_MUSIC_SKY_LEDGER : GAME_MUSIC_LANTERN_CURRENT;
    if (
        state == GAME_AUDIO_STATE_UI &&
        game && game->mode == GAME_MODE_ENCOUNTER
    )
        return GAME_MUSIC_CROWN_CRATER;
    return base_music;
}

static bool apply_audio_state(
    game_audio *audio, const game_state *game, game_audio_state state)
{
    int music;
    uint32_t settings;
    float music_gain;
    float effects_gain;
    float ambience_gain;
    if (
        !audio || !game ||
        state < GAME_AUDIO_STATE_FIELD ||
        state >= GAME_AUDIO_STATE_COUNT
    )
        return false;
    music = audio_music_for_state(game, state, audio->base_music);
    settings = user_audio_signature(game);
    music_gain = user_audio_gain(game, GAME_SETTING_MUSIC_VOLUME);
    effects_gain = user_audio_gain(game, GAME_SETTING_EFFECTS_VOLUME);
    ambience_gain =
        user_audio_gain(game, GAME_SETTING_AMBIENCE_VOLUME);
    if (music < 0 || music >= (int)GAME_MUSIC_TRACK_COUNT)
        return false;
    if (
        (audio->world_music != music ||
         audio->runtime.current_music == NULL) &&
        !kilix_game_audio_set_scene(&audio->runtime, (uint32_t)music)
    )
        return false;
    if (audio->state != state ||
        audio->observed_settings != settings) {
        kilix_game_audio_fade_bus(
            &audio->runtime, KILIX_GAME_AUDIO_BUS_MUSIC,
            GAME_AUDIO_MUSIC_TARGETS[state] * music_gain,
            GAME_AUDIO_STATE_FADE_SECONDS);
        kilix_game_audio_fade_bus(
            &audio->runtime, KILIX_GAME_AUDIO_BUS_SFX,
            GAME_AUDIO_SFX_TARGETS[state] * effects_gain,
            GAME_AUDIO_STATE_FADE_SECONDS);
        kilix_game_audio_fade_bus(
            &audio->runtime, KILIX_GAME_AUDIO_BUS_AMBIENCE,
            GAME_AUDIO_AMBIENCE_TARGETS[state] * ambience_gain,
            GAME_AUDIO_STATE_FADE_SECONDS);
        kilix_game_audio_fade_bus(
            &audio->runtime, KILIX_GAME_AUDIO_BUS_UI,
            effects_gain,
            GAME_AUDIO_STATE_FADE_SECONDS);
    }
    audio->state = state;
    audio->world_music = music;
    audio->observed_settings = settings;
    return true;
}

bool game_audio_sync_state(game_audio *audio, const game_state *game)
{
    int world;
    int previous_world;
    if (!audio || !game) return false;
    audio->base_music = game_world_music(game);
    if (
        audio->base_music < 0 ||
        audio->base_music >= (int)GAME_MUSIC_TRACK_COUNT
    )
        return false;
    world = (int)game->world_state;
    previous_world = audio->observed_world;
    audio->observed_world = world;
    if (previous_world >= 0 && previous_world != world) {
        audio->transient_seconds =
            GAME_AUDIO_TRANSFORMATION_SECONDS;
        return apply_audio_state(
            audio, game, GAME_AUDIO_STATE_TRANSFORMATION);
    }
    if (audio->transient_seconds > 0.0f)
        return audio->state >= GAME_AUDIO_STATE_FIELD &&
               audio->state < GAME_AUDIO_STATE_COUNT &&
               apply_audio_state(audio, game, audio->state);
    return apply_audio_state(audio, game, audio_base_state(game));
}

bool game_audio_sync_world(game_audio *audio, const game_state *game)
{
    return game_audio_sync_state(audio, game);
}

void game_audio_notify_event(
    game_audio *audio, const game_state *game, game_event event)
{
    int cue;
    if (!audio) return;
    cue = game_audio_cue_for_event(game, event);
    if (cue >= 0 && cue < (int)GAME_AUDIO_CUE_COUNT)
        game_audio_play(audio, (game_audio_cue)cue);
    if (event == GAME_EVENT_VICTORY && game) {
        if (
            audio->world_music >= 0 &&
            audio->world_music < (int)GAME_MUSIC_TRACK_COUNT
        )
            audio->base_music = audio->world_music;
        else
            audio->base_music = game_world_music(game);
        audio->transient_seconds = GAME_AUDIO_VICTORY_SECONDS;
        (void)apply_audio_state(
            audio, game, GAME_AUDIO_STATE_VICTORY);
    } else if (event == GAME_EVENT_DEFEAT) {
        kilix_game_audio_fade_bus(
            &audio->runtime, KILIX_GAME_AUDIO_BUS_MUSIC,
            0.20f *
            user_audio_gain(game, GAME_SETTING_MUSIC_VOLUME),
            GAME_AUDIO_STATE_FADE_SECONDS);
    }
}

void game_audio_update(game_audio *audio, float seconds)
{
    if (!audio) return;
    kilix_game_audio_update(&audio->runtime, seconds);
    if (
        isfinite(seconds) && seconds > 0.0f &&
        audio->transient_seconds > 0.0f
    ) {
        audio->transient_seconds -= seconds;
        if (audio->transient_seconds < 0.0f)
            audio->transient_seconds = 0.0f;
    }
}

void game_audio_shutdown(game_audio *audio)
{
    if (!audio) return;
    kilix_game_audio_shutdown(&audio->runtime);
    (void)memset(audio, 0, sizeof *audio);
}

bool game_audio_selftest(void)
{
    static const int16_t impulse[] = {
        12000, 7000, 2000, -3000, -5000, -2500, 0, 0
    };
    const pcmmix_sample sample = {
        impulse, sizeof impulse / sizeof impulse[0]
    };
    kilix_game_audio_options options;
    game_audio audio;
    char error[160];
    int16_t output[64];
    bool nonzero = false;
    size_t index;
    uint32_t scene;
    game_state game;

    (void)memset(&audio, 0, sizeof audio);
    reset_semantic_audio_state(&audio);
    kilix_game_audio_options_init(&options);
    options.cue_count = GAME_AUDIO_BANK_COUNT;
    options.scenes = GAME_MUSIC_SCENES;
    options.scene_count = GAME_MUSIC_TRACK_COUNT;
    options.mixer.offline = true;
    options.require_mixer = true;
    if (!kilix_game_audio_init(&audio.runtime, &options,
                               error, sizeof error))
        return false;
    if (!pcmmix_bank_set_borrowed(&audio.runtime.bank,
                                  GAME_AUDIO_CONFIRM, 0u,
                                  &sample, 1.0f, 1.0f)) {
        game_audio_shutdown(&audio);
        return false;
    }
    for (scene = 0u; scene < GAME_MUSIC_TRACK_COUNT; ++scene)
        if (!pcmmix_bank_set_borrowed(
                &audio.runtime.bank,
                GAME_AUDIO_CUE_COUNT + scene, 0u,
                &sample, 1.0f, 1.0f)) {
            game_audio_shutdown(&audio);
            return false;
        }
    if (kilix_game_audio_play(&audio.runtime, GAME_AUDIO_CONFIRM,
                              KILIX_GAME_AUDIO_BUS_UI,
                              1.0f, 1.0f) <= 0) {
        game_audio_shutdown(&audio);
        return false;
    }
    for (scene = 0u; scene < GAME_MUSIC_TRACK_COUNT; ++scene)
        if (!kilix_game_audio_set_scene(&audio.runtime, scene) ||
            audio.runtime.current_scene != scene) {
            game_audio_shutdown(&audio);
            return false;
        }
    game_init(&game);
    if (!game_audio_sync_world(&audio, &game) ||
        audio.world_music != GAME_MUSIC_CRYSTAL_ROAD ||
        !game_set_world_state(
            &game, FANTASY_WORLD_OVERPRINT, 0, 2, 2) ||
        !game_audio_sync_world(&audio, &game) ||
        audio.world_music != GAME_MUSIC_OVERPRINT ||
        !game_set_world_state(
            &game, FANTASY_WORLD_MANYROAD, 0, 2, 2) ||
        !game_audio_sync_world(&audio, &game) ||
        audio.world_music != GAME_MUSIC_MANYROAD) {
        game_audio_shutdown(&audio);
        return false;
    }
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.runtime.mixer, output,
                     sizeof output / sizeof output[0]);
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    game_audio_shutdown(&audio);
    return nonzero;
}

static bool audio_state_fail(
    char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static bool init_audio_state_fixture(
    game_audio *audio, const pcmmix_sample *sample,
    char *error, size_t error_size)
{
    kilix_game_audio_options options;
    uint32_t cue;
    if (!audio || !sample)
        return audio_state_fail(
            error, error_size, "audio-state fixture is absent");
    (void)memset(audio, 0, sizeof *audio);
    reset_semantic_audio_state(audio);
    kilix_game_audio_options_init(&options);
    options.cue_count = GAME_AUDIO_BANK_COUNT;
    options.scenes = GAME_MUSIC_SCENES;
    options.scene_count = GAME_MUSIC_TRACK_COUNT;
    options.mixer.offline = true;
    options.require_mixer = true;
    if (!kilix_game_audio_init(
            &audio->runtime, &options, error, error_size))
        return false;
    for (cue = 0u; cue < GAME_AUDIO_BANK_COUNT; ++cue)
        if (!pcmmix_bank_set_borrowed(
                &audio->runtime.bank, cue, 0u,
                sample, 1.0f, 1.0f)) {
            game_audio_shutdown(audio);
            return audio_state_fail(
                error, error_size,
                "audio-state sample bank is incomplete");
        }
    for (cue = 0u; cue < GAME_MUSIC_TRACK_COUNT; ++cue)
        if (!GAME_MUSIC_SCENES[cue].loop) {
            game_audio_shutdown(audio);
            return audio_state_fail(
                error, error_size,
                "audio-state music scene does not loop");
        }
    return true;
}

static uint32_t audio_state_vector(const game_audio *audio)
{
    uint32_t music_target;
    uint32_t sfx_target;
    if (
        !audio ||
        audio->state < GAME_AUDIO_STATE_FIELD ||
        audio->state >= GAME_AUDIO_STATE_COUNT
    )
        return 0u;
    music_target = (uint32_t)(
        audio->runtime.buses[KILIX_GAME_AUDIO_BUS_MUSIC].target *
        100.0f + 0.5f);
    sfx_target = (uint32_t)(
        audio->runtime.buses[KILIX_GAME_AUDIO_BUS_SFX].target *
        100.0f + 0.5f);
    return (uint32_t)audio->state |
           ((uint32_t)audio->world_music << 8u) |
           (music_target << 16u) |
           (sfx_target << 24u);
}

static bool capture_audio_state(
    const game_audio *audio, game_audio_state expected_state,
    int expected_music, uint32_t vectors[GAME_AUDIO_STATE_COUNT],
    uint32_t *coverage, uint32_t *music_coverage,
    uint32_t *transition_digest, char *error, size_t error_size)
{
    uint32_t vector;
    if (
        !audio || !vectors || !coverage || !music_coverage ||
        !transition_digest ||
        audio->state != expected_state ||
        audio->world_music != expected_music ||
        audio->runtime.current_scene != (uint32_t)expected_music ||
        audio->runtime.buses[KILIX_GAME_AUDIO_BUS_MUSIC].target !=
            GAME_AUDIO_MUSIC_TARGETS[expected_state] ||
        audio->runtime.buses[KILIX_GAME_AUDIO_BUS_SFX].target !=
            GAME_AUDIO_SFX_TARGETS[expected_state] ||
        audio->runtime.buses[KILIX_GAME_AUDIO_BUS_AMBIENCE].target !=
            GAME_AUDIO_AMBIENCE_TARGETS[expected_state]
    )
        return audio_state_fail(
            error, error_size,
            "audio-state routing or bus target differs");
    vector = audio_state_vector(audio);
    vectors[expected_state] = vector;
    *coverage |= UINT32_C(1) << (unsigned int)expected_state;
    *music_coverage |= UINT32_C(1) << (unsigned int)expected_music;
    *transition_digest =
        (*transition_digest ^ vector) * UINT32_C(16777619);
    return true;
}

static void write_audio_state_report(
    uint8_t report[64], size_t *offset, uint32_t value)
{
    if (!report || !offset || *offset + 4u > 64u) return;
    report[*offset] = (uint8_t)value;
    report[*offset + 1u] = (uint8_t)(value >> 8u);
    report[*offset + 2u] = (uint8_t)(value >> 16u);
    report[*offset + 3u] = (uint8_t)(value >> 24u);
    *offset += 4u;
}

bool game_audio_state_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    static const int16_t impulse[] = {
        12000, 7000, 2000, -3000, -5000, -2500, 0, 0
    };
    const pcmmix_sample sample = {
        impulse, sizeof impulse / sizeof impulse[0]
    };
    uint8_t report[64] = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    uint32_t vectors[GAME_AUDIO_STATE_COUNT] = {0u};
    uint32_t coverage = 0u;
    uint32_t music_coverage = 0u;
    uint32_t transition_digest = UINT32_C(2166136261);
    size_t offset = 0u;
    game_audio audio;
    game_state game;
    game_state restored;
    float faded_gain;
    int state;

    if (error && error_size > 0u) error[0] = '\0';
    if (!init_audio_state_fixture(
            &audio, &sample, error, error_size))
        return false;

    game_init(&game);
    if (
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_FIELD,
            GAME_MUSIC_CRYSTAL_ROAD, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    if (
        !game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 1, 2, 2) ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_TOWN,
            GAME_MUSIC_LUMEN_HEARTH, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    if (
        !game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 2, 1, 1) ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_DUNGEON,
            GAME_MUSIC_ROOTGLASS_DEPTHS, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    game_init(&game);
    game.vehicle_unlocked |= UINT32_C(1);
    game.vehicle_zone[0] = game.zone;
    game.vehicle_x[0] = game.player_x;
    game.vehicle_y[0] = game.player_y;
    if (
        game_vehicle_action(&game) != GAME_EVENT_QUEST ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_VEHICLE,
            GAME_MUSIC_LANTERN_CURRENT, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    game_init(&game);
    if (
        game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_BATTLE,
            GAME_MUSIC_CROWN_CRATER, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    game_init(&game);
    if (
        !game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 6, 8, 4) ||
        game_begin_encounter_id(&game, 160) != GAME_EVENT_ENCOUNTER ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_BOSS,
            GAME_MUSIC_CROWN_CRATER, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    game_audio_notify_event(&audio, &game, GAME_EVENT_VICTORY);
    if (
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_VICTORY,
            GAME_MUSIC_CROWN_CRATER, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size) ||
        audio.transient_seconds != GAME_AUDIO_VICTORY_SECONDS
    )
        goto fail;
    game_audio_update(&audio, 2.0f);

    game_init(&game);
    if (
        !game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 0, 3, 2) ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_DIALOGUE ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_EVENT,
            GAME_MUSIC_CRYSTAL_ROAD, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    game_init(&game);
    if (
        game_open_system_menu(&game) != GAME_EVENT_MENU ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_UI,
            GAME_MUSIC_CRYSTAL_ROAD, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size)
    )
        goto fail;

    kilix_game_audio_set_bus(
        &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC, 1.0f);
    game_init(&game);
    if (
        !game_audio_sync_state(&audio, &game) ||
        !game_set_world_state(
            &game, FANTASY_WORLD_OVERPRINT, 0, 2, 2) ||
        !game_audio_sync_state(&audio, &game) ||
        !capture_audio_state(
            &audio, GAME_AUDIO_STATE_TRANSFORMATION,
            GAME_MUSIC_OVERPRINT, vectors, &coverage,
            &music_coverage, &transition_digest, error, error_size) ||
        audio.transient_seconds != GAME_AUDIO_TRANSFORMATION_SECONDS
    )
        goto fail;
    game_audio_update(&audio, 0.10f);
    faded_gain = kilix_game_audio_bus_gain(
        &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC);
    if (!(faded_gain < 1.0f && faded_gain >
          GAME_AUDIO_MUSIC_TARGETS[GAME_AUDIO_STATE_TRANSFORMATION]))
        goto fail;
    game_audio_update(&audio, 0.10f);
    if (
        kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC) !=
        GAME_AUDIO_MUSIC_TARGETS[GAME_AUDIO_STATE_TRANSFORMATION]
    )
        goto fail;

    game_init(&game);
    if (
        !game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 6, 8, 4) ||
        game_begin_encounter_id(&game, 160) != GAME_EVENT_ENCOUNTER ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload)
    )
        goto fail;
    game_audio_shutdown(&audio);
    if (
        !init_audio_state_fixture(
            &audio, &sample, error, error_size) ||
        !game_audio_sync_state(&audio, &restored) ||
        audio.state != GAME_AUDIO_STATE_BOSS ||
        audio.world_music != GAME_MUSIC_CROWN_CRATER
    )
        goto fail;

    if (
        coverage !=
            (UINT32_C(1) << GAME_AUDIO_STATE_COUNT) - UINT32_C(1) ||
        music_coverage != UINT32_C(0x77)
    )
        goto fail;

    write_audio_state_report(
        report, &offset, UINT32_C(0x41554453));
    write_audio_state_report(
        report, &offset,
        (uint32_t)GAME_AUDIO_STATE_COUNT |
        ((uint32_t)GAME_MUSIC_TRACK_COUNT << 16u));
    write_audio_state_report(report, &offset, coverage);
    write_audio_state_report(report, &offset, music_coverage);
    write_audio_state_report(report, &offset, transition_digest);
    write_audio_state_report(
        report, &offset,
        (uint32_t)restored.mode |
        ((uint32_t)audio.state << 8u) |
        ((uint32_t)audio.world_music << 16u));
    for (state = 0; state < GAME_AUDIO_STATE_COUNT; ++state)
        write_audio_state_report(
            report, &offset, vectors[state]);
    if (offset != sizeof report)
        goto fail;
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    game_audio_shutdown(&audio);
    if (error && error_size > 0u) error[0] = '\0';
    return true;

fail:
    game_audio_shutdown(&audio);
    if (error && error_size > 0u && error[0] != '\0')
        return false;
    return audio_state_fail(
        error, error_size, "audio-state transition trace differs");
}

bool game_audio_assets_selftest(size_t *loaded_cues)
{
    game_audio audio;
    int16_t output[8192];
    size_t index;
    uint32_t cue;
    uint32_t scene;
    bool nonzero = false;

    if (loaded_cues) *loaded_cues = 0u;
    if (!game_audio_init(&audio, false)) return false;
    if (audio.runtime.loaded_cues == 0u) {
        game_audio_shutdown(&audio);
        return true;
    }
    if (audio.runtime.loaded_cues != GAME_AUDIO_BANK_COUNT) {
        game_audio_shutdown(&audio);
        return false;
    }
    for (cue = 0u; cue < GAME_AUDIO_CUE_COUNT; ++cue)
        game_audio_play(&audio, (game_audio_cue)cue);
    for (scene = 0u; scene < GAME_MUSIC_TRACK_COUNT; ++scene)
        if (!kilix_game_audio_set_scene(&audio.runtime, scene)) {
            game_audio_shutdown(&audio);
            return false;
        }
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.runtime.mixer, output,
                     sizeof output / sizeof output[0]);
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    if (loaded_cues) *loaded_cues = audio.runtime.loaded_cues;
    game_audio_shutdown(&audio);
    return nonzero;
}
