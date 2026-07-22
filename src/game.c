#include "game.h"

#include <stdio.h>
#include <string.h>

#define GAME_SAVE_MAGIC UINT32_C(0x3147524b)
#define GAME_SAVE_VERSION UINT32_C(1)

static void set_message(game_state *game, const char *message)
{
    if (!game) return;
    (void)snprintf(game->message, sizeof game->message, "%s", message);
}

static uint32_t next_random(game_state *game)
{
    uint32_t value = game->rng;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    game->rng = value ? value : UINT32_C(0x6d2b79f5);
    return game->rng;
}

static bool tile_walkable(int x, int y)
{
    char tile;
    if (x < 0 || x >= GAME_WORLD_COLUMNS ||
        y < 0 || y >= GAME_WORLD_ROWS)
        return false;
    tile = GAME_PROFILE.world[y][x];
    return tile != '#' && tile != '~';
}

static bool objective_nearby(const game_state *game)
{
    static const int offsets[][2] = {
        {0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}
    };
    size_t index;
    for (index = 0; index < sizeof offsets / sizeof offsets[0]; ++index) {
        int x = game->player_x + offsets[index][0];
        int y = game->player_y + offsets[index][1];
        if (x >= 0 && x < GAME_WORLD_COLUMNS &&
            y >= 0 && y < GAME_WORLD_ROWS &&
            GAME_PROFILE.world[y][x] == 'N')
            return true;
    }
    return false;
}

void game_init(game_state *game)
{
    if (!game) return;
    (void)memset(game, 0, sizeof *game);
    game->player_x = GAME_PROFILE.start_x;
    game->player_y = GAME_PROFILE.start_y;
    game->max_hp = 100;
    game->hp = game->max_hp;
    game->max_resource = 24;
    game->resource = game->max_resource;
    game->currency = 25;
    game->rng = UINT32_C(0xc11f00d);
    game->mode = GAME_MODE_WORLD;
    set_message(game, GAME_PROFILE.objective);
}

void game_update(game_state *game)
{
    if (!game) return;
    game->tick++;
    if (game->flash_ticks > 0) game->flash_ticks--;
    if (game->mode == GAME_MODE_ENCOUNTER &&
        game->tick % UINT32_C(90) == 0 && game->hp < game->max_hp)
        game->hp++;
}

game_event game_begin_encounter(game_state *game)
{
    if (!game || game->mode == GAME_MODE_ENCOUNTER)
        return GAME_EVENT_NONE;
    game->mode = GAME_MODE_ENCOUNTER;
    game->enemy_max_hp = 24 + game->progress * 4;
    if (game->enemy_max_hp > 96) game->enemy_max_hp = 96;
    game->enemy_hp = game->enemy_max_hp;
    game->flash_ticks = 8;
    (void)snprintf(game->message, sizeof game->message,
                   "%s closes in.", GAME_PROFILE.enemy_name);
    return GAME_EVENT_ENCOUNTER;
}

game_event game_move(game_state *game, int dx, int dy)
{
    int next_x;
    int next_y;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    next_x = game->player_x + dx;
    next_y = game->player_y + dy;
    if (!tile_walkable(next_x, next_y)) {
        set_message(game, "That route is blocked.");
        return GAME_EVENT_NONE;
    }
    game->player_x = next_x;
    game->player_y = next_y;
    game->steps++;
    if (GAME_PROFILE.world[next_y][next_x] == 'N')
        set_message(game, "A contact is waiting. Press Enter.");
    else
        (void)snprintf(game->message, sizeof game->message,
                       "%s // step %u", GAME_PROFILE.location,
                       game->steps);
    if (GAME_PROFILE.encounter_stride > 0 && game->steps > 0u &&
        game->steps % (uint32_t)GAME_PROFILE.encounter_stride == 0u)
        return game_begin_encounter(game);
    return GAME_EVENT_CONFIRM;
}

game_event game_action(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_WORLD) {
        if (objective_nearby(game)) {
            game->progress++;
            game->currency += 5 + game->progress;
            game->resource += 2;
            if (game->resource > game->max_resource)
                game->resource = game->max_resource;
            set_message(game, "Objective advanced; prototype reward granted.");
        } else {
            set_message(game, "Nothing unusual here yet.");
        }
        return GAME_EVENT_CONFIRM;
    }

    {
        int damage = 7 + game->progress % 5;
        if (game->resource > 0) {
            game->resource--;
            damage += 3;
        }
        game->enemy_hp -= damage;
        game->flash_ticks = 5;
        if (game->enemy_hp <= 0) {
            game->enemy_hp = 0;
            game->mode = GAME_MODE_WORLD;
            game->progress++;
            game->currency += 8 + game->progress * 2;
            set_message(game, "Encounter cleared; exploration resumed.");
            return GAME_EVENT_CONFIRM;
        }
        game->hp -= 2 + (int)(next_random(game) % UINT32_C(5));
        if (game->hp <= 0) {
            game->hp = game->max_hp / 2;
            game->mode = GAME_MODE_WORLD;
            set_message(game, "Prototype recovery returned the party to safety.");
        } else {
            (void)snprintf(game->message, sizeof game->message,
                           "Action dealt %d; hostile has %d HP.",
                           damage, game->enemy_hp);
        }
    }
    return GAME_EVENT_CONFIRM;
}

game_event game_back(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER) {
        game->mode = GAME_MODE_WORLD;
        game->hp -= 3;
        if (game->hp < 1) game->hp = 1;
        set_message(game, "The party withdrew from the encounter.");
        return GAME_EVENT_CONFIRM;
    }
    game->quit = true;
    return GAME_EVENT_NONE;
}

void game_autopilot(game_state *game)
{
    static const int directions[][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    unsigned int direction;
    unsigned int attempt;
    if (!game) return;
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (game->tick % UINT32_C(4) == 0u) (void)game_action(game);
        return;
    }
    direction = (unsigned int)((game->tick / UINT32_C(12)) % UINT32_C(4));
    for (attempt = 0; attempt < 4u; ++attempt) {
        unsigned int selected = (direction + attempt) % 4u;
        int old_x = game->player_x;
        int old_y = game->player_y;
        (void)game_move(game, directions[selected][0], directions[selected][1]);
        if (old_x != game->player_x || old_y != game->player_y) break;
    }
    if (game->tick > 0u && game->tick % UINT32_C(120) == 0u)
        (void)game_begin_encounter(game);
}

bool game_validate(const game_state *game, char *error, size_t error_size)
{
    int row;
    const char *message = NULL;
    if (!game) message = "state pointer is null";
    for (row = 0; !message && row < GAME_WORLD_ROWS; ++row)
        if (!GAME_PROFILE.world[row] ||
            strlen(GAME_PROFILE.world[row]) != GAME_WORLD_COLUMNS)
            message = "profile map dimensions are invalid";
    if (!message && !tile_walkable(game->player_x, game->player_y))
        message = "player occupies a blocked tile";
    if (!message && (game->hp < 1 || game->hp > game->max_hp))
        message = "HP is outside its bounds";
    if (!message && (game->resource < 0 ||
                     game->resource > game->max_resource))
        message = "resource is outside its bounds";
    if (!message && (game->currency < 0 || game->progress < 0))
        message = "progress counters are negative";
    if (!message && game->mode != GAME_MODE_WORLD &&
        game->mode != GAME_MODE_ENCOUNTER)
        message = "game mode is invalid";
    if (message && error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    else if (!message && error && error_size)
        error[0] = '\0';
    return message == NULL;
}

static void put_u32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static uint32_t get_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
           (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES])
{
    if (!game || !payload) return 0u;
    put_u32(payload + 0u, GAME_SAVE_MAGIC);
    put_u32(payload + 4u, GAME_SAVE_VERSION);
    put_u32(payload + 8u, (uint32_t)game->player_x);
    put_u32(payload + 12u, (uint32_t)game->player_y);
    put_u32(payload + 16u, (uint32_t)game->hp);
    put_u32(payload + 20u, (uint32_t)game->resource);
    put_u32(payload + 24u, (uint32_t)game->currency);
    put_u32(payload + 28u, (uint32_t)game->progress);
    put_u32(payload + 32u, game->steps);
    put_u32(payload + 36u, game->rng);
    return GAME_SAVE_BYTES;
}

bool game_save_decode(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    game_state restored;
    if (!game || !payload || payload_size != GAME_SAVE_BYTES ||
        get_u32(payload + 0u) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != GAME_SAVE_VERSION)
        return false;
    game_init(&restored);
    restored.player_x = (int)get_u32(payload + 8u);
    restored.player_y = (int)get_u32(payload + 12u);
    restored.hp = (int)get_u32(payload + 16u);
    restored.resource = (int)get_u32(payload + 20u);
    restored.currency = (int)get_u32(payload + 24u);
    restored.progress = (int)get_u32(payload + 28u);
    restored.steps = get_u32(payload + 32u);
    restored.rng = get_u32(payload + 36u);
    set_message(&restored, "Save loaded; exploration resumed.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

kilixstate_result game_save_store(kilixstate_store *store,
                                  const game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = game_save_encode(game, payload);
    if (size != GAME_SAVE_BYTES) return KILIXSTATE_INVALID;
    return kilixstate_save(store, payload, size);
}

kilixstate_result game_load_store(kilixstate_store *store,
                                  game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = 0u;
    kilixstate_result result = kilixstate_load(store, payload,
                                               sizeof payload, &size);
    if (result != KILIXSTATE_OK) return result;
    return game_save_decode(game, payload, size) ?
           KILIXSTATE_OK : KILIXSTATE_CORRUPT;
}
