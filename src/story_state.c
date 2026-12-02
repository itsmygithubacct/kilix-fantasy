/* Shared story-flag access; keeps flag word layout in one module. */
#include "game_internal.h"
#include "generated_campaign.h"

uint32_t game_story_flag_word(const game_state *game, int word)
{
    if (!game || word < 0 || word >= FANTASY_STORY_FLAG_WORD_COUNT)
        return 0u;
    return word == 0 ? game->world_flags :
           game->extended_flags[word - 1];
}

bool game_story_flag_index_is_set(const game_state *game, int index)
{
    uint32_t bit;
    if (!game || index < 0 || index >= FANTASY_STORY_FLAG_COUNT)
        return false;
    bit = UINT32_C(1) << (unsigned int)(index % 32);
    return (game_story_flag_word(game, index / 32) & bit) != 0u;
}

bool game_story_flag_assign(game_state *game, int index, bool value)
{
    kilix_story_state story;
    uint64_t words[2];
    uint32_t bit;
    if (!game || index < 0 || index >= FANTASY_STORY_FLAG_COUNT)
        return false;
    words[0] =
        (uint64_t)game->world_flags |
        (uint64_t)game->extended_flags[0] << 32;
    words[1] = (uint64_t)game->extended_flags[1];
    if (kilix_story_state_bind(&story, words, 2u, NULL, 0u) !=
            KILIX_STORY_OK ||
        kilix_story_flag_set(&story, (uint32_t)index, value) !=
            KILIX_STORY_OK)
        return false;
    game->world_flags = (uint32_t)words[0];
    game->extended_flags[0] = (uint32_t)(words[0] >> 32);
    game->extended_flags[1] = (uint32_t)words[1];
    if (index < 32) {
        bit = UINT32_C(1) << (unsigned int)index;
        if (value)
            game->event_flags |= bit;
        else
            game->event_flags &= ~bit;
    }
    return true;
}

bool game_story_mask_satisfied(
    const game_state *game,
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT])
{
    int word;
    if (!game || !mask) return false;
    for (word = 0; word < FANTASY_STORY_FLAG_WORD_COUNT; ++word)
        if ((game_story_flag_word(game, word) & mask[word]) != mask[word])
            return false;
    return true;
}

bool game_story_mask_overlaps(
    const game_state *game,
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT])
{
    int word;
    if (!game || !mask) return false;
    for (word = 0; word < FANTASY_STORY_FLAG_WORD_COUNT; ++word)
        if ((game_story_flag_word(game, word) & mask[word]) != 0u)
            return true;
    return false;
}

