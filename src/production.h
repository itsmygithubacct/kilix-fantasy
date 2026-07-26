#ifndef KILIX_FANTASY_PRODUCTION_H
#define KILIX_FANTASY_PRODUCTION_H

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum game_runtime_log_event {
    GAME_RUNTIME_LOG_STARTUP = 0,
    GAME_RUNTIME_LOG_STORAGE = 1,
    GAME_RUNTIME_LOG_TERMINAL = 2,
    GAME_RUNTIME_LOG_RECOVERY = 3,
    GAME_RUNTIME_LOG_SHUTDOWN = 4,
    GAME_RUNTIME_LOG_RESET = 5,
    GAME_RUNTIME_LOG_ROTATE = 6,
    GAME_RUNTIME_LOG_EVENT_COUNT = 7
} game_runtime_log_event;

typedef enum game_runtime_log_status {
    GAME_RUNTIME_LOG_OK = 0,
    GAME_RUNTIME_LOG_UNAVAILABLE = 1,
    GAME_RUNTIME_LOG_RECOVERED = 2,
    GAME_RUNTIME_LOG_ERROR = 3,
    GAME_RUNTIME_LOG_SIGNAL = 4,
    GAME_RUNTIME_LOG_STATUS_COUNT = 5
} game_runtime_log_status;

typedef struct game_runtime_log {
    kilixstate_store store;
    bool ready;
} game_runtime_log;

typedef struct game_soak_result {
    uint32_t hash;
    uint32_t hours;
    uint32_t ticks;
    uint32_t encounters;
    uint32_t victories;
    uint32_t defeats;
    uint32_t commands;
    uint32_t campaigns;
    uint64_t battle_ticks;
    uint32_t modes;
    uint32_t checkpoints;
} game_soak_result;

bool game_runtime_log_init(
    game_runtime_log *log, const char *base_directory);
void game_runtime_log_close(game_runtime_log *log);
bool game_runtime_log_remove(game_runtime_log *log);
bool game_runtime_log_record(
    game_runtime_log *log, game_runtime_log_event event,
    game_runtime_log_status status);
bool game_runtime_log_snapshot(
    game_runtime_log *log, char *bytes, size_t capacity,
    size_t *byte_count);

bool game_soak_selftest(
    unsigned int hours, game_soak_result *result,
    char *error, size_t error_size);

#endif
