/* Title front end and attract-mode demo script. */
#include "title.h"

#include <stdio.h>
#include <string.h>

static const char *const TITLE_ITEM_NAMES[GAME_TITLE_ITEM_COUNT] = {
    "Continue", "New Journey", "Load Game", "Settings", "Controls", "Quit"
};

/* Picker order runs from gentlest to hardest; values are the stored
 * difficulty codes (Standard is zero so legacy saves keep their balance). */
static const int TITLE_DIFFICULTY_ORDER[3] = {
    GAME_DIFFICULTY_STORY, GAME_DIFFICULTY_STANDARD, GAME_DIFFICULTY_VETERAN
};

const char *game_title_item_name(int item)
{
    return item >= 0 && item < GAME_TITLE_ITEM_COUNT ?
           TITLE_ITEM_NAMES[item] : "";
}

const char *game_difficulty_name(int difficulty)
{
    switch (difficulty) {
    case GAME_DIFFICULTY_STORY: return "Story";
    case GAME_DIFFICULTY_VETERAN: return "Veteran";
    default: return "Standard";
    }
}

const char *game_difficulty_summary(int difficulty)
{
    switch (difficulty) {
    case GAME_DIFFICULTY_STORY:
        return "Foes are frailer and strike softer. For the journey and its people.";
    case GAME_DIFFICULTY_VETERAN:
        return "Foes are hardier and hit harder. Every item and formation counts.";
    default:
        return "The balance the campaign was tuned for.";
    }
}

int game_title_difficulty_at(int cursor)
{
    if (cursor < 0 || cursor > 2) cursor = 1;
    return TITLE_DIFFICULTY_ORDER[cursor];
}

bool game_title_item_enabled(const game_title *title, int item)
{
    if (!title || item < 0 || item >= GAME_TITLE_ITEM_COUNT) return false;
    return item != GAME_TITLE_CONTINUE || title->can_continue;
}

static void title_enter(game_title *title, game_title_phase phase)
{
    title->phase = phase;
    title->phase_tick = 0u;
    title->idle_ticks = 0u;
}

void game_title_init(game_title *title, bool can_continue)
{
    if (!title) return;
    (void)memset(title, 0, sizeof *title);
    title->can_continue = can_continue;
    title->cursor = can_continue ? GAME_TITLE_CONTINUE : GAME_TITLE_NEW_GAME;
    title->difficulty_cursor = 1;
    title->phase = GAME_TITLE_PHASE_INTRO;
}

game_title_command game_title_update(game_title *title)
{
    if (!title) return GAME_TITLE_COMMAND_NONE;
    ++title->tick;
    ++title->phase_tick;
    switch (title->phase) {
    case GAME_TITLE_PHASE_INTRO:
        if (title->phase_tick >= GAME_TITLE_INTRO_TICKS)
            title_enter(title, GAME_TITLE_PHASE_MENU);
        return GAME_TITLE_COMMAND_NONE;
    case GAME_TITLE_PHASE_MENU:
        if (++title->idle_ticks >= GAME_TITLE_ATTRACT_IDLE_TICKS) {
            ++title->attract_count;
            title_enter(title, GAME_TITLE_PHASE_ATTRACT);
            return GAME_TITLE_COMMAND_START_ATTRACT;
        }
        return GAME_TITLE_COMMAND_NONE;
    case GAME_TITLE_PHASE_ATTRACT:
        if (title->phase_tick >= GAME_TITLE_DEMO_TICKS) {
            /* Return to the menu without replaying the logo reveal. */
            title_enter(title, GAME_TITLE_PHASE_MENU);
            return GAME_TITLE_COMMAND_END_ATTRACT;
        }
        return GAME_TITLE_COMMAND_NONE;
    default:
        return GAME_TITLE_COMMAND_NONE;
    }
}

static game_title_command title_activate(game_title *title)
{
    switch (title->cursor) {
    case GAME_TITLE_CONTINUE:
        if (!title->can_continue) return GAME_TITLE_COMMAND_DENIED;
        title_enter(title, GAME_TITLE_PHASE_DONE);
        return GAME_TITLE_COMMAND_CONTINUE;
    case GAME_TITLE_NEW_GAME:
        title_enter(title, GAME_TITLE_PHASE_DIFFICULTY);
        return GAME_TITLE_COMMAND_CONFIRM;
    case GAME_TITLE_LOAD:
        title_enter(title, GAME_TITLE_PHASE_OVERLAY);
        return GAME_TITLE_COMMAND_OPEN_LOAD;
    case GAME_TITLE_SETTINGS:
        title_enter(title, GAME_TITLE_PHASE_OVERLAY);
        return GAME_TITLE_COMMAND_OPEN_SETTINGS;
    case GAME_TITLE_CONTROLS:
        title_enter(title, GAME_TITLE_PHASE_OVERLAY);
        return GAME_TITLE_COMMAND_OPEN_CONTROLS;
    case GAME_TITLE_QUIT:
        title_enter(title, GAME_TITLE_PHASE_DONE);
        return GAME_TITLE_COMMAND_QUIT;
    default:
        return GAME_TITLE_COMMAND_NONE;
    }
}

game_title_command game_title_input(game_title *title,
                                    game_input_action action)
{
    if (!title) return GAME_TITLE_COMMAND_NONE;
    title->idle_ticks = 0u;
    switch (title->phase) {
    case GAME_TITLE_PHASE_INTRO:
        if (action == GAME_INPUT_QUIT) {
            title_enter(title, GAME_TITLE_PHASE_DONE);
            return GAME_TITLE_COMMAND_QUIT;
        }
        /* Any input skips the reveal straight to the menu. */
        title_enter(title, GAME_TITLE_PHASE_MENU);
        return GAME_TITLE_COMMAND_CONFIRM;
    case GAME_TITLE_PHASE_ATTRACT:
        title_enter(title, GAME_TITLE_PHASE_MENU);
        return GAME_TITLE_COMMAND_END_ATTRACT;
    case GAME_TITLE_PHASE_MENU:
        if (action == GAME_INPUT_UP || action == GAME_INPUT_DOWN) {
            int step = action == GAME_INPUT_UP ? -1 : 1;
            int next = title->cursor;
            int guard;
            for (guard = 0; guard < GAME_TITLE_ITEM_COUNT; ++guard) {
                next = (next + step + GAME_TITLE_ITEM_COUNT) %
                       GAME_TITLE_ITEM_COUNT;
                if (game_title_item_enabled(title, next)) break;
            }
            title->cursor = next;
            return GAME_TITLE_COMMAND_MOVE;
        }
        if (action == GAME_INPUT_CONFIRM) return title_activate(title);
        if (action == GAME_INPUT_QUIT) {
            title_enter(title, GAME_TITLE_PHASE_DONE);
            return GAME_TITLE_COMMAND_QUIT;
        }
        if (action == GAME_INPUT_CANCEL || action == GAME_INPUT_MENU) {
            if (title->cursor == GAME_TITLE_QUIT)
                return GAME_TITLE_COMMAND_DENIED;
            title->cursor = GAME_TITLE_QUIT;
            return GAME_TITLE_COMMAND_CANCEL;
        }
        return GAME_TITLE_COMMAND_NONE;
    case GAME_TITLE_PHASE_DIFFICULTY:
        if (action == GAME_INPUT_UP || action == GAME_INPUT_LEFT) {
            title->difficulty_cursor = (title->difficulty_cursor + 2) % 3;
            return GAME_TITLE_COMMAND_MOVE;
        }
        if (action == GAME_INPUT_DOWN || action == GAME_INPUT_RIGHT) {
            title->difficulty_cursor = (title->difficulty_cursor + 1) % 3;
            return GAME_TITLE_COMMAND_MOVE;
        }
        if (action == GAME_INPUT_CONFIRM) {
            title_enter(title, GAME_TITLE_PHASE_DONE);
            return GAME_TITLE_COMMAND_NEW_GAME;
        }
        if (action == GAME_INPUT_CANCEL || action == GAME_INPUT_MENU) {
            title_enter(title, GAME_TITLE_PHASE_MENU);
            return GAME_TITLE_COMMAND_CANCEL;
        }
        if (action == GAME_INPUT_QUIT) {
            title_enter(title, GAME_TITLE_PHASE_DONE);
            return GAME_TITLE_COMMAND_QUIT;
        }
        return GAME_TITLE_COMMAND_NONE;
    default:
        return GAME_TITLE_COMMAND_NONE;
    }
}

game_title_command game_title_pointer(game_title *title, int x, int y,
                                      bool click)
{
    int row;
    if (!title || title->row_count <= 0 || title->row_height <= 0)
        return GAME_TITLE_COMMAND_NONE;
    if (title->phase == GAME_TITLE_PHASE_INTRO ||
        title->phase == GAME_TITLE_PHASE_ATTRACT)
        return click ? game_title_input(title, GAME_INPUT_CONFIRM) :
               GAME_TITLE_COMMAND_NONE;
    if (title->phase != GAME_TITLE_PHASE_MENU &&
        title->phase != GAME_TITLE_PHASE_DIFFICULTY)
        return GAME_TITLE_COMMAND_NONE;
    if (x < title->row_x || x >= title->row_x + title->row_width ||
        y < title->row_y)
        return GAME_TITLE_COMMAND_NONE;
    row = (y - title->row_y) / title->row_height;
    if (row < 0 || row >= title->row_count) return GAME_TITLE_COMMAND_NONE;
    title->idle_ticks = 0u;
    if (title->phase == GAME_TITLE_PHASE_MENU) {
        bool moved;
        if (!game_title_item_enabled(title, row))
            return click ? GAME_TITLE_COMMAND_DENIED : GAME_TITLE_COMMAND_NONE;
        moved = title->cursor != row;
        title->cursor = row;
        if (click) return title_activate(title);
        return moved ? GAME_TITLE_COMMAND_MOVE : GAME_TITLE_COMMAND_NONE;
    }
    {
        bool moved = title->difficulty_cursor != row;
        title->difficulty_cursor = row;
        if (click) {
            title_enter(title, GAME_TITLE_PHASE_DONE);
            return GAME_TITLE_COMMAND_NEW_GAME;
        }
        return moved ? GAME_TITLE_COMMAND_MOVE : GAME_TITLE_COMMAND_NONE;
    }
}

void game_title_overlay_closed(game_title *title)
{
    if (title && title->phase == GAME_TITLE_PHASE_OVERLAY)
        title_enter(title, GAME_TITLE_PHASE_MENU);
}

/* ---- Attract-mode demo -------------------------------------------------
 * A fixed 36-second tour through real simulation calls: a village stroll,
 * the overworld, an auto-played battle and the opening pages of a story
 * scene. Every step is deterministic, so the selftest can freeze it. */

enum {
    DEMO_VILLAGE_END = 7 * 60,
    DEMO_FIELD_END = 13 * 60,
    DEMO_BATTLE_END = 28 * 60
};

/* Closed loops over open paving and meadow (no doors, exits or water), so
 * the tour always returns to its starting tile. */
static const signed char DEMO_VILLAGE_PATH[][2] = {
    {1, 0}, {1, 0}, {0, -1}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0},
    {0, 1}, {1, 0}, {1, 0}, {1, 0}
};

static const signed char DEMO_FIELD_PATH[][2] = {
    {-1, 0}, {-1, 0}, {0, 1}, {0, 1}, {1, 0}, {1, 0}, {0, -1}, {0, -1}
};

static void demo_place(game_state *demo, int zone, int x, int y)
{
    demo->world_flags = UINT32_C(0xfff);
    demo->event_flags = UINT32_C(0x7ff);
    demo->zone = zone;
    demo->player_x = x;
    demo->player_y = y;
    demo->mode = GAME_MODE_WORLD;
    demo->zone_entry_tick = demo->tick;
}

bool game_title_demo_begin(game_state *demo)
{
    if (!demo) return false;
    game_init(demo);
    /* Encounters are scripted below; random ones would break the tour. */
    demo->presentation_settings = (uint16_t)(
        (demo->presentation_settings &
         ~(UINT32_C(3) << GAME_SETTING_ENCOUNTERS_SHIFT)) |
        ((uint32_t)GAME_ENCOUNTERS_OFF << GAME_SETTING_ENCOUNTERS_SHIFT));
    demo_place(demo, 1, 9, 7);
    return true;
}

static game_event demo_battle_turn(game_state *demo)
{
    int attempt;
    for (attempt = 0; attempt < FANTASY_PARTY_COUNT; ++attempt) {
        int member = demo->active_member;
        if (member >= 0 && member < FANTASY_PARTY_COUNT &&
            demo->party_atb[member].phase == FANTASY_ATB_SELECTING) {
            int hurt = -1;
            int index;
            for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
                if (demo->party[index].hp > 0 &&
                    demo->party[index].hp * 2 < demo->party[index].max_hp)
                    hurt = index;
            if (member == FANTASY_JOB_NAMEKEEPER && hurt >= 0) {
                demo->selected_spell = FANTASY_SPELL_CURE;
                demo->selected_party = hurt;
                return game_battle_command(demo, FANTASY_COMMAND_MAGIC);
            }
            if (member == FANTASY_JOB_STORM_READER &&
                demo->party[member].mp >= 4) {
                demo->selected_spell = FANTASY_SPELL_FIRE;
                return game_battle_command(demo, FANTASY_COMMAND_MAGIC);
            }
            return game_standard_attack(demo);
        }
        (void)game_cycle_ready_actor(demo, 1);
    }
    return GAME_EVENT_NONE;
}

game_event game_title_demo_step(game_state *demo, uint32_t tick)
{
    if (!demo) return GAME_EVENT_NONE;
    if (tick < DEMO_VILLAGE_END) {
        if (tick % 30u == 15u) {
            size_t step = (tick / 30u) %
                (sizeof DEMO_VILLAGE_PATH / sizeof DEMO_VILLAGE_PATH[0]);
            return game_move(demo, DEMO_VILLAGE_PATH[step][0],
                             DEMO_VILLAGE_PATH[step][1]);
        }
        return GAME_EVENT_NONE;
    }
    if (tick == DEMO_VILLAGE_END) {
        demo_place(demo, 0, 9, 5);
        return GAME_EVENT_NONE;
    }
    if (tick < DEMO_FIELD_END) {
        if (demo->mode != GAME_MODE_WORLD) return game_action(demo);
        if (tick % 30u == 15u) {
            size_t step = ((tick - DEMO_VILLAGE_END) / 30u) %
                (sizeof DEMO_FIELD_PATH / sizeof DEMO_FIELD_PATH[0]);
            return game_move(demo, DEMO_FIELD_PATH[step][0],
                             DEMO_FIELD_PATH[step][1]);
        }
        return GAME_EVENT_NONE;
    }
    if (tick == DEMO_FIELD_END) {
        demo->mode = GAME_MODE_WORLD;
        return game_begin_encounter_id(demo, 58);
    }
    if (tick < DEMO_BATTLE_END) {
        if (demo->mode == GAME_MODE_ENCOUNTER) {
            if (tick % 12u == 0u) return demo_battle_turn(demo);
            return GAME_EVENT_NONE;
        }
        /* Victory text and rewards advance at a readable pace. */
        if (tick % 90u == 0u) return game_action(demo);
        return GAME_EVENT_NONE;
    }
    if (tick == DEMO_BATTLE_END) {
        int scene = game_cinematic_find("cin.lantern-cut-rescue");
        const fantasy_cinematic_data *data = game_cinematic_at(scene);
        game_init(demo);
        if (!data) return GAME_EVENT_NONE;
        demo->world_flags = data->requires_world_flags;
        demo->zone = data->fallback_zone;
        return game_begin_cinematic_id(demo, data->id);
    }
    if ((tick - DEMO_BATTLE_END) % 150u == 0u &&
        demo->mode == GAME_MODE_CINEMATIC)
        return game_action(demo);
    return GAME_EVENT_NONE;
}

/* ---- Selftest ---------------------------------------------------------- */

static uint32_t title_mix(uint32_t hash, uint32_t value)
{
    int byte;
    for (byte = 0; byte < 4; ++byte) {
        hash ^= (value >> (unsigned int)(byte * 8)) & UINT32_C(0xff);
        hash *= UINT32_C(16777619);
    }
    return hash;
}

static bool title_fail(char *error, size_t size, const char *message)
{
    if (error && size > 0u) (void)snprintf(error, size, "%s", message);
    return false;
}

bool game_title_selftest(uint32_t *hash, char *error, size_t error_size)
{
    game_title title;
    game_state demo;
    uint32_t value = UINT32_C(2166136261);
    uint32_t tick;
    bool saw_battle = false;
    bool saw_cinematic = false;
    bool saw_damage = false;
    int enemy_hp_before = 0;
    int index;

    if (hash) *hash = 0u;
    /* Fresh install: Continue is disabled and skipped by the cursor. */
    game_title_init(&title, false);
    if (title.cursor != GAME_TITLE_NEW_GAME ||
        game_title_item_enabled(&title, GAME_TITLE_CONTINUE))
        return title_fail(error, error_size, "continue enabled without a save");
    if (game_title_input(&title, GAME_INPUT_CONFIRM) !=
            GAME_TITLE_COMMAND_CONFIRM ||
        title.phase != GAME_TITLE_PHASE_MENU)
        return title_fail(error, error_size, "intro skip failed");
    for (index = 0; index < GAME_TITLE_ITEM_COUNT; ++index) {
        (void)game_title_input(&title, GAME_INPUT_DOWN);
        if (title.cursor == GAME_TITLE_CONTINUE)
            return title_fail(error, error_size, "cursor landed on continue");
        value = title_mix(value, (uint32_t)title.cursor);
    }
    title.cursor = GAME_TITLE_NEW_GAME;
    if (game_title_input(&title, GAME_INPUT_CONFIRM) !=
            GAME_TITLE_COMMAND_CONFIRM ||
        title.phase != GAME_TITLE_PHASE_DIFFICULTY ||
        title.difficulty_cursor != 1)
        return title_fail(error, error_size, "difficulty picker failed");
    (void)game_title_input(&title, GAME_INPUT_UP);
    if (game_title_difficulty_at(title.difficulty_cursor) !=
            GAME_DIFFICULTY_STORY ||
        game_title_input(&title, GAME_INPUT_CANCEL) !=
            GAME_TITLE_COMMAND_CANCEL ||
        title.phase != GAME_TITLE_PHASE_MENU)
        return title_fail(error, error_size, "difficulty cancel failed");
    title.cursor = GAME_TITLE_NEW_GAME;
    (void)game_title_input(&title, GAME_INPUT_CONFIRM);
    (void)game_title_input(&title, GAME_INPUT_DOWN);
    (void)game_title_input(&title, GAME_INPUT_DOWN);
    if (game_title_difficulty_at(title.difficulty_cursor) !=
            GAME_DIFFICULTY_VETERAN ||
        game_title_input(&title, GAME_INPUT_CONFIRM) !=
            GAME_TITLE_COMMAND_NEW_GAME)
        return title_fail(error, error_size, "new journey failed");

    /* With a save, Continue is the default and overlays return to menu. */
    game_title_init(&title, true);
    (void)game_title_input(&title, GAME_INPUT_CONFIRM);
    if (title.cursor != GAME_TITLE_CONTINUE)
        return title_fail(error, error_size, "continue is not the default");
    title.cursor = GAME_TITLE_SETTINGS;
    if (game_title_input(&title, GAME_INPUT_CONFIRM) !=
            GAME_TITLE_COMMAND_OPEN_SETTINGS ||
        title.phase != GAME_TITLE_PHASE_OVERLAY)
        return title_fail(error, error_size, "settings overlay failed");
    game_title_overlay_closed(&title);
    if (title.phase != GAME_TITLE_PHASE_MENU)
        return title_fail(error, error_size, "overlay return failed");
    /* Pointer hit-testing follows the published row rectangles. */
    title.row_x = 100; title.row_y = 50; title.row_width = 80;
    title.row_height = 12; title.row_count = GAME_TITLE_ITEM_COUNT;
    if (game_title_pointer(&title, 120, 50 + 12 * GAME_TITLE_LOAD + 3,
                           false) != GAME_TITLE_COMMAND_MOVE ||
        title.cursor != GAME_TITLE_LOAD ||
        game_title_pointer(&title, 20, 20, true) != GAME_TITLE_COMMAND_NONE ||
        game_title_pointer(&title, 120, 50 + 12 * GAME_TITLE_LOAD + 3,
                           true) != GAME_TITLE_COMMAND_OPEN_LOAD)
        return title_fail(error, error_size, "pointer hit-test failed");
    game_title_overlay_closed(&title);

    /* Idle long enough and attract mode starts, then ends by itself. */
    for (tick = 0u; tick < GAME_TITLE_ATTRACT_IDLE_TICKS; ++tick)
        if (game_title_update(&title) == GAME_TITLE_COMMAND_START_ATTRACT)
            break;
    if (title.phase != GAME_TITLE_PHASE_ATTRACT || title.attract_count != 1u)
        return title_fail(error, error_size, "attract did not start");
    if (!game_title_demo_begin(&demo))
        return title_fail(error, error_size, "demo setup failed");
    for (tick = 0u; tick < GAME_TITLE_DEMO_TICKS; ++tick) {
        game_event event = game_title_demo_step(&demo, tick);
        if (event == GAME_EVENT_ERROR) {
            if (error && error_size > 0u)
                (void)snprintf(error, error_size,
                               "demo step error tick=%u mode=%d zone=%d "
                               "x=%d y=%d message=%s", tick, (int)demo.mode,
                               demo.zone, demo.player_x, demo.player_y,
                               demo.message);
            return false;
        }
        game_update(&demo);
        (void)game_take_pending_event(&demo);
        if (demo.mode == GAME_MODE_ENCOUNTER) {
            int enemy_hp = 0;
            for (index = 0; index < demo.enemy_count; ++index)
                enemy_hp += demo.enemies[index].hp;
            if (!saw_battle) enemy_hp_before = enemy_hp;
            else if (enemy_hp < enemy_hp_before) saw_damage = true;
            saw_battle = true;
        }
        if (demo.mode == GAME_MODE_CINEMATIC) saw_cinematic = true;
        if (game_title_update(&title) == GAME_TITLE_COMMAND_END_ATTRACT)
            break;
        if (tick % 60u == 0u) {
            value = title_mix(value, (uint32_t)demo.mode);
            value = title_mix(value, (uint32_t)demo.zone);
            value = title_mix(value, (uint32_t)demo.player_x);
            value = title_mix(value, (uint32_t)demo.player_y);
        }
    }
    if (!saw_battle || !saw_damage || !saw_cinematic)
        return title_fail(error, error_size, "demo tour incomplete");
    if (title.phase != GAME_TITLE_PHASE_MENU)
        return title_fail(error, error_size, "attract did not end");
    /* Any input during attract returns to the menu immediately. */
    title.phase = GAME_TITLE_PHASE_ATTRACT;
    if (game_title_input(&title, GAME_INPUT_LEFT) !=
            GAME_TITLE_COMMAND_END_ATTRACT ||
        title.phase != GAME_TITLE_PHASE_MENU)
        return title_fail(error, error_size, "attract interrupt failed");
    if (hash) *hash = value;
    return true;
}
