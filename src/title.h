#ifndef KILIX_FANTASY_TITLE_H
#define KILIX_FANTASY_TITLE_H

#include "game.h"
#include "input.h"

#include <stdbool.h>
#include <stdint.h>

/* The front end lives outside game_state: it never changes the save format
 * and the campaign simulation never sees it. main.c owns the transitions
 * into play; this module is pure, deterministic and headless-testable. */

#define GAME_TITLE_TICKS_PER_SECOND 60u
#define GAME_TITLE_INTRO_TICKS 150u
#define GAME_TITLE_ATTRACT_IDLE_TICKS (30u * GAME_TITLE_TICKS_PER_SECOND)
#define GAME_TITLE_DEMO_TICKS (36u * GAME_TITLE_TICKS_PER_SECOND)

typedef enum game_title_phase {
    GAME_TITLE_PHASE_INTRO = 0,
    GAME_TITLE_PHASE_MENU = 1,
    GAME_TITLE_PHASE_DIFFICULTY = 2,
    GAME_TITLE_PHASE_OVERLAY = 3,
    GAME_TITLE_PHASE_ATTRACT = 4,
    GAME_TITLE_PHASE_DONE = 5
} game_title_phase;

typedef enum game_title_item {
    GAME_TITLE_CONTINUE = 0,
    GAME_TITLE_NEW_GAME = 1,
    GAME_TITLE_LOAD = 2,
    GAME_TITLE_SETTINGS = 3,
    GAME_TITLE_CONTROLS = 4,
    GAME_TITLE_QUIT = 5,
    GAME_TITLE_ITEM_COUNT = 6
} game_title_item;

/* What main.c must do after an input or a tick. */
typedef enum game_title_command {
    GAME_TITLE_COMMAND_NONE = 0,
    GAME_TITLE_COMMAND_MOVE = 1,
    GAME_TITLE_COMMAND_CONFIRM = 2,
    GAME_TITLE_COMMAND_CANCEL = 3,
    GAME_TITLE_COMMAND_DENIED = 4,
    GAME_TITLE_COMMAND_CONTINUE = 5,
    GAME_TITLE_COMMAND_NEW_GAME = 6,
    GAME_TITLE_COMMAND_OPEN_LOAD = 7,
    GAME_TITLE_COMMAND_OPEN_SETTINGS = 8,
    GAME_TITLE_COMMAND_OPEN_CONTROLS = 9,
    GAME_TITLE_COMMAND_QUIT = 10,
    GAME_TITLE_COMMAND_START_ATTRACT = 11,
    GAME_TITLE_COMMAND_END_ATTRACT = 12
} game_title_command;

typedef struct game_title {
    game_title_phase phase;
    int cursor;
    int difficulty_cursor;
    uint32_t tick;
    uint32_t phase_tick;
    uint32_t idle_ticks;
    uint32_t attract_count;
    bool can_continue;
    /* Logical-pixel rectangles of the visible menu rows, published by the
     * renderer's layout helper so mouse clicks hit exactly what is drawn. */
    int row_x;
    int row_y;
    int row_width;
    int row_height;
    int row_count;
} game_title;

void game_title_init(game_title *title, bool can_continue);
game_title_command game_title_update(game_title *title);
game_title_command game_title_input(game_title *title,
                                    game_input_action action);
/* Pointer support: hover selects, click activates. Coordinates are logical
 * 480x270 canvas pixels; returns NONE when nothing was hit. */
game_title_command game_title_pointer(game_title *title, int x, int y,
                                      bool click);
void game_title_overlay_closed(game_title *title);
void game_title_layout(const game_state *game, game_title *title);
const char *game_title_item_name(int item);
bool game_title_item_enabled(const game_title *title, int item);
int game_title_difficulty_at(int cursor);
const char *game_difficulty_name(int difficulty);
const char *game_difficulty_summary(int difficulty);

/* Attract mode drives an independent demo game_state with a scripted,
 * deterministic sequence of real simulation calls. */
bool game_title_demo_begin(game_state *demo);
game_event game_title_demo_step(game_state *demo, uint32_t tick);

/* Draws the title (or the attract demo with its banner) and packs RGBA. */
bool game_render_title(ki_td_soft_renderer *renderer, const game_state *game,
                       const game_graphics *graphics,
                       const game_title *title, const game_state *demo);

bool game_title_selftest(uint32_t *hash, char *error, size_t error_size);

#endif
