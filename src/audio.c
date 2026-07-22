#include "game.h"

#include <string.h>
#include <unistd.h>

static void load_optional_cues(game_audio *audio)
{
    uint32_t cue;
    for (cue = 0u; cue < GAME_AUDIO_CUE_COUNT; ++cue) {
        const char *path = GAME_PROFILE.audio_paths[cue];
        char error[160];
        if (path && access(path, R_OK) == 0)
            (void)pcmmix_bank_load_wav(&audio->bank, cue, 0u, path,
                                       1.0f, 1.0f, error, sizeof error);
    }
}

bool game_audio_init(game_audio *audio, bool live)
{
    pcmmix_options options;
    if (!audio) return false;
    (void)memset(audio, 0, sizeof *audio);
    if (!pcmmix_bank_init(&audio->bank, GAME_AUDIO_CUE_COUNT,
                          UINT32_C(0xa710)))
        return false;
    pcmmix_options_init(&options);
    options.offline = !live;
    audio->running = pcmmix_start(&audio->mixer, &options);
    load_optional_cues(audio);
    return audio->running;
}

void game_audio_play(game_audio *audio, game_audio_cue cue)
{
    if (!audio || !audio->running || cue < GAME_AUDIO_CONFIRM ||
        cue > GAME_AUDIO_SAVE)
        return;
    (void)pcmmix_bank_play(&audio->mixer, &audio->bank,
                           (uint32_t)cue, 1.0f, 1.0f);
}

void game_audio_shutdown(game_audio *audio)
{
    if (!audio) return;
    pcmmix_stop(&audio->mixer);
    pcmmix_bank_clear(&audio->bank);
    (void)memset(audio, 0, sizeof *audio);
}

bool game_audio_selftest(void)
{
    static const int16_t impulse[] = {
        12000, 7000, 2000, -3000, -5000, -2500, 0, 0
    };
    pcmmix_sample sample = {impulse, sizeof impulse / sizeof impulse[0]};
    game_audio audio;
    int16_t output[64];
    bool nonzero = false;
    size_t index;

    (void)memset(&audio, 0, sizeof audio);
    if (!pcmmix_bank_init(&audio.bank, GAME_AUDIO_CUE_COUNT,
                          UINT32_C(7)))
        return false;
    if (!pcmmix_bank_set_borrowed(&audio.bank, GAME_AUDIO_CONFIRM, 0u,
                                  &sample, 1.0f, 1.0f)) {
        pcmmix_bank_clear(&audio.bank);
        return false;
    }
    {
        pcmmix_options options;
        pcmmix_options_init(&options);
        options.offline = true;
        if (!pcmmix_start(&audio.mixer, &options)) {
            pcmmix_bank_clear(&audio.bank);
            return false;
        }
    }
    audio.running = true;
    if (pcmmix_bank_play(&audio.mixer, &audio.bank, GAME_AUDIO_CONFIRM,
                         1.0f, 1.0f) <= 0) {
        game_audio_shutdown(&audio);
        return false;
    }
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.mixer, output,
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
    size_t loaded = 0u;
    size_t index;
    uint32_t cue;
    bool nonzero = false;
    if (loaded_cues) *loaded_cues = 0u;
    if (!game_audio_init(&audio, false)) return false;
    for (cue = 0u; cue < GAME_AUDIO_CUE_COUNT; ++cue) {
        if (pcmmix_bank_variant_count(&audio.bank, cue) > 0u) {
            loaded++;
            game_audio_play(&audio, (game_audio_cue)cue);
        }
    }
    if (loaded == 0u) {
        game_audio_shutdown(&audio);
        return true;
    }
    if (loaded != GAME_AUDIO_CUE_COUNT) {
        game_audio_shutdown(&audio);
        return false;
    }
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.mixer, output,
                     sizeof output / sizeof output[0]);
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    game_audio_shutdown(&audio);
    if (loaded_cues) *loaded_cues = loaded;
    return nonzero;
}
