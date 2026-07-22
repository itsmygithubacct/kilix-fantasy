#ifndef KILIX_FANTASY_GAME_H
#define KILIX_FANTASY_GAME_H

#include "kilix_game_kit.h"
#include "kilix_top_down.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GAME_LOGICAL_WIDTH 320
#define GAME_LOGICAL_HEIGHT 240
#define GAME_WORLD_COLUMNS 20
#define GAME_WORLD_ROWS 12
#define GAME_SAVE_BYTES 40u
#define GAME_AUDIO_CUE_COUNT 3u

typedef enum game_mode {
    GAME_MODE_WORLD = 0,
    GAME_MODE_ENCOUNTER = 1
} game_mode;

typedef enum game_event {
    GAME_EVENT_NONE = 0,
    GAME_EVENT_CONFIRM = 1,
    GAME_EVENT_ENCOUNTER = 2,
    GAME_EVENT_SAVE = 3
} game_event;

typedef enum game_audio_cue {
    GAME_AUDIO_CONFIRM = 0,
    GAME_AUDIO_ENCOUNTER = 1,
    GAME_AUDIO_SAVE = 2
} game_audio_cue;

typedef struct game_profile {
    const char *id;
    const char *title;
    const char *tagline;
    const char *location;
    const char *resource_label;
    const char *currency_label;
    const char *enemy_name;
    const char *objective;
    const char *world[GAME_WORLD_ROWS];
    const char *audio_paths[GAME_AUDIO_CUE_COUNT];
    int start_x;
    int start_y;
    int encounter_stride;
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

typedef struct game_state {
    int player_x;
    int player_y;
    int hp;
    int max_hp;
    int resource;
    int max_resource;
    int currency;
    int progress;
    int enemy_hp;
    int enemy_max_hp;
    uint32_t steps;
    uint32_t tick;
    uint32_t rng;
    int flash_ticks;
    game_mode mode;
    bool quit;
    char message[80];
} game_state;

typedef struct game_audio {
    pcmmix mixer;
    pcmmix_bank bank;
    bool running;
} game_audio;

extern const game_profile GAME_PROFILE;

void game_init(game_state *game);
void game_update(game_state *game);
game_event game_move(game_state *game, int dx, int dy);
game_event game_action(game_state *game);
game_event game_begin_encounter(game_state *game);
game_event game_back(game_state *game);
void game_autopilot(game_state *game);
bool game_validate(const game_state *game, char *error, size_t error_size);

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES]);
bool game_save_decode(game_state *game, const uint8_t *payload,
                      size_t payload_size);
kilixstate_result game_save_store(kilixstate_store *store,
                                  const game_state *game);
kilixstate_result game_load_store(kilixstate_store *store,
                                  game_state *game);

bool game_audio_init(game_audio *audio, bool live);
void game_audio_play(game_audio *audio, game_audio_cue cue);
void game_audio_shutdown(game_audio *audio);
bool game_audio_selftest(void);
bool game_audio_assets_selftest(size_t *loaded_cues);

bool game_render(ki_td_soft_renderer *renderer, const game_state *game);

#endif
