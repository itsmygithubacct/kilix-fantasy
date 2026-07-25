#include "game.h"

#include <string.h>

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

static kilix_game_audio_bus cue_bus(game_audio_cue cue)
{
    return cue == GAME_AUDIO_CONFIRM || cue == GAME_AUDIO_MENU ||
           cue == GAME_AUDIO_ERROR
        ? KILIX_GAME_AUDIO_BUS_UI
        : KILIX_GAME_AUDIO_BUS_SFX;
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
    audio->world_music = -1;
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
    if (!initialized) audio->world_music = -1;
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

bool game_audio_sync_world(game_audio *audio, const game_state *game)
{
    int music;
    if (!audio || !game) return false;
    music = game_world_music(game);
    if (music < 0 || music >= (int)GAME_MUSIC_TRACK_COUNT)
        return false;
    if (audio->world_music == music &&
        audio->runtime.current_music != NULL)
        return true;
    if (!kilix_game_audio_set_scene(
            &audio->runtime, (uint32_t)music))
        return false;
    audio->world_music = music;
    return true;
}

void game_audio_update(game_audio *audio, float seconds)
{
    if (audio) kilix_game_audio_update(&audio->runtime, seconds);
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
    audio.world_music = -1;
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
