#include "game.h"

#include "generated_campaign.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define GAME_SAVE_MAGIC UINT32_C(0x544e464b)
#define GAME_SAVE_VERSION UINT32_C(5)
#define GAME_V4_BYTES 512u
#define GAME_V4_FIELDS_BYTES 368u
#define GAME_V3_FIELDS_BYTES 340u
#define GAME_V2_BYTES 160u
#define GAME_LEGACY_MAGIC UINT32_C(0x3147524b)
#define GAME_LEGACY_BYTES 40u

#define WORLD_FLAG_SKIFF UINT32_C(2)
#define WORLD_FLAG_FORMATION UINT32_C(64)
#define WORLD_FLAG_CAIRN UINT32_C(8192)
#define WORLD_FLAG_ROUTE_ANOMALIES UINT32_C(16384)
#define FANTASY_STANDARD_ATTACK_TICKS 12

typedef struct fantasy_spell_data {
    const char *name;
    int cost;
    int power;
    fantasy_element element;
    int restorative;
} fantasy_spell_data;

static const char *const PARTY_NAMES[FANTASY_PARTY_COUNT] = {
    "ARDEN", "MIRA", "SOL"
};

static const char *const JOB_NAMES[FANTASY_PARTY_COUNT] = {
    "KNIGHT", "BLACK MAGE", "WHITE MAGE"
};

static const fantasy_spell_data SPELLS[FANTASY_SPELL_COUNT] = {
    {"CRESCENT", 3, 15, FANTASY_ELEMENT_NONE, 0},
    {"FIRE", 5, 24, FANTASY_ELEMENT_FIRE, 0},
    {"BLIZZARD", 6, 27, FANTASY_ELEMENT_ICE, 0},
    {"CURE", 5, 31, FANTASY_ELEMENT_HOLY, 1},
    {"ESUNA", 4, 0, FANTASY_ELEMENT_HOLY, 2},
    {"THUNDER", 8, 34, FANTASY_ELEMENT_LIGHTNING, 0}
};

static const char *const ITEM_NAMES[FANTASY_INVENTORY_COUNT] = {
    "POTION", "ETHER", "ANTIDOTE", "PHOENIX FEATHER"
};

static const char *const GEAR_NAMES[FANTASY_GEAR_COUNT] = {
    "BRONZE BLADE", "ASH STAFF", "YEW ROD", "STEEL RONDEL",
    "EMBER ROD", "SAGE CROOK", "LEATHER MAIL", "PRISM MAIL",
    "WARD CHARM"
};

static const int WEAPON_POWER[FANTASY_GEAR_COUNT] = {
    4, 2, 2, 9, 7, 6, 0, 0, 0
};

static const int ARMOR_DEFENSE[FANTASY_GEAR_COUNT] = {
    0, 0, 0, 0, 0, 0, 3, 7, 2
};

static void set_message(game_state *game, const char *message)
{
    if (!game) return;
    (void)snprintf(game->message, sizeof game->message, "%s", message);
}

static void clear_standard_attack(game_state *game)
{
    if (!game) return;
    game->standard_attack_ticks = 0;
    game->standard_attack_actor = -1;
    game->standard_attack_target = -1;
}

static bool fail_test(char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static int minimum_int(int left, int right)
{
    return left < right ? left : right;
}

static int maximum_int(int left, int right)
{
    return left > right ? left : right;
}

static int saturating_add_int(int value, int addition)
{
    return value > INT_MAX - addition ? INT_MAX : value + addition;
}

static uint32_t next_random(game_state *game)
{
    uint32_t value = game->rng;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    game->rng = value != 0u ? value : UINT32_C(0x6d2b79f5);
    return game->rng;
}

static const fantasy_zone_data *zone_data(const game_state *game)
{
    if (!game || game->zone < 0 || game->zone >= FANTASY_ZONE_COUNT)
        return &FANTASY_ZONES[0];
    return &FANTASY_ZONES[game->zone];
}

const char *game_party_name(int index)
{
    return index >= 0 && index < FANTASY_PARTY_COUNT ? PARTY_NAMES[index] : "?";
}

const char *game_job_name(int index)
{
    return index >= 0 && index < FANTASY_PARTY_COUNT ? JOB_NAMES[index] : "?";
}

const char *game_spell_name(int index)
{
    return index >= 0 && index < FANTASY_SPELL_COUNT ? SPELLS[index].name : "?";
}

const char *game_enemy_name(int kind)
{
    return kind >= 0 && kind < FANTASY_ENEMY_CATALOG_COUNT ?
           FANTASY_ENEMY_CATALOG[kind].name : "MONSTER";
}

const char *game_status_name(fantasy_status status)
{
    switch (status) {
    case FANTASY_STATUS_POISON: return "POISON";
    case FANTASY_STATUS_SILENCE: return "SILENCE";
    case FANTASY_STATUS_BLIND: return "BLIND";
    case FANTASY_STATUS_SLEEP: return "SLEEP";
    default: return "OK";
    }
}

const char *game_item_name(int index)
{
    return index >= 0 && index < FANTASY_INVENTORY_COUNT ? ITEM_NAMES[index] : "?";
}

const char *game_gear_name(int index)
{
    return index >= 0 && index < FANTASY_GEAR_COUNT ? GEAR_NAMES[index] : "?";
}

const char *game_zone_name(const game_state *game)
{
    return zone_data(game)->name;
}

const char *game_zone_kind(const game_state *game)
{
    return zone_data(game)->kind;
}

char game_zone_tile(const game_state *game, int x, int y)
{
    if (!game || x < 0 || x >= GAME_WORLD_COLUMNS ||
        y < 0 || y >= GAME_WORLD_ROWS)
        return '#';
    return zone_data(game)->rows[y][x];
}

bool game_world_event_completed(const game_state *game, int x, int y)
{
    int index;
    if (!game) return false;
    for (index = 0; index < FANTASY_EVENT_COUNT; ++index) {
        const fantasy_event_data *event = &FANTASY_EVENTS[index];
        if (event->zone == game->zone && event->x == x && event->y == y)
            return event->flag != 0u &&
                   (game->event_flags & event->flag) != 0u;
    }
    return false;
}

int game_shop_count(void)
{
    return FANTASY_SHOP_COUNT;
}

const char *game_shop_name(int slot)
{
    return slot >= 0 && slot < FANTASY_SHOP_COUNT ?
           FANTASY_SHOP[slot].name : "?";
}

int game_shop_price(int slot)
{
    return slot >= 0 && slot < FANTASY_SHOP_COUNT ?
           FANTASY_SHOP[slot].price : 0;
}

static int member_max_hp(int index, int level)
{
    static const int base[FANTASY_PARTY_COUNT] = {118, 72, 86};
    static const int growth[FANTASY_PARTY_COUNT] = {10, 7, 8};
    return base[index] + growth[index] * level;
}

static int member_max_mp(int index, int level)
{
    static const int base[FANTASY_PARTY_COUNT] = {4, 27, 23};
    static const int growth[FANTASY_PARTY_COUNT] = {2, 5, 4};
    return base[index] + growth[index] * level;
}

static uint32_t initial_spells(int index)
{
    if (index == FANTASY_JOB_KNIGHT)
        return UINT32_C(1) << FANTASY_SPELL_CRESCENT;
    if (index == FANTASY_JOB_BLACK_MAGE)
        return UINT32_C(1) << FANTASY_SPELL_FIRE;
    return UINT32_C(1) << FANTASY_SPELL_CURE;
}

static uint32_t allowed_spells(int index)
{
    if (index == FANTASY_JOB_KNIGHT)
        return UINT32_C(1) << FANTASY_SPELL_CRESCENT;
    if (index == FANTASY_JOB_BLACK_MAGE)
        return (UINT32_C(1) << FANTASY_SPELL_FIRE) |
               (UINT32_C(1) << FANTASY_SPELL_BLIZZARD) |
               (UINT32_C(1) << FANTASY_SPELL_THUNDER);
    return (UINT32_C(1) << FANTASY_SPELL_CURE) |
           (UINT32_C(1) << FANTASY_SPELL_ESUNA);
}

static void refresh_spells(fantasy_party_member *member, int index)
{
    if (index == FANTASY_JOB_BLACK_MAGE && member->level >= 2)
        member->learned_spells |= UINT32_C(1) << FANTASY_SPELL_BLIZZARD;
    if (index == FANTASY_JOB_BLACK_MAGE && member->level >= 4)
        member->learned_spells |= UINT32_C(1) << FANTASY_SPELL_THUNDER;
    if (index == FANTASY_JOB_WHITE_MAGE && member->level >= 2)
        member->learned_spells |= UINT32_C(1) << FANTASY_SPELL_ESUNA;
}

static bool world_cell_walkable(void *context, kilix_world_cell cell)
{
    const game_state *game = context;
    char tile = game_zone_tile(game, (int)cell.x, (int)cell.y);
    if (tile == '#') return false;
    if (tile == '~')
        return (game->world_flags & WORLD_FLAG_SKIFF) != 0u &&
               game->vehicle_mode != 0;
    return true;
}

static bool game_world_grid_init(const game_state *game,
                                 kilix_world_grid *grid)
{
    return game && grid &&
           kilix_world_grid_init(
               grid, GAME_WORLD_COLUMNS, GAME_WORLD_ROWS, (void *)game,
               world_cell_walkable, NULL, NULL) == KILIX_WORLD_OK;
}

static bool tile_walkable(const game_state *game, int x, int y)
{
    kilix_world_grid grid;
    return game_world_grid_init(game, &grid) &&
           kilix_world_cell_walkable(
               &grid, (kilix_world_cell){(int32_t)x, (int32_t)y});
}

static int event_at_or_near(const game_state *game)
{
    int index;
    for (index = 0; index < FANTASY_EVENT_COUNT; ++index) {
        const fantasy_event_data *event = &FANTASY_EVENTS[index];
        int distance;
        if (event->zone != game->zone) continue;
        distance = (event->x > game->player_x ?
                    event->x - game->player_x : game->player_x - event->x) +
                   (event->y > game->player_y ?
                    event->y - game->player_y : game->player_y - event->y);
        if (distance <= 1) return index;
    }
    return -1;
}

static bool party_alive(const game_state *game)
{
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game->party[index].hp > 0) return true;
    return false;
}

static int first_living_party(const game_state *game)
{
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game->party[index].hp > 0) return index;
    return -1;
}

static int next_living_party(const game_state *game, int after)
{
    int offset;
    for (offset = 1; offset <= FANTASY_PARTY_COUNT; ++offset) {
        int index = (after + offset) % FANTASY_PARTY_COUNT;
        if (game->party[index].hp > 0) return index;
    }
    return -1;
}

static int lowest_party_hp(const game_state *game)
{
    int result = -1;
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        if (member->hp <= 0) continue;
        if (result < 0 || member->hp * game->party[result].max_hp <
                          game->party[result].hp * member->max_hp)
            result = index;
    }
    return result;
}

static bool enemies_alive(const game_state *game)
{
    int index;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].hp > 0) return true;
    return false;
}

static int first_living_enemy(const game_state *game)
{
    int index;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].hp > 0) return index;
    return -1;
}

static int living_target_by_roll(const game_state *game, uint32_t roll)
{
    int living[FANTASY_PARTY_COUNT];
    int count = 0;
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game->party[index].hp > 0) living[count++] = index;
    if (count == 0) return -1;
    return living[roll % (uint32_t)count];
}

static int physical_defense(const fantasy_party_member *member)
{
    int defense = 0;
    if (member->armor >= 0 && member->armor < FANTASY_GEAR_COUNT)
        defense += ARMOR_DEFENSE[member->armor];
    if (member->accessory >= 0 && member->accessory < FANTASY_GEAR_COUNT)
        defense += ARMOR_DEFENSE[member->accessory];
    return defense;
}

static int physical_power(const fantasy_party_member *member)
{
    int power = 0;
    if (member->weapon >= 0 && member->weapon < FANTASY_GEAR_COUNT)
        power = WEAPON_POWER[member->weapon];
    return power;
}

int game_standard_attack_damage(game_state *game, int party_index)
{
    static const int base_power[FANTASY_PARTY_COUNT] = {13, 7, 8};
    const fantasy_party_member *member;
    int damage;
    if (!game || party_index < 0 ||
        party_index >= FANTASY_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    damage = base_power[party_index] + member->level * 2 +
             physical_power(member) +
             (int)(next_random(game) % UINT32_C(3));
    if (member->row != 0) damage = (damage + 1) / 2;
    if (member->status == FANTASY_STATUS_BLIND)
        damage = (damage + 1) / 2;
    return damage;
}

game_event game_standard_attack(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, FANTASY_COMMAND_ATTACK);
    if (game->mode != GAME_MODE_WORLD ||
        game->standard_attack_ticks > 0 ||
        game->party[FANTASY_JOB_KNIGHT].hp <= 0)
        return GAME_EVENT_NONE;
    game->standard_attack_ticks = FANTASY_STANDARD_ATTACK_TICKS;
    game->standard_attack_actor = FANTASY_JOB_KNIGHT;
    game->standard_attack_target = -1;
    game->active_member = FANTASY_JOB_KNIGHT;
    set_message(game,
                "Arden swings the Bronze Blade through a complete practice arc.");
    return GAME_EVENT_ATTACK;
}

static bool level_member(fantasy_party_member *member, int index)
{
    bool leveled = false;
    while (member->level < 30 && member->xp >= member->level * 24) {
        int old_hp = member->max_hp;
        int old_mp = member->max_mp;
        member->xp -= member->level * 24;
        member->level++;
        member->max_hp = member_max_hp(index, member->level);
        member->max_mp = member_max_mp(index, member->level);
        member->hp = minimum_int(member->max_hp,
                                 member->hp + member->max_hp - old_hp + 8);
        member->mp = minimum_int(member->max_mp,
                                 member->mp + member->max_mp - old_mp + 3);
        refresh_spells(member, index);
        leveled = true;
    }
    return leveled;
}

static void restore_party(game_state *game, bool full)
{
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        member->hp = full ? member->max_hp : maximum_int(1, member->max_hp / 2);
        member->mp = full ? member->max_mp : member->max_mp / 2;
        member->status = FANTASY_STATUS_NONE;
    }
}

static void select_default_spell(game_state *game)
{
    const fantasy_party_member *member = &game->party[game->active_member];
    int preferred = game->active_member == FANTASY_JOB_KNIGHT ?
                    FANTASY_SPELL_CRESCENT :
                    (game->active_member == FANTASY_JOB_BLACK_MAGE ?
                     FANTASY_SPELL_FIRE : FANTASY_SPELL_CURE);
    if ((member->learned_spells &
         (UINT32_C(1) << (unsigned int)game->selected_spell)) == 0u)
        game->selected_spell = preferred;
}

static void recover_party(game_state *game)
{
    restore_party(game, false);
    game->zone = game->checkpoint_zone;
    game->player_x = game->checkpoint_x;
    game->player_y = game->checkpoint_y;
    game->active_member = 0;
    game->mode = GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->defend_mask = 0u;
    game->boss_phase = 0;
    clear_standard_attack(game);
    game->gil = game->gil > 12 ? game->gil - 12 : 0;
    set_message(game, "The checkpoint crystal recalls the defeated party.");
}

static void complete_battle(game_state *game)
{
    const char *on_complete_cinematic =
        game->encounter_id >= 0 &&
        game->encounter_id < FANTASY_ENCOUNTER_COUNT ?
        FANTASY_ENCOUNTERS[game->encounter_id].on_complete_cinematic : NULL;
    int xp = 0;
    int reward = 0;
    bool leveled = false;
    int index;
    for (index = 0; index < game->enemy_count; ++index) {
        int kind = game->enemies[index].kind;
        if (kind >= 0 && kind < FANTASY_ENEMY_CATALOG_COUNT) {
            xp += FANTASY_ENEMY_CATALOG[kind].xp;
            reward += FANTASY_ENEMY_CATALOG[kind].gil;
        }
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        member->xp = saturating_add_int(member->xp, xp);
        if (member->hp <= 0) member->hp = 1;
        if (level_member(member, index)) leveled = true;
    }
    game->gil = saturating_add_int(game->gil, reward);
    if (game->encounter_id == 5) {
        game->world_flags |= UINT32_C(128);
        game->event_flags |= UINT32_C(128);
        game->quest_stage = maximum_int(game->quest_stage, 4);
    } else if (game->encounter_id == 7) {
        game->world_flags |= UINT32_C(4096);
        game->event_flags |= UINT32_C(4096);
        game->quest_stage = maximum_int(game->quest_stage, 8);
    }
    game->mode = GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->defend_mask = 0u;
    game->boss_phase = 0;
    clear_standard_attack(game);
    if (game->inventory[FANTASY_ITEM_POTION] < 99 &&
        game->quest_stage % 2 == 0)
        game->inventory[FANTASY_ITEM_POTION]++;
    if (leveled)
        (void)snprintf(game->message, sizeof game->message,
                       "Victory: %d XP, %d gil, and new spellcraft.", xp, reward);
    else
        (void)snprintf(game->message, sizeof game->message,
                       "Victory: the party earns %d XP and %d gil.", xp, reward);
    if (on_complete_cinematic)
        (void)game_begin_cinematic_id(game, on_complete_cinematic);
}

static int elemental_damage(int damage, fantasy_element element, int enemy_kind)
{
    const fantasy_enemy_data *data;
    if (enemy_kind < 0 || enemy_kind >= FANTASY_ENEMY_CATALOG_COUNT)
        return damage;
    data = &FANTASY_ENEMY_CATALOG[enemy_kind];
    if (element != FANTASY_ELEMENT_NONE && element == data->weakness)
        return damage * 2;
    if (element != FANTASY_ELEMENT_NONE && element == data->element)
        return maximum_int(1, damage / 2);
    return damage;
}

static bool damage_enemy(game_state *game, int index, int damage,
                         fantasy_element element)
{
    fantasy_enemy *enemy;
    if (index < 0 || index >= game->enemy_count ||
        game->enemies[index].hp <= 0)
        return false;
    enemy = &game->enemies[index];
    damage = elemental_damage(maximum_int(1, damage), element, enemy->kind);
    enemy->hp -= damage;
    if (enemy->hp < 0) enemy->hp = 0;
    game->flash_ticks = 5;
    if (game->encounter_id == 7 && enemy->kind == 7 &&
        enemy->hp > 0 && enemy->hp <= enemy->max_hp / 2 &&
        game->boss_phase < 2) {
        game->boss_phase = 2;
        enemy->phase = 2;
        set_message(game, "The Wyrm Core fractures; the crown enters phase two!");
    }
    if (!enemies_alive(game)) {
        complete_battle(game);
        return true;
    }
    return false;
}

static void damage_party_member(game_state *game, int target_index,
                                int raw_damage)
{
    fantasy_party_member *target = &game->party[target_index];
    int damage = raw_damage - physical_defense(target);
    uint32_t bit = UINT32_C(1) << (unsigned int)target_index;
    if (target->row != 0) damage = (damage * 3 + 3) / 4;
    if ((game->defend_mask & bit) != 0u) damage = (damage + 1) / 2;
    damage = maximum_int(1, damage);
    target->hp -= damage;
    if (target->hp < 0) target->hp = 0;
}

static void enemy_phase(game_state *game)
{
    int index;
    for (index = 0; index < game->enemy_count; ++index) {
        fantasy_enemy *enemy = &game->enemies[index];
        const fantasy_enemy_data *data;
        int target_index;
        uint32_t roll;
        int damage;
        if (enemy->hp <= 0 || !party_alive(game)) continue;
        data = &FANTASY_ENEMY_CATALOG[enemy->kind];
        roll = next_random(game);
        target_index = living_target_by_roll(game, roll);
        if (target_index < 0) break;
        damage = data->attack + game->battle_round / 4 + enemy->phase * 2;
        if (data->ai_pattern == 3 && game->battle_round % 3 != 0) {
            enemy->phase = 1;
            (void)snprintf(game->message, sizeof game->message,
                           "%s gathers force behind its guard.", data->name);
            continue;
        }
        if (data->ai_pattern == 3 && enemy->phase != 0) {
            damage += 9;
            enemy->phase = 0;
        }
        if (data->ai_pattern == 4 && game->battle_round % 3 == 0) {
            int party_index;
            for (party_index = 0; party_index < FANTASY_PARTY_COUNT;
                 ++party_index)
                if (game->party[party_index].hp > 0)
                    damage_party_member(game, party_index, damage - 2);
            set_message(game, "The boss pattern strikes every row.");
        } else {
            damage_party_member(game, target_index, damage);
            if (game->party[target_index].hp > 0) {
                if (data->ai_pattern == 1 && game->battle_round % 3 == 0)
                    game->party[target_index].status = FANTASY_STATUS_SILENCE;
                else if (data->ai_pattern == 2 && roll % UINT32_C(5) == 0u)
                    game->party[target_index].status = FANTASY_STATUS_BLIND;
                else if (data->ai_pattern == 4 && roll % UINT32_C(4) == 0u)
                    game->party[target_index].status = FANTASY_STATUS_POISON;
            }
            (void)snprintf(game->message, sizeof game->message,
                           "%s executes pattern %d against %s.", data->name,
                           data->ai_pattern, game_party_name(target_index));
        }
    }
    game->defend_mask = 0u;
    if (game->battle_round < INT_MAX) game->battle_round++;
    game->flash_ticks = game->accessibility_mode == 2 ? 0 : 6;
    if (!party_alive(game)) {
        recover_party(game);
        return;
    }
    game->active_member = first_living_party(game);
    game->selected_party = lowest_party_hp(game);
    select_default_spell(game);
}

static void advance_party_turn(game_state *game, int previous)
{
    int next;
    if (game->mode != GAME_MODE_ENCOUNTER) return;
    next = next_living_party(game, previous);
    if (next < 0) {
        recover_party(game);
        return;
    }
    if (next <= previous) {
        enemy_phase(game);
        return;
    }
    game->active_member = next;
    select_default_spell(game);
}

void game_init(game_state *game)
{
    int index;
    if (!game) return;
    (void)memset(game, 0, sizeof *game);
    game->player_x = FANTASY_START_X;
    game->player_y = FANTASY_START_Y;
    game->zone = FANTASY_START_ZONE;
    game->checkpoint_x = game->player_x;
    game->checkpoint_y = game->player_y;
    game->checkpoint_zone = game->zone;
    game->gil = 80;
    game->inventory[FANTASY_ITEM_POTION] = 3;
    game->inventory[FANTASY_ITEM_ETHER] = 1;
    game->inventory[FANTASY_ITEM_ANTIDOTE] = 1;
    game->rng = UINT32_C(0x0fa17a5e);
    game->mode = GAME_MODE_WORLD;
    game->gear_owned = UINT32_C(0x147); /* starter weapons, mail and charm */
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        member->level = 1;
        member->max_hp = member_max_hp(index, member->level);
        member->max_mp = member_max_mp(index, member->level);
        member->hp = member->max_hp;
        member->mp = member->max_mp;
        member->status = FANTASY_STATUS_NONE;
        member->row = index == FANTASY_JOB_KNIGHT ? 0 : 1;
        member->weapon = index;
        member->armor = index == FANTASY_JOB_KNIGHT ? 6 : -1;
        member->accessory = index == FANTASY_JOB_WHITE_MAGE ? 8 : -1;
        member->learned_spells = initial_spells(index);
    }
    game->active_member = 0;
    game->selected_party = 0;
    game->selected_spell = FANTASY_SPELL_CRESCENT;
    game->dialogue_event = -1;
    game->shop_id = -1;
    game->cinematic_id = -1;
    game->cinematic_return_mode = GAME_MODE_WORLD;
    clear_standard_attack(game);
    set_message(game, GAME_PROFILE.objective);
}

void game_update(game_state *game)
{
    if (!game) return;
    game->tick++;
    if (game->flash_ticks > 0) game->flash_ticks--;
    if (game->standard_attack_ticks > 0) {
        game->standard_attack_ticks--;
        if (game->standard_attack_ticks == 0)
            clear_standard_attack(game);
    }
    if (game->walk_ticks > 0u) {
        game->walk_ticks--;
        game->walk_phase++;
    }
}

game_event game_begin_encounter_id(game_state *game, int encounter_id)
{
    const fantasy_encounter_data *encounter;
    int index;
    if (!game || game->mode != GAME_MODE_WORLD || !party_alive(game) ||
        encounter_id < 0 || encounter_id >= FANTASY_ENCOUNTER_COUNT)
        return GAME_EVENT_NONE;
    encounter = &FANTASY_ENCOUNTERS[encounter_id];
    game->mode = GAME_MODE_ENCOUNTER;
    clear_standard_attack(game);
    game->battle_round = 1;
    game->defend_mask = 0u;
    game->active_member = first_living_party(game);
    game->enemy_count = encounter->enemy_count;
    game->encounter_id = encounter_id;
    game->boss_phase = encounter->boss != 0 ? 1 : 0;
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        fantasy_enemy *enemy = &game->enemies[index];
        if (index < encounter->enemy_count) {
            int kind = encounter->enemies[index];
            int rank_bonus = game->quest_stage * 3;
            enemy->kind = kind;
            enemy->max_hp = FANTASY_ENEMY_CATALOG[kind].hp + rank_bonus;
            enemy->hp = enemy->max_hp;
            enemy->phase = 0;
            enemy->status = FANTASY_STATUS_NONE;
            enemy->part = encounter->boss != 0 ? index : 0;
        } else {
            *enemy = (fantasy_enemy){0, 0, 0, 0, FANTASY_STATUS_NONE, 0};
        }
    }
    game->selected_enemy = first_living_enemy(game);
    game->selected_party = lowest_party_hp(game);
    select_default_spell(game);
    game->flash_ticks = game->accessibility_mode == 2 ? 0 : 8;
    (void)snprintf(game->message, sizeof game->message,
                   "%s takes the first turn; choose a target and command.",
                   game_party_name(game->active_member));
    return GAME_EVENT_ENCOUNTER;
}

game_event game_begin_encounter(game_state *game)
{
    int candidates[FANTASY_ENCOUNTER_COUNT];
    int count = 0;
    int index;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    for (index = 0; index < FANTASY_ENCOUNTER_COUNT; ++index) {
        const fantasy_encounter_data *encounter = &FANTASY_ENCOUNTERS[index];
        if (encounter->zone == game->zone && encounter->boss == 0)
            candidates[count++] = index;
    }
    if (count == 0) return GAME_EVENT_NONE;
    index = candidates[next_random(game) % (uint32_t)count];
    return game_begin_encounter_id(game, index);
}

static uint32_t cinematic_bit(int index)
{
    return index >= 0 && index < 32 ?
           UINT32_C(1) << (unsigned int)index : 0u;
}

static void clear_cinematic_cursor(game_state *game)
{
    game->cinematic_id = -1;
    game->cinematic_page = 0;
    game->cinematic_return_mode = GAME_MODE_WORLD;
    game->cinematic_replay = 0;
}

static game_event begin_cinematic(game_state *game, int index, bool replay)
{
    const fantasy_cinematic_data *cinematic = game_cinematic_at(index);
    uint32_t bit = cinematic_bit(index);
    game_mode return_mode;
    if (!game || !cinematic || bit == 0u ||
        (game->mode != GAME_MODE_WORLD &&
         game->mode != GAME_MODE_CHRONICLE))
        return GAME_EVENT_NONE;
    if ((game->world_flags & cinematic->requires_world_flags) !=
        cinematic->requires_world_flags) {
        set_message(game, "The Chronicle cannot open before its story state.");
        return GAME_EVENT_ERROR;
    }
    if (replay) {
        if ((game->cinematic_seen & bit) == 0u) {
            set_message(game, "That cinematic has not been recorded yet.");
            return GAME_EVENT_ERROR;
        }
    } else if ((game->cinematic_seen & bit) != 0u) {
        set_message(game, "That cinematic is already recorded in the Chronicle.");
        return GAME_EVENT_CONFIRM;
    }
    return_mode =
        replay && game->mode == GAME_MODE_CHRONICLE ?
        GAME_MODE_CHRONICLE : GAME_MODE_WORLD;
    game->mode = GAME_MODE_CINEMATIC;
    game->cinematic_id = index;
    game->cinematic_page = 0;
    game->cinematic_return_mode = return_mode;
    game->cinematic_replay = replay ? 1 : 0;
    game->chronicle_cursor = index;
    game->chronicle_page = 0;
    clear_standard_attack(game);
    (void)snprintf(game->message, sizeof game->message,
                   "%s // %s", cinematic->title, cinematic->location);
    return replay ? GAME_EVENT_CONFIRM : GAME_EVENT_CINEMATIC_START;
}

game_event game_begin_cinematic_id(game_state *game, const char *id)
{
    int index = game_cinematic_find(id);
    return index >= 0 ?
           begin_cinematic(game, index, false) : GAME_EVENT_ERROR;
}

game_event game_open_chronicle(game_state *game)
{
    int index;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    for (index = 0; index < game_cinematic_count(); ++index)
        if ((game->cinematic_seen & cinematic_bit(index)) != 0u) break;
    if (index >= game_cinematic_count()) {
        set_message(game, "No illustrated scenes have been recorded yet.");
        return GAME_EVENT_ERROR;
    }
    game->mode = GAME_MODE_CHRONICLE;
    game->chronicle_cursor = index;
    game->chronicle_page = 0;
    set_message(game, "Chronicle opened; left/right select, up/down read.");
    return GAME_EVENT_MENU;
}

static game_event move_chronicle(game_state *game, int dx, int dy)
{
    const fantasy_cinematic_data *cinematic;
    int count = game_cinematic_count();
    int step = dx < 0 ? -1 : 1;
    int attempts;
    if (!game || game->mode != GAME_MODE_CHRONICLE || count < 1)
        return GAME_EVENT_NONE;
    if (dx != 0) {
        for (attempts = 0; attempts < count; ++attempts) {
            game->chronicle_cursor += step;
            if (game->chronicle_cursor < 0)
                game->chronicle_cursor = count - 1;
            game->chronicle_cursor %= count;
            if ((game->cinematic_seen &
                 cinematic_bit(game->chronicle_cursor)) != 0u)
                break;
        }
        game->chronicle_page = 0;
    }
    cinematic = game_cinematic_at(game->chronicle_cursor);
    if (!cinematic) return GAME_EVENT_ERROR;
    if (dy != 0) {
        game->chronicle_page += dy < 0 ? -1 : 1;
        if (game->chronicle_page < 0)
            game->chronicle_page = cinematic->page_count - 1;
        game->chronicle_page %= cinematic->page_count;
    }
    (void)snprintf(game->message, sizeof game->message,
                   "Chronicle: %s // transcript %d/%d.",
                   cinematic->title, game->chronicle_page + 1,
                   cinematic->page_count);
    return GAME_EVENT_CONFIRM;
}

static game_event complete_cinematic(game_state *game)
{
    const fantasy_cinematic_data *cinematic;
    game_mode return_mode;
    uint32_t bit;
    bool replay;
    if (!game || game->mode != GAME_MODE_CINEMATIC)
        return GAME_EVENT_NONE;
    cinematic = game_cinematic_at(game->cinematic_id);
    bit = cinematic_bit(game->cinematic_id);
    if (!cinematic || bit == 0u) {
        game->mode = GAME_MODE_WORLD;
        clear_cinematic_cursor(game);
        set_message(game, "The invalid cinematic checkpoint was closed safely.");
        return GAME_EVENT_ERROR;
    }
    replay = game->cinematic_replay != 0;
    return_mode = game->cinematic_return_mode;
    if (!replay && (game->cinematic_seen & bit) == 0u) {
        game->world_flags |= cinematic->completion_world_flags;
        game->quest_stage = maximum_int(
            game->quest_stage, cinematic->completion_quest_stage);
        game->cinematic_seen |= bit;
    }
    game->mode =
        replay && return_mode == GAME_MODE_CHRONICLE ?
        GAME_MODE_CHRONICLE : GAME_MODE_WORLD;
    clear_cinematic_cursor(game);
    set_message(game, cinematic->completion_message);
    return replay ? GAME_EVENT_CONFIRM : GAME_EVENT_CINEMATIC_COMPLETE;
}

static game_event continue_cinematic(game_state *game)
{
    const fantasy_cinematic_data *cinematic;
    if (!game || game->mode != GAME_MODE_CINEMATIC)
        return GAME_EVENT_NONE;
    cinematic = game_cinematic_at(game->cinematic_id);
    if (!cinematic) return complete_cinematic(game);
    if (game->cinematic_page + 1 < cinematic->page_count) {
        game->cinematic_page++;
        return GAME_EVENT_CONFIRM;
    }
    return complete_cinematic(game);
}

static void face_movement(game_state *game, int dx, int dy)
{
    game_player_facing facing = game->player_facing;
    if (dx < 0) facing = GAME_PLAYER_LEFT;
    else if (dx > 0) facing = GAME_PLAYER_RIGHT;
    else if (dy < 0) facing = GAME_PLAYER_UP;
    else if (dy > 0) facing = GAME_PLAYER_DOWN;
    if (facing != game->player_facing) {
        game->player_facing = facing;
        game->walk_ticks = 0u;
        game->walk_phase = 0u;
    }
}

game_event game_move(game_state *game, int dx, int dy)
{
    const fantasy_zone_data *zone;
    int next_x;
    int next_y;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_CHRONICLE)
        return move_chronicle(game, dx, dy);
    if (game->mode == GAME_MODE_MENU)
        return game_menu_action(game, dy != 0 ? dy : dx);
    if (game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    face_movement(game, dx, dy);
    next_x = game->player_x + dx;
    next_y = game->player_y + dy;
    if (!tile_walkable(game, next_x, next_y)) {
        set_message(game, game_zone_tile(game, next_x, next_y) == '~' ?
                    "The water route needs the skiff; find the reedwright." :
                    "The party cannot cross that terrain.");
        return GAME_EVENT_ERROR;
    }
    game->player_x = next_x;
    game->player_y = next_y;
    game->steps++;
    game->walk_ticks = 12u;
    zone = zone_data(game);
    if (event_at_or_near(game) >= 0)
        set_message(game, "An event is nearby. Press Enter to interact.");
    else
        (void)snprintf(game->message, sizeof game->message,
                       "%s // %s route // step %u", zone->name, zone->kind,
                       game->steps);
    if (zone->encounter_stride > 0 && game->steps > 0u &&
        game->steps % (uint32_t)zone->encounter_stride == 0u)
        return game_begin_encounter(game);
    return GAME_EVENT_CONFIRM;
}

game_event game_cycle_target(game_state *game, int direction)
{
    int offset;
    if (!game || game->mode != GAME_MODE_ENCOUNTER) return GAME_EVENT_NONE;
    for (offset = 1; offset <= game->enemy_count; ++offset) {
        int index = game->selected_enemy +
                    (direction < 0 ? -offset : offset);
        while (index < 0) index += game->enemy_count;
        index %= game->enemy_count;
        if (game->enemies[index].hp > 0) {
            game->selected_enemy = index;
            break;
        }
    }
    game->selected_party += direction < 0 ? -1 : 1;
    if (game->selected_party < 0) game->selected_party = FANTASY_PARTY_COUNT - 1;
    game->selected_party %= FANTASY_PARTY_COUNT;
    (void)snprintf(game->message, sizeof game->message,
                   "Targets: %s / %s.",
                   game_enemy_name(game->enemies[game->selected_enemy].kind),
                   game_party_name(game->selected_party));
    return GAME_EVENT_CONFIRM;
}

game_event game_cycle_spell(game_state *game, int direction)
{
    const fantasy_party_member *member;
    int offset;
    if (!game || game->mode != GAME_MODE_ENCOUNTER) return GAME_EVENT_NONE;
    member = &game->party[game->active_member];
    for (offset = 1; offset <= FANTASY_SPELL_COUNT; ++offset) {
        int spell = game->selected_spell + (direction < 0 ? -offset : offset);
        while (spell < 0) spell += FANTASY_SPELL_COUNT;
        spell %= FANTASY_SPELL_COUNT;
        if ((member->learned_spells &
             (UINT32_C(1) << (unsigned int)spell)) != 0u) {
            game->selected_spell = spell;
            break;
        }
    }
    (void)snprintf(game->message, sizeof game->message,
                   "%s prepares %s.", game_party_name(game->active_member),
                   game_spell_name(game->selected_spell));
    return GAME_EVENT_CONFIRM;
}

static game_event use_item(game_state *game)
{
    int target = game->selected_party;
    fantasy_party_member *member;
    if (target < 0 || target >= FANTASY_PARTY_COUNT) target = lowest_party_hp(game);
    if (target < 0) return GAME_EVENT_NONE;
    member = &game->party[target];
    if (member->hp <= 0 && game->inventory[FANTASY_ITEM_PHOENIX] > 0) {
        game->inventory[FANTASY_ITEM_PHOENIX]--;
        member->hp = maximum_int(1, member->max_hp / 3);
        member->status = FANTASY_STATUS_NONE;
        set_message(game, "A phoenix feather returns an ally to the formation.");
        return GAME_EVENT_CONFIRM;
    }
    if (member->hp < member->max_hp && game->inventory[FANTASY_ITEM_POTION] > 0) {
        game->inventory[FANTASY_ITEM_POTION]--;
        member->hp = minimum_int(member->max_hp, member->hp + 40);
        (void)snprintf(game->message, sizeof game->message,
                       "A potion restores %s.", game_party_name(target));
        return GAME_EVENT_CONFIRM;
    }
    if (member->mp < member->max_mp && game->inventory[FANTASY_ITEM_ETHER] > 0) {
        game->inventory[FANTASY_ITEM_ETHER]--;
        member->mp = minimum_int(member->max_mp, member->mp + 18);
        (void)snprintf(game->message, sizeof game->message,
                       "An ether restores %s's MP.", game_party_name(target));
        return GAME_EVENT_CONFIRM;
    }
    if (member->status != FANTASY_STATUS_NONE &&
        game->inventory[FANTASY_ITEM_ANTIDOTE] > 0) {
        game->inventory[FANTASY_ITEM_ANTIDOTE]--;
        member->status = FANTASY_STATUS_NONE;
        set_message(game, "An antidote clears the selected condition.");
        return GAME_EVENT_CONFIRM;
    }
    set_message(game, "No carried item can help the selected ally.");
    return GAME_EVENT_ERROR;
}

static game_event cast_selected_spell(game_state *game, int actor_index)
{
    fantasy_party_member *actor = &game->party[actor_index];
    const fantasy_spell_data *spell = &SPELLS[game->selected_spell];
    uint32_t bit = UINT32_C(1) << (unsigned int)game->selected_spell;
    int target;
    if ((actor->learned_spells & bit) == 0u || actor->mp < spell->cost ||
        (actor->status == FANTASY_STATUS_SILENCE &&
         actor_index != FANTASY_JOB_KNIGHT)) {
        set_message(game, "That spell is not learned or cannot be cast now.");
        return GAME_EVENT_ERROR;
    }
    actor->mp -= spell->cost;
    if (game->selected_spell == FANTASY_SPELL_CRESCENT) {
        int index;
        int power = spell->power + actor->level * 3 + physical_power(actor);
        for (index = 0; index < game->enemy_count; ++index) {
            if (game->mode != GAME_MODE_ENCOUNTER) break;
            if (game->enemies[index].hp > 0)
                (void)damage_enemy(game, index, power, spell->element);
        }
        if (game->mode == GAME_MODE_ENCOUNTER)
            set_message(game, "Crescent cuts across the entire formation.");
        return GAME_EVENT_CONFIRM;
    }
    if (spell->restorative != 0) {
        target = game->selected_party;
        if (target < 0 || target >= FANTASY_PARTY_COUNT ||
            game->party[target].hp <= 0)
            target = lowest_party_hp(game);
        if (target < 0) return GAME_EVENT_NONE;
        if (spell->restorative == 1) {
            int healing = spell->power + actor->level * 5;
            game->party[target].hp = minimum_int(game->party[target].max_hp,
                                                 game->party[target].hp + healing);
            (void)snprintf(game->message, sizeof game->message,
                           "Cure restores %s.", game_party_name(target));
        } else {
            game->party[target].status = FANTASY_STATUS_NONE;
            (void)snprintf(game->message, sizeof game->message,
                           "Esuna clears %s's condition.", game_party_name(target));
        }
        return GAME_EVENT_CONFIRM;
    }
    target = game->selected_enemy;
    if (target < 0 || target >= game->enemy_count || game->enemies[target].hp <= 0)
        target = first_living_enemy(game);
    if (target < 0) return GAME_EVENT_NONE;
    (void)damage_enemy(game, target, spell->power + actor->level * 4,
                       spell->element);
    if (game->mode == GAME_MODE_ENCOUNTER)
        (void)snprintf(game->message, sizeof game->message,
                       "%s strikes %s.", spell->name,
                       game_enemy_name(game->enemies[target].kind));
    return GAME_EVENT_CONFIRM;
}

game_event game_battle_command(game_state *game, fantasy_command command)
{
    fantasy_party_member *actor;
    int actor_index;
    game_event result = GAME_EVENT_CONFIRM;
    if (!game || command < FANTASY_COMMAND_ATTACK ||
        command > FANTASY_COMMAND_ROW || game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 || game->active_member >= FANTASY_PARTY_COUNT)
        return GAME_EVENT_NONE;
    actor_index = game->active_member;
    actor = &game->party[actor_index];
    if (actor->hp <= 0) {
        advance_party_turn(game, actor_index);
        return GAME_EVENT_NONE;
    }
    if (actor->status == FANTASY_STATUS_POISON) {
        actor->hp = maximum_int(0, actor->hp - 3);
        if (actor->hp == 0) {
            (void)snprintf(game->message, sizeof game->message,
                           "%s falls to poison.", game_party_name(actor_index));
            advance_party_turn(game, actor_index);
            return GAME_EVENT_CONFIRM;
        }
    }
    if (actor->status == FANTASY_STATUS_SLEEP) {
        actor->status = FANTASY_STATUS_NONE;
        set_message(game, "The sleeping ally loses a turn, then wakes.");
        advance_party_turn(game, actor_index);
        return GAME_EVENT_CONFIRM;
    }
    if (command == FANTASY_COMMAND_SKILL) {
        result = cast_selected_spell(game, actor_index);
        if (result == GAME_EVENT_ERROR) return result;
        if (result == GAME_EVENT_CONFIRM) result = GAME_EVENT_MAGIC;
    } else if (command == FANTASY_COMMAND_ITEM) {
        result = use_item(game);
        if (result == GAME_EVENT_ERROR) return result;
        if (result == GAME_EVENT_CONFIRM) result = GAME_EVENT_ITEM;
    } else if (command == FANTASY_COMMAND_DEFEND) {
        game->defend_mask |= UINT32_C(1) << (unsigned int)actor_index;
        (void)snprintf(game->message, sizeof game->message,
                       "%s braces in the %s row.", game_party_name(actor_index),
                       actor->row == 0 ? "front" : "back");
        result = GAME_EVENT_DEFEND;
    } else if (command == FANTASY_COMMAND_ROW) {
        if ((game->world_flags & WORLD_FLAG_FORMATION) == 0u) {
            set_message(game, "The formation command has not been unlocked.");
            return GAME_EVENT_ERROR;
        }
        actor->row = actor->row == 0 ? 1 : 0;
        (void)snprintf(game->message, sizeof game->message,
                       "%s moves to the %s row.", game_party_name(actor_index),
                       actor->row == 0 ? "front" : "back");
        result = GAME_EVENT_ROW;
    } else {
        int target = game->selected_enemy;
        int damage;
        if (target < 0 || target >= game->enemy_count ||
            game->enemies[target].hp <= 0)
            target = first_living_enemy(game);
        if (target < 0) return GAME_EVENT_NONE;
        damage = game_standard_attack_damage(game, actor_index);
        game->standard_attack_ticks = FANTASY_STANDARD_ATTACK_TICKS;
        game->standard_attack_actor = actor_index;
        game->standard_attack_target = target;
        (void)damage_enemy(game, target, damage, FANTASY_ELEMENT_NONE);
        if (game->mode == GAME_MODE_ENCOUNTER)
            (void)snprintf(game->message, sizeof game->message,
                           "%s attacks selected %s for %d.",
                           game_party_name(actor_index),
                           game_enemy_name(game->enemies[target].kind), damage);
        result = GAME_EVENT_ATTACK;
    }
    if (game->mode == GAME_MODE_CINEMATIC)
        return GAME_EVENT_CINEMATIC_START;
    if (game->mode != GAME_MODE_ENCOUNTER) return GAME_EVENT_VICTORY;
    advance_party_turn(game, actor_index);
    if (game->mode != GAME_MODE_ENCOUNTER) return GAME_EVENT_DEFEAT;
    return result;
}

static uint32_t story_bit_index(uint32_t mask)
{
    uint32_t index = 0u;
    while (index < 32u && (mask & (UINT32_C(1) << index)) == 0u) ++index;
    return index;
}

static void apply_event_reward(game_state *game, const fantasy_event_data *event)
{
    kilix_story_action actions[2];
    kilix_story_state story;
    uint64_t flags;
    uint32_t index;
    if (event->flag == 0u || (game->event_flags & event->flag) != 0u) return;
    index = story_bit_index(event->flag);
    if (index >= 32u) return;
    flags = (uint64_t)game->world_flags |
            (uint64_t)game->event_flags << 32;
    if (kilix_story_state_bind(&story, &flags, 1u, NULL, 0u) !=
        KILIX_STORY_OK)
        return;
    actions[0] = (kilix_story_action){
        KILIX_STORY_ACTION_SET_FLAG, index, 0
    };
    actions[1] = (kilix_story_action){
        KILIX_STORY_ACTION_SET_FLAG, UINT32_C(32) + index, 0
    };
    if (kilix_story_apply_actions(&story, actions, 2u) != KILIX_STORY_OK)
        return;
    game->world_flags = (uint32_t)flags;
    game->event_flags = (uint32_t)(flags >> 32);
    if (event->flag == UINT32_C(1)) game->quest_stage = maximum_int(game->quest_stage, 1);
    if (event->flag == UINT32_C(4)) {
        game->party[FANTASY_JOB_BLACK_MAGE].learned_spells |=
            UINT32_C(1) << FANTASY_SPELL_BLIZZARD;
        game->party[FANTASY_JOB_WHITE_MAGE].learned_spells |=
            UINT32_C(1) << FANTASY_SPELL_ESUNA;
        game->quest_stage = maximum_int(game->quest_stage, 3);
    }
    if (event->flag == UINT32_C(8)) game->gear_owned |= UINT32_C(1) << 3;
    if (event->flag == UINT32_C(16)) {
        game->party[FANTASY_JOB_BLACK_MAGE].learned_spells |=
            UINT32_C(1) << FANTASY_SPELL_THUNDER;
        game->gear_owned |= UINT32_C(1) << 8;
        game->quest_stage = maximum_int(game->quest_stage, 5);
    }
    if (event->flag == UINT32_C(512)) {
        game->gear_owned |= UINT32_C(1) << 7;
        game->quest_stage = maximum_int(game->quest_stage, 6);
    }
    if (event->flag == UINT32_C(2048)) game->quest_stage = maximum_int(game->quest_stage, 7);
    if (event->kind == FANTASY_EVENT_DIALOGUE ||
        event->kind == FANTASY_EVENT_CUTSCENE)
        game->gil = saturating_add_int(game->gil, 12);
}

static game_event finish_dialogue(game_state *game)
{
    const fantasy_event_data *event;
    if (game->dialogue_event < 0 || game->dialogue_event >= FANTASY_EVENT_COUNT) {
        game->mode = GAME_MODE_WORLD;
        return GAME_EVENT_NONE;
    }
    event = &FANTASY_EVENTS[game->dialogue_event];
    apply_event_reward(game, event);
    game->mode = GAME_MODE_WORLD;
    game->dialogue_event = -1;
    game->dialogue_line = 0;
    set_message(game, "The chronicle records this change in the world.");
    return event->flag != 0u ? GAME_EVENT_QUEST : GAME_EVENT_CONFIRM;
}

static game_event continue_dialogue(game_state *game)
{
    const fantasy_event_data *event;
    if (game->dialogue_event < 0 || game->dialogue_event >= FANTASY_EVENT_COUNT) {
        game->mode = GAME_MODE_WORLD;
        return GAME_EVENT_NONE;
    }
    event = &FANTASY_EVENTS[game->dialogue_event];
    game->dialogue_line++;
    if (game->dialogue_line < 3 && event->lines[game->dialogue_line][0] != '\0') {
        set_message(game, event->lines[game->dialogue_line]);
        return GAME_EVENT_CONFIRM;
    }
    return finish_dialogue(game);
}

game_event game_action(game_state *game)
{
    const fantasy_event_data *event;
    int event_index;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, FANTASY_COMMAND_ATTACK);
    if (game->mode == GAME_MODE_CINEMATIC)
        return continue_cinematic(game);
    if (game->mode == GAME_MODE_CHRONICLE)
        return begin_cinematic(game, game->chronicle_cursor, true);
    if (game->mode == GAME_MODE_DIALOGUE) return continue_dialogue(game);
    if (game->mode == GAME_MODE_MENU) return game_menu_action(game, 0);
    if (game->mode == GAME_MODE_SHOP) {
        set_message(game, "Choose shop slot 1-4, or Escape to leave.");
        return GAME_EVENT_CONFIRM;
    }
    event_index = event_at_or_near(game);
    if (event_index < 0) {
        set_message(game, "There is nothing to interact with here.");
        return GAME_EVENT_ERROR;
    }
    event = &FANTASY_EVENTS[event_index];
    if ((game->world_flags & event->requires) != event->requires) {
        set_message(game, "A missing quest flag seals this route or event.");
        return GAME_EVENT_ERROR;
    }
    if (event->kind == FANTASY_EVENT_TRANSITION) {
        game->zone = event->next_zone;
        game->player_x = event->next_x;
        game->player_y = event->next_y;
        game->vehicle_mode = 0;
        set_message(game, event->lines[0]);
        return GAME_EVENT_CONFIRM;
    }
    if (event->kind == FANTASY_EVENT_SHOP) {
        game->mode = GAME_MODE_SHOP;
        game->shop_id = event->arg;
        set_message(game, event->lines[0]);
        return GAME_EVENT_CONFIRM;
    }
    if (event->kind == FANTASY_EVENT_SAVE_POINT) {
        restore_party(game, true);
        game->checkpoint_zone = game->zone;
        game->checkpoint_x = game->player_x;
        game->checkpoint_y = game->player_y;
        set_message(game, event->lines[0]);
        return GAME_EVENT_REST;
    }
    if (event->kind == FANTASY_EVENT_VEHICLE) {
        if ((game->world_flags & event->flag) == 0u) apply_event_reward(game, event);
        game->vehicle_mode = game->vehicle_mode == 0 ? 1 : 0;
        set_message(game, game->vehicle_mode != 0 ?
                    "The party boards the skiff; shallow water is passable." :
                    "The party beaches the skiff.");
        return GAME_EVENT_QUEST;
    }
    if (event->kind == FANTASY_EVENT_CHEST) {
        if ((game->event_flags & event->flag) != 0u) {
            set_message(game, "The authored chest is already empty.");
            return GAME_EVENT_CONFIRM;
        }
        apply_event_reward(game, event);
        if (event->arg >= 0 && event->arg < FANTASY_INVENTORY_COUNT)
            game->inventory[event->arg] = minimum_int(99,
                game->inventory[event->arg] + (event->arg == 1 ? 2 : 1));
        set_message(game, event->lines[0]);
        return GAME_EVENT_QUEST;
    }
    if (event->kind == FANTASY_EVENT_BOSS) {
        if ((game->event_flags & event->flag) != 0u) {
            set_message(game, "Only a quiet crystal scar remains here.");
            return GAME_EVENT_CONFIRM;
        }
        return game_begin_encounter_id(game, event->arg);
    }
    if ((game->event_flags & event->flag) != 0u) {
        set_message(game, "This conversation is complete; its world flag remains.");
        return GAME_EVENT_CONFIRM;
    }
    game->mode = GAME_MODE_DIALOGUE;
    game->dialogue_event = event_index;
    game->dialogue_line = 0;
    set_message(game, event->lines[0]);
    return GAME_EVENT_CONFIRM;
}

game_event game_shop_buy(game_state *game, int slot)
{
    const fantasy_shop_data *entry;
    if (!game || game->mode != GAME_MODE_SHOP ||
        slot < 0 || slot >= FANTASY_SHOP_COUNT)
        return GAME_EVENT_NONE;
    entry = &FANTASY_SHOP[slot];
    if (game->gil < entry->price) {
        set_message(game, "The party does not have enough gil.");
        return GAME_EVENT_ERROR;
    }
    if (entry->item >= 0 && game->inventory[entry->item] >= 99) {
        set_message(game, "That inventory stack is full.");
        return GAME_EVENT_ERROR;
    }
    if (entry->gear >= 0 &&
        (game->gear_owned & (UINT32_C(1) << (unsigned int)entry->gear)) != 0u) {
        set_message(game, "The party already owns that equipment.");
        return GAME_EVENT_ERROR;
    }
    game->gil -= entry->price;
    if (entry->item >= 0) game->inventory[entry->item]++;
    if (entry->gear >= 0)
        game->gear_owned |= UINT32_C(1) << (unsigned int)entry->gear;
    (void)snprintf(game->message, sizeof game->message,
                   "Purchased %s for %d gil.", entry->name, entry->price);
    return GAME_EVENT_PURCHASE;
}

static bool gear_compatible(int member, int gear)
{
    if (member == FANTASY_JOB_KNIGHT)
        return gear == 0 || gear == 3 || gear == 6 || gear == 7 || gear == 8;
    if (member == FANTASY_JOB_BLACK_MAGE)
        return gear == 1 || gear == 4 || gear == 7 || gear == 8;
    return gear == 2 || gear == 5 || gear == 7 || gear == 8;
}

static void equip_gear(fantasy_party_member *member, int gear)
{
    if (gear <= 5) member->weapon = gear;
    else if (gear <= 7) member->armor = gear;
    else member->accessory = gear;
}

game_event game_menu_action(game_state *game, int direction)
{
    int offset;
    fantasy_party_member *member;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_WORLD) {
        game->mode = GAME_MODE_MENU;
        game->menu_index = 0;
        set_message(game, "Equipment and inventory opened; arrows choose an ally.");
        return GAME_EVENT_MENU;
    }
    if (game->mode != GAME_MODE_MENU) return GAME_EVENT_NONE;
    if (direction != 0) {
        game->menu_index += direction < 0 ? -1 : 1;
        if (game->menu_index < 0) game->menu_index = FANTASY_PARTY_COUNT - 1;
        game->menu_index %= FANTASY_PARTY_COUNT;
        (void)snprintf(game->message, sizeof game->message,
                       "Equipment focus: %s.", game_party_name(game->menu_index));
        return GAME_EVENT_CONFIRM;
    }
    member = &game->party[game->menu_index];
    for (offset = 1; offset <= FANTASY_GEAR_COUNT; ++offset) {
        int gear = (member->weapon + offset) % FANTASY_GEAR_COUNT;
        uint32_t bit = UINT32_C(1) << (unsigned int)gear;
        if ((game->gear_owned & bit) != 0u &&
            gear_compatible(game->menu_index, gear) &&
            gear != member->weapon && gear != member->armor &&
            gear != member->accessory) {
            equip_gear(member, gear);
            (void)snprintf(game->message, sizeof game->message,
                           "%s equips %s.", game_party_name(game->menu_index),
                           game_gear_name(gear));
            return GAME_EVENT_EQUIP;
        }
    }
    set_message(game, "No other compatible owned equipment is available.");
    return GAME_EVENT_ERROR;
}

game_event game_toggle_accessibility(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    game->accessibility_mode = (game->accessibility_mode + 1) % 3;
    if (game->accessibility_mode == 1)
        set_message(game, "Accessibility: high contrast labels enabled.");
    else if (game->accessibility_mode == 2)
        set_message(game, "Accessibility: reduced motion and strong contrast.");
    else
        set_message(game, "Accessibility: standard presentation.");
    return GAME_EVENT_CONFIRM;
}

game_event game_back(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_CINEMATIC) {
        const fantasy_cinematic_data *cinematic =
            game_cinematic_at(game->cinematic_id);
        if (!cinematic || !cinematic->skippable) {
            set_message(game, "This cinematic cannot be skipped at this point.");
            return GAME_EVENT_ERROR;
        }
        return complete_cinematic(game);
    }
    if (game->mode == GAME_MODE_DIALOGUE)
        return finish_dialogue(game);
    if (game->mode == GAME_MODE_CHRONICLE) {
        game->mode = GAME_MODE_WORLD;
        game->chronicle_page = 0;
        set_message(game, "Chronicle closed; exploration resumed.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (game->boss_phase != 0) {
            set_message(game, "Boss encounters cannot be escaped.");
            return GAME_EVENT_ERROR;
        }
        game->mode = GAME_MODE_WORLD;
        game->enemy_count = 0;
        game->defend_mask = 0u;
        clear_standard_attack(game);
        game->gil = game->gil > 8 ? game->gil - 8 : 0;
        game->steps += 3u;
        set_message(game, "The party escapes, losing gil and route time.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode != GAME_MODE_WORLD) {
        game->mode = GAME_MODE_WORLD;
        game->dialogue_event = -1;
        game->shop_id = -1;
        clear_cinematic_cursor(game);
        set_message(game, "Returned to exploration.");
        return GAME_EVENT_CONFIRM;
    }
    game->quit = true;
    return GAME_EVENT_NONE;
}

void game_autopilot(game_state *game)
{
    static const int directions[][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    unsigned int direction;
    unsigned int attempt;
    if (!game) return;
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (game->tick % UINT32_C(5) == 0u) {
            fantasy_party_member *member = &game->party[game->active_member];
            if (member->hp < member->max_hp / 3 &&
                game->inventory[FANTASY_ITEM_POTION] > 0)
                (void)game_battle_command(game, FANTASY_COMMAND_ITEM);
            else if (member->mp >= SPELLS[game->selected_spell].cost)
                (void)game_battle_command(game, FANTASY_COMMAND_SKILL);
            else
                (void)game_battle_command(game, FANTASY_COMMAND_ATTACK);
        }
        return;
    }
    if (game->mode == GAME_MODE_DIALOGUE) {
        if (game->tick % UINT32_C(7) == 0u) (void)game_action(game);
        return;
    }
    if (game->mode == GAME_MODE_CINEMATIC) {
        if (game->tick % UINT32_C(7) == 0u) (void)game_action(game);
        return;
    }
    if (game->mode != GAME_MODE_WORLD) {
        (void)game_back(game);
        return;
    }
    direction = (unsigned int)((game->tick / UINT32_C(10)) % UINT32_C(4));
    for (attempt = 0u; attempt < 4u; ++attempt) {
        unsigned int selected = (direction + attempt) % 4u;
        int old_x = game->player_x;
        int old_y = game->player_y;
        (void)game_move(game, directions[selected][0], directions[selected][1]);
        if (old_x != game->player_x || old_y != game->player_y) break;
    }
    if (game->tick > 0u && game->tick % UINT32_C(151) == 0u)
        (void)game_begin_encounter(game);
}

bool game_validate(const game_state *game, char *error, size_t error_size)
{
    const char *message = NULL;
    int index;
    int row;
    if (!game) message = "state pointer is null";
    if (!message && (game->zone < 0 || game->zone >= FANTASY_ZONE_COUNT))
        message = "zone is invalid";
    for (row = 0; !message && row < GAME_WORLD_ROWS; ++row)
        if (strlen(zone_data(game)->rows[row]) != GAME_WORLD_COLUMNS)
            message = "compiled zone dimensions are invalid";
    if (!message && !tile_walkable(game, game->player_x, game->player_y))
        message = "party occupies a blocked tile";
    if (!message && (game->checkpoint_zone < 0 ||
                     game->checkpoint_zone >= FANTASY_ZONE_COUNT ||
                     game->checkpoint_x < 0 ||
                     game->checkpoint_x >= GAME_WORLD_COLUMNS ||
                     game->checkpoint_y < 0 ||
                     game->checkpoint_y >= GAME_WORLD_ROWS))
        message = "checkpoint is invalid";
    if (!message &&
        (FANTASY_ZONES[game->checkpoint_zone]
             .rows[game->checkpoint_y][game->checkpoint_x] == '#' ||
         FANTASY_ZONES[game->checkpoint_zone]
             .rows[game->checkpoint_y][game->checkpoint_x] == '~'))
        message = "checkpoint occupies a blocked tile";
    if (!message && (game->gil < 0 || game->quest_stage < 0 ||
                     game->quest_stage > 99))
        message = "campaign counters are invalid";
    if (!message && (game->mode < GAME_MODE_WORLD ||
                     game->mode > GAME_MODE_CHRONICLE))
        message = "game mode is invalid";
    if (!message &&
        (game->player_facing < GAME_PLAYER_DOWN ||
         game->player_facing > GAME_PLAYER_UP ||
         game->walk_ticks > 12u))
        message = "player movement presentation is invalid";
    if (!message && (game->enemy_count < 0 ||
                     game->enemy_count > FANTASY_ENEMY_COUNT))
        message = "enemy count is invalid";
    if (!message && (game->defend_mask & ~UINT32_C(0x7)) != 0u)
        message = "defend mask is invalid";
    if (!message && (game->boss_phase < 0 || game->boss_phase > 2 ||
                     (game->mode != GAME_MODE_ENCOUNTER &&
                      game->boss_phase != 0)))
        message = "boss phase is invalid";
    if (!message &&
        (game->standard_attack_ticks < 0 ||
         game->standard_attack_ticks > FANTASY_STANDARD_ATTACK_TICKS ||
         (game->standard_attack_ticks == 0 &&
          (game->standard_attack_actor != -1 ||
           game->standard_attack_target != -1)) ||
         (game->standard_attack_ticks > 0 &&
          (game->standard_attack_actor < 0 ||
           game->standard_attack_actor >= FANTASY_PARTY_COUNT ||
           !((game->mode == GAME_MODE_WORLD &&
              game->standard_attack_actor == FANTASY_JOB_KNIGHT &&
              game->standard_attack_target == -1) ||
             (game->mode == GAME_MODE_ENCOUNTER &&
              game->standard_attack_target >= 0 &&
              game->standard_attack_target < game->enemy_count))))))
        message = "standard attack presentation is invalid";
    for (index = 0; !message && index < FANTASY_INVENTORY_COUNT; ++index)
        if (game->inventory[index] < 0 || game->inventory[index] > 99)
            message = "inventory count is invalid";
    if (!message && (game->gear_owned & ~UINT32_C(0x1ff)) != 0u)
        message = "gear ownership mask is invalid";
    for (index = 0; !message && index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        if (member->level < 1 || member->level > 30 || member->xp < 0)
            message = "party progression is invalid";
        else if (member->max_hp != member_max_hp(index, member->level) ||
                 member->max_mp != member_max_mp(index, member->level) ||
                 member->hp < 0 || member->hp > member->max_hp ||
                 member->mp < 0 || member->mp > member->max_mp)
            message = "party HP or MP is invalid";
        else if (member->status < FANTASY_STATUS_NONE ||
                 member->status > FANTASY_STATUS_SLEEP ||
                 member->row < 0 || member->row > 1)
            message = "party condition or row is invalid";
        else if (member->weapon < 0 || member->weapon > 5 ||
                 (member->armor >= 0 &&
                  (member->armor < 6 || member->armor > 7)) ||
                 member->armor < -1 ||
                 (member->accessory != -1 && member->accessory != 8) ||
                 member->learned_spells == 0u ||
                 (member->learned_spells & ~allowed_spells(index)) != 0u ||
                 (member->learned_spells & initial_spells(index)) == 0u)
            message = "party loadout is invalid";
        else if (!gear_compatible(index, member->weapon) ||
                 (member->armor >= 0 &&
                  !gear_compatible(index, member->armor)) ||
                 (member->accessory >= 0 &&
                  !gear_compatible(index, member->accessory)) ||
                 (game->gear_owned &
                  (UINT32_C(1) << (unsigned int)member->weapon)) == 0u ||
                 (member->armor >= 0 &&
                  (game->gear_owned &
                   (UINT32_C(1) << (unsigned int)member->armor)) == 0u) ||
                 (member->accessory >= 0 &&
                  (game->gear_owned &
                   (UINT32_C(1) << (unsigned int)member->accessory)) == 0u))
            message = "party equipment is incompatible or not owned";
    }
    if (!message && !party_alive(game)) message = "the party is defeated";
    if (!message && (game->active_member < 0 ||
                     game->active_member >= FANTASY_PARTY_COUNT ||
                     game->selected_party < 0 ||
                     game->selected_party >= FANTASY_PARTY_COUNT ||
                     game->selected_spell < 0 ||
                     game->selected_spell >= FANTASY_SPELL_COUNT))
        message = "party selection is invalid";
    if (!message && game->mode == GAME_MODE_ENCOUNTER &&
        (game->enemy_count < 1 || game->enemy_count > FANTASY_ENEMY_COUNT ||
         !enemies_alive(game) || game->selected_enemy < 0 ||
         game->selected_enemy >= game->enemy_count))
        message = "encounter formation is invalid";
    if (!message && game->mode == GAME_MODE_ENCOUNTER &&
        (game->encounter_id < 0 || game->encounter_id >= FANTASY_ENCOUNTER_COUNT))
        message = "encounter id is invalid";
    if (!message && game->mode == GAME_MODE_ENCOUNTER &&
        ((FANTASY_ENCOUNTERS[game->encounter_id].boss == 0 &&
          game->boss_phase != 0) ||
         (FANTASY_ENCOUNTERS[game->encounter_id].boss != 0 &&
          game->boss_phase == 0)))
        message = "encounter boss state is inconsistent";
    if (!message && game->mode == GAME_MODE_DIALOGUE &&
        (game->dialogue_event < 0 || game->dialogue_event >= FANTASY_EVENT_COUNT ||
         game->dialogue_line < 0 || game->dialogue_line > 2))
        message = "dialogue cursor is invalid";
    if (!message && game->mode == GAME_MODE_SHOP && game->shop_id != 0)
        message = "shop cursor is invalid";
    if (!message && game->mode == GAME_MODE_MENU &&
        (game->menu_index < 0 || game->menu_index >= FANTASY_PARTY_COUNT))
        message = "equipment menu cursor is invalid";
    if (!message) {
        int count = game_cinematic_count();
        uint32_t allowed_seen =
            count >= 32 ? UINT32_MAX :
            ((UINT32_C(1) << (unsigned int)count) - UINT32_C(1));
        if (count < 1 || count > GAME_CINEMATIC_CAPACITY ||
            (game->cinematic_seen & ~allowed_seen) != 0u)
            message = "cinematic completion mask is invalid";
        else if (game->chronicle_cursor < 0 ||
                 game->chronicle_cursor >= count ||
                 game->chronicle_page < 0 ||
                 game->chronicle_page >= GAME_CINEMATIC_PAGE_CAPACITY)
            message = "chronicle cursor is invalid";
        else if (game->mode == GAME_MODE_CHRONICLE) {
            const fantasy_cinematic_data *cinematic =
                game_cinematic_at(game->chronicle_cursor);
            if (!cinematic ||
                (game->cinematic_seen &
                 cinematic_bit(game->chronicle_cursor)) == 0u ||
                game->chronicle_page >= cinematic->page_count)
                message = "chronicle selection is not recorded";
        }
        if (!message && game->mode == GAME_MODE_CINEMATIC) {
            const fantasy_cinematic_data *cinematic =
                game_cinematic_at(game->cinematic_id);
            if (!cinematic || game->cinematic_page < 0 ||
                game->cinematic_page >= cinematic->page_count ||
                (game->cinematic_return_mode != GAME_MODE_WORLD &&
                 game->cinematic_return_mode != GAME_MODE_CHRONICLE) ||
                (game->cinematic_replay != 0 &&
                 game->cinematic_replay != 1) ||
                (game->world_flags & cinematic->requires_world_flags) !=
                 cinematic->requires_world_flags ||
                (game->cinematic_replay != 0 &&
                 (game->cinematic_seen &
                  cinematic_bit(game->cinematic_id)) == 0u))
                message = "active cinematic checkpoint is invalid";
        } else if (!message &&
                   (game->cinematic_id != -1 ||
                    game->cinematic_page != 0 ||
                    game->cinematic_return_mode != GAME_MODE_WORLD ||
                    game->cinematic_replay != 0)) {
            message = "inactive cinematic cursor is not clear";
        }
    }
    for (index = 0; !message && index < game->enemy_count; ++index) {
        const fantasy_enemy *enemy = &game->enemies[index];
        if (enemy->kind < 0 || enemy->kind >= FANTASY_ENEMY_CATALOG_COUNT ||
            enemy->max_hp < 1 || enemy->hp < 0 || enemy->hp > enemy->max_hp ||
            enemy->phase < 0 || enemy->phase > 2 ||
            enemy->part < 0 || enemy->part >= FANTASY_ENEMY_COUNT ||
            enemy->status < FANTASY_STATUS_NONE ||
            enemy->status > FANTASY_STATUS_SLEEP)
            message = "enemy state is invalid";
    }
    if (!message && (game->accessibility_mode < 0 ||
                     game->accessibility_mode > 2 ||
                     game->vehicle_mode < 0 || game->vehicle_mode > 1))
        message = "presentation or vehicle state is invalid";
    if (message && error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    else if (!message && error && error_size > 0u)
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

static void write_field(uint8_t *payload, size_t *offset, uint32_t value)
{
    put_u32(payload + *offset, value);
    *offset += 4u;
}

static bool read_int_field(const uint8_t *payload, size_t *offset, int *value)
{
    uint32_t raw = get_u32(payload + *offset);
    *offset += 4u;
    if (raw > (uint32_t)INT_MAX) return false;
    *value = (int)raw;
    return true;
}

static void write_signed_field(uint8_t *payload, size_t *offset, int value)
{
    write_field(payload, offset, value < 0 ? UINT32_MAX : (uint32_t)value);
}

static bool read_signed_field(const uint8_t *payload, size_t *offset, int *value)
{
    uint32_t raw = get_u32(payload + *offset);
    *offset += 4u;
    if (raw == UINT32_MAX) {
        *value = -1;
        return true;
    }
    if (raw > (uint32_t)INT_MAX) return false;
    *value = (int)raw;
    return true;
}

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES])
{
    size_t offset = 0u;
    int index;
    if (!game || !payload || !game_validate(game, NULL, 0u)) return 0u;
    (void)memset(payload, 0, GAME_SAVE_BYTES);
    write_field(payload, &offset, GAME_SAVE_MAGIC);
    write_field(payload, &offset, GAME_SAVE_VERSION);
    write_field(payload, &offset, (uint32_t)game->player_x);
    write_field(payload, &offset, (uint32_t)game->player_y);
    write_field(payload, &offset, (uint32_t)game->zone);
    write_field(payload, &offset, (uint32_t)game->checkpoint_x);
    write_field(payload, &offset, (uint32_t)game->checkpoint_y);
    write_field(payload, &offset, (uint32_t)game->checkpoint_zone);
    write_field(payload, &offset, (uint32_t)game->gil);
    write_field(payload, &offset, (uint32_t)game->quest_stage);
    write_field(payload, &offset, game->world_flags);
    write_field(payload, &offset, game->event_flags);
    write_field(payload, &offset, game->steps);
    write_field(payload, &offset, game->tick);
    write_field(payload, &offset, game->rng);
    write_field(payload, &offset, (uint32_t)game->mode);
    for (index = 0; index < FANTASY_INVENTORY_COUNT; ++index)
        write_field(payload, &offset, (uint32_t)game->inventory[index]);
    write_field(payload, &offset, game->gear_owned);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        write_field(payload, &offset, (uint32_t)member->hp);
        write_field(payload, &offset, (uint32_t)member->mp);
        write_field(payload, &offset, (uint32_t)member->level);
        write_field(payload, &offset, (uint32_t)member->xp);
        write_field(payload, &offset, (uint32_t)member->status);
        write_field(payload, &offset, (uint32_t)member->row);
        write_signed_field(payload, &offset, member->weapon);
        write_signed_field(payload, &offset, member->armor);
        write_signed_field(payload, &offset, member->accessory);
        write_field(payload, &offset, member->learned_spells);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        const fantasy_enemy *enemy = &game->enemies[index];
        write_field(payload, &offset, (uint32_t)enemy->hp);
        write_field(payload, &offset, (uint32_t)enemy->max_hp);
        write_field(payload, &offset, (uint32_t)enemy->kind);
        write_field(payload, &offset, (uint32_t)enemy->phase);
        write_field(payload, &offset, (uint32_t)enemy->status);
        write_field(payload, &offset, (uint32_t)enemy->part);
    }
    write_field(payload, &offset, (uint32_t)game->active_member);
    write_field(payload, &offset, (uint32_t)game->enemy_count);
    write_field(payload, &offset, (uint32_t)game->battle_round);
    write_field(payload, &offset, game->defend_mask);
    write_field(payload, &offset, (uint32_t)game->selected_enemy);
    write_field(payload, &offset, (uint32_t)game->selected_party);
    write_field(payload, &offset, (uint32_t)game->selected_spell);
    write_field(payload, &offset, (uint32_t)game->encounter_id);
    write_field(payload, &offset, (uint32_t)game->boss_phase);
    write_signed_field(payload, &offset, game->dialogue_event);
    write_field(payload, &offset, (uint32_t)game->dialogue_line);
    write_signed_field(payload, &offset, game->shop_id);
    write_field(payload, &offset, (uint32_t)game->menu_index);
    write_field(payload, &offset, (uint32_t)game->vehicle_mode);
    write_field(payload, &offset, (uint32_t)game->accessibility_mode);
    write_field(payload, &offset, (uint32_t)game->flash_ticks);
    write_field(payload, &offset, game->cinematic_seen);
    write_signed_field(payload, &offset, game->cinematic_id);
    write_field(payload, &offset, (uint32_t)game->cinematic_page);
    write_field(payload, &offset, (uint32_t)game->cinematic_return_mode);
    write_field(payload, &offset, (uint32_t)game->cinematic_replay);
    write_field(payload, &offset, (uint32_t)game->chronicle_cursor);
    write_field(payload, &offset, (uint32_t)game->chronicle_page);
    return offset <= GAME_SAVE_BYTES ? GAME_SAVE_BYTES : 0u;
}

static bool decode_v1(game_state *game, const uint8_t *payload, size_t size)
{
    game_state restored;
    int hp;
    int mp;
    if (size != GAME_LEGACY_BYTES || get_u32(payload) != GAME_LEGACY_MAGIC ||
        get_u32(payload + 4u) != UINT32_C(1) ||
        get_u32(payload + 8u) > (uint32_t)INT_MAX ||
        get_u32(payload + 12u) > (uint32_t)INT_MAX ||
        get_u32(payload + 16u) > (uint32_t)INT_MAX ||
        get_u32(payload + 20u) > (uint32_t)INT_MAX ||
        get_u32(payload + 24u) > (uint32_t)INT_MAX ||
        get_u32(payload + 28u) > (uint32_t)INT_MAX)
        return false;
    game_init(&restored);
    restored.player_x = (int)get_u32(payload + 8u);
    restored.player_y = (int)get_u32(payload + 12u);
    hp = (int)get_u32(payload + 16u);
    mp = (int)get_u32(payload + 20u);
    restored.party[0].hp = minimum_int(hp, restored.party[0].max_hp);
    restored.party[0].mp = minimum_int(mp, restored.party[0].max_mp);
    restored.gil = (int)get_u32(payload + 24u);
    restored.quest_stage = (int)get_u32(payload + 28u);
    restored.steps = get_u32(payload + 32u);
    restored.rng = get_u32(payload + 36u);
    if (!tile_walkable(&restored, restored.player_x, restored.player_y)) {
        restored.player_x = FANTASY_START_X;
        restored.player_y = FANTASY_START_Y;
    }
    set_message(&restored, "Version-1 chronicle migrated into the Crystal Road.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static bool decode_v2(game_state *game, const uint8_t *payload, size_t size)
{
    game_state restored;
    size_t offset = 8u;
    int old_mode;
    int old_potions;
    int old_enemy_count;
    int index;
    size_t reserve;
    if (size != GAME_V2_BYTES || get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != UINT32_C(2))
        return false;
    game_init(&restored);
    if (!read_int_field(payload, &offset, &restored.player_x) ||
        !read_int_field(payload, &offset, &restored.player_y) ||
        !read_int_field(payload, &offset, &restored.gil) ||
        !read_int_field(payload, &offset, &restored.quest_stage))
        return false;
    restored.event_flags = get_u32(payload + offset); offset += 4u;
    restored.world_flags = restored.event_flags;
    restored.steps = get_u32(payload + offset); offset += 4u;
    restored.tick = get_u32(payload + offset); offset += 4u;
    restored.rng = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &old_mode) ||
        !read_int_field(payload, &offset, &restored.active_member) ||
        !read_int_field(payload, &offset, &old_potions) ||
        !read_int_field(payload, &offset, &old_enemy_count) ||
        !read_int_field(payload, &offset, &restored.battle_round))
        return false;
    if (old_mode < GAME_MODE_WORLD || old_mode > GAME_MODE_ENCOUNTER)
        return false;
    restored.inventory[FANTASY_ITEM_POTION] = old_potions;
    restored.defend_mask = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &restored.flash_ticks)) return false;
    restored.enemy_count = old_enemy_count;
    for (index = 0; index < 2; ++index) {
        int old_kind;
        if (!read_int_field(payload, &offset, &restored.enemies[index].hp) ||
            !read_int_field(payload, &offset, &restored.enemies[index].max_hp) ||
            !read_int_field(payload, &offset, &old_kind))
            return false;
        restored.enemies[index].kind = old_kind == 2 ? 7 : old_kind;
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &restored.party[index];
        int status;
        if (!read_int_field(payload, &offset, &member->hp) ||
            !read_int_field(payload, &offset, &member->mp) ||
            !read_int_field(payload, &offset, &member->level) ||
            !read_int_field(payload, &offset, &member->xp) ||
            !read_int_field(payload, &offset, &status))
            return false;
        if (member->level < 1 || member->level > 20) return false;
        member->max_hp = member_max_hp(index, member->level);
        member->max_mp = member_max_mp(index, member->level);
        member->status = (fantasy_status)status;
        refresh_spells(member, index);
    }
    for (reserve = offset; reserve < GAME_V2_BYTES; ++reserve)
        if (payload[reserve] != 0u) return false;
    offset = GAME_V2_BYTES;
    if (offset != GAME_V2_BYTES) return false;
    if (!tile_walkable(&restored, restored.player_x, restored.player_y)) {
        restored.player_x = FANTASY_START_X;
        restored.player_y = FANTASY_START_Y;
    }
    restored.mode = old_mode == 1 && restored.enemy_count > 0 ?
                    GAME_MODE_ENCOUNTER : GAME_MODE_WORLD;
    restored.selected_enemy = first_living_enemy(&restored);
    if (restored.selected_enemy < 0) restored.selected_enemy = 0;
    restored.selected_party = lowest_party_hp(&restored);
    restored.encounter_id = 0;
    select_default_spell(&restored);
    set_message(&restored, "Version-2 party save migrated with loadouts inferred.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static bool decode_v3_or_later(game_state *game, const uint8_t *payload,
                               size_t size, uint32_t version)
{
    game_state restored;
    size_t expected_size =
        version == GAME_SAVE_VERSION ? GAME_SAVE_BYTES : GAME_V4_BYTES;
    size_t offset = 8u;
    size_t reserve;
    const char *message;
    int mode;
    int index;
    if (!game || !payload) return false;
    if (size != expected_size || get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != version ||
        (version != UINT32_C(3) && version != UINT32_C(4) &&
         version != GAME_SAVE_VERSION))
        return false;
    game_init(&restored);
    if (!read_int_field(payload, &offset, &restored.player_x) ||
        !read_int_field(payload, &offset, &restored.player_y) ||
        !read_int_field(payload, &offset, &restored.zone) ||
        !read_int_field(payload, &offset, &restored.checkpoint_x) ||
        !read_int_field(payload, &offset, &restored.checkpoint_y) ||
        !read_int_field(payload, &offset, &restored.checkpoint_zone) ||
        !read_int_field(payload, &offset, &restored.gil) ||
        !read_int_field(payload, &offset, &restored.quest_stage))
        return false;
    restored.world_flags = get_u32(payload + offset); offset += 4u;
    restored.event_flags = get_u32(payload + offset); offset += 4u;
    restored.steps = get_u32(payload + offset); offset += 4u;
    restored.tick = get_u32(payload + offset); offset += 4u;
    restored.rng = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &mode)) return false;
    restored.mode = (game_mode)mode;
    for (index = 0; index < FANTASY_INVENTORY_COUNT; ++index)
        if (!read_int_field(payload, &offset, &restored.inventory[index])) return false;
    restored.gear_owned = get_u32(payload + offset); offset += 4u;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &restored.party[index];
        int status;
        if (!read_int_field(payload, &offset, &member->hp) ||
            !read_int_field(payload, &offset, &member->mp) ||
            !read_int_field(payload, &offset, &member->level) ||
            !read_int_field(payload, &offset, &member->xp) ||
            !read_int_field(payload, &offset, &status) ||
            !read_int_field(payload, &offset, &member->row) ||
            !read_signed_field(payload, &offset, &member->weapon) ||
            !read_signed_field(payload, &offset, &member->armor) ||
            !read_signed_field(payload, &offset, &member->accessory))
            return false;
        member->status = (fantasy_status)status;
        member->learned_spells = get_u32(payload + offset); offset += 4u;
        if (member->level < 1 || member->level > 30) return false;
        member->max_hp = member_max_hp(index, member->level);
        member->max_mp = member_max_mp(index, member->level);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        fantasy_enemy *enemy = &restored.enemies[index];
        int status;
        if (!read_int_field(payload, &offset, &enemy->hp) ||
            !read_int_field(payload, &offset, &enemy->max_hp) ||
            !read_int_field(payload, &offset, &enemy->kind) ||
            !read_int_field(payload, &offset, &enemy->phase) ||
            !read_int_field(payload, &offset, &status) ||
            !read_int_field(payload, &offset, &enemy->part))
            return false;
        enemy->status = (fantasy_status)status;
    }
    if (!read_int_field(payload, &offset, &restored.active_member) ||
        !read_int_field(payload, &offset, &restored.enemy_count) ||
        !read_int_field(payload, &offset, &restored.battle_round)) return false;
    restored.defend_mask = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &restored.selected_enemy) ||
        !read_int_field(payload, &offset, &restored.selected_party) ||
        !read_int_field(payload, &offset, &restored.selected_spell) ||
        !read_int_field(payload, &offset, &restored.encounter_id) ||
        !read_int_field(payload, &offset, &restored.boss_phase) ||
        !read_signed_field(payload, &offset, &restored.dialogue_event) ||
        !read_int_field(payload, &offset, &restored.dialogue_line) ||
        !read_signed_field(payload, &offset, &restored.shop_id) ||
        !read_int_field(payload, &offset, &restored.menu_index) ||
        !read_int_field(payload, &offset, &restored.vehicle_mode) ||
        !read_int_field(payload, &offset, &restored.accessibility_mode) ||
        !read_int_field(payload, &offset, &restored.flash_ticks))
        return false;
    if (offset != GAME_V3_FIELDS_BYTES) return false;
    if (version >= UINT32_C(4)) {
        int cinematic_return_mode;
        restored.cinematic_seen = get_u32(payload + offset); offset += 4u;
        if (!read_signed_field(payload, &offset, &restored.cinematic_id) ||
            !read_int_field(payload, &offset, &restored.cinematic_page) ||
            !read_int_field(payload, &offset, &cinematic_return_mode) ||
            !read_int_field(payload, &offset, &restored.cinematic_replay) ||
            !read_int_field(payload, &offset, &restored.chronicle_cursor) ||
            !read_int_field(payload, &offset, &restored.chronicle_page))
            return false;
        restored.cinematic_return_mode = (game_mode)cinematic_return_mode;
        if (offset != GAME_V4_FIELDS_BYTES) return false;
    }
    for (reserve = offset; reserve < expected_size; ++reserve)
        if (payload[reserve] != 0u) return false;
    restored.quit = false;
    if (version == GAME_SAVE_VERSION)
        message = "Version-5 Crystal Road chronicle restored.";
    else if (version == UINT32_C(4))
        message = "Version-4 Crystal Road chronicle migrated.";
    else
        message = "Version-3 Crystal Road chronicle migrated.";
    set_message(&restored, message);
    if (offset > expected_size || !game_validate(&restored, NULL, 0u))
        return false;
    *game = restored;
    return true;
}

static bool decode_v3(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v3_or_later(game, payload, size, UINT32_C(3));
}

static bool decode_v4(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v3_or_later(game, payload, size, UINT32_C(4));
}

static bool decode_v5(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v3_or_later(game, payload, size, GAME_SAVE_VERSION);
}

typedef struct save_decode_context {
    game_state *game;
    const uint8_t *payload;
    size_t payload_size;
} save_decode_context;

static bool finish_migration(kilixstate_reader *reader, bool decoded)
{
    return decoded &&
           kilixstate_skip(reader, kilixstate_reader_remaining(reader));
}

static bool migrate_v1(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v1(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v2(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v2(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v3(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v3(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v4(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v4(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v5(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v5(decode->game, decode->payload, decode->payload_size));
}

bool game_save_decode(game_state *game, const uint8_t *payload, size_t size)
{
    static const kilixstate_migration migrations[] = {
        {UINT32_C(1), GAME_LEGACY_BYTES - 4u, false, migrate_v1},
        {UINT32_C(2), GAME_V2_BYTES - 4u, false, migrate_v2},
        {UINT32_C(3), GAME_V4_BYTES - 4u, false, migrate_v3},
        {UINT32_C(4), GAME_V4_BYTES - 4u, false, migrate_v4},
        {GAME_SAVE_VERSION, GAME_SAVE_BYTES - 4u, false, migrate_v5}
    };
    save_decode_context context = {game, payload, size};
    if (!game || !payload || size < 8u) return false;
    return kilixstate_migrate(
               payload + 4u, size - 4u,
               migrations, sizeof migrations / sizeof migrations[0],
               &context, NULL) == KILIXSTATE_CODEC_OK;
}

kilixstate_result game_save_store(kilixstate_store *store, const game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = game_save_encode(game, payload);
    if (size != GAME_SAVE_BYTES) return KILIXSTATE_INVALID;
    return kilixstate_save(store, payload, size);
}

kilixstate_result game_load_store(kilixstate_store *store, game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = 0u;
    kilixstate_result result = kilixstate_load(store, payload,
                                               sizeof payload, &size);
    if (result != KILIXSTATE_OK) return result;
    return game_save_decode(game, payload, size) ?
           KILIXSTATE_OK : KILIXSTATE_CORRUPT;
}

static void make_v2_fixture(uint8_t payload[GAME_V2_BYTES])
{
    size_t offset = 0u;
    int index;
    (void)memset(payload, 0, GAME_V2_BYTES);
    write_field(payload, &offset, GAME_SAVE_MAGIC);
    write_field(payload, &offset, UINT32_C(2));
    write_field(payload, &offset, UINT32_C(2));
    write_field(payload, &offset, UINT32_C(2));
    write_field(payload, &offset, UINT32_C(314));
    write_field(payload, &offset, UINT32_C(3));
    write_field(payload, &offset, UINT32_C(1));
    write_field(payload, &offset, UINT32_C(42));
    write_field(payload, &offset, UINT32_C(99));
    write_field(payload, &offset, UINT32_C(0x1234));
    write_field(payload, &offset, UINT32_C(0));
    write_field(payload, &offset, UINT32_C(0));
    write_field(payload, &offset, UINT32_C(6));
    write_field(payload, &offset, UINT32_C(0));
    write_field(payload, &offset, UINT32_C(1));
    write_field(payload, &offset, UINT32_C(0));
    write_field(payload, &offset, UINT32_C(0));
    for (index = 0; index < 2; ++index) {
        write_field(payload, &offset, UINT32_C(0));
        write_field(payload, &offset, UINT32_C(0));
        write_field(payload, &offset, UINT32_C(0));
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        write_field(payload, &offset, (uint32_t)member_max_hp(index, 1));
        write_field(payload, &offset, (uint32_t)member_max_mp(index, 1));
        write_field(payload, &offset, UINT32_C(1));
        write_field(payload, &offset, UINT32_C(0));
        write_field(payload, &offset, UINT32_C(0));
    }
    write_field(payload, &offset, UINT32_C(0));
    write_field(payload, &offset, UINT32_C(0));
}

bool game_genre_selftest(char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t v4[GAME_V4_BYTES];
    uint8_t v3[GAME_V4_BYTES];
    uint8_t v2[GAME_V2_BYTES];
    uint8_t legacy[GAME_LEGACY_BYTES] = {0};
    int hp;
    int gil;
    int old_target;
    int index;

    game_init(&game);
    for (index = 0; index < 8; ++index) {
        int damage = game_standard_attack_damage(
            &game, FANTASY_JOB_KNIGHT);
        if (damage < 19 || damage > 21)
            return fail_test(error, error_size,
                             "Bronze Blade standard-attack range drifted");
    }
    if (game_standard_attack(&game) != GAME_EVENT_ATTACK ||
        game.mode != GAME_MODE_WORLD ||
        game.standard_attack_ticks != FANTASY_STANDARD_ATTACK_TICKS ||
        game.standard_attack_actor != FANTASY_JOB_KNIGHT ||
        game.standard_attack_target != -1 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "world Bronze Blade practice swing failed");
    game_update(&game);
    if (game.standard_attack_ticks !=
        FANTASY_STANDARD_ATTACK_TICKS - 1)
        return fail_test(error, error_size,
                         "world Bronze Blade swing did not animate");

    game_init(&game);
    game.party[FANTASY_JOB_KNIGHT].learned_spells |=
        UINT32_C(1) << FANTASY_SPELL_FIRE;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size, "cross-job spell loadout accepted");
    game_init(&game);
    game.player_x = 3;
    game.player_y = 2;
    (void)game_action(&game);
    (void)game_action(&game);
    (void)game_action(&game);
    (void)game_action(&game);
    if ((game.world_flags & UINT32_C(1)) == 0u || game.quest_stage < 1)
        return fail_test(error, error_size, "authored dialogue quest failed");
    {
        game_state advanced;
        game_state skipped;
        uint8_t advanced_payload[GAME_SAVE_BYTES];
        uint8_t skipped_payload[GAME_SAVE_BYTES];
        game_init(&advanced);
        game_init(&skipped);
        advanced.player_x = skipped.player_x = 3;
        advanced.player_y = skipped.player_y = 2;
        (void)game_action(&advanced);
        (void)game_action(&skipped);
        while (advanced.mode == GAME_MODE_DIALOGUE)
            (void)game_action(&advanced);
        if (game_back(&skipped) != GAME_EVENT_QUEST ||
            game_save_encode(&advanced, advanced_payload) != GAME_SAVE_BYTES ||
            game_save_encode(&skipped, skipped_payload) != GAME_SAVE_BYTES ||
            memcmp(advanced_payload, skipped_payload,
                   GAME_SAVE_BYTES) != 0)
            return fail_test(error, error_size,
                             "dialogue skip changed its postcondition");
    }

    game.player_x = 15;
    game.player_y = 1;
    if (game_action(&game) == GAME_EVENT_NONE || game.zone != 1)
        return fail_test(error, error_size, "zone transition failed");
    game.player_x = 5;
    game.player_y = 4;
    (void)game_action(&game);
    gil = game.gil;
    if (game_shop_buy(&game, 0) != GAME_EVENT_PURCHASE || game.gil >= gil)
        return fail_test(error, error_size, "shop purchase failed");
    (void)game_back(&game);
    game.gear_owned |= UINT32_C(1) << 3;
    (void)game_menu_action(&game, 0);
    if (game_menu_action(&game, 0) != GAME_EVENT_EQUIP ||
        game.party[0].weapon != 3)
        return fail_test(error, error_size, "equipment menu failed");
    (void)game_back(&game);

    game.zone = 0;
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "formation did not start");
    old_target = game.selected_enemy;
    (void)game_cycle_target(&game, 1);
    if (game.selected_enemy == old_target)
        return fail_test(error, error_size, "target selection failed");
    game.active_member = FANTASY_JOB_BLACK_MAGE;
    game.selected_spell = FANTASY_SPELL_FIRE;
    hp = game.enemies[1].hp;
    game.selected_enemy = 1;
    if (game_battle_command(&game, FANTASY_COMMAND_SKILL) != GAME_EVENT_MAGIC ||
        game.enemies[1].hp >= hp)
        return fail_test(error, error_size, "elemental spell failed");
    game.world_flags |= WORLD_FLAG_FORMATION;
    game.active_member = FANTASY_JOB_KNIGHT;
    if (game_battle_command(&game, FANTASY_COMMAND_ROW) != GAME_EVENT_ROW)
        return fail_test(error, error_size, "formation row failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "standard-attack pose setup failed");
    hp = game.enemies[game.selected_enemy].hp;
    if (game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK ||
        game.enemies[0].hp >= hp ||
        game.standard_attack_ticks != 12 ||
        game.standard_attack_actor != FANTASY_JOB_KNIGHT)
        return fail_test(error, error_size,
                         "standard-attack pose did not start");
    game_update(&game);
    if (game.standard_attack_ticks != 11)
        return fail_test(error, error_size,
                         "standard-attack pose did not advance");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "audio victory setup failed");
    game.enemies[0].hp = 1;
    game.enemies[1].hp = 0;
    game.selected_enemy = 0;
    if (game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_VICTORY ||
        game.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size, "battle victory event failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "audio defeat setup failed");
    game.party[0].hp = 0;
    game.party[1].hp = 0;
    game.party[2].hp = 1;
    game.active_member = 2;
    if (game_battle_command(&game, FANTASY_COMMAND_DEFEND) !=
            GAME_EVENT_DEFEAT ||
        game.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size, "battle defeat event failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 7) != GAME_EVENT_ENCOUNTER ||
        game.enemy_count != 3 || game.boss_phase != 1)
        return fail_test(error, error_size, "multipart boss failed");
    game.enemies[1].hp = game.enemies[1].max_hp / 2 + 1;
    (void)damage_enemy(&game, 1, 2, FANTASY_ELEMENT_NONE);
    if (game.boss_phase != 2)
        return fail_test(error, error_size, "boss phase transition failed");

    {
        game_state resumed;
        game_state advanced;
        game_state skipped;
        uint8_t advanced_payload[GAME_SAVE_BYTES];
        uint8_t skipped_payload[GAME_SAVE_BYTES];
        uint32_t completed_flags;
        uint32_t completed_seen;
        int completed_stage;
        int guard = 0;
        game_init(&game);
        game.world_flags = UINT32_C(4096);
        game.event_flags = UINT32_C(4096);
        game.quest_stage = 8;
        if (game_begin_cinematic_id(&game, "cin.crown-unbound") !=
                GAME_EVENT_CINEMATIC_START ||
            game.mode != GAME_MODE_CINEMATIC ||
            game.cinematic_page != 0 ||
            game_cinematic_find("cin.crown-unbound") != 0 ||
            (game.cinematic_seen & UINT32_C(1)) != 0u)
            return fail_test(error, error_size,
                             "cinematic did not enter at a stable first node");
        (void)game_action(&game);
        if (game.cinematic_page != 1 ||
            game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&resumed, payload, sizeof payload) ||
            resumed.mode != GAME_MODE_CINEMATIC ||
            resumed.cinematic_id != 0 || resumed.cinematic_page != 1)
            return fail_test(error, error_size,
                             "cinematic save did not resume its stable node");
        (void)memcpy(v4, payload, sizeof v4);
        put_u32(v4 + 4u, UINT32_C(4));
        (void)memset(v4 + GAME_V4_FIELDS_BYTES, 0,
                     sizeof v4 - GAME_V4_FIELDS_BYTES);
        if (!game_save_decode(&resumed, v4, sizeof v4) ||
            resumed.mode != GAME_MODE_CINEMATIC ||
            resumed.cinematic_id != 0 || resumed.cinematic_page != 1)
            return fail_test(error, error_size,
                             "version-4 cinematic migration failed");
        advanced = resumed;
        skipped = resumed;
        while (advanced.mode == GAME_MODE_CINEMATIC && guard < 8) {
            (void)game_action(&advanced);
            guard++;
        }
        if (guard >= 8 || advanced.mode != GAME_MODE_WORLD ||
            game_back(&skipped) != GAME_EVENT_CINEMATIC_COMPLETE ||
            skipped.mode != GAME_MODE_WORLD ||
            game_save_encode(&advanced, advanced_payload) != GAME_SAVE_BYTES ||
            game_save_encode(&skipped, skipped_payload) != GAME_SAVE_BYTES ||
            memcmp(advanced_payload, skipped_payload,
                   GAME_SAVE_BYTES) != 0 ||
            (advanced.world_flags &
             (WORLD_FLAG_CAIRN | WORLD_FLAG_ROUTE_ANOMALIES)) !=
             (WORLD_FLAG_CAIRN | WORLD_FLAG_ROUTE_ANOMALIES) ||
            advanced.quest_stage < 9 ||
            (advanced.cinematic_seen & UINT32_C(1)) == 0u)
            return fail_test(error, error_size,
                             "cinematic skip and playback postconditions differ");
        completed_flags = advanced.world_flags;
        completed_seen = advanced.cinematic_seen;
        completed_stage = advanced.quest_stage;
        if (game_open_chronicle(&advanced) != GAME_EVENT_MENU ||
            advanced.mode != GAME_MODE_CHRONICLE ||
            game_action(&advanced) != GAME_EVENT_CONFIRM ||
            advanced.mode != GAME_MODE_CINEMATIC ||
            advanced.cinematic_replay != 1 ||
            game_back(&advanced) != GAME_EVENT_CONFIRM ||
            advanced.mode != GAME_MODE_CHRONICLE ||
            advanced.world_flags != completed_flags ||
            advanced.cinematic_seen != completed_seen ||
            advanced.quest_stage != completed_stage ||
            game_back(&advanced) != GAME_EVENT_CONFIRM ||
            advanced.mode != GAME_MODE_WORLD)
            return fail_test(error, error_size,
                             "Chronicle replay changed story state");
    }

    game_init(&game);
    game.world_flags = UINT32_C(0x255);
    game.event_flags = UINT32_C(0x255);
    game.inventory[FANTASY_ITEM_ETHER] = 7;
    game.party[1].learned_spells |= UINT32_C(1) << FANTASY_SPELL_THUNDER;
    game.accessibility_mode = 2;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.world_flags != game.world_flags ||
        restored.inventory[FANTASY_ITEM_ETHER] != 7 ||
        restored.accessibility_mode != 2)
        return fail_test(error, error_size, "version-5 save round-trip failed");
    put_u32(payload + 280u, UINT32_C(4));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "oversized enemy formation accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 308u, UINT32_C(3));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "invalid boss phase accepted");
    (void)game_save_encode(&game, payload);
    payload[GAME_SAVE_BYTES - 1u] = UINT8_C(1);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "nonzero save reserve accepted");
    (void)game_save_encode(&game, payload);
    payload[4] = UINT8_C(99);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "unknown save version accepted");
    (void)game_save_encode(&game, payload);
    (void)memcpy(v3, payload, sizeof v3);
    put_u32(v3 + 4u, UINT32_C(3));
    (void)memset(v3 + GAME_V3_FIELDS_BYTES, 0,
                 sizeof v3 - GAME_V3_FIELDS_BYTES);
    if (!game_save_decode(&restored, v3, sizeof v3) ||
        restored.cinematic_id != -1 ||
        restored.cinematic_seen != 0u ||
        restored.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size, "version-3 migration failed");

    make_v2_fixture(v2);
    if (!game_save_decode(&restored, v2, sizeof v2) ||
        restored.gil != 314 || restored.inventory[FANTASY_ITEM_POTION] != 6)
        return fail_test(error, error_size, "version-2 migration failed");
    v2[GAME_V2_BYTES - 1u] = UINT8_C(1);
    if (game_save_decode(&restored, v2, sizeof v2))
        return fail_test(error, error_size, "version-2 reserve data accepted");
    put_u32(legacy, GAME_LEGACY_MAGIC);
    put_u32(legacy + 4u, UINT32_C(1));
    put_u32(legacy + 8u, UINT32_C(2));
    put_u32(legacy + 12u, UINT32_C(2));
    put_u32(legacy + 16u, UINT32_C(90));
    put_u32(legacy + 20u, UINT32_C(4));
    put_u32(legacy + 24u, UINT32_C(120));
    put_u32(legacy + 28u, UINT32_C(3));
    put_u32(legacy + 32u, UINT32_C(18));
    put_u32(legacy + 36u, UINT32_C(9));
    if (!game_save_decode(&restored, legacy, sizeof legacy) ||
        restored.gil != 120 || restored.quest_stage != 3)
        return fail_test(error, error_size, "version-1 migration failed");
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

static bool complete_test_dialogue(game_state *game, int zone, int x, int y,
                                   uint32_t expected_flag)
{
    int guard = 0;
    game->zone = zone;
    game->player_x = x;
    game->player_y = y;
    if (game_action(game) == GAME_EVENT_NONE) return false;
    while (game->mode == GAME_MODE_DIALOGUE && guard < 4) {
        (void)game_action(game);
        guard++;
    }
    return game->mode == GAME_MODE_WORLD &&
           (game->world_flags & expected_flag) == expected_flag;
}

bool game_campaign_selftest(uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    uint8_t payload[GAME_SAVE_BYTES];
    int tick;
    game_init(&game);
    if (!complete_test_dialogue(&game, 0, 3, 2, UINT32_C(1)))
        return fail_test(error, error_size, "campaign path: opening quest failed");
    game.player_x = 5;
    game.player_y = 6;
    if (game_action(&game) == GAME_EVENT_NONE ||
        (game.world_flags & WORLD_FLAG_SKIFF) == 0u)
        return fail_test(error, error_size, "campaign path: skiff failed");
    if (!complete_test_dialogue(&game, 0, 14, 9, UINT32_C(4)) ||
        !complete_test_dialogue(&game, 1, 5, 7, UINT32_C(8)) ||
        !complete_test_dialogue(&game, 1, 13, 7, UINT32_C(16)) ||
        !complete_test_dialogue(&game, 2, 5, 9, WORLD_FLAG_FORMATION))
        return fail_test(error, error_size, "campaign path: middle quests failed");
    game.zone = 2;
    game.player_x = 18;
    game.player_y = 10;
    if (game_action(&game) != GAME_EVENT_ENCOUNTER) {
        return fail_test(error, error_size, "campaign path: sentinel missing");
    }
    game.enemies[0].hp = 1;
    (void)game_battle_command(&game, FANTASY_COMMAND_ATTACK);
    if ((game.world_flags & UINT32_C(128)) == 0u)
        return fail_test(error, error_size, "campaign path: sentinel flag failed");
    if (!complete_test_dialogue(&game, 3, 13, 4, UINT32_C(512)) ||
        !complete_test_dialogue(&game, 4, 5, 9, UINT32_C(2048)))
        return fail_test(error, error_size, "campaign path: final quests failed");
    game.zone = 4;
    game.player_x = 17;
    game.player_y = 10;
    if (game_action(&game) != GAME_EVENT_ENCOUNTER || game.enemy_count != 3)
        return fail_test(error, error_size, "campaign path: final boss missing");
    for (tick = 0; tick < game.enemy_count; ++tick) game.enemies[tick].hp = 1;
    game.active_member = FANTASY_JOB_KNIGHT;
    game.selected_spell = FANTASY_SPELL_CRESCENT;
    if (game_battle_command(&game, FANTASY_COMMAND_SKILL) !=
            GAME_EVENT_CINEMATIC_START ||
        game.mode != GAME_MODE_CINEMATIC ||
        (game.world_flags & UINT32_C(4096)) == 0u ||
        game.quest_stage < 8)
        return fail_test(error, error_size, "campaign path: finale flag failed");
    while (game.mode == GAME_MODE_CINEMATIC) (void)game_action(&game);
    if (game.mode != GAME_MODE_WORLD ||
        (game.world_flags &
         (WORLD_FLAG_CAIRN | WORLD_FLAG_ROUTE_ANOMALIES)) !=
         (WORLD_FLAG_CAIRN | WORLD_FLAG_ROUTE_ANOMALIES) ||
        (game.cinematic_seen & UINT32_C(1)) == 0u ||
        game.quest_stage < 9)
        return fail_test(error, error_size,
                         "campaign path: Crown Unbound postcondition failed");
    game.player_x = 9;
    game.player_y = 6;
    if (game_action(&game) != GAME_EVENT_REST)
        return fail_test(error, error_size, "campaign path: final checkpoint failed");
    for (tick = 0; tick < 24000; ++tick) {
        game_autopilot(&game);
        game_update(&game);
        if (!game_validate(&game, error, error_size)) return false;
    }
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "long-form save encoding failed");
    if (hash) *hash = kilixstate_crc32(payload, sizeof payload);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}
