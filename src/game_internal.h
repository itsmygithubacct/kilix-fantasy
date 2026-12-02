#ifndef KILIX_FANTASY_GAME_INTERNAL_H
#define KILIX_FANTASY_GAME_INTERNAL_H

#include "game.h"

/* Shared implementation helpers. Public consumers use game.h; modules should
 * add only the operations they need here, rather than expose mutable tables. */
void game_set_message(game_state *game, const char *message);

uint32_t game_story_flag_word(const game_state *game, int word);
bool game_story_flag_index_is_set(const game_state *game, int index);
bool game_story_flag_assign(game_state *game, int index, bool value);
bool game_story_mask_satisfied(
    const game_state *game,
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT]);
bool game_story_mask_overlaps(
    const game_state *game,
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT]);

#endif
