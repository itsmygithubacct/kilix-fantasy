/* Discovery, presentation data, and navigation for the Field Guide. */
#include "game_internal.h"
#include "generated_campaign.h"

#include <stdio.h>
#include <string.h>

static bool field_guide_enemy_seen(const game_state *game, int kind)
{
    if (!game || kind < 0 || kind >= FANTASY_ENEMY_CATALOG_COUNT)
        return false;
    return (game->bestiary_seen[(unsigned int)kind / 32u] &
            (UINT32_C(1) << ((unsigned int)kind % 32u))) != 0u;
}

static int field_guide_mask_progress(
    const game_state *game,
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT])
{
    int count = 0;
    int word;
    for (word = 0; word < FANTASY_STORY_FLAG_WORD_COUNT; ++word) {
        uint32_t remaining = game_story_flag_word(game, word) & mask[word];
        while (remaining != 0u) {
            remaining &= remaining - UINT32_C(1);
            count++;
        }
    }
    return count;
}

static int field_guide_mask_total(
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT])
{
    int count = 0;
    int word;
    for (word = 0; word < FANTASY_STORY_FLAG_WORD_COUNT; ++word) {
        uint32_t remaining = mask[word];
        while (remaining != 0u) {
            remaining &= remaining - UINT32_C(1);
            count++;
        }
    }
    return count;
}

static bool field_guide_lead_ready(
    const game_state *game, const fantasy_field_guide_lead_data *lead)
{
    return game && lead &&
           game_story_mask_satisfied(game, lead->requires) &&
           !game_story_mask_satisfied(game, lead->completes);
}

static bool field_guide_lead_complete(
    const game_state *game, const fantasy_field_guide_lead_data *lead)
{
    return game && lead &&
           game_story_mask_satisfied(game, lead->completes);
}

static bool field_guide_tutorial_unlocked(
    const game_state *game,
    const fantasy_field_guide_tutorial_data *tutorial)
{
    int word;
    if (!game || !tutorial) return false;
    switch (tutorial->unlock) {
    case FANTASY_GUIDE_UNLOCK_ALWAYS:
        return true;
    case FANTASY_GUIDE_UNLOCK_BESTIARY_SEEN:
        for (word = 0; word < FANTASY_BESTIARY_WORDS; ++word)
            if (game->bestiary_seen[word] != 0u) return true;
        return false;
    case FANTASY_GUIDE_UNLOCK_BESTIARY_SCANNED:
        for (word = 0; word < FANTASY_BESTIARY_WORDS; ++word)
            if (game->bestiary_scanned[word] != 0u) return true;
        return false;
    case FANTASY_GUIDE_UNLOCK_STORY_FLAG:
        return game_story_flag_index_is_set(game, tutorial->flag);
    default:
        return false;
    }
}

const char *game_field_guide_page_name(int page)
{
    static const char *const names[GAME_FIELD_GUIDE_PAGE_COUNT] = {
        "LEADS", "HISTORY", "BESTIARY", "TUTORIALS"
    };
    return page >= 0 && page < GAME_FIELD_GUIDE_PAGE_COUNT ?
           names[page] : "FIELD GUIDE";
}

int game_field_guide_entry_count(
    const game_state *game, game_field_guide_page page)
{
    int count = 0;
    int index;
    if (!game || page < GAME_FIELD_GUIDE_LEADS ||
        page >= GAME_FIELD_GUIDE_PAGE_COUNT)
        return 0;
    if (page == GAME_FIELD_GUIDE_LEADS ||
        page == GAME_FIELD_GUIDE_HISTORY) {
        for (index = 0; index < FANTASY_FIELD_GUIDE_LEAD_COUNT; ++index) {
            const fantasy_field_guide_lead_data *lead =
                &FANTASY_FIELD_GUIDE_LEADS[index];
            if ((page == GAME_FIELD_GUIDE_LEADS &&
                 field_guide_lead_ready(game, lead)) ||
                (page == GAME_FIELD_GUIDE_HISTORY &&
                 field_guide_lead_complete(game, lead)))
                count++;
        }
    } else if (page == GAME_FIELD_GUIDE_BESTIARY) {
        for (index = 0; index < FANTASY_ENEMY_CATALOG_COUNT; ++index)
            if (field_guide_enemy_seen(game, index)) count++;
    } else {
        for (index = 0; index < FANTASY_FIELD_GUIDE_TUTORIAL_COUNT;
             ++index)
            if (field_guide_tutorial_unlocked(
                    game, &FANTASY_FIELD_GUIDE_TUTORIALS[index]))
                count++;
    }
    return count;
}

static int field_guide_source_index(
    const game_state *game, game_field_guide_page page, int visible_index)
{
    int index;
    if (visible_index < 0) return -1;
    if (page == GAME_FIELD_GUIDE_HISTORY) {
        for (index = FANTASY_FIELD_GUIDE_LEAD_COUNT - 1;
             index >= 0; --index)
            if (field_guide_lead_complete(
                    game, &FANTASY_FIELD_GUIDE_LEADS[index]) &&
                visible_index-- == 0)
                return index;
        return -1;
    }
    if (page == GAME_FIELD_GUIDE_LEADS) {
        for (index = 0; index < FANTASY_FIELD_GUIDE_LEAD_COUNT; ++index)
            if (field_guide_lead_ready(
                    game, &FANTASY_FIELD_GUIDE_LEADS[index]) &&
                visible_index-- == 0)
                return index;
        return -1;
    }
    if (page == GAME_FIELD_GUIDE_BESTIARY) {
        for (index = 0; index < FANTASY_ENEMY_CATALOG_COUNT; ++index)
            if (field_guide_enemy_seen(game, index) &&
                visible_index-- == 0)
                return index;
        return -1;
    }
    if (page == GAME_FIELD_GUIDE_TUTORIALS)
        for (index = 0; index < FANTASY_FIELD_GUIDE_TUTORIAL_COUNT;
             ++index)
            if (field_guide_tutorial_unlocked(
                    game, &FANTASY_FIELD_GUIDE_TUTORIALS[index]) &&
                visible_index-- == 0)
                return index;
    return -1;
}

static void field_guide_append_affinity(
    char *text, size_t text_size, const char *label, uint32_t mask)
{
    fantasy_element element;
    size_t used;
    bool first = true;
    if (!text || text_size == 0u || !label || mask == 0u) return;
    used = strlen(text);
    if (used >= text_size) return;
    (void)snprintf(text + used, text_size - used, " | %s:", label);
    for (element = FANTASY_ELEMENT_FIRE;
         element < FANTASY_ELEMENT_COUNT;
         element = (fantasy_element)(element + 1)) {
        if ((mask & FANTASY_ELEMENT_BIT(element)) == 0u) continue;
        used = strlen(text);
        if (used >= text_size) return;
        (void)snprintf(
            text + used, text_size - used, "%s%s",
            first ? "" : "/", game_element_name(element));
        first = false;
    }
}

bool game_field_guide_entry_at(
    const game_state *game, game_field_guide_page page, int visible_index,
    game_field_guide_view *view)
{
    int source;
    if (!view) return false;
    memset(view, 0, sizeof *view);
    source = field_guide_source_index(game, page, visible_index);
    if (source < 0) return false;
    view->source_index = source;
    if (page == GAME_FIELD_GUIDE_LEADS ||
        page == GAME_FIELD_GUIDE_HISTORY) {
        const fantasy_field_guide_lead_data *lead =
            &FANTASY_FIELD_GUIDE_LEADS[source];
        (void)snprintf(
            view->status, sizeof view->status, "%s",
            page == GAME_FIELD_GUIDE_HISTORY ? "COMPLETE" :
            (lead->critical ? "CRITICAL" : "OPTIONAL"));
        (void)snprintf(
            view->title, sizeof view->title, "%s", lead->title);
        (void)snprintf(
            view->location, sizeof view->location, "%s", lead->location);
        (void)snprintf(
            view->detail, sizeof view->detail, "%s", lead->summary);
        view->progress =
            field_guide_mask_progress(game, lead->completes);
        view->progress_total =
            field_guide_mask_total(lead->completes);
        view->revealed = 1;
        return true;
    }
    if (page == GAME_FIELD_GUIDE_BESTIARY) {
        const fantasy_enemy_data *enemy = &FANTASY_ENEMY_CATALOG[source];
        bool scanned = game_enemy_scanned(game, source);
        (void)snprintf(
            view->status, sizeof view->status,
            "%s", scanned ? "SCANNED" : "SEEN");
        (void)snprintf(
            view->title, sizeof view->title, "%s", enemy->name);
        if (!scanned) {
            (void)snprintf(
                view->detail, sizeof view->detail,
                "Scan this foe in battle to reveal stats and affinities.");
            return true;
        }
        (void)snprintf(
            view->detail, sizeof view->detail,
            "LV %d  HP %d  ATK %d  DEF %d  MDEF %d",
            enemy->level, enemy->hp, enemy->attack,
            enemy->defense, enemy->magic_defense);
        field_guide_append_affinity(
            view->detail, sizeof view->detail, "WEAK",
            enemy->weak_elements);
        field_guide_append_affinity(
            view->detail, sizeof view->detail, "RESIST",
            enemy->resist_elements);
        field_guide_append_affinity(
            view->detail, sizeof view->detail, "IMMUNE",
            enemy->immune_elements);
        field_guide_append_affinity(
            view->detail, sizeof view->detail, "ABSORB",
            enemy->absorb_elements);
        view->revealed = 1;
        return true;
    }
    if (page == GAME_FIELD_GUIDE_TUTORIALS) {
        const fantasy_field_guide_tutorial_data *tutorial =
            &FANTASY_FIELD_GUIDE_TUTORIALS[source];
        (void)snprintf(
            view->status, sizeof view->status, "DISCOVERED");
        (void)snprintf(
            view->title, sizeof view->title, "%s", tutorial->title);
        (void)snprintf(
            view->detail, sizeof view->detail, "%s", tutorial->text);
        view->revealed = 1;
        return true;
    }
    return false;
}

game_event game_open_field_guide(game_state *game)
{
    if (!game || game->mode != GAME_MODE_WORLD ||
        game->input_system_open != GAME_INPUT_OVERLAY_SYSTEM)
        return GAME_EVENT_NONE;
    game->input_system_open = GAME_INPUT_OVERLAY_FIELD_GUIDE;
    game->input_system_cursor = 0;
    game->field_guide_page = GAME_FIELD_GUIDE_LEADS;
    game->field_guide_cursor = 0;
    game_set_message(game, "Field Guide opened.");
    return GAME_EVENT_MENU;
}

game_event game_close_field_guide(game_state *game)
{
    if (!game ||
        game->input_system_open != GAME_INPUT_OVERLAY_FIELD_GUIDE)
        return GAME_EVENT_NONE;
    game->input_system_open = GAME_INPUT_OVERLAY_SYSTEM;
    game->input_system_cursor = 5;
    game->field_guide_page = GAME_FIELD_GUIDE_LEADS;
    game->field_guide_cursor = 0;
    game_set_message(game, "Returned to the system menu.");
    return GAME_EVENT_MENU;
}

game_event game_move_field_guide(game_state *game, int dx, int dy)
{
    int count;
    if (!game ||
        game->input_system_open != GAME_INPUT_OVERLAY_FIELD_GUIDE ||
        (dx == 0 && dy == 0))
        return GAME_EVENT_NONE;
    if (dx != 0) {
        game->field_guide_page += dx < 0 ? -1 : 1;
        if (game->field_guide_page < GAME_FIELD_GUIDE_LEADS)
            game->field_guide_page = GAME_FIELD_GUIDE_PAGE_COUNT - 1;
        game->field_guide_page %= GAME_FIELD_GUIDE_PAGE_COUNT;
        game->field_guide_cursor = 0;
    }
    count = game_field_guide_entry_count(
        game, (game_field_guide_page)game->field_guide_page);
    if (dy != 0 && count > 0) {
        game->field_guide_cursor += dy < 0 ? -1 : 1;
        if (game->field_guide_cursor < 0)
            game->field_guide_cursor = count - 1;
        game->field_guide_cursor %= count;
    } else if (count == 0) {
        game->field_guide_cursor = 0;
    }
    (void)snprintf(
        game->message, sizeof game->message, "Field Guide: %s.",
        game_field_guide_page_name(game->field_guide_page));
    return GAME_EVENT_CONFIRM;
}

