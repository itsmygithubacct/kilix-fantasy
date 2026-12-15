#ifndef KILIX_FANTASY_INPUT_H
#define KILIX_FANTASY_INPUT_H

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GAME_INPUT_CONFIG_VERSION 1
#define GAME_INPUT_EVENT_CAPACITY 16u

typedef enum game_input_action {
    GAME_INPUT_UP = 0,
    GAME_INPUT_DOWN = 1,
    GAME_INPUT_LEFT = 2,
    GAME_INPUT_RIGHT = 3,
    GAME_INPUT_CONFIRM = 4,
    GAME_INPUT_CANCEL = 5,
    GAME_INPUT_DETAIL = 6,
    GAME_INPUT_CONTEXT = 7,
    GAME_INPUT_COMMAND_PREVIOUS = 8,
    GAME_INPUT_COMMAND_NEXT = 9,
    GAME_INPUT_MENU = 10,
    GAME_INPUT_FORMATION = 11,
    GAME_INPUT_CHRONICLE = 12,
    GAME_INPUT_PARTY = 13,
    GAME_INPUT_VEHICLE = 14,
    GAME_INPUT_ACCESSIBILITY = 15,
    GAME_INPUT_BEGIN_BATTLE = 16,
    GAME_INPUT_ATB_MODE = 17,
    GAME_INPUT_PAUSE = 18,
    GAME_INPUT_TARGET = 19,
    GAME_INPUT_UNIQUE = 20,
    GAME_INPUT_SPEED_DOWN = 21,
    GAME_INPUT_SPEED_UP = 22,
    GAME_INPUT_MESSAGE_DOWN = 23,
    GAME_INPUT_MESSAGE_UP = 24,
    GAME_INPUT_SAVE = 25,
    GAME_INPUT_LOAD = 26,
    GAME_INPUT_QUIT = 27,
    GAME_INPUT_COMMAND_1 = 28,
    GAME_INPUT_COMMAND_2 = 29,
    GAME_INPUT_COMMAND_3 = 30,
    GAME_INPUT_COMMAND_4 = 31,
    GAME_INPUT_COMMAND_5 = 32,
    GAME_INPUT_COMMAND_6 = 33,
    GAME_INPUT_COMMAND_7 = 34,
    GAME_INPUT_COMMAND_8 = 35,
    GAME_INPUT_SIGNATURE_1 = 36,
    GAME_INPUT_SIGNATURE_2 = 37,
    GAME_INPUT_SIGNATURE_3 = 38,
    GAME_INPUT_SIGNATURE_4 = 39,
    GAME_INPUT_WITHDRAW = 40,
    GAME_INPUT_ACTION_COUNT = 41
} game_input_action;

typedef enum game_input_system_request {
    GAME_INPUT_REQUEST_NONE = 0,
    GAME_INPUT_REQUEST_SAVE = 1,
    GAME_INPUT_REQUEST_LOAD = 2,
    GAME_INPUT_REQUEST_QUIT = 3
} game_input_system_request;

typedef struct game_input_outcome {
    game_event event;
    game_input_system_request request;
} game_input_outcome;

typedef struct game_input {
    kittyin_action_map actions;
    kittyin_gamepads gamepads;
    bool initialized;
} game_input;

bool game_input_init(game_input *input);
void game_input_shutdown(game_input *input);
bool game_input_load_config(game_input *input, const char *path,
                            bool required, char *error, size_t error_size);
size_t game_input_key(game_input *input, const kittykb_event *key,
                      kittyin_action_event *events, size_t capacity);
size_t game_input_poll(game_input *input, int64_t now_ms,
                       uint32_t elapsed_ms, kittyin_action_event *events,
                       size_t capacity);
size_t game_input_release_all(game_input *input,
                              kittyin_action_event *events,
                              size_t capacity);
game_prompt_device game_input_prompt_device(const game_input *input);
const char *game_input_action_name(game_input_action action);
game_input_outcome game_input_apply(game_state *game,
                                    const kittyin_action_event *event);
bool game_input_selftest(uint32_t *hash, char *error, size_t error_size);
bool game_battle_settings_selftest(
    uint32_t *hash, char *error, size_t error_size);
bool game_settings_selftest(
    uint32_t *hash, char *error, size_t error_size);

#endif
