#ifndef KILIX_FANTASY_SAVE_SYSTEM_H
#define KILIX_FANTASY_SAVE_SYSTEM_H

#include "game.h"

/* Owns open store handles. Initialize once, then close before reuse.
 * Autosave snapshots discard transient overlays without mutating live state.
 * Startup tries autosave, recovery, then the legacy campaign store. */
typedef struct game_save_system {
    kilixstate_store entries[GAME_SAVE_ENTRY_COUNT];
    bool entry_ready[GAME_SAVE_ENTRY_COUNT];
    kilixstate_store legacy;
    bool legacy_ready;
    bool ready;
} game_save_system;

void game_save_system_close(game_save_system *system);

bool game_save_system_init(
    game_save_system *system, const char *base_directory);

void game_save_system_refresh(
    game_save_system *system, game_state *game);

kilixstate_result game_save_system_manual_save(
    game_save_system *system, int entry, const game_state *game);

kilixstate_result game_save_system_load(
    game_save_system *system, int entry, game_state *game);

kilixstate_result game_save_system_autosave(
    game_save_system *system, const game_state *game);

kilixstate_result game_save_system_startup_load(
    game_save_system *system, game_state *game);

bool game_save_system_remove_all(game_save_system *system);

bool game_save_legacy_store_init(kilixstate_store *store, const char *base);

#endif
