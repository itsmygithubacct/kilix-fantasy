#include "game.h"

#include "generated_campaign.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define GAME_SAVE_MAGIC UINT32_C(0x544e464b)
#define GAME_SAVE_VERSION UINT32_C(11)
#define GAME_V11_FIELDS_BYTES 4091u
#define GAME_V10_FIELDS_BYTES 4083u
#define GAME_V9_FIELDS_BYTES 4014u
#define GAME_V8_FIELDS_BYTES 3988u
#define GAME_V7_FIELDS_BYTES 1704u
#define GAME_V6_FIELDS_BYTES 632u
#define GAME_V5_BYTES 4096u
#define GAME_V5_FIELDS_BYTES 368u
#define GAME_V4_BYTES 512u
#define GAME_V4_FIELDS_BYTES 368u
#define GAME_V3_FIELDS_BYTES 340u
#define GAME_V2_BYTES 160u
#define GAME_LEGACY_MAGIC UINT32_C(0x3147524b)
#define GAME_LEGACY_BYTES 40u

#define WORLD_FLAG_SKIFF UINT32_C(2)
#define WORLD_FLAG_CAIRN UINT32_C(8192)
#define WORLD_FLAG_ROUTE_ANOMALIES UINT32_C(16384)
#define FANTASY_STANDARD_ATTACK_TICKS 12
#define FANTASY_ATB_UNITS_PER_SPEED 4u
#define FANTASY_ACTION_PREPARE_TICKS 6u
#define FANTASY_ACTION_EXECUTE_TICKS 4u
#define FANTASY_ACTION_RECOVERY_TICKS 8u
#define FANTASY_ESCAPE_ATTEMPTS 3
#define FANTASY_ESCAPE_ATTEMPT_LIMIT 7
#define FANTASY_LEGACY_PARTY_COUNT 3

static const uint32_t BATTLE_SPEED_NUMERATOR[FANTASY_BATTLE_SPEED_COUNT] = {
    3u, 7u, 1u, 9u, 5u
};

static const uint32_t BATTLE_SPEED_DENOMINATOR[FANTASY_BATTLE_SPEED_COUNT] = {
    4u, 8u, 1u, 8u, 4u
};

static const char *const BATTLE_SPEED_NAMES[FANTASY_BATTLE_SPEED_COUNT] = {
    "RELAXED", "SLOW", "STANDARD", "FAST", "URGENT"
};

static const char *const ITEM_NAMES[FANTASY_INVENTORY_COUNT] = {
    "POTION", "ETHER", "ANTIDOTE", "PHOENIX FEATHER"
};

typedef struct fantasy_protected_record_data {
    const char *name;
    const char *description;
    const char *flag_id;
} fantasy_protected_record_data;

static const fantasy_protected_record_data
PROTECTED_KEY_GOODS[FANTASY_KEY_GOOD_COUNT] = {
    {
        "Consent Key",
        "A shared route marked by residents and migrating lives.",
        "principle.consent"
    },
    {
        "Witness Key",
        "Protected names restored without replacing living testimony.",
        "principle.witness"
    },
    {
        "Revision Key",
        "Published corrections that keep every forecast answerable.",
        "principle.revision"
    }
};

static const fantasy_protected_record_data
PROTECTED_COVENANTS[FANTASY_COVENANT_RECORD_COUNT] = {
    {
        "Lumen Road Covenant",
        "Maintain the road and publish its next review.",
        "covenant.lumen"
    },
    {
        "Sky Archive Covenant",
        "Preserve rejected forecasts beside accepted ones.",
        "covenant.archive"
    },
    {
        "Bracken Ferry Covenant",
        "Let each flood revise the ferry chart.",
        "covenant.bracken"
    },
    {
        "Sable Beacon Covenant",
        "Sound the beacon for arrivals missing from every ledger.",
        "covenant.sable"
    },
    {
        "Bellweather Covenant",
        "Give every emergency exception an expiry.",
        "covenant.bellweather"
    },
    {
        "Mosswake Covenant",
        "Let migrating lives redraw a settled boundary.",
        "covenant.mosswake"
    },
    {
        "Emberstep Covenant",
        "Keep builders answerable after the kiln cools.",
        "covenant.emberstep"
    },
    {
        "Orrery Covenant",
        "Print uncertainty beside every safe route.",
        "covenant.orrery"
    },
    {
        "Pale Orchard Covenant",
        "Host dissent without treating it as delay.",
        "covenant.orchard"
    },
    {
        "Meridian Covenant",
        "Publish omissions before calling any census complete.",
        "covenant.meridian"
    }
};

static int minimum_int(int left, int right);
static const fantasy_roster_data *member_roster_data(
    const fantasy_party_member *member);
static const fantasy_form_data *member_form_data(
    const fantasy_party_member *member);
static int expected_member_speed(const fantasy_party_member *member);
static const fantasy_event_data *active_script_event(
    const game_state *game);
static game_event run_event_script(game_state *game);
static game_event skip_event_script(game_state *game);
static void clear_event_runtime(game_state *game);
static int member_gear_index(const fantasy_party_member *member, int slot);

static void telemetry_increment(uint32_t *value)
{
    if (value && *value < UINT32_MAX) (*value)++;
}

static void telemetry_add_u32(uint32_t *value, uint32_t amount)
{
    if (!value) return;
    if (amount > UINT32_MAX - *value)
        *value = UINT32_MAX;
    else
        *value += amount;
}

static void telemetry_add_u64(uint64_t *value, uint64_t amount)
{
    if (!value) return;
    if (amount > UINT64_MAX - *value)
        *value = UINT64_MAX;
    else
        *value += amount;
}

static uint32_t telemetry_bit_count(uint32_t value)
{
    uint32_t count = 0u;
    while (value != 0u) {
        count += value & UINT32_C(1);
        value >>= 1u;
    }
    return count;
}

static void telemetry_reset(game_state *game)
{
    int index;
    if (!game) return;
    (void)memset(&game->telemetry, 0, sizeof game->telemetry);
    game->telemetry.maximum_quest_stage =
        game->quest_stage > 0 ? (uint32_t)game->quest_stage : 0u;
    game->telemetry.observed_story_flags[0] = game->world_flags;
    for (index = 1; index < FANTASY_STORY_FLAG_WORD_COUNT; ++index)
        game->telemetry.observed_story_flags[index] =
            game->extended_flags[index - 1];
}

static void telemetry_record_gil_change(game_state *game, int before)
{
    if (!game) return;
    if (game->gil > before)
        telemetry_add_u64(
            &game->telemetry.gil_earned,
            (uint64_t)(game->gil - before));
    else if (game->gil < before)
        telemetry_add_u64(
            &game->telemetry.gil_spent,
            (uint64_t)(before - game->gil));
}

static void telemetry_capture_knockouts(game_state *game)
{
    uint32_t mask = 0u;
    uint32_t newly_knocked_out;
    int index;
    if (!game) return;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game->party[index].hp <= 0)
            mask |= UINT32_C(1) << (unsigned int)index;
    newly_knocked_out = mask & ~game->telemetry.observed_ko_mask;
    telemetry_add_u32(
        &game->telemetry.knockouts,
        telemetry_bit_count(newly_knocked_out));
    game->telemetry.observed_ko_mask = mask;
}

static void telemetry_observe_progress(game_state *game)
{
    int index;
    if (!game) return;
    if (game->quest_stage > 0 &&
        (uint32_t)game->quest_stage >
            game->telemetry.maximum_quest_stage)
        game->telemetry.maximum_quest_stage =
            (uint32_t)game->quest_stage;
    for (index = 0; index < FANTASY_STORY_FLAG_WORD_COUNT; ++index) {
        uint32_t current =
            index == 0 ? game->world_flags :
            game->extended_flags[index - 1];
        uint32_t gained =
            current & ~game->telemetry.observed_story_flags[index];
        telemetry_add_u32(
            &game->telemetry.story_flags_gained,
            telemetry_bit_count(gained));
        game->telemetry.observed_story_flags[index] = current;
    }
}

static void telemetry_begin_tick(game_state *game)
{
    uint64_t party_hp = 0u;
    uint64_t party_max_hp = 0u;
    bool enemy_ready = false;
    int index;
    if (!game) return;
    telemetry_add_u64(&game->telemetry.session_ticks, UINT64_C(1));
    if (game->mode != GAME_MODE_ENCOUNTER) return;
    telemetry_add_u64(&game->telemetry.battle_ticks, UINT64_C(1));
    if (game->ready_count > 0)
        telemetry_add_u64(
            &game->telemetry.ready_wait_ticks, UINT64_C(1));
    if (game->ready_count > 0 &&
        (uint32_t)game->ready_count >
            game->telemetry.maximum_ready_queue)
        game->telemetry.maximum_ready_queue =
            (uint32_t)game->ready_count;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemy_atb[index].phase == FANTASY_ATB_READY) {
            enemy_ready = true;
            break;
        }
    if (enemy_ready)
        telemetry_add_u64(
            &game->telemetry.enemy_ready_ticks, UINT64_C(1));
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        if (game->party[index].hp > 0)
            party_hp += (uint64_t)game->party[index].hp;
        if (game->party[index].max_hp > 0)
            party_max_hp += (uint64_t)game->party[index].max_hp;
    }
    if (party_max_hp > 0u && party_hp * UINT64_C(2) < party_max_hp)
        telemetry_add_u64(
            &game->telemetry.low_hp_ticks, UINT64_C(1));
}

static void telemetry_sample_build(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        int slot;
        if (member->roster_id >= 0 &&
            member->roster_id < FANTASY_ROSTER_COUNT)
            telemetry_increment(
                &game->telemetry.roster_encounters[member->roster_id]);
        if (member->equipped_summon >= 0 &&
            member->equipped_summon < FANTASY_SUMMON_COUNT)
            telemetry_increment(
                &game->telemetry.summon_encounters[
                    member->equipped_summon]);
        for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
            int gear = member_gear_index(member, slot);
            if (gear >= 0 && gear < FANTASY_GEAR_COUNT)
                telemetry_increment(
                    &game->telemetry.gear_encounters[gear]);
        }
    }
}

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

static void clear_enemy_attack(game_state *game)
{
    if (!game) return;
    game->enemy_attack_ticks = 0;
    game->enemy_attack_actor = -1;
    game->enemy_attack_target = -1;
    game->enemy_attack_damage = 0;
}

static int encounter_party_limit(const game_state *game)
{
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->encounter_id < 0 ||
        game->encounter_id >= FANTASY_ENCOUNTER_COUNT)
        return FANTASY_PARTY_COUNT;
    return FANTASY_ENCOUNTERS[game->encounter_id].party_limit;
}

bool game_party_member_participates(
    const game_state *game, int index)
{
    return game && index >= 0 &&
           index < encounter_party_limit(game);
}

static bool battle_setting_enabled(
    const game_state *game, uint32_t setting)
{
    return game && (game->battle_settings & setting) != 0u;
}

static uint32_t command_memory_bits(
    const game_state *game, const fantasy_party_member *member)
{
    if (!battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT) ||
        !member)
        return 0u;
    return member->command_state & FANTASY_COMMAND_MEMORY_MASK;
}

static int remembered_command(const fantasy_party_member *member)
{
    return member ?
        (int)((member->command_state & FANTASY_COMMAND_MEMORY_MASK) >>
              FANTASY_COMMAND_MEMORY_SHIFT) :
        FANTASY_COMMAND_ATTACK;
}

static void remember_command(
    game_state *game, fantasy_party_member *member,
    fantasy_command command)
{
    if (!battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT) ||
        !member || command < FANTASY_COMMAND_ATTACK ||
        command >= FANTASY_COMMAND_COUNT)
        return;
    member->command_state =
        (member->command_state & ~FANTASY_COMMAND_MEMORY_MASK) |
        ((uint32_t)command << FANTASY_COMMAND_MEMORY_SHIFT);
}

static void clear_member_command_runtime(
    const game_state *game, fantasy_party_member *member)
{
    if (!member) return;
    member->command_meter = 0;
    member->command_state = command_memory_bits(game, member);
    member->delayed_target_id = 0u;
    member->delayed_ticks = 0;
    member->delayed_power = 0;
    member->delayed_element = FANTASY_ELEMENT_NONE;
    member->controlled_actor_id = 0u;
}

static void start_enemy_attack(game_state *game, int actor, int target,
                               int damage)
{
    if (!game) return;
    game->enemy_attack_ticks = FANTASY_ENEMY_ATTACK_TICKS;
    game->enemy_attack_actor = actor;
    game->enemy_attack_target = target;
    game->enemy_attack_damage = damage > 0 ? damage : 0;
}

static void clear_battle_runtime(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        game->party_atb[index].gauge = 0u;
        game->party_atb[index].phase = FANTASY_ATB_REMOVED;
        game->party_atb[index].phase_ticks = 0u;
        game->ready_queue[index] = -1;
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        game->enemy_atb[index].gauge = 0u;
        game->enemy_atb[index].phase = FANTASY_ATB_REMOVED;
        game->enemy_atb[index].phase_ticks = 0u;
    }
    game->ready_count = 0;
    game->battle_action = (fantasy_battle_action){
        .active = false,
        .side = FANTASY_ACTOR_PARTY,
        .actor = -1,
        .command = FANTASY_COMMAND_ATTACK,
        .target_enemy = -1,
        .target_party = -1,
        .spell = -1,
        .summon = -1,
        .unique_command = -1,
        .phase = FANTASY_ACTION_COMPLETE
    };
    game->atb_context = FANTASY_ATB_CONTEXT_NONE;
    game->manual_pause = 0;
    game->atb_tick = 0u;
    game->escape_progress = 0;
    game->formation = FANTASY_FORMATION_NORMAL;
    game->objective = FANTASY_OBJECTIVE_DEFEAT_ALL;
    game->objective_value = 0;
    game->objective_target = -1;
    game->objective_progress = 0;
    game->escape_allowed = 1;
    game->battle_flags = 0u;
    game->battle_terrain = FANTASY_ELEMENT_NONE;
    game->last_command_index = -1;
    game->last_command_source_id = 0u;
    game->last_command_target_id = 0u;
    game->last_command_power = 0;
    game->last_command_element = FANTASY_ELEMENT_NONE;
    game->command_witness_mask = 0u;
    game->summon_used_mask = 0u;
    game->battle_log_head = 0;
    game->battle_log_count = 0;
    game->last_effect_count = 0;
    game->last_reaction_depth = 0;
    game->resolution_capped = 0;
    (void)memset(game->battle_log, 0, sizeof game->battle_log);
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        const fantasy_roster_data *data = member_roster_data(member);
        const fantasy_form_data *form = member_form_data(member);
        clear_member_command_runtime(game, member);
        if (data) {
            member->traits = data->traits | (form ? form->traits : 0u);
            member->speed = expected_member_speed(member);
        }
    }
    clear_enemy_attack(game);
}

static void initialize_battle_runtime(game_state *game)
{
    fantasy_formation formation = game->formation;
    fantasy_objective objective = game->objective;
    int objective_value = game->objective_value;
    int objective_target = game->objective_target;
    int escape_allowed = game->escape_allowed;
    int index;
    clear_battle_runtime(game);
    game->formation = formation;
    game->objective = objective;
    game->objective_value = objective_value;
    game->objective_target = objective_target;
    game->escape_allowed = escape_allowed;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        game->party_atb[index].phase =
            game_party_member_participates(game, index) &&
            game->party[index].hp > 0 ?
            FANTASY_ATB_FILLING : FANTASY_ATB_REMOVED;
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index)
        game->enemy_atb[index].phase =
            index < game->enemy_count && game->enemies[index].hp > 0 ?
            FANTASY_ATB_FILLING : FANTASY_ATB_REMOVED;
    if (game->formation == FANTASY_FORMATION_PREEMPTIVE) {
        for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
            if (game->party_atb[index].phase == FANTASY_ATB_FILLING)
                game->party_atb[index].gauge =
                    FANTASY_ATB_GAUGE_MAX * UINT32_C(3) / UINT32_C(4);
    } else if (game->formation == FANTASY_FORMATION_BACK ||
               game->formation == FANTASY_FORMATION_PINCER) {
        for (index = 0; index < game->enemy_count; ++index)
            if (game->enemy_atb[index].phase == FANTASY_ATB_FILLING)
                game->enemy_atb[index].gauge =
                    game->formation == FANTASY_FORMATION_PINCER ?
                    FANTASY_ATB_GAUGE_MAX * UINT32_C(3) / UINT32_C(4) :
                    FANTASY_ATB_GAUGE_MAX / UINT32_C(2);
        if (game->formation == FANTASY_FORMATION_PINCER)
            for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
                if (game->party_atb[index].phase == FANTASY_ATB_FILLING)
                    game->party_atb[index].gauge =
                        FANTASY_ATB_GAUGE_MAX / UINT32_C(8);
    } else if (game->formation == FANTASY_FORMATION_SIDE) {
        for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
            if (game->party_atb[index].phase == FANTASY_ATB_FILLING)
                game->party_atb[index].gauge =
                    FANTASY_ATB_GAUGE_MAX / UINT32_C(3);
        for (index = 0; index < game->enemy_count; ++index)
            if (game->enemy_atb[index].phase == FANTASY_ATB_FILLING)
                game->enemy_atb[index].gauge =
                    FANTASY_ATB_GAUGE_MAX / UINT32_C(3);
    }
}

static void update_battle(game_state *game);
static void ready_queue_remove(game_state *game, int actor);
static void select_ready_front(game_state *game);
static int member_max_hp(int roster_id, int level);
static int member_max_mp(int roster_id, int level);
static int expected_member_max_hp(const fantasy_party_member *member);
static int expected_member_max_mp(const fantasy_party_member *member);
static int expected_member_speed(const fantasy_party_member *member);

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
    int64_t result = (int64_t)value + (int64_t)addition;
    if (result > INT_MAX) return INT_MAX;
    if (result < INT_MIN) return INT_MIN;
    return (int)result;
}

static int clamp_int64(int64_t value)
{
    if (value > INT_MAX) return INT_MAX;
    if (value < INT_MIN) return INT_MIN;
    return (int)value;
}

static int add_clamped_int(int value, int addition)
{
    return clamp_int64((int64_t)value + addition);
}

static int scale_clamped_int(int value, int numerator, int denominator)
{
    if (denominator == 0) return 0;
    return clamp_int64((int64_t)value * numerator / denominator);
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

static bool has_status(uint32_t statuses, fantasy_status status)
{
    return status > FANTASY_STATUS_NONE && status < FANTASY_STATUS_COUNT &&
           (statuses & FANTASY_STATUS_BIT(status)) != 0u;
}

static void clear_statuses(uint32_t *statuses,
                           uint16_t ticks[FANTASY_STATUS_COUNT])
{
    if (statuses) *statuses = 0u;
    if (ticks)
        (void)memset(ticks, 0,
                     sizeof(uint16_t) * (size_t)FANTASY_STATUS_COUNT);
}

static void set_status(uint32_t *statuses,
                       uint16_t ticks[FANTASY_STATUS_COUNT],
                       fantasy_status status, uint16_t duration)
{
    if (!statuses || status <= FANTASY_STATUS_NONE ||
        status >= FANTASY_STATUS_COUNT)
        return;
    *statuses |= FANTASY_STATUS_BIT(status);
    if (ticks)
        ticks[status] = duration;
}

static void remove_status(uint32_t *statuses,
                          uint16_t ticks[FANTASY_STATUS_COUNT],
                          fantasy_status status)
{
    if (!statuses || status <= FANTASY_STATUS_NONE ||
        status >= FANTASY_STATUS_COUNT)
        return;
    *statuses &= ~FANTASY_STATUS_BIT(status);
    if (ticks) ticks[status] = 0u;
}

static fantasy_time_status time_status_for(uint32_t statuses)
{
    bool haste = has_status(statuses, FANTASY_STATUS_HASTE);
    bool slow = has_status(statuses, FANTASY_STATUS_SLOW);
    if (has_status(statuses, FANTASY_STATUS_STOP))
        return FANTASY_TIME_STOP;
    if (haste == slow) return FANTASY_TIME_NORMAL;
    return haste ? FANTASY_TIME_HASTE : FANTASY_TIME_SLOW;
}

static uint32_t legacy_status_mask(int status)
{
    switch (status) {
    case 1: return FANTASY_STATUS_BIT(FANTASY_STATUS_POISON);
    case 2: return FANTASY_STATUS_BIT(FANTASY_STATUS_SILENCE);
    case 3: return FANTASY_STATUS_BIT(FANTASY_STATUS_BLIND);
    case 4: return FANTASY_STATUS_BIT(FANTASY_STATUS_SLEEP);
    default: return 0u;
    }
}

static uint32_t legacy_time_status_mask(int status)
{
    if (status == FANTASY_TIME_HASTE)
        return FANTASY_STATUS_BIT(FANTASY_STATUS_HASTE);
    if (status == FANTASY_TIME_SLOW)
        return FANTASY_STATUS_BIT(FANTASY_STATUS_SLOW);
    if (status == FANTASY_TIME_STOP)
        return FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
    return 0u;
}

static int legacy_status_value(uint32_t statuses)
{
    if (has_status(statuses, FANTASY_STATUS_POISON)) return 1;
    if (has_status(statuses, FANTASY_STATUS_SILENCE)) return 2;
    if (has_status(statuses, FANTASY_STATUS_BLIND)) return 3;
    if (has_status(statuses, FANTASY_STATUS_SLEEP)) return 4;
    return 0;
}

static void normalize_legacy_ko_state(game_state *game)
{
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        if (game->party[index].hp <= 0)
            set_status(&game->party[index].statuses,
                       game->party[index].status_ticks,
                       FANTASY_STATUS_KO, 0u);
        else
            remove_status(&game->party[index].statuses,
                          game->party[index].status_ticks,
                          FANTASY_STATUS_KO);
    }
    for (index = 0;
         index < game->enemy_count && index < FANTASY_ENEMY_COUNT;
         ++index) {
        if (game->enemies[index].hp <= 0)
            set_status(&game->enemies[index].statuses,
                       game->enemies[index].status_ticks,
                       FANTASY_STATUS_KO, 0u);
        else
            remove_status(&game->enemies[index].statuses,
                          game->enemies[index].status_ticks,
                          FANTASY_STATUS_KO);
    }
}

static const fantasy_zone_data *zone_data(const game_state *game)
{
    if (!game || game->zone < 0 || game->zone >= FANTASY_ZONE_COUNT)
        return &FANTASY_ZONES[0];
    return &FANTASY_ZONES[game->zone];
}

static const fantasy_zone_variant_data *zone_variant_data(
    const game_state *game)
{
    int world = game ? (int)game->world_state : 0;
    if (world < 0 || world >= FANTASY_WORLD_STATE_COUNT) world = 0;
    return &zone_data(game)->variants[world];
}

static uint32_t tile_terrain(char tile)
{
    if (tile == '~') return FANTASY_TERRAIN_SHALLOW;
    if (tile == '=') return FANTASY_TERRAIN_DEEP;
    if (tile == '^') return FANTASY_TERRAIN_MOUNTAIN;
    if (tile == '#') return 0u;
    return FANTASY_TERRAIN_LAND;
}

static const fantasy_encounter_region_data *current_encounter_region(
    const game_state *game)
{
    int region;
    const fantasy_zone_variant_data *variant;
    if (!game) return NULL;
    variant = zone_variant_data(game);
    region = variant->encounter_region;
    if (region < 0 || region >= FANTASY_ENCOUNTER_REGION_COUNT)
        return NULL;
    return &FANTASY_ENCOUNTER_REGIONS[region];
}

static void reset_encounter_cadence(game_state *game)
{
    const fantasy_encounter_region_data *region;
    uint32_t span;
    if (!game) return;
    game->encounter_region =
        zone_variant_data(game)->encounter_region;
    game->encounter_meter = 0u;
    region = current_encounter_region(game);
    if (!region) {
        game->encounter_target = 0u;
        return;
    }
    span = (uint32_t)(region->step_max - region->step_min + 1);
    game->encounter_target =
        (uint16_t)(region->step_min +
                   (int)(next_random(game) % span));
}

const char *game_party_name(int index)
{
    return index >= 0 && index < FANTASY_ROSTER_COUNT ?
           FANTASY_ROSTER_DATA[index].name : "?";
}

const char *game_job_name(int index)
{
    return index >= 0 && index < FANTASY_ROSTER_COUNT ?
           FANTASY_ROSTER_DATA[index].job : "?";
}

static const fantasy_roster_data *member_roster_data(
    const fantasy_party_member *member)
{
    if (!member || member->roster_id < 0 ||
        member->roster_id >= FANTASY_ROSTER_COUNT)
        return NULL;
    return &FANTASY_ROSTER_DATA[member->roster_id];
}

static const fantasy_form_data *member_form_data(
    const fantasy_party_member *member)
{
    if (!member || member->form < 0 || member->form >= FANTASY_FORM_COUNT)
        return NULL;
    if (FANTASY_FORMS[member->form].roster_id != member->roster_id)
        return NULL;
    return &FANTASY_FORMS[member->form];
}

static int member_gear_index(const fantasy_party_member *member, int slot)
{
    if (!member) return -1;
    switch (slot) {
    case 0: return member->weapon;
    case 1: return member->offhand;
    case 2: return member->head;
    case 3: return member->armor;
    case 4: return member->accessory;
    case 5: return member->relic2;
    default: return -1;
    }
}

static int *member_gear_address(fantasy_party_member *member, int slot)
{
    if (!member) return NULL;
    switch (slot) {
    case 0: return &member->weapon;
    case 1: return &member->offhand;
    case 2: return &member->head;
    case 3: return &member->armor;
    case 4: return &member->accessory;
    case 5: return &member->relic2;
    default: return NULL;
    }
}

static const fantasy_gear_data *member_gear(
    const fantasy_party_member *member, int slot)
{
    int index = member_gear_index(member, slot);
    return index >= 0 && index < FANTASY_GEAR_COUNT ?
           &FANTASY_GEAR[index] : NULL;
}

uint32_t game_member_gear_hooks(const fantasy_party_member *member)
{
    uint32_t hooks = 0u;
    int slot;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (gear) hooks |= gear->hooks;
    }
    return hooks;
}

fantasy_weapon_style game_weapon_style(
    const fantasy_party_member *member)
{
    const fantasy_gear_data *weapon = member_gear(member, 0);
    const fantasy_gear_data *offhand = member_gear(member, 1);
    if (!weapon) return FANTASY_WEAPON_UNARMED;
    if ((weapon->hooks & FANTASY_GEAR_HOOK_RANGED) != 0u)
        return FANTASY_WEAPON_RANGED;
    if ((weapon->hooks & FANTASY_GEAR_HOOK_TWO_HAND) != 0u)
        return FANTASY_WEAPON_TWO_HAND;
    if (offhand &&
        offhand->slot == FANTASY_GEAR_SLOT_WEAPON)
        return FANTASY_WEAPON_DUAL_WIELD;
    return FANTASY_WEAPON_ONE_HAND;
}

const char *game_weapon_style_name(fantasy_weapon_style style)
{
    static const char *const names[FANTASY_WEAPON_STYLE_COUNT] = {
        "UNARMED", "ONE-HAND", "TWO-HAND", "DUAL-WIELD", "RANGED"
    };
    return style >= FANTASY_WEAPON_UNARMED &&
           style < FANTASY_WEAPON_STYLE_COUNT ?
           names[style] : "?";
}

static int gear_stat_sum(const fantasy_party_member *member, int stat)
{
    int total = 0;
    int slot;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (!gear) continue;
        switch (stat) {
        case 0: total = saturating_add_int(total, gear->attack); break;
        case 1: total = saturating_add_int(total, gear->defense); break;
        case 2: total = saturating_add_int(total, gear->magic_power); break;
        case 3: total = saturating_add_int(total, gear->magic_defense); break;
        case 4: total = saturating_add_int(total, gear->speed); break;
        case 5: total = saturating_add_int(total, gear->max_hp); break;
        case 6: total = saturating_add_int(total, gear->max_mp); break;
        case 7: total = saturating_add_int(total, gear->hit); break;
        case 8: total = saturating_add_int(total, gear->evasion); break;
        default: break;
        }
    }
    return total;
}

int game_member_attack(const fantasy_party_member *member)
{
    const fantasy_roster_data *data = member_roster_data(member);
    const fantasy_form_data *form = member_form_data(member);
    int attack = (data ? data->attack : 0) +
                 (form ? form->attack_bonus : 0) +
                 (member ? member->bonus_attack : 0) +
                 gear_stat_sum(member, 0);
    const fantasy_gear_data *weapon = member_gear(member, 0);
    uint32_t hooks = game_member_gear_hooks(member);
    if (weapon && member_gear_index(member, 1) < 0 &&
        (weapon->hooks & FANTASY_GEAR_HOOK_TWO_HAND) != 0u &&
        (hooks & FANTASY_GEAR_HOOK_TWO_HAND_BOOST) != 0u)
        attack = saturating_add_int(attack, weapon->attack);
    return maximum_int(0, attack);
}

int game_member_magic(const fantasy_party_member *member)
{
    const fantasy_roster_data *data = member_roster_data(member);
    return maximum_int(
        0, (data ? data->magic_power : 0) +
           (member ? member->bonus_magic : 0) + gear_stat_sum(member, 2));
}

int game_member_defense(const fantasy_party_member *member)
{
    return maximum_int(0, gear_stat_sum(member, 1));
}

int game_member_magic_defense(const fantasy_party_member *member)
{
    return maximum_int(0, gear_stat_sum(member, 3));
}

int game_member_hit(const fantasy_party_member *member)
{
    return maximum_int(0, 90 + gear_stat_sum(member, 7));
}

int game_member_evasion(const fantasy_party_member *member)
{
    return maximum_int(0, gear_stat_sum(member, 8));
}

uint32_t game_member_resists(const fantasy_party_member *member)
{
    uint32_t result = 0u;
    int slot;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (gear) result |= gear->resist_elements;
    }
    return result;
}

uint32_t game_member_absorbs(const fantasy_party_member *member)
{
    uint32_t result = 0u;
    int slot;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (gear) result |= gear->absorb_elements;
    }
    return result;
}

uint32_t game_member_element_immunities(
    const fantasy_party_member *member)
{
    uint32_t result = 0u;
    int slot;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (gear) result |= gear->immune_elements;
    }
    return result;
}

uint32_t game_member_status_immunities(
    const fantasy_party_member *member)
{
    uint32_t result = 0u;
    int slot;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (gear) result |= gear->status_immunities;
    }
    return result;
}

int game_spell_cost(const fantasy_party_member *member, int spell)
{
    int cost;
    if (spell < 0 || spell >= FANTASY_SPELL_COUNT) return INT_MAX;
    cost = FANTASY_SPELLS[spell].cost;
    if (cost > 0 &&
        (game_member_gear_hooks(member) &
         FANTASY_GEAR_HOOK_HALF_MP) != 0u)
        cost = maximum_int(1, (cost + 1) / 2);
    return cost;
}

const fantasy_party_member *game_roster_member(const game_state *game,
                                               int roster_id)
{
    int index;
    if (!game || roster_id < 0 || roster_id >= FANTASY_ROSTER_COUNT)
        return NULL;
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index)
        if (game->party[index].roster_id == roster_id)
            return &game->party[index];
    return NULL;
}

fantasy_party_member *game_roster_member_mut(game_state *game, int roster_id)
{
    return (fantasy_party_member *)game_roster_member(game, roster_id);
}

static int roster_position(const game_state *game, int roster_id)
{
    const fantasy_party_member *member = game_roster_member(game, roster_id);
    return member ? (int)(member - game->party) : -1;
}

const char *game_active_party_name(const game_state *game, int index)
{
    const fantasy_party_member *member;
    const fantasy_form_data *form;
    if (!game || index < 0 || index >= FANTASY_PARTY_COUNT) return "?";
    member = &game->party[index];
    form = member_form_data(member);
    return form ? form->name : game_party_name(member->roster_id);
}

const char *game_active_job_name(const game_state *game, int index)
{
    if (!game || index < 0 || index >= FANTASY_PARTY_COUNT) return "?";
    return game_job_name(game->party[index].roster_id);
}

int game_active_sprite(const game_state *game, int index)
{
    const fantasy_party_member *member;
    const fantasy_form_data *form;
    const fantasy_roster_data *data;
    if (!game || index < 0 || index >= FANTASY_PARTY_COUNT) return 0;
    member = &game->party[index];
    form = member_form_data(member);
    data = member_roster_data(member);
    return form ? form->sprite : (data ? data->sprite : 0);
}

fantasy_roster_state game_roster_state(const game_state *game, int roster_id)
{
    const fantasy_party_member *member = game_roster_member(game, roster_id);
    int position;
    if (!member) return FANTASY_ROSTER_STATE_UNRECRUITED;
    switch (member->condition) {
    case FANTASY_ROSTER_GUEST: return FANTASY_ROSTER_STATE_GUEST;
    case FANTASY_ROSTER_UNAVAILABLE:
        return FANTASY_ROSTER_STATE_UNAVAILABLE;
    case FANTASY_ROSTER_SEPARATED: return FANTASY_ROSTER_STATE_SEPARATED;
    case FANTASY_ROSTER_INJURED: return FANTASY_ROSTER_STATE_INJURED;
    case FANTASY_ROSTER_DEPARTED: return FANTASY_ROSTER_STATE_DEPARTED;
    case FANTASY_ROSTER_UNRECRUITED:
        return FANTASY_ROSTER_STATE_UNRECRUITED;
    default: break;
    }
    position = roster_position(game, roster_id);
    return position >= 0 && position < FANTASY_PARTY_COUNT &&
           member->party_owner == game->active_party_group ?
           FANTASY_ROSTER_STATE_ACTIVE : FANTASY_ROSTER_STATE_RESERVE;
}

const char *game_roster_state_name(fantasy_roster_state state)
{
    switch (state) {
    case FANTASY_ROSTER_STATE_GUEST: return "GUEST";
    case FANTASY_ROSTER_STATE_UNAVAILABLE: return "UNAVAILABLE";
    case FANTASY_ROSTER_STATE_SEPARATED: return "SEPARATED";
    case FANTASY_ROSTER_STATE_ACTIVE: return "ACTIVE";
    case FANTASY_ROSTER_STATE_RESERVE: return "RESERVE";
    case FANTASY_ROSTER_STATE_INJURED: return "INJURED";
    case FANTASY_ROSTER_STATE_DEPARTED: return "DEPARTED";
    default: return "UNRECRUITED";
    }
}

static int member_base_command_count(const fantasy_party_member *member)
{
    const fantasy_form_data *form = member_form_data(member);
    const fantasy_roster_data *data = member_roster_data(member);
    return form ? form->command_count : (data ? data->command_count : 0);
}

static int member_base_command_index(
    const fantasy_party_member *member, int slot)
{
    const fantasy_form_data *form = member_form_data(member);
    const fantasy_roster_data *data = member_roster_data(member);
    int count = form ? form->command_count : (data ? data->command_count : 0);
    if (slot < 0 || slot >= count) return -1;
    return form ? form->commands[slot] : data->commands[slot];
}

static int member_command_list(
    const fantasy_party_member *member,
    int commands[FANTASY_RUNTIME_COMMAND_CAPACITY])
{
    int replacement = -1;
    int count = 0;
    int slot;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (gear &&
            (gear->hooks & FANTASY_GEAR_HOOK_COMMAND_REPLACE) != 0u)
            replacement = gear->granted_command;
    }
    if (replacement >= 0)
        commands[count++] = replacement;
    else {
        int base_count = member_base_command_count(member);
        for (slot = 0; slot < base_count &&
             count < FANTASY_RUNTIME_COMMAND_CAPACITY; ++slot) {
            int command = member_base_command_index(member, slot);
            if (command >= 0) commands[count++] = command;
        }
    }
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT &&
         count < FANTASY_RUNTIME_COMMAND_CAPACITY; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        int command;
        int existing;
        if (!gear ||
            (gear->hooks & FANTASY_GEAR_HOOK_COMMAND_ADD) == 0u)
            continue;
        command = gear->granted_command;
        if (command < 0) continue;
        for (existing = 0; existing < count; ++existing)
            if (commands[existing] == command) break;
        if (existing == count) commands[count++] = command;
    }
    return count;
}

static int member_command_count(const fantasy_party_member *member)
{
    int commands[FANTASY_RUNTIME_COMMAND_CAPACITY];
    return member_command_list(member, commands);
}

static int member_command_index(const fantasy_party_member *member, int slot)
{
    int commands[FANTASY_RUNTIME_COMMAND_CAPACITY];
    int count = member_command_list(member, commands);
    return slot >= 0 && slot < count ? commands[slot] : -1;
}

static fantasy_control_policy member_control(
    const fantasy_party_member *member)
{
    const fantasy_form_data *form = member_form_data(member);
    const fantasy_roster_data *data = member_roster_data(member);
    return form ? form->control :
           (data ? data->control : FANTASY_CONTROL_NONE);
}

static bool member_has_behavior(const fantasy_party_member *member,
                                fantasy_command_behavior behavior)
{
    int count = member_command_count(member);
    int slot;
    for (slot = 0; slot < count; ++slot) {
        int command = member_command_index(member, slot);
        if (command >= 0 && command < FANTASY_SIGNATURE_COMMAND_COUNT &&
            FANTASY_SIGNATURE_COMMANDS[command].behavior == behavior)
            return true;
    }
    return false;
}

static bool member_has_command(const fantasy_party_member *member,
                               int command)
{
    int count = member_command_count(member);
    int slot;
    for (slot = 0; slot < count; ++slot)
        if (member_command_index(member, slot) == command)
            return true;
    return false;
}

uint32_t game_spell_sources(const fantasy_party_member *member, int spell)
{
    const fantasy_roster_data *data = member_roster_data(member);
    uint32_t sources = 0u;
    uint32_t bit;
    int slot;
    if (!member || !data || spell < 0 || spell >= FANTASY_SPELL_COUNT)
        return 0u;
    bit = UINT32_C(1) << (unsigned int)spell;
    if ((member->learned_spells & bit) != 0u) {
        if ((data->magic_mask & bit) != 0u)
            sources |= FANTASY_SPELL_SOURCE_INNATE;
        if ((member->summon_learned_spells & bit) != 0u)
            sources |= FANTASY_SPELL_SOURCE_SUMMON;
    }
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        const fantasy_gear_data *gear = member_gear(member, slot);
        if (gear && gear->granted_spell == spell)
            sources |= FANTASY_SPELL_SOURCE_EQUIPMENT;
    }
    for (slot = 0; slot < member_command_count(member); ++slot) {
        int command = member_command_index(member, slot);
        if (command >= 0 && command < FANTASY_SIGNATURE_COMMAND_COUNT &&
            FANTASY_SIGNATURE_COMMANDS[command].granted_spell == spell)
            sources |= FANTASY_SPELL_SOURCE_COMMAND;
    }
    if (member->equipped_summon >= 0 &&
        member->equipped_summon < FANTASY_SUMMON_COUNT) {
        const fantasy_summon_data *summon =
            &FANTASY_SUMMONS[member->equipped_summon];
        for (slot = 0; slot < summon->spell_count; ++slot)
            if (summon->spells[slot] == spell &&
                (member->learned_spells & bit) == 0u)
                sources |= FANTASY_SPELL_SOURCE_LEARNING;
    }
    return sources;
}

static bool member_spell_available(
    const fantasy_party_member *member, int spell)
{
    uint32_t sources = game_spell_sources(member, spell);
    return (sources &
            (FANTASY_SPELL_SOURCE_INNATE |
             FANTASY_SPELL_SOURCE_EQUIPMENT |
             FANTASY_SPELL_SOURCE_COMMAND |
             FANTASY_SPELL_SOURCE_SUMMON)) != 0u;
}

const char *game_unique_command_name(const game_state *game, int party_index)
{
    const fantasy_party_member *member;
    int count;
    int slot;
    int command;
    if (!game || party_index < 0 || party_index >= FANTASY_PARTY_COUNT)
        return "?";
    member = &game->party[party_index];
    count = member_command_count(member);
    if (count < 1) return "WAIT";
    slot = game->selected_unique;
    if (slot < 0) slot = 0;
    slot %= count;
    command = member_command_index(member, slot);
    return command >= 0 && command < FANTASY_SIGNATURE_COMMAND_COUNT ?
           FANTASY_SIGNATURE_COMMANDS[command].name : "?";
}

static bool roster_condition_can_form(fantasy_roster_condition condition)
{
    return condition == FANTASY_ROSTER_READY ||
           condition == FANTASY_ROSTER_GUEST ||
           condition == FANTASY_ROSTER_SEPARATED;
}

static bool roster_member_can_battle(const fantasy_party_member *member)
{
    const fantasy_roster_data *data = member_roster_data(member);
    return data && data->role != FANTASY_ROSTER_ROLE_NONCOMBATANT &&
           member_command_count(member) > 0;
}

static void swap_roster_positions(game_state *game, int first, int second)
{
    fantasy_party_member temporary;
    if (!game || first < 0 || first >= FANTASY_ROSTER_COUNT ||
        second < 0 || second >= FANTASY_ROSTER_COUNT || first == second)
        return;
    temporary = game->party[first];
    game->party[first] = game->party[second];
    game->party[second] = temporary;
}

static bool active_party_contract_valid(const game_state *game)
{
    uint32_t present = 0u;
    int count = 0;
    int index;
    if (!game || game->active_party_group < 0 ||
        game->active_party_group >= FANTASY_PARTY_GROUP_COUNT)
        return false;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        if (member->party_owner != game->active_party_group ||
            member->party_slot != index ||
            !roster_condition_can_form(member->condition) ||
            member->condition == FANTASY_ROSTER_SEPARATED ||
            !roster_member_can_battle(member))
            continue;
        present |= UINT32_C(1) << (unsigned int)member->roster_id;
        count++;
    }
    return count >= game->party_minimum[game->active_party_group] &&
           (present & game->party_required[game->active_party_group]) ==
               game->party_required[game->active_party_group];
}

bool game_formation_assign(game_state *game, int party_slot, int roster_id)
{
    fantasy_party_member *candidate;
    fantasy_party_member *outgoing;
    int candidate_position;
    if (!game || game->mode == GAME_MODE_ENCOUNTER ||
        party_slot < 0 || party_slot >= FANTASY_PARTY_COUNT)
        return false;
    candidate_position = roster_position(game, roster_id);
    if (candidate_position < 0) return false;
    candidate = &game->party[candidate_position];
    outgoing = &game->party[party_slot];
    if (!roster_condition_can_form(candidate->condition) ||
        candidate->condition == FANTASY_ROSTER_SEPARATED ||
        !roster_member_can_battle(candidate) ||
        candidate->party_owner != game->active_party_group)
        return false;
    if (candidate_position >= FANTASY_PARTY_COUNT &&
        (game->party_required[game->active_party_group] &
         (UINT32_C(1) << (unsigned int)outgoing->roster_id)) != 0u)
        return false;
    if (candidate_position == party_slot) return true;
    if (candidate_position < FANTASY_PARTY_COUNT) {
        int other_slot = candidate_position;
        swap_roster_positions(game, party_slot, other_slot);
        game->party[party_slot].party_slot = party_slot;
        game->party[other_slot].party_slot = other_slot;
    } else {
        candidate->party_slot = party_slot;
        outgoing->party_slot = -1;
        swap_roster_positions(game, party_slot, candidate_position);
    }
    game->active_member = 0;
    game->selected_party = 0;
    game->selected_unique = 0;
    return active_party_contract_valid(game);
}

bool game_roster_set_condition(game_state *game, int roster_id,
                               fantasy_roster_condition condition)
{
    fantasy_party_member *member;
    const fantasy_roster_data *data;
    int position;
    if (!game || game->mode == GAME_MODE_ENCOUNTER ||
        condition < FANTASY_ROSTER_UNRECRUITED ||
        condition >= FANTASY_ROSTER_CONDITION_COUNT)
        return false;
    member = game_roster_member_mut(game, roster_id);
    if (!member) return false;
    data = member_roster_data(member);
    position = (int)(member - game->party);
    if (member->condition == condition)
        return condition != FANTASY_ROSTER_DEPARTED;
    if (member->condition == FANTASY_ROSTER_DEPARTED ||
        condition == FANTASY_ROSTER_SEPARATED ||
        (condition == FANTASY_ROSTER_UNRECRUITED &&
         member->condition != FANTASY_ROSTER_UNRECRUITED) ||
        (member->condition == FANTASY_ROSTER_UNRECRUITED &&
         (condition == FANTASY_ROSTER_INJURED ||
          condition == FANTASY_ROSTER_DEPARTED)))
        return false;
    if (condition == FANTASY_ROSTER_GUEST &&
        (!data || data->role != FANTASY_ROSTER_ROLE_GUEST))
        return false;
    if (condition == FANTASY_ROSTER_READY &&
        data && data->role == FANTASY_ROSTER_ROLE_GUEST)
        return false;
    if (position < FANTASY_PARTY_COUNT &&
        condition != FANTASY_ROSTER_READY &&
        condition != FANTASY_ROSTER_GUEST) {
        int reserve;
        if ((game->party_required[game->active_party_group] &
             (UINT32_C(1) << (unsigned int)roster_id)) != 0u)
            return false;
        for (reserve = FANTASY_PARTY_COUNT;
             reserve < FANTASY_ROSTER_COUNT; ++reserve) {
            fantasy_party_member *replacement = &game->party[reserve];
            if (replacement->party_owner == game->active_party_group &&
                replacement->condition == FANTASY_ROSTER_READY &&
                roster_member_can_battle(replacement) &&
                game_formation_assign(game, position,
                                      replacement->roster_id))
                break;
        }
        if (reserve == FANTASY_ROSTER_COUNT) return false;
        member = game_roster_member_mut(game, roster_id);
    }
    if (member->form >= 0 &&
        condition != FANTASY_ROSTER_READY &&
        condition != FANTASY_ROSTER_GUEST)
        (void)game_clear_form(game, roster_id);
    member->condition = condition;
    if (condition == FANTASY_ROSTER_READY ||
        condition == FANTASY_ROSTER_GUEST) {
        int gear_slot;
        for (gear_slot = 0;
             gear_slot < FANTASY_LOADOUT_SLOT_COUNT; ++gear_slot) {
            int gear = member_gear_index(member, gear_slot);
            if (gear >= 0)
                game->gear_owned |=
                    UINT32_C(1) << (unsigned int)gear;
        }
        if (member->party_owner < 0)
            member->party_owner = game->active_party_group;
        if (condition == FANTASY_ROSTER_READY &&
            member->party_owner != game->active_party_group)
            member->condition = FANTASY_ROSTER_SEPARATED;
    } else {
        member->party_slot = -1;
        if (condition == FANTASY_ROSTER_DEPARTED ||
            condition == FANTASY_ROSTER_UNRECRUITED)
            member->party_owner = -1;
    }
    return true;
}

bool game_party_assign_owner(game_state *game, int roster_id, int party_group,
                             int party_slot)
{
    fantasy_party_member *member;
    int position;
    int index;
    if (!game || game->mode == GAME_MODE_ENCOUNTER ||
        party_group < 0 || party_group >= FANTASY_PARTY_GROUP_COUNT ||
        party_slot < -1 || party_slot >= FANTASY_PARTY_COUNT)
        return false;
    member = game_roster_member_mut(game, roster_id);
    if (!member || !roster_member_can_battle(member) ||
        !roster_condition_can_form(member->condition))
        return false;
    if (party_group == game->active_party_group && party_slot >= 0)
        return game_formation_assign(game, party_slot, roster_id);
    position = (int)(member - game->party);
    if (party_slot >= 0)
        for (index = 0; index < FANTASY_ROSTER_COUNT; ++index)
            if (&game->party[index] != member &&
                game->party[index].party_owner == party_group &&
                game->party[index].party_slot == party_slot)
                return false;
    if (position < FANTASY_PARTY_COUNT &&
        party_group != game->active_party_group) {
        int reserve;
        if ((game->party_required[game->active_party_group] &
             (UINT32_C(1) << (unsigned int)roster_id)) != 0u)
            return false;
        for (reserve = FANTASY_PARTY_COUNT;
             reserve < FANTASY_ROSTER_COUNT; ++reserve) {
            fantasy_party_member *replacement = &game->party[reserve];
            if (replacement->party_owner ==
                    game->active_party_group &&
                replacement->condition == FANTASY_ROSTER_READY &&
                roster_member_can_battle(replacement) &&
                game_formation_assign(
                    game, position, replacement->roster_id))
                break;
        }
        if (reserve == FANTASY_ROSTER_COUNT) return false;
        member = game_roster_member_mut(game, roster_id);
        if (!member) return false;
    }
    member->party_owner = party_group;
    member->party_slot = party_slot;
    if (party_group != game->active_party_group &&
        member->condition == FANTASY_ROSTER_READY)
        member->condition = FANTASY_ROSTER_SEPARATED;
    else if (party_group == game->active_party_group &&
             member->condition == FANTASY_ROSTER_SEPARATED)
        member->condition = FANTASY_ROSTER_READY;
    return true;
}

bool game_switch_party_group(game_state *game, int party_group)
{
    int roster_ids[FANTASY_PARTY_COUNT];
    uint32_t present = 0u;
    int count = 0;
    int slot;
    int index;
    if (!game || game->mode == GAME_MODE_ENCOUNTER ||
        game->vehicle_mode != 0 ||
        party_group < 0 || party_group >= FANTASY_PARTY_GROUP_COUNT)
        return false;
    if (party_group == game->active_party_group)
        return active_party_contract_valid(game);
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot) {
        roster_ids[slot] = -1;
        for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
            const fantasy_party_member *member = &game->party[index];
            if (member->party_owner == party_group &&
                member->party_slot == slot &&
                roster_condition_can_form(member->condition) &&
                roster_member_can_battle(member)) {
                roster_ids[slot] = member->roster_id;
                present |= UINT32_C(1) <<
                           (unsigned int)member->roster_id;
                count++;
                break;
            }
        }
    }
    if (count < game->party_minimum[party_group] ||
        (present & game->party_required[party_group]) !=
            game->party_required[party_group])
        return false;
    game->party_zone[game->active_party_group] = game->zone;
    game->party_x[game->active_party_group] = game->player_x;
    game->party_y[game->active_party_group] = game->player_y;
    game->party_vehicle[game->active_party_group] = game->vehicle_mode;
    game->party_position_mask |=
        UINT32_C(1) << (unsigned int)game->active_party_group;
    if ((game->party_position_mask &
         (UINT32_C(1) << (unsigned int)party_group)) == 0u) {
        game->party_zone[party_group] = game->zone;
        game->party_x[party_group] = game->player_x;
        game->party_y[party_group] = game->player_y;
        game->party_vehicle[party_group] = 0;
        game->party_position_mask |=
            UINT32_C(1) << (unsigned int)party_group;
    }
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index)
        if (game->party[index].condition == FANTASY_ROSTER_READY &&
            game->party[index].party_owner ==
                game->active_party_group)
            game->party[index].condition = FANTASY_ROSTER_SEPARATED;
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot) {
        int position = roster_position(game, roster_ids[slot]);
        if (position < 0) return false;
        swap_roster_positions(game, slot, position);
    }
    game->active_party_group = party_group;
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index)
        if (game->party[index].condition == FANTASY_ROSTER_SEPARATED &&
            game->party[index].party_owner == party_group)
            game->party[index].condition = FANTASY_ROSTER_READY;
    game->active_member = 0;
    game->selected_party = 0;
    game->selected_unique = 0;
    game->zone = game->party_zone[party_group];
    game->player_x = game->party_x[party_group];
    game->player_y = game->party_y[party_group];
    game->vehicle_mode = game->party_vehicle[party_group];
    reset_encounter_cadence(game);
    return active_party_contract_valid(game);
}

game_event game_cycle_party_group(game_state *game, int direction)
{
    int offset;
    if (!game || game->mode != GAME_MODE_WORLD)
        return GAME_EVENT_NONE;
    for (offset = 1; offset < FANTASY_PARTY_GROUP_COUNT; ++offset) {
        int group = game->active_party_group +
                    (direction < 0 ? -offset : offset);
        while (group < 0) group += FANTASY_PARTY_GROUP_COUNT;
        group %= FANTASY_PARTY_GROUP_COUNT;
        if (game_switch_party_group(game, group)) {
            (void)snprintf(
                game->message, sizeof game->message,
                "Control passes to party %d at %s.",
                group + 1, game_zone_name(game));
            return GAME_EVENT_MENU;
        }
    }
    set_message(game, "No other complete scenario party can take control.");
    return GAME_EVENT_ERROR;
}

bool game_set_world_state(game_state *game, fantasy_world_state state,
                          int zone, int x, int y)
{
    fantasy_world_state old_state;
    int old_zone;
    int old_x;
    int old_y;
    if (!game || state < FANTASY_WORLD_CROWNED ||
        state > FANTASY_WORLD_MANYROAD ||
        zone < 0 || zone >= FANTASY_ZONE_COUNT ||
        x < 0 || x >= GAME_WORLD_COLUMNS ||
        y < 0 || y >= GAME_WORLD_ROWS)
        return false;
    old_state = game->world_state;
    old_zone = game->zone;
    old_x = game->player_x;
    old_y = game->player_y;
    game->world_state = state;
    game->zone = zone;
    game->player_x = x;
    game->player_y = y;
    game->vehicle_mode = 0;
    if (tile_terrain(game_zone_tile(game, x, y)) !=
            FANTASY_TERRAIN_LAND) {
        game->world_state = old_state;
        game->zone = old_zone;
        game->player_x = old_x;
        game->player_y = old_y;
        return false;
    }
    game->party_zone[game->active_party_group] = zone;
    game->party_x[game->active_party_group] = x;
    game->party_y[game->active_party_group] = y;
    game->party_vehicle[game->active_party_group] = 0;
    game->party_position_mask |=
        UINT32_C(1) << (unsigned int)game->active_party_group;
    reset_encounter_cadence(game);
    if (state != old_state)
        telemetry_increment(&game->telemetry.world_changes);
    return true;
}

game_event game_vehicle_action(game_state *game)
{
    int vehicle;
    if (!game || game->mode != GAME_MODE_WORLD)
        return GAME_EVENT_NONE;
    vehicle = game->vehicle_mode - 1;
    if (vehicle >= 0 && vehicle < FANTASY_VEHICLE_COUNT) {
        const fantasy_vehicle_data *data = &FANTASY_VEHICLES[vehicle];
        static const int offsets[4][2] = {
            {0, 1}, {-1, 0}, {1, 0}, {0, -1}
        };
        int index;
        for (index = 0; index < 4; ++index) {
            int x = game->player_x + offsets[index][0];
            int y = game->player_y + offsets[index][1];
            uint32_t terrain =
                tile_terrain(game_zone_tile(game, x, y));
            if ((data->landing_mask & terrain) == 0u) continue;
            game->vehicle_zone[vehicle] = game->zone;
            game->vehicle_x[vehicle] = game->player_x;
            game->vehicle_y[vehicle] = game->player_y;
            game->player_x = x;
            game->player_y = y;
            game->vehicle_mode = 0;
            game->party_vehicle[game->active_party_group] = 0;
            game->party_x[game->active_party_group] = x;
            game->party_y[game->active_party_group] = y;
            reset_encounter_cadence(game);
            (void)snprintf(
                game->message, sizeof game->message,
                "%s lands safely; the craft remains at the adjacent route.",
                data->name);
            return GAME_EVENT_QUEST;
        }
        set_message(game, "No adjacent tile satisfies this vehicle's landing rule.");
        return GAME_EVENT_ERROR;
    }
    for (vehicle = 0; vehicle < FANTASY_VEHICLE_COUNT; ++vehicle) {
        const fantasy_vehicle_data *data = &FANTASY_VEHICLES[vehicle];
        uint32_t bit = UINT32_C(1) << (unsigned int)vehicle;
        uint32_t world_bit =
            UINT32_C(1) << (unsigned int)game->world_state;
        int distance;
        if ((game->vehicle_unlocked & bit) == 0u ||
            (data->world_mask & world_bit) == 0u ||
            game->vehicle_zone[vehicle] != game->zone)
            continue;
        distance =
            (game->vehicle_x[vehicle] > game->player_x ?
             game->vehicle_x[vehicle] - game->player_x :
             game->player_x - game->vehicle_x[vehicle]) +
            (game->vehicle_y[vehicle] > game->player_y ?
             game->vehicle_y[vehicle] - game->player_y :
             game->player_y - game->vehicle_y[vehicle]);
        if (distance > 1) continue;
        game->vehicle_mode = vehicle + 1;
        game->player_x = game->vehicle_x[vehicle];
        game->player_y = game->vehicle_y[vehicle];
        game->party_vehicle[game->active_party_group] =
            game->vehicle_mode;
        game->party_x[game->active_party_group] = game->player_x;
        game->party_y[game->active_party_group] = game->player_y;
        reset_encounter_cadence(game);
        (void)snprintf(
            game->message, sizeof game->message,
            "Boarded %s // %s // speed %d.",
            data->name, data->role, data->speed);
        return GAME_EVENT_QUEST;
    }
    set_message(game, "No unlocked parked vehicle is within boarding range.");
    return GAME_EVENT_ERROR;
}

bool game_apply_form(game_state *game, int roster_id, int form_id)
{
    fantasy_party_member *member;
    const fantasy_form_data *form;
    int hp_bonus;
    int mp_bonus;
    if (!game || form_id < 0 || form_id >= FANTASY_FORM_COUNT)
        return false;
    member = game_roster_member_mut(game, roster_id);
    form = &FANTASY_FORMS[form_id];
    if (!member || member->form >= 0 || form->roster_id != roster_id ||
        !roster_condition_can_form(member->condition))
        return false;
    hp_bonus = form->hp_bonus;
    mp_bonus = form->mp_bonus;
    member->form = form_id;
    member->form_ticks = (uint32_t)form->duration;
    member->max_hp = expected_member_max_hp(member);
    member->max_mp = expected_member_max_mp(member);
    member->hp = minimum_int(member->max_hp,
                             saturating_add_int(member->hp, hp_bonus));
    member->mp = minimum_int(member->max_mp,
                             saturating_add_int(member->mp, mp_bonus));
    member->speed = expected_member_speed(member);
    member->traits =
        FANTASY_ROSTER_DATA[roster_id].traits | form->traits;
    member->command_meter = 0;
    member->command_state = command_memory_bits(game, member);
    return true;
}

bool game_clear_form(game_state *game, int roster_id)
{
    fantasy_party_member *member = game_roster_member_mut(game, roster_id);
    const fantasy_roster_data *data;
    if (!member || member->form < 0) return false;
    data = member_roster_data(member);
    member->form = -1;
    member->form_ticks = 0u;
    member->max_hp = expected_member_max_hp(member);
    member->max_mp = expected_member_max_mp(member);
    member->hp = minimum_int(member->hp, member->max_hp);
    member->mp = minimum_int(member->mp, member->max_mp);
    member->speed = expected_member_speed(member);
    member->traits = data ? data->traits : 0u;
    member->command_meter = 0;
    member->command_state = command_memory_bits(game, member);
    return true;
}

const char *game_spell_name(int index)
{
    return index >= 0 && index < FANTASY_SPELL_COUNT ?
           FANTASY_SPELLS[index].name : "?";
}

const char *game_summon_name(int index)
{
    return index >= 0 && index < FANTASY_SUMMON_COUNT ?
           FANTASY_SUMMONS[index].name : "NONE";
}

const char *game_gear_slot_name(int slot)
{
    static const char *const names[FANTASY_LOADOUT_SLOT_COUNT] = {
        "WEAPON", "OFFHAND", "HEAD", "BODY", "RELIC 1", "RELIC 2"
    };
    return slot >= 0 && slot < FANTASY_LOADOUT_SLOT_COUNT ?
           names[slot] : "?";
}

const char *game_enemy_name(int kind)
{
    return kind >= 0 && kind < FANTASY_ENEMY_CATALOG_COUNT ?
           FANTASY_ENEMY_CATALOG[kind].name : "MONSTER";
}

const char *game_status_name(fantasy_status status)
{
    switch (status) {
    case FANTASY_STATUS_KO: return "KO";
    case FANTASY_STATUS_POISON: return "POISON";
    case FANTASY_STATUS_SILENCE: return "SILENCE";
    case FANTASY_STATUS_BLIND: return "BLIND";
    case FANTASY_STATUS_SLEEP: return "SLEEP";
    case FANTASY_STATUS_CONFUSION: return "CONFUSE";
    case FANTASY_STATUS_BERSERK: return "BERSERK";
    case FANTASY_STATUS_CHARM: return "CHARM";
    case FANTASY_STATUS_HASTE: return "HASTE";
    case FANTASY_STATUS_SLOW: return "SLOW";
    case FANTASY_STATUS_STOP: return "STOP";
    case FANTASY_STATUS_REFLECT: return "REFLECT";
    case FANTASY_STATUS_REGEN: return "REGEN";
    case FANTASY_STATUS_SAP: return "SAP";
    case FANTASY_STATUS_FLOAT: return "FLOAT";
    case FANTASY_STATUS_DOOM: return "DOOM";
    case FANTASY_STATUS_VANISH: return "VANISH";
    default: return "OK";
    }
}

const char *game_status_mask_name(uint32_t statuses)
{
    fantasy_status status;
    if (statuses == 0u) return "OK";
    for (status = FANTASY_STATUS_KO;
         status < FANTASY_STATUS_COUNT;
         status = (fantasy_status)(status + 1))
        if (has_status(statuses, status)) return game_status_name(status);
    return "OK";
}

const char *game_formation_name(fantasy_formation formation)
{
    switch (formation) {
    case FANTASY_FORMATION_PREEMPTIVE: return "PREEMPTIVE";
    case FANTASY_FORMATION_BACK: return "BACK ATTACK";
    case FANTASY_FORMATION_PINCER: return "PINCER";
    case FANTASY_FORMATION_SIDE: return "SIDE ATTACK";
    default: return "NORMAL";
    }
}

const char *game_objective_name(fantasy_objective objective)
{
    switch (objective) {
    case FANTASY_OBJECTIVE_SURVIVE: return "SURVIVE";
    case FANTASY_OBJECTIVE_PROTECT: return "PROTECT";
    case FANTASY_OBJECTIVE_SCRIPTED: return "SCRIPTED";
    default: return "DEFEAT ALL";
    }
}

const char *game_element_name(fantasy_element element)
{
    switch (element) {
    case FANTASY_ELEMENT_FIRE: return "FIRE";
    case FANTASY_ELEMENT_ICE: return "ICE";
    case FANTASY_ELEMENT_LIGHTNING: return "LIGHTNING";
    case FANTASY_ELEMENT_WATER: return "WATER";
    case FANTASY_ELEMENT_EARTH: return "EARTH";
    case FANTASY_ELEMENT_WIND: return "WIND";
    case FANTASY_ELEMENT_HOLY: return "HOLY";
    case FANTASY_ELEMENT_SHADOW: return "SHADOW";
    default: return "NONE";
    }
}

fantasy_element game_spell_element(int spell)
{
    return spell >= 0 && spell < FANTASY_SPELL_COUNT ?
           FANTASY_SPELLS[spell].element : FANTASY_ELEMENT_NONE;
}

int game_spell_animation(int spell)
{
    return spell >= 0 && spell < FANTASY_SPELL_COUNT ?
           FANTASY_SPELLS[spell].animation : -1;
}

int game_spell_audio(int spell)
{
    return spell >= 0 && spell < FANTASY_SPELL_COUNT ?
           FANTASY_SPELLS[spell].audio : -1;
}

int game_spell_ai_value(int spell)
{
    return spell >= 0 && spell < FANTASY_SPELL_COUNT ?
           FANTASY_SPELLS[spell].ai_value : -1;
}

int game_enemy_level(int kind)
{
    return kind >= 0 && kind < FANTASY_ENEMY_CATALOG_COUNT ?
           FANTASY_ENEMY_CATALOG[kind].level : 0;
}

fantasy_element_outcome game_enemy_affinity(int kind,
                                             fantasy_element element)
{
    const fantasy_enemy_data *data;
    uint32_t bit;
    if (kind < 0 || kind >= FANTASY_ENEMY_CATALOG_COUNT ||
        element <= FANTASY_ELEMENT_NONE ||
        element >= FANTASY_ELEMENT_COUNT)
        return FANTASY_ELEMENT_NORMAL;
    data = &FANTASY_ENEMY_CATALOG[kind];
    bit = FANTASY_ELEMENT_BIT(element);
    if ((data->absorb_elements & bit) != 0u)
        return FANTASY_ELEMENT_ABSORB;
    if ((data->immune_elements & bit) != 0u)
        return FANTASY_ELEMENT_IMMUNE;
    if ((data->weak_elements & bit) != 0u)
        return FANTASY_ELEMENT_WEAK;
    if ((data->resist_elements & bit) != 0u)
        return FANTASY_ELEMENT_RESIST;
    return FANTASY_ELEMENT_NORMAL;
}

bool game_enemy_scanned(const game_state *game, int kind)
{
    if (!game || kind < 0 || kind >= FANTASY_ENEMY_CATALOG_COUNT)
        return false;
    return (game->bestiary_scanned[(unsigned int)kind / 32u] &
            (UINT32_C(1) << ((unsigned int)kind % 32u))) != 0u;
}

const fantasy_battle_log_entry *game_battle_log_recent(
    const game_state *game, int offset)
{
    int index;
    if (!game || offset < 0 || offset >= game->battle_log_count)
        return NULL;
    index = game->battle_log_head + game->battle_log_count - 1 - offset;
    index %= FANTASY_BATTLE_LOG_CAPACITY;
    return &game->battle_log[index];
}

const char *game_item_name(int index)
{
    return index >= 0 && index < FANTASY_INVENTORY_COUNT ? ITEM_NAMES[index] : "?";
}

const char *game_gear_name(int index)
{
    return index >= 0 && index < FANTASY_GEAR_COUNT ?
           FANTASY_GEAR[index].name : "?";
}

const char *game_world_state_name(const game_state *game)
{
    int world = game ? (int)game->world_state : -1;
    return world >= 0 && world < FANTASY_WORLD_STATE_COUNT ?
           FANTASY_WORLDS[world].name : "?";
}

int game_world_music(const game_state *game)
{
    const fantasy_zone_variant_data *variant;
    int world;
    int music;
    if (!game) return -1;
    variant = zone_variant_data(game);
    music = variant->music;
    if (music >= 0 && music < (int)GAME_MUSIC_TRACK_COUNT)
        return music;
    world = (int)game->world_state;
    if (world < 0 || world >= FANTASY_WORLD_STATE_COUNT)
        return -1;
    music = FANTASY_WORLDS[world].music;
    return music >= 0 && music < (int)GAME_MUSIC_TRACK_COUNT ?
           music : -1;
}

int game_world_backdrop(const game_state *game)
{
    const fantasy_zone_variant_data *variant;
    int world;
    int backdrop;
    if (!game) return -1;
    variant = zone_variant_data(game);
    backdrop = variant->backdrop;
    if (backdrop >= 0 && backdrop < GAME_GRAPHICS_BACKDROP_COUNT)
        return backdrop;
    world = (int)game->world_state;
    if (world < 0 || world >= FANTASY_WORLD_STATE_COUNT)
        return -1;
    backdrop = FANTASY_WORLDS[world].backdrop;
    return backdrop >= 0 && backdrop < GAME_GRAPHICS_BACKDROP_COUNT ?
           backdrop : -1;
}

int game_encounter_backdrop(const game_state *game)
{
    const fantasy_encounter_region_data *region =
        current_encounter_region(game);
    if (region && region->backdrop >= 0 &&
        region->backdrop < GAME_GRAPHICS_BACKDROP_COUNT)
        return region->backdrop;
    return game_world_backdrop(game);
}

const char *game_vehicle_name(const game_state *game)
{
    int vehicle = game ? game->vehicle_mode - 1 : -1;
    return vehicle >= 0 && vehicle < FANTASY_VEHICLE_COUNT ?
           FANTASY_VEHICLES[vehicle].name : "Foot";
}

const char *game_zone_name(const game_state *game)
{
    return zone_variant_data(game)->name;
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
    return zone_variant_data(game)->rows[y][x];
}

static uint32_t story_flag_word(const game_state *game, int word)
{
    if (!game || word < 0 || word >= FANTASY_STORY_FLAG_WORD_COUNT)
        return 0u;
    return word == 0 ? game->world_flags :
           game->extended_flags[word - 1];
}

static bool story_flag_index_is_set(const game_state *game, int index)
{
    uint32_t bit;
    if (!game || index < 0 || index >= FANTASY_STORY_FLAG_COUNT)
        return false;
    bit = UINT32_C(1) << (unsigned int)(index % 32);
    return (story_flag_word(game, index / 32) & bit) != 0u;
}

static bool story_flag_assign(game_state *game, int index, bool value)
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

static bool story_mask_satisfied(
    const game_state *game,
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT])
{
    int word;
    if (!game || !mask) return false;
    for (word = 0; word < FANTASY_STORY_FLAG_WORD_COUNT; ++word)
        if ((story_flag_word(game, word) & mask[word]) != mask[word])
            return false;
    return true;
}

static bool story_mask_overlaps(
    const game_state *game,
    const uint32_t mask[FANTASY_STORY_FLAG_WORD_COUNT])
{
    int word;
    if (!game || !mask) return false;
    for (word = 0; word < FANTASY_STORY_FLAG_WORD_COUNT; ++word)
        if ((story_flag_word(game, word) & mask[word]) != 0u)
            return true;
    return false;
}

int game_story_flag_find(const char *id)
{
    int index;
    if (!id) return -1;
    for (index = 0; index < FANTASY_STORY_FLAG_COUNT; ++index)
        if (strcmp(FANTASY_STORY_FLAG_IDS[index], id) == 0)
            return index;
    return -1;
}

bool game_story_flag(const game_state *game, const char *id)
{
    return story_flag_index_is_set(game, game_story_flag_find(id));
}

static const fantasy_protected_record_data *protected_record_data(
    fantasy_protected_record_kind kind, int index)
{
    if (kind == FANTASY_PROTECTED_KEY_GOOD)
        return index >= 0 && index < FANTASY_KEY_GOOD_COUNT ?
               &PROTECTED_KEY_GOODS[index] : NULL;
    if (kind == FANTASY_PROTECTED_COVENANT)
        return index >= 0 && index < FANTASY_COVENANT_RECORD_COUNT ?
               &PROTECTED_COVENANTS[index] : NULL;
    return NULL;
}

int game_protected_record_count(fantasy_protected_record_kind kind)
{
    if (kind == FANTASY_PROTECTED_KEY_GOOD)
        return FANTASY_KEY_GOOD_COUNT;
    if (kind == FANTASY_PROTECTED_COVENANT)
        return FANTASY_COVENANT_RECORD_COUNT;
    return 0;
}

const char *game_protected_record_name(
    fantasy_protected_record_kind kind, int index)
{
    const fantasy_protected_record_data *record =
        protected_record_data(kind, index);
    return record ? record->name : "?";
}

const char *game_protected_record_description(
    fantasy_protected_record_kind kind, int index)
{
    const fantasy_protected_record_data *record =
        protected_record_data(kind, index);
    return record ? record->description : "Unknown protected record.";
}

bool game_protected_record_owned(
    const game_state *game, fantasy_protected_record_kind kind, int index)
{
    const fantasy_protected_record_data *record =
        protected_record_data(kind, index);
    return game && record && game_story_flag(game, record->flag_id);
}

int game_protected_record_owned_count(
    const game_state *game, fantasy_protected_record_kind kind)
{
    int count = game_protected_record_count(kind);
    int owned = 0;
    int index;
    for (index = 0; index < count; ++index)
        if (game_protected_record_owned(game, kind, index))
            owned++;
    return owned;
}

bool game_protected_record_grant(
    game_state *game, fantasy_protected_record_kind kind, int index)
{
    const fantasy_protected_record_data *record =
        protected_record_data(kind, index);
    int flag;
    if (!game || !record) return false;
    flag = game_story_flag_find(record->flag_id);
    return flag >= 0 &&
           (story_flag_index_is_set(game, flag) ||
            story_flag_assign(game, flag, true));
}

game_event game_protected_record_dispose(
    game_state *game, fantasy_protected_record_kind kind, int index,
    fantasy_protected_disposition disposition)
{
    const fantasy_protected_record_data *record =
        protected_record_data(kind, index);
    if (!game || !record ||
        disposition < FANTASY_PROTECTED_DROP ||
        disposition >= FANTASY_PROTECTED_DISPOSITION_COUNT)
        return GAME_EVENT_ERROR;
    if (!game_protected_record_owned(game, kind, index)) {
        set_message(game, "That protected record has not been acquired.");
        return GAME_EVENT_ERROR;
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "%s is protected and cannot be %s.",
        record->name,
        disposition == FANTASY_PROTECTED_SELL ? "sold" : "dropped");
    return GAME_EVENT_ERROR;
}

bool game_world_event_completed(const game_state *game, int x, int y)
{
    int index;
    if (!game) return false;
    for (index = 0; index < FANTASY_EVENT_COUNT; ++index) {
        const fantasy_event_data *event = &FANTASY_EVENTS[index];
        uint32_t world_bit =
            UINT32_C(1) << (unsigned int)game->world_state;
        if (event->zone == game->zone && event->x == x && event->y == y &&
            (event->world_mask & world_bit) != 0u)
            return story_flag_index_is_set(game, event->flag);
    }
    return false;
}

int game_shop_count(void)
{
    return FANTASY_SHOP_COUNT;
}

int game_service_shop_count(const game_state *game)
{
    const fantasy_service_data *service;
    if (!game || game->shop_id < 0 ||
        game->shop_id >= FANTASY_SERVICE_COUNT)
        return 0;
    service = &FANTASY_SERVICES[game->shop_id];
    return service->kind == FANTASY_SERVICE_SHOP ?
           service->shop_count : 0;
}

static int service_shop_entry(const game_state *game, int slot)
{
    const fantasy_service_data *service;
    if (!game || game->shop_id < 0 ||
        game->shop_id >= FANTASY_SERVICE_COUNT)
        return -1;
    service = &FANTASY_SERVICES[game->shop_id];
    if (service->kind != FANTASY_SERVICE_SHOP ||
        slot < 0 || slot >= service->shop_count)
        return -1;
    return service->shop_start + slot;
}

const char *game_service_shop_name(const game_state *game, int slot)
{
    int entry = service_shop_entry(game, slot);
    return entry >= 0 && entry < FANTASY_SHOP_COUNT ?
           FANTASY_SHOP[entry].name : "?";
}

int game_service_shop_price(const game_state *game, int slot)
{
    int entry = service_shop_entry(game, slot);
    return entry >= 0 && entry < FANTASY_SHOP_COUNT ?
           FANTASY_SHOP[entry].price : 0;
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

static int member_max_hp(int roster_id, int level)
{
    const fantasy_roster_data *data;
    if (roster_id < 0 || roster_id >= FANTASY_ROSTER_COUNT) return 1;
    data = &FANTASY_ROSTER_DATA[roster_id];
    return data->base_hp + data->hp_growth * level;
}

static int member_max_mp(int roster_id, int level)
{
    const fantasy_roster_data *data;
    if (roster_id < 0 || roster_id >= FANTASY_ROSTER_COUNT) return 0;
    data = &FANTASY_ROSTER_DATA[roster_id];
    return data->base_mp + data->mp_growth * level;
}

static int expected_member_max_hp(const fantasy_party_member *member)
{
    const fantasy_form_data *form = member_form_data(member);
    int result = member_max_hp(member ? member->roster_id : -1,
                               member ? member->level : 1);
    if (member)
        result = saturating_add_int(
            result, member->bonus_hp + gear_stat_sum(member, 5));
    if (form) result = saturating_add_int(result, form->hp_bonus);
    return maximum_int(1, result);
}

static int expected_member_max_mp(const fantasy_party_member *member)
{
    const fantasy_form_data *form = member_form_data(member);
    int result = member_max_mp(member ? member->roster_id : -1,
                               member ? member->level : 1);
    if (member)
        result = saturating_add_int(
            result, member->bonus_mp + gear_stat_sum(member, 6));
    if (form) result = saturating_add_int(result, form->mp_bonus);
    return maximum_int(0, result);
}

static int expected_member_speed(const fantasy_party_member *member)
{
    const fantasy_roster_data *data = member_roster_data(member);
    const fantasy_form_data *form = member_form_data(member);
    int result = (data ? data->speed : 1) +
                 (member ? member->bonus_speed : 0) +
                 gear_stat_sum(member, 4) +
                 (form ? form->speed_bonus : 0);
    return minimum_int(255, maximum_int(1, result));
}

static uint32_t initial_spells(int roster_id)
{
    uint32_t mask;
    if (roster_id < 0 || roster_id >= FANTASY_ROSTER_COUNT) return 0u;
    mask = FANTASY_ROSTER_DATA[roster_id].magic_mask;
    return mask == 0u ? 0u : mask & (~mask + UINT32_C(1));
}

static uint32_t allowed_spells(int roster_id)
{
    const fantasy_roster_data *data;
    uint32_t allowed;
    int summon;
    if (roster_id < 0 || roster_id >= FANTASY_ROSTER_COUNT) return 0u;
    data = &FANTASY_ROSTER_DATA[roster_id];
    allowed = data->magic_mask;
    for (summon = 0; summon < FANTASY_SUMMON_COUNT; ++summon) {
        int lesson;
        if ((data->summon_mask &
             (UINT32_C(1) << (unsigned int)summon)) == 0u)
            continue;
        for (lesson = 0;
             lesson < FANTASY_SUMMONS[summon].spell_count; ++lesson)
            allowed |= UINT32_C(1) <<
                (unsigned int)FANTASY_SUMMONS[summon].spells[lesson];
    }
    return allowed;
}

static uint32_t innate_spells_for_level(int roster_id, int level)
{
    uint32_t allowed;
    uint32_t learned_mask = 0u;
    int learned = 0;
    int spell;
    if (roster_id < 0 || roster_id >= FANTASY_ROSTER_COUNT)
        return 0u;
    allowed = FANTASY_ROSTER_DATA[roster_id].magic_mask;
    for (spell = 0; spell < FANTASY_SPELL_COUNT; ++spell) {
        uint32_t bit = UINT32_C(1) << (unsigned int)spell;
        if ((allowed & bit) == 0u) continue;
        if (level >= 1 + learned * 2)
            learned_mask |= bit;
        learned++;
    }
    return learned_mask;
}

static void refresh_spells(fantasy_party_member *member, int roster_id)
{
    if (!member) return;
    member->learned_spells |=
        innate_spells_for_level(roster_id, member->level);
}

static bool world_cell_walkable(void *context, kilix_world_cell cell)
{
    const game_state *game = context;
    char tile = game_zone_tile(game, (int)cell.x, (int)cell.y);
    uint32_t terrain = tile_terrain(tile);
    int vehicle = game ? game->vehicle_mode - 1 : -1;
    if (terrain == 0u) return false;
    if (vehicle < 0)
        return terrain == FANTASY_TERRAIN_LAND;
    if (vehicle >= FANTASY_VEHICLE_COUNT)
        return false;
    return (FANTASY_VEHICLES[vehicle].movement_mask & terrain) != 0u;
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
    uint32_t world_bit;
    int index;
    if (!game || game->world_state < FANTASY_WORLD_CROWNED ||
        game->world_state > FANTASY_WORLD_MANYROAD)
        return -1;
    world_bit = UINT32_C(1) << (unsigned int)game->world_state;
    for (index = 0; index < FANTASY_EVENT_COUNT; ++index) {
        const fantasy_event_data *event = &FANTASY_EVENTS[index];
        int distance;
        if (event->zone != game->zone ||
            (event->world_mask & world_bit) == 0u)
            continue;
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
        if (game_party_member_participates(game, index) &&
            game->party[index].hp > 0)
            return true;
    return false;
}

static int first_living_party(const game_state *game)
{
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game_party_member_participates(game, index) &&
            game->party[index].hp > 0)
            return index;
    return -1;
}

static int lowest_party_hp(const game_state *game)
{
    int result = -1;
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        if (!game_party_member_participates(game, index) ||
            member->hp <= 0)
            continue;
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

static int party_index_for_actor_id(const game_state *game, uint32_t actor_id)
{
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game->party[index].actor_id == actor_id) return index;
    return -1;
}

static int enemy_index_for_actor_id(const game_state *game, uint32_t actor_id)
{
    int index;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].actor_id == actor_id) return index;
    return -1;
}

static bool actor_id_reserved(const game_state *game, uint32_t actor_id)
{
    int index;
    if (actor_id == 0u ||
        actor_id <= (uint32_t)FANTASY_ROSTER_COUNT)
        return true;
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index)
        if (game->enemies[index].actor_id == actor_id)
            return true;
    for (index = 0; index < FANTASY_BATTLE_LOG_CAPACITY; ++index)
        if (game->battle_log[index].source_actor_id == actor_id ||
            game->battle_log[index].target_actor_id == actor_id)
            return true;
    return false;
}

static uint32_t allocate_actor_id(game_state *game)
{
    int attempts;
    if (game->next_actor_id <= (uint32_t)FANTASY_ROSTER_COUNT)
        game->next_actor_id =
            (uint32_t)FANTASY_ROSTER_COUNT + UINT32_C(1);
    for (attempts = 0;
         attempts < FANTASY_PARTY_COUNT + FANTASY_ENEMY_COUNT +
                    FANTASY_BATTLE_LOG_CAPACITY + 2;
         ++attempts) {
        uint32_t candidate = game->next_actor_id;
        game->next_actor_id++;
        if (game->next_actor_id <= (uint32_t)FANTASY_ROSTER_COUNT)
            game->next_actor_id =
                (uint32_t)FANTASY_ROSTER_COUNT + UINT32_C(1);
        if (!actor_id_reserved(game, candidate)) return candidate;
    }
    return 0u;
}

static bool actor_present(const game_state *game, fantasy_actor_ref actor)
{
    if (!game ||
        (actor.side != FANTASY_ACTOR_PARTY &&
         actor.side != FANTASY_ACTOR_ENEMY) ||
        actor.actor_id == 0u)
        return false;
    return actor.side == FANTASY_ACTOR_PARTY ?
           party_index_for_actor_id(game, actor.actor_id) >= 0 :
           enemy_index_for_actor_id(game, actor.actor_id) >= 0;
}

static int actor_hp(const game_state *game, fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return 0;
    return actor.side == FANTASY_ACTOR_PARTY ?
           game->party[index].hp : game->enemies[index].hp;
}

static int actor_max_hp(const game_state *game, fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return 1;
    return actor.side == FANTASY_ACTOR_PARTY ?
           game->party[index].max_hp : game->enemies[index].max_hp;
}

static int actor_row(const game_state *game, fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return 0;
    return actor.side == FANTASY_ACTOR_PARTY ?
           game->party[index].row : game->enemies[index].row;
}

static int actor_threat(const game_state *game, fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return 0;
    if (actor.side == FANTASY_ACTOR_PARTY)
        return game->party[index].level * 8 + game->party[index].speed;
    if (game->enemies[index].kind >= 0 &&
        game->enemies[index].kind < FANTASY_ENEMY_CATALOG_COUNT)
        return FANTASY_ENEMY_CATALOG[game->enemies[index].kind].attack * 8 +
               game->enemies[index].speed;
    return 0;
}

static void sort_target_set(fantasy_target_set *targets)
{
    int index;
    for (index = 1; index < targets->count; ++index) {
        fantasy_actor_ref value = targets->actors[index];
        int cursor = index;
        while (cursor > 0 &&
               targets->actors[cursor - 1].actor_id > value.actor_id) {
            targets->actors[cursor] = targets->actors[cursor - 1];
            cursor--;
        }
        targets->actors[cursor] = value;
    }
}

static bool target_side_matches(fantasy_actor_side candidate,
                                fantasy_actor_side source,
                                fantasy_target_side requested)
{
    if (requested == FANTASY_TARGET_SIDE_EITHER) return true;
    if (requested == FANTASY_TARGET_SIDE_SOURCE ||
        requested == FANTASY_TARGET_SIDE_ALLIED)
        return candidate == source;
    return candidate != source;
}

static bool target_request_valid(const fantasy_target_request *request)
{
    return request &&
           request->mode >= FANTASY_TARGET_SELF &&
           request->mode < FANTASY_TARGET_MODE_COUNT &&
           request->selection >= FANTASY_SELECTION_MANUAL &&
           request->selection < FANTASY_SELECTION_COUNT &&
           request->side >= FANTASY_TARGET_SIDE_SOURCE &&
           request->side <= FANTASY_TARGET_SIDE_EITHER &&
           request->row >= FANTASY_TARGET_ROW_FRONT &&
           request->row <= FANTASY_TARGET_ROW_EITHER &&
           request->split_power >= FANTASY_SPLIT_NONE &&
           request->split_power <= FANTASY_SPLIT_SCALED_GROUP &&
           request->count >= 0 &&
           request->count <= FANTASY_TARGET_RECORD_COUNT_LIMIT;
}

static void add_target_candidate(const game_state *game,
                                 fantasy_target_set *targets,
                                 fantasy_actor_ref actor,
                                 const fantasy_target_request *request,
                                 bool dead_only)
{
    int hp;
    if (!actor_present(game, actor) ||
        targets->count >= FANTASY_TARGET_CAPACITY)
        return;
    if (actor.side == FANTASY_ACTOR_PARTY) {
        int party = party_index_for_actor_id(game, actor.actor_id);
        if (party >= 0 &&
            (!game_party_member_participates(game, party) ||
             game->party[party].delayed_ticks > 0))
            return;
    }
    hp = actor_hp(game, actor);
    if (dead_only ? hp > 0 : (!request->include_ko && hp <= 0))
        return;
    if (request->row != FANTASY_TARGET_ROW_EITHER &&
        actor_row(game, actor) != (int)request->row)
        return;
    targets->actors[targets->count++] = actor;
}

bool game_resolve_targets(game_state *game, fantasy_actor_ref source,
                          const fantasy_target_request *request,
                          fantasy_target_set *targets)
{
    fantasy_target_side side = FANTASY_TARGET_SIDE_OPPOSING;
    bool group = false;
    bool dead_only = false;
    int index;
    int limit;
    if (!game || !targets || !actor_present(game, source) ||
        !target_request_valid(request))
        return false;
    targets->count = 0;
    if (request->mode == FANTASY_TARGET_SELF) {
        add_target_candidate(game, targets, source, request, false);
    } else {
        switch (request->mode) {
        case FANTASY_TARGET_SINGLE_ALLY:
            side = FANTASY_TARGET_SIDE_ALLIED;
            break;
        case FANTASY_TARGET_ALL_ALLIES:
            side = FANTASY_TARGET_SIDE_ALLIED;
            group = true;
            break;
        case FANTASY_TARGET_SINGLE_ENEMY:
            side = FANTASY_TARGET_SIDE_OPPOSING;
            break;
        case FANTASY_TARGET_ALL_ENEMIES:
            side = FANTASY_TARGET_SIDE_OPPOSING;
            group = true;
            break;
        case FANTASY_TARGET_SIDE:
            side = request->side;
            group = true;
            break;
        case FANTASY_TARGET_RANDOM:
            side = request->side;
            break;
        case FANTASY_TARGET_DEAD_ALLY:
            side = FANTASY_TARGET_SIDE_ALLIED;
            dead_only = true;
            break;
        case FANTASY_TARGET_ROW:
            side = request->side;
            group = true;
            break;
        case FANTASY_TARGET_EVERYONE:
            side = FANTASY_TARGET_SIDE_EITHER;
            group = true;
            break;
        case FANTASY_TARGET_OBJECTIVE:
            if (game->objective_target >= 0 &&
                game->objective_target < game->enemy_count) {
                fantasy_actor_ref objective_actor = {
                    FANTASY_ACTOR_ENEMY,
                    game->enemies[game->objective_target].actor_id
                };
                add_target_candidate(game, targets, objective_actor,
                                     request, false);
            }
            break;
        default:
            break;
        }
        if (request->mode != FANTASY_TARGET_OBJECTIVE) {
            for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
                fantasy_actor_ref actor = {
                    FANTASY_ACTOR_PARTY, game->party[index].actor_id
                };
                if (target_side_matches(actor.side, source.side, side))
                    add_target_candidate(game, targets, actor, request,
                                         dead_only);
            }
            for (index = 0; index < game->enemy_count; ++index) {
                fantasy_actor_ref actor = {
                    FANTASY_ACTOR_ENEMY, game->enemies[index].actor_id
                };
                if (target_side_matches(actor.side, source.side, side))
                    add_target_candidate(game, targets, actor, request,
                                         dead_only);
            }
        }
    }
    sort_target_set(targets);
    if (!group && targets->count > 1) {
        int selected = 0;
        if (request->selection == FANTASY_SELECTION_MANUAL) {
            selected = -1;
            for (index = 0; index < targets->count; ++index)
                if (targets->actors[index].actor_id ==
                    request->selected_actor_id) {
                    selected = index;
                    break;
                }
            if (selected < 0) {
                for (index = 0; index < targets->count; ++index)
                    if (targets->actors[index].actor_id >
                        request->selected_actor_id) {
                        selected = index;
                        break;
                    }
            }
            if (selected < 0) selected = 0;
        } else if (request->selection == FANTASY_SELECTION_RANDOM_STABLE ||
                   request->mode == FANTASY_TARGET_RANDOM) {
            selected = (int)(next_random(game) %
                             (uint32_t)targets->count);
        } else if (request->selection == FANTASY_SELECTION_LOWEST_HP) {
            for (index = 1; index < targets->count; ++index)
                if ((int64_t)actor_hp(game, targets->actors[index]) *
                        actor_max_hp(game, targets->actors[selected]) <
                    (int64_t)actor_hp(game, targets->actors[selected]) *
                        actor_max_hp(game, targets->actors[index]))
                    selected = index;
        } else if (request->selection ==
                   FANTASY_SELECTION_HIGHEST_THREAT) {
            for (index = 1; index < targets->count; ++index)
                if (actor_threat(game, targets->actors[index]) >
                    actor_threat(game, targets->actors[selected]))
                    selected = index;
        }
        targets->actors[0] = targets->actors[selected];
        targets->count = 1;
    }
    limit = request->count > 0 ? request->count : FANTASY_TARGET_CAPACITY;
    if (targets->count > limit) targets->count = limit;
    return targets->count > 0 || request->allow_empty;
}

static int living_target_by_roll(const game_state *game, uint32_t roll)
{
    int living[FANTASY_PARTY_COUNT];
    int count = 0;
    int index;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game_party_member_participates(game, index) &&
            game->party[index].hp > 0 &&
            game->party[index].delayed_ticks == 0)
            living[count++] = index;
    if (count == 0) return -1;
    return living[roll % (uint32_t)count];
}

static int physical_defense(const fantasy_party_member *member)
{
    return game_member_defense(member);
}

static int physical_power(const fantasy_party_member *member)
{
    return game_member_attack(member);
}

int game_standard_attack_damage(game_state *game, int party_index)
{
    const fantasy_party_member *member;
    int damage;
    if (!game || party_index < 0 ||
        party_index >= FANTASY_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    damage = physical_power(member) + member->level * 2 +
             (int)(next_random(game) % UINT32_C(3));
    if (member->row != 0 &&
        (game_member_gear_hooks(member) &
         FANTASY_GEAR_HOOK_RANGED) == 0u)
        damage = (damage + 1) / 2;
    if (has_status(member->statuses, FANTASY_STATUS_BLIND))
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
        game->party[0].hp <= 0)
        return GAME_EVENT_NONE;
    game->standard_attack_ticks = FANTASY_STANDARD_ATTACK_TICKS;
    game->standard_attack_actor = 0;
    game->standard_attack_target = -1;
    game->active_member = 0;
    (void)snprintf(game->message, sizeof game->message,
                   "%s completes a measured practice arc.",
                   game_active_party_name(game, 0));
    return GAME_EVENT_ATTACK;
}

static bool level_member(fantasy_party_member *member)
{
    bool leveled = false;
    while (member->level < FANTASY_LEVEL_CAP &&
           member->xp >= member->level * FANTASY_XP_FACTOR) {
        int old_hp = member->max_hp;
        int old_mp = member->max_mp;
        member->xp -= member->level * FANTASY_XP_FACTOR;
        member->level++;
        if (member->equipped_summon >= 0 &&
            member->equipped_summon < FANTASY_SUMMON_COUNT) {
            const fantasy_summon_data *summon =
                &FANTASY_SUMMONS[member->equipped_summon];
            int amount = summon->level_bonus_amount;
            switch (summon->level_bonus_stat) {
            case FANTASY_SUMMON_BONUS_HP:
                member->bonus_hp =
                    saturating_add_int(member->bonus_hp, amount);
                break;
            case FANTASY_SUMMON_BONUS_MP:
                member->bonus_mp =
                    saturating_add_int(member->bonus_mp, amount);
                break;
            case FANTASY_SUMMON_BONUS_ATTACK:
                member->bonus_attack =
                    saturating_add_int(member->bonus_attack, amount);
                break;
            case FANTASY_SUMMON_BONUS_MAGIC:
                member->bonus_magic =
                    saturating_add_int(member->bonus_magic, amount);
                break;
            case FANTASY_SUMMON_BONUS_SPEED:
                member->bonus_speed =
                    saturating_add_int(member->bonus_speed, amount);
                break;
            default: break;
            }
        }
        member->max_hp = expected_member_max_hp(member);
        member->max_mp = expected_member_max_mp(member);
        member->hp = minimum_int(member->max_hp,
                                 member->hp + member->max_hp - old_hp + 8);
        member->mp = minimum_int(member->max_mp,
                                 member->mp + member->max_mp - old_mp + 3);
        refresh_spells(member, member->roster_id);
        member->speed = expected_member_speed(member);
        leveled = true;
    }
    return leveled;
}

static bool advance_summon_learning(
    fantasy_party_member *member, int magic_points)
{
    const fantasy_summon_data *summon;
    bool learned = false;
    int lesson;
    if (!member || magic_points <= 0 ||
        member->equipped_summon < 0 ||
        member->equipped_summon >= FANTASY_SUMMON_COUNT)
        return false;
    summon = &FANTASY_SUMMONS[member->equipped_summon];
    for (lesson = 0; lesson < summon->spell_count; ++lesson) {
        int spell = summon->spells[lesson];
        uint32_t bit = UINT32_C(1) << (unsigned int)spell;
        int gain;
        int progress;
        if ((member->learned_spells & bit) != 0u) continue;
        gain = maximum_int(
            1, magic_points * (int)summon->learning_rates[lesson] / 10);
        progress = minimum_int(
            FANTASY_SPELL_PROGRESS_MAX,
            (int)member->spell_progress[spell] + gain);
        member->spell_progress[spell] = (uint8_t)progress;
        if (progress >= FANTASY_SPELL_PROGRESS_MAX) {
            member->learned_spells |= bit;
            member->summon_learned_spells |= bit;
            learned = true;
        }
    }
    return learned;
}

static void restore_party(game_state *game, bool full)
{
    int index;
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        if (member->condition == FANTASY_ROSTER_UNRECRUITED ||
            member->condition == FANTASY_ROSTER_DEPARTED)
            continue;
        member->hp = full ? member->max_hp : maximum_int(1, member->max_hp / 2);
        member->mp = full ? member->max_mp : member->max_mp / 2;
        clear_statuses(&member->statuses, member->status_ticks);
    }
}

static void select_default_spell(game_state *game)
{
    const fantasy_party_member *member = &game->party[game->active_member];
    int spell;
    if (member_spell_available(member, game->selected_spell)) return;
    for (spell = 0; spell < FANTASY_SPELL_COUNT; ++spell)
        if (member_spell_available(member, spell)) {
            game->selected_spell = spell;
            return;
        }
    game->selected_spell = 0;
}

static void recover_party(game_state *game)
{
    int gil_before;
    if (!game) return;
    gil_before = game->gil;
    telemetry_capture_knockouts(game);
    restore_party(game, false);
    game->world_state = game->checkpoint_world;
    game->zone = game->checkpoint_zone;
    game->player_x = game->checkpoint_x;
    game->player_y = game->checkpoint_y;
    game->vehicle_mode = 0;
    game->party_zone[game->active_party_group] = game->zone;
    game->party_x[game->active_party_group] = game->player_x;
    game->party_y[game->active_party_group] = game->player_y;
    game->party_vehicle[game->active_party_group] = 0;
    game->party_position_mask |=
        UINT32_C(1) << (unsigned int)game->active_party_group;
    reset_encounter_cadence(game);
    game->active_member = 0;
    game->mode = GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->defend_mask = 0u;
    game->boss_phase = 0;
    clear_battle_runtime(game);
    clear_standard_attack(game);
    clear_event_runtime(game);
    game->gil = game->gil > 12 ? game->gil - 12 : 0;
    telemetry_record_gil_change(game, gil_before);
    telemetry_add_u64(
        &game->telemetry.defeat_gil_lost,
        (uint64_t)(gil_before - game->gil));
    telemetry_increment(&game->telemetry.defeats);
    game->pending_event = GAME_EVENT_DEFEAT;
    set_message(game, "The checkpoint crystal recalls the defeated party.");
}

static void complete_battle(game_state *game)
{
    const fantasy_encounter_data *encounter;
    const char *on_complete_cinematic;
    int xp = 0;
    int magic_points = 0;
    int reward = 0;
    int item_reward = 0;
    int item_reward_quantity = 0;
    int active_level_total = 0;
    int catchup_level;
    bool leveled = false;
    int index;
    int gil_before;
    if (!game) return;
    encounter =
        game->encounter_id >= 0 &&
        game->encounter_id < FANTASY_ENCOUNTER_COUNT ?
        &FANTASY_ENCOUNTERS[game->encounter_id] : NULL;
    on_complete_cinematic =
        encounter ? encounter->on_complete_cinematic : NULL;
    gil_before = game->gil;
    telemetry_capture_knockouts(game);
    if (!encounter || encounter->rewards_allowed != 0) {
        for (index = 0; index < game->enemy_count; ++index) {
            int kind = game->enemies[index].kind;
            if (game->enemies[index].hp <= 0 &&
                kind >= 0 && kind < FANTASY_ENEMY_CATALOG_COUNT) {
                xp += FANTASY_ENEMY_CATALOG[kind].xp;
                reward += FANTASY_ENEMY_CATALOG[kind].gil;
                magic_points +=
                    FANTASY_ENEMY_CATALOG[kind].magic_points;
            }
        }
        if (encounter) {
            item_reward = encounter->reward_item;
            item_reward_quantity = encounter->reward_quantity;
        }
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        active_level_total += game->party[index].level;
    catchup_level =
        active_level_total / FANTASY_PARTY_COUNT -
        FANTASY_CATCHUP_LEVEL_GAP;
    if (catchup_level < 1) catchup_level = 1;
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        const fantasy_roster_data *data = member_roster_data(member);
        int award;
        int learning_award;
        int old_level;
        int old_progress = 0;
        int new_progress = 0;
        uint32_t old_learned;
        bool active =
            index < FANTASY_PARTY_COUNT &&
            game_party_member_participates(game, index);
        bool knocked_out = active && member->hp <= 0;
        int spell;
        if (knocked_out) {
            member->hp = 1;
            remove_status(&member->statuses, member->status_ticks,
                          FANTASY_STATUS_KO);
        }
        if (!data || !data->persistent_growth ||
            (member->condition != FANTASY_ROSTER_READY &&
             member->condition != FANTASY_ROSTER_GUEST) ||
            knocked_out)
            continue;
        old_level = member->level;
        old_learned = member->learned_spells;
        for (spell = 0; spell < FANTASY_SPELL_COUNT; ++spell)
            old_progress += (int)member->spell_progress[spell];
        award = xp * (active ?
                      FANTASY_ACTIVE_XP_PERCENT :
                      FANTASY_RESERVE_XP_PERCENT) / 100;
        learning_award =
            magic_points *
            (active ?
             FANTASY_ACTIVE_XP_PERCENT :
             FANTASY_RESERVE_XP_PERCENT) / 100;
        telemetry_add_u64(
            &game->telemetry.xp_awarded, (uint64_t)award);
        telemetry_add_u64(
            &game->telemetry.learning_points_awarded,
            (uint64_t)learning_award);
        member->xp = saturating_add_int(member->xp, award);
        if (advance_summon_learning(member, learning_award))
            leveled = true;
        while (!active &&
               member->level < catchup_level) {
            int needed = member->level * FANTASY_XP_FACTOR - member->xp;
            if (needed > 0)
                member->xp = saturating_add_int(member->xp, needed);
            if (!level_member(member)) break;
            telemetry_increment(&game->telemetry.catchup_levels);
            leveled = true;
        }
        if (level_member(member)) leveled = true;
        if (member->level > old_level)
            telemetry_add_u32(
                &game->telemetry.level_ups,
                (uint32_t)(member->level - old_level));
        telemetry_add_u32(
            &game->telemetry.spells_learned,
            telemetry_bit_count(
                member->learned_spells & ~old_learned));
        for (spell = 0; spell < FANTASY_SPELL_COUNT; ++spell)
            new_progress += (int)member->spell_progress[spell];
        if (new_progress > old_progress)
            telemetry_add_u64(
                &game->telemetry.spell_progress_gained,
                (uint64_t)(new_progress - old_progress));
    }
    game->gil = saturating_add_int(game->gil, reward);
    telemetry_record_gil_change(game, gil_before);
    if (item_reward >= 0 &&
        item_reward < FANTASY_INVENTORY_COUNT &&
        item_reward_quantity > 0) {
        int before = game->inventory[item_reward];
        game->inventory[item_reward] =
            minimum_int(
                99,
                saturating_add_int(
                    game->inventory[item_reward],
                    item_reward_quantity));
        item_reward_quantity =
            game->inventory[item_reward] - before;
        if (item_reward_quantity > 0)
            telemetry_add_u32(
                &game->telemetry.items_acquired,
                (uint32_t)item_reward_quantity);
    } else {
        item_reward = -1;
        item_reward_quantity = 0;
    }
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
    clear_battle_runtime(game);
    clear_standard_attack(game);
    if (item_reward_quantity > 0)
        (void)snprintf(
            game->message, sizeof game->message,
            "Victory: %d XP, %d gil, and %s x%d.",
            xp, reward, game_item_name(item_reward),
            item_reward_quantity);
    else if (leveled)
        (void)snprintf(game->message, sizeof game->message,
                       "Victory: %d XP, %d gil, and new spellcraft.", xp, reward);
    else
        (void)snprintf(game->message, sizeof game->message,
                       "Victory: the party earns %d XP and %d gil.", xp, reward);
    telemetry_increment(&game->telemetry.victories);
    game->pending_event = GAME_EVENT_VICTORY;
    if (on_complete_cinematic)
        (void)game_begin_cinematic_id(game, on_complete_cinematic);
    else if (game->event_script >= 0) {
        game->mode = GAME_MODE_EVENT;
        (void)run_event_script(game);
    }
}

typedef struct fantasy_resolution {
    int effect_count;
    int depth;
    int maximum_depth;
    bool capped;
} fantasy_resolution;

static uint32_t actor_statuses(const game_state *game,
                               fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return 0u;
    return actor.side == FANTASY_ACTOR_PARTY ?
           game->party[index].statuses : game->enemies[index].statuses;
}

static uint32_t actor_traits(const game_state *game, fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return 0u;
    if (actor.side == FANTASY_ACTOR_PARTY) {
        uint32_t traits = game->party[index].traits;
        uint32_t hooks = game_member_gear_hooks(&game->party[index]);
        if ((hooks & FANTASY_GEAR_HOOK_COVER) != 0u)
            traits |= FANTASY_TRAIT_COVER;
        if ((hooks & FANTASY_GEAR_HOOK_COUNTER) != 0u)
            traits |= FANTASY_TRAIT_COUNTER;
        return traits;
    }
    if (game->enemies[index].kind < 0 ||
        game->enemies[index].kind >= FANTASY_ENEMY_CATALOG_COUNT)
        return 0u;
    return FANTASY_ENEMY_CATALOG[game->enemies[index].kind].traits;
}

static uint32_t *actor_statuses_address(game_state *game,
                                        fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return NULL;
    return actor.side == FANTASY_ACTOR_PARTY ?
           &game->party[index].statuses : &game->enemies[index].statuses;
}

static uint16_t *actor_status_ticks(game_state *game,
                                    fantasy_actor_ref actor)
{
    int index = actor.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, actor.actor_id) :
                enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0) return NULL;
    return actor.side == FANTASY_ACTOR_PARTY ?
           game->party[index].status_ticks :
           game->enemies[index].status_ticks;
}

static void append_battle_log(game_state *game, fantasy_battle_log_kind kind,
                              fantasy_actor_ref source,
                              fantasy_actor_ref target, int amount,
                              fantasy_element element, uint32_t flags)
{
    int slot;
    if (!game) return;
    if (game->battle_log_count < FANTASY_BATTLE_LOG_CAPACITY) {
        slot = (game->battle_log_head + game->battle_log_count) %
               FANTASY_BATTLE_LOG_CAPACITY;
        game->battle_log_count++;
    } else {
        slot = game->battle_log_head;
        game->battle_log_head =
            (game->battle_log_head + 1) % FANTASY_BATTLE_LOG_CAPACITY;
    }
    game->battle_log[slot] = (fantasy_battle_log_entry){
        game->atb_tick, kind, source.actor_id, target.actor_id,
        amount, element, flags
    };
}

static fantasy_element first_element(uint32_t elements)
{
    fantasy_element element;
    for (element = FANTASY_ELEMENT_FIRE;
         element < FANTASY_ELEMENT_COUNT;
         element = (fantasy_element)(element + 1))
        if ((elements & FANTASY_ELEMENT_BIT(element)) != 0u)
            return element;
    return FANTASY_ELEMENT_NONE;
}

static const char *element_abbreviation(fantasy_element element)
{
    switch (element) {
    case FANTASY_ELEMENT_FIRE: return "F";
    case FANTASY_ELEMENT_ICE: return "I";
    case FANTASY_ELEMENT_LIGHTNING: return "L";
    case FANTASY_ELEMENT_WATER: return "W";
    case FANTASY_ELEMENT_EARTH: return "E";
    case FANTASY_ELEMENT_WIND: return "N";
    case FANTASY_ELEMENT_HOLY: return "H";
    case FANTASY_ELEMENT_SHADOW: return "S";
    default: return "-";
    }
}

static void format_element_mask(uint32_t elements, char *text,
                                size_t text_size)
{
    size_t offset = 0u;
    fantasy_element element;
    if (!text || text_size == 0u) return;
    text[0] = '\0';
    for (element = FANTASY_ELEMENT_FIRE;
         element < FANTASY_ELEMENT_COUNT;
         element = (fantasy_element)(element + 1)) {
        int written;
        if ((elements & FANTASY_ELEMENT_BIT(element)) == 0u) continue;
        written = snprintf(text + offset, text_size - offset, "%s",
                           element_abbreviation(element));
        if (written < 0 || (size_t)written >= text_size - offset) {
            text[text_size - 1u] = '\0';
            return;
        }
        offset += (size_t)written;
    }
    if (offset == 0u)
        (void)snprintf(text, text_size, "-");
}

static void set_scan_message(game_state *game, int enemy_index)
{
    const fantasy_enemy *enemy;
    const fantasy_enemy_data *data;
    char weak[9];
    char resist[9];
    char immune[9];
    char absorb[9];
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return;
    enemy = &game->enemies[enemy_index];
    if (enemy->kind < 0 || enemy->kind >= FANTASY_ENEMY_CATALOG_COUNT)
        return;
    data = &FANTASY_ENEMY_CATALOG[enemy->kind];
    format_element_mask(data->weak_elements, weak, sizeof weak);
    format_element_mask(data->resist_elements, resist, sizeof resist);
    format_element_mask(data->immune_elements, immune, sizeof immune);
    format_element_mask(data->absorb_elements, absorb, sizeof absorb);
    (void)snprintf(
        game->message, sizeof game->message,
        "SCAN %.18s L%d HP %d/%d W:%s R:%s I:%s A:%s %s",
        data->name, data->level, enemy->hp, enemy->max_hp,
        weak, resist, immune, absorb,
        game_status_mask_name(enemy->statuses));
}

static fantasy_element_outcome element_outcome(
    const game_state *game, fantasy_actor_ref target,
    fantasy_element element)
{
    uint32_t bit;
    if (element == FANTASY_ELEMENT_NONE)
        return FANTASY_ELEMENT_NORMAL;
    bit = FANTASY_ELEMENT_BIT(element);
    if (target.side == FANTASY_ACTOR_ENEMY) {
        int index = enemy_index_for_actor_id(game, target.actor_id);
        const fantasy_enemy_data *data;
        if (index < 0 || game->enemies[index].kind < 0 ||
            game->enemies[index].kind >= FANTASY_ENEMY_CATALOG_COUNT)
            return FANTASY_ELEMENT_NORMAL;
        data = &FANTASY_ENEMY_CATALOG[game->enemies[index].kind];
        if ((data->absorb_elements & bit) != 0u)
            return FANTASY_ELEMENT_ABSORB;
        if ((data->immune_elements & bit) != 0u)
            return FANTASY_ELEMENT_IMMUNE;
        if ((data->weak_elements & bit) != 0u)
            return FANTASY_ELEMENT_WEAK;
        if ((data->resist_elements & bit) != 0u)
            return FANTASY_ELEMENT_RESIST;
    } else {
        int index = party_index_for_actor_id(game, target.actor_id);
        const fantasy_party_member *member;
        if (index < 0) return FANTASY_ELEMENT_NORMAL;
        member = &game->party[index];
        if ((game_member_absorbs(member) & bit) != 0u)
            return FANTASY_ELEMENT_ABSORB;
        if ((game_member_element_immunities(member) & bit) != 0u)
            return FANTASY_ELEMENT_IMMUNE;
        if ((game_member_resists(member) & bit) != 0u)
            return FANTASY_ELEMENT_RESIST;
        if (element == FANTASY_ELEMENT_EARTH &&
            has_status(member->statuses, FANTASY_STATUS_FLOAT))
            return FANTASY_ELEMENT_IMMUNE;
    }
    return FANTASY_ELEMENT_NORMAL;
}

static int apply_element_multiplier(const game_state *game,
                                    fantasy_actor_ref target, int damage,
                                    uint32_t elements,
                                    fantasy_element_outcome *reported)
{
    int total = 0;
    int count = 0;
    fantasy_element element;
    if (elements == 0u) {
        if (reported) *reported = FANTASY_ELEMENT_NORMAL;
        return damage;
    }
    for (element = FANTASY_ELEMENT_FIRE;
         element < FANTASY_ELEMENT_COUNT;
         element = (fantasy_element)(element + 1)) {
        fantasy_element_outcome outcome;
        if ((elements & FANTASY_ELEMENT_BIT(element)) == 0u) continue;
        outcome = element_outcome(game, target, element);
        if (outcome == FANTASY_ELEMENT_WEAK) total += 200;
        else if (outcome == FANTASY_ELEMENT_RESIST) total += 50;
        else if (outcome == FANTASY_ELEMENT_IMMUNE) total += 0;
        else if (outcome == FANTASY_ELEMENT_ABSORB) total -= 100;
        else total += 100;
        count++;
    }
    if (count < 1) return damage;
    if (reported) {
        if (total < 0)
            *reported = FANTASY_ELEMENT_ABSORB;
        else if (total == 0)
            *reported = FANTASY_ELEMENT_IMMUNE;
        else if (total < count * 100)
            *reported = FANTASY_ELEMENT_RESIST;
        else if (total > count * 100)
            *reported = FANTASY_ELEMENT_WEAK;
        else
            *reported = FANTASY_ELEMENT_NORMAL;
    }
    return scale_clamped_int(damage, total, count * 100);
}

static fantasy_actor_ref cover_target(game_state *game,
                                      fantasy_actor_ref target)
{
    int index;
    fantasy_actor_ref result = target;
    if (target.side != FANTASY_ACTOR_PARTY ||
        actor_hp(game, target) > actor_max_hp(game, target) / 2)
        return result;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_actor_ref candidate = {
            FANTASY_ACTOR_PARTY, game->party[index].actor_id
        };
        if (game_party_member_participates(game, index) &&
            candidate.actor_id != target.actor_id &&
            game->party[index].hp > 0 && game->party[index].row == 0 &&
            (actor_traits(game, candidate) &
             FANTASY_TRAIT_COVER) != 0u)
            return candidate;
    }
    return result;
}

static fantasy_actor_ref intercept_target(game_state *game,
                                          fantasy_actor_ref source,
                                          fantasy_actor_ref target)
{
    int index;
    if (source.side == target.side || actor_row(game, target) == 0)
        return target;
    if (target.side == FANTASY_ACTOR_PARTY) {
        for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
            if (game_party_member_participates(game, index) &&
                game->party[index].actor_id != target.actor_id &&
                game->party[index].hp > 0 &&
                (actor_traits(
                     game,
                     (fantasy_actor_ref){
                         FANTASY_ACTOR_PARTY,
                         game->party[index].actor_id
                     }) & FANTASY_TRAIT_INTERCEPT) != 0u)
                return (fantasy_actor_ref){
                    FANTASY_ACTOR_PARTY, game->party[index].actor_id
                };
    } else {
        for (index = 0; index < game->enemy_count; ++index)
            if (game->enemies[index].actor_id != target.actor_id &&
                game->enemies[index].hp > 0 &&
                (actor_traits(game,
                    (fantasy_actor_ref){
                        FANTASY_ACTOR_ENEMY,
                        game->enemies[index].actor_id
                    }) & FANTASY_TRAIT_INTERCEPT) != 0u)
                return (fantasy_actor_ref){
                    FANTASY_ACTOR_ENEMY, game->enemies[index].actor_id
                };
    }
    return target;
}

static int calculate_damage(game_state *game, fantasy_actor_ref source,
                            fantasy_actor_ref target, int power,
                            uint32_t elements, uint32_t flags,
                            fantasy_element_outcome *outcome)
{
    bool percentage =
        (flags & FANTASY_EFFECT_FLAG_PERCENTAGE) != 0u;
    int damage = percentage ?
        maximum_int(1, scale_clamped_int(
            actor_hp(game, target), maximum_int(1, power), 100)) :
        maximum_int(0, power);
    int source_index;
    int target_index;
    uint32_t roll;
    if ((flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u &&
        has_status(actor_statuses(game, target), FANTASY_STATUS_VANISH)) {
        if (outcome) *outcome = FANTASY_ELEMENT_IMMUNE;
        return 0;
    }
    if (!percentage && source.side == FANTASY_ACTOR_PARTY) {
        source_index = party_index_for_actor_id(game, source.actor_id);
        if (source_index >= 0) {
            const fantasy_party_member *member = &game->party[source_index];
            damage = add_clamped_int(
                damage, member->level *
                ((flags & FANTASY_EFFECT_FLAG_MAGICAL) != 0u ? 4 : 2));
            if ((flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u)
                damage = add_clamped_int(damage,
                                         physical_power(member));
            else if ((flags & FANTASY_EFFECT_FLAG_MAGICAL) != 0u)
                damage = add_clamped_int(
                    damage, game_member_magic(member));
            if (has_status(member->statuses, FANTASY_STATUS_BERSERK) &&
                (flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u)
                damage = scale_clamped_int(damage, 3, 2);
            if (has_status(member->statuses, FANTASY_STATUS_BLIND) &&
                (flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u)
                damage = damage / 2 + damage % 2;
            if (member->row != 0 &&
                (flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u &&
                (game_member_gear_hooks(member) &
                 FANTASY_GEAR_HOOK_RANGED) == 0u)
                damage = damage / 2 + damage % 2;
        }
    } else if (!percentage) {
        source_index = enemy_index_for_actor_id(game, source.actor_id);
        if (source_index >= 0) {
            damage = add_clamped_int(
                damage, game->enemies[source_index].phase * 2 +
                        game->battle_round / 4);
            if (has_status(game->enemies[source_index].statuses,
                           FANTASY_STATUS_BERSERK) &&
                (flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u)
                damage = scale_clamped_int(damage, 3, 2);
        }
    }
    if (!percentage && source.side == FANTASY_ACTOR_PARTY &&
        game->formation == FANTASY_FORMATION_BACK)
        damage = scale_clamped_int(damage, 3, 4);
    else if (!percentage && source.side == FANTASY_ACTOR_ENEMY &&
             game->formation == FANTASY_FORMATION_PINCER)
        damage = scale_clamped_int(damage, 5, 4);
    else if (!percentage && game->formation == FANTASY_FORMATION_SIDE &&
             actor_row(game, source) != actor_row(game, target))
        damage = scale_clamped_int(damage, 5, 4);
    target_index = target.side == FANTASY_ACTOR_PARTY ?
                   party_index_for_actor_id(game, target.actor_id) :
                   enemy_index_for_actor_id(game, target.actor_id);
    if (!percentage && target_index >= 0) {
        int defense;
        if (target.side == FANTASY_ACTOR_PARTY)
            defense = (flags & FANTASY_EFFECT_FLAG_MAGICAL) != 0u ?
                      game_member_magic_defense(
                          &game->party[target_index]) :
                      physical_defense(&game->party[target_index]);
        else {
            const fantasy_enemy_data *data =
                &FANTASY_ENEMY_CATALOG[game->enemies[target_index].kind];
            defense = (flags & FANTASY_EFFECT_FLAG_MAGICAL) != 0u ?
                      data->magic_defense : data->defense;
        }
        damage = maximum_int(1, damage - defense);
    }
    damage = apply_element_multiplier(game, target, damage, elements,
                                      outcome);
    if (!percentage &&
        target.side == FANTASY_ACTOR_PARTY && target_index >= 0) {
        uint32_t bit = UINT32_C(1) << (unsigned int)target_index;
        if (game->party[target_index].row != 0 &&
            (flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u)
            damage = damage * 3 / 4;
        if ((game->defend_mask & bit) != 0u) damage /= 2;
    }
    if (damage == 0 &&
        (!outcome ||
         (*outcome != FANTASY_ELEMENT_IMMUNE &&
          *outcome != FANTASY_ELEMENT_ABSORB)))
        damage = 1;
    if (!percentage && damage > 0 &&
        (flags & FANTASY_EFFECT_FLAG_PERIODIC) == 0u) {
        roll = next_random(game);
        damage = scale_clamped_int(
            damage, 95 + (int)(roll % UINT32_C(11)), 100);
        if ((roll & UINT32_C(15)) == 0u)
            damage = scale_clamped_int(damage, 3, 2);
    }
    if (damage == 0 &&
        (!outcome ||
         (*outcome != FANTASY_ELEMENT_IMMUNE &&
          *outcome != FANTASY_ELEMENT_ABSORB)))
        damage = 1;
    if (damage > 9999) damage = 9999;
    if (damage > 0) damage = maximum_int(1, damage);
    if (damage < -9999) damage = -9999;
    return damage;
}

static void remove_from_timeline(game_state *game, fantasy_actor_ref actor)
{
    int index;
    if (actor.side == FANTASY_ACTOR_PARTY) {
        index = party_index_for_actor_id(game, actor.actor_id);
        if (index < 0) return;
        ready_queue_remove(game, index);
        game->party_atb[index] = (fantasy_atb_actor){
            0u, FANTASY_ATB_REMOVED, 0u
        };
        if (game->ready_count > 0) select_ready_front(game);
    } else {
        index = enemy_index_for_actor_id(game, actor.actor_id);
        if (index < 0) return;
        game->enemy_atb[index] = (fantasy_atb_actor){
            0u, FANTASY_ATB_REMOVED, 0u
        };
    }
}

static void apply_hp_change(game_state *game, fantasy_actor_ref target,
                            int amount)
{
    int index;
    uint32_t *statuses = actor_statuses_address(game, target);
    uint16_t *ticks = actor_status_ticks(game, target);
    if (target.side == FANTASY_ACTOR_PARTY) {
        index = party_index_for_actor_id(game, target.actor_id);
        if (index < 0) return;
        game->party[index].hp =
            minimum_int(game->party[index].max_hp,
                        maximum_int(
                            0, add_clamped_int(game->party[index].hp,
                                               amount)));
        if (game->party[index].hp <= 0) {
            set_status(statuses, ticks, FANTASY_STATUS_KO, 0u);
            remove_from_timeline(game, target);
        } else {
            remove_status(statuses, ticks, FANTASY_STATUS_KO);
        }
    } else {
        index = enemy_index_for_actor_id(game, target.actor_id);
        if (index < 0) return;
        game->enemies[index].hp =
            minimum_int(game->enemies[index].max_hp,
                        maximum_int(
                            0, add_clamped_int(game->enemies[index].hp,
                                               amount)));
        if (game->enemies[index].hp <= 0) {
            set_status(statuses, ticks, FANTASY_STATUS_KO, 0u);
            remove_from_timeline(game, target);
        } else {
            remove_status(statuses, ticks, FANTASY_STATUS_KO);
        }
    }
}

static bool spawn_enemy(game_state *game, int kind, int row,
                        fantasy_actor_ref source)
{
    int slot = -1;
    int index;
    if (kind < 0 || kind >= FANTASY_ENEMY_CATALOG_COUNT) return false;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].hp <= 0 &&
            (!game->battle_action.active ||
             game->battle_action.side != FANTASY_ACTOR_ENEMY ||
             game->battle_action.actor != index)) {
            slot = index;
            break;
        }
    if (slot < 0 && game->enemy_count < FANTASY_ENEMY_COUNT)
        slot = game->enemy_count++;
    if (slot < 0) return false;
    game->enemies[slot] = (fantasy_enemy){0};
    game->enemies[slot].actor_id = allocate_actor_id(game);
    if (game->enemies[slot].actor_id == 0u) return false;
    game->enemies[slot].kind = kind;
    game->enemies[slot].max_hp =
        FANTASY_ENEMY_CATALOG[kind].hp + game->quest_stage * 3;
    game->enemies[slot].hp = game->enemies[slot].max_hp;
    game->enemies[slot].row = row != 0 ? 1 : 0;
    game->enemies[slot].part = slot;
    game->enemies[slot].speed =
        36 + FANTASY_ENEMY_CATALOG[kind].ai_pattern * 3 + kind % 5;
    game->enemy_atb[slot] = (fantasy_atb_actor){
        0u, FANTASY_ATB_FILLING, 0u
    };
    game->bestiary_seen[(unsigned int)kind / 32u] |=
        UINT32_C(1) << ((unsigned int)kind % 32u);
    append_battle_log(
        game, FANTASY_LOG_TRANSFORM, source,
        (fantasy_actor_ref){FANTASY_ACTOR_ENEMY,
                            game->enemies[slot].actor_id},
        kind, FANTASY_ELEMENT_NONE, FANTASY_TRAIT_SPAWN_ADD);
    return true;
}

static void apply_effect(game_state *game, fantasy_actor_ref source,
                         const fantasy_effect *effect,
                         fantasy_resolution *resolution);

static bool effect_valid(const fantasy_effect *effect)
{
    if (!effect ||
        effect->kind < FANTASY_EFFECT_DAMAGE ||
        effect->kind >= FANTASY_EFFECT_KIND_COUNT ||
        !target_request_valid(&effect->target) ||
        (effect->elements & ~FANTASY_ELEMENT_MASK_ALL) != 0u ||
        (effect->kind != FANTASY_EFFECT_SET_BATTLE_FLAG &&
         (effect->flags & ~FANTASY_EFFECT_FLAG_MASK_ALL) != 0u) ||
        ((effect->flags & FANTASY_EFFECT_FLAG_MAGICAL) != 0u &&
         (effect->flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u))
        return false;
    if (effect->kind == FANTASY_EFFECT_ADD_STATUS)
        return effect->status > FANTASY_STATUS_NONE &&
               effect->status < FANTASY_STATUS_COUNT;
    if (effect->kind == FANTASY_EFFECT_REMOVE_STATUS)
        return effect->status >= FANTASY_STATUS_NONE &&
               effect->status < FANTASY_STATUS_COUNT;
    if (effect->kind == FANTASY_EFFECT_TRANSFORM ||
        effect->kind == FANTASY_EFFECT_SPAWN)
        return effect->amount >= 0 &&
               effect->amount < FANTASY_ENEMY_CATALOG_COUNT;
    return true;
}

static void apply_reaction_damage(game_state *game,
                                  fantasy_actor_ref source,
                                  fantasy_actor_ref target, int power,
                                  fantasy_resolution *resolution,
                                  bool final_action)
{
    fantasy_effect reaction = {
        .kind = FANTASY_EFFECT_DAMAGE,
        .target = {
            .mode = final_action ? FANTASY_TARGET_ALL_ENEMIES :
                    FANTASY_TARGET_SINGLE_ENEMY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = final_action ? FANTASY_TARGET_CAPACITY : 1,
            .include_ko = false,
            .allow_empty = true,
            .split_power = final_action ?
                           FANTASY_SPLIT_SCALED_GROUP :
                           FANTASY_SPLIT_NONE,
            .selected_actor_id = target.actor_id
        },
        .power = power,
        .elements = 0u,
        .status = FANTASY_STATUS_NONE,
        .chance = UINT16_MAX,
        .flags = FANTASY_EFFECT_FLAG_PHYSICAL | FANTASY_EFFECT_FLAG_NO_REACTION
    };
    if (resolution->depth >= FANTASY_REACTION_DEPTH_LIMIT) {
        resolution->capped = true;
        return;
    }
    resolution->depth++;
    if (resolution->depth > resolution->maximum_depth)
        resolution->maximum_depth = resolution->depth;
    append_battle_log(game, FANTASY_LOG_REACTION, source, target,
                      power, FANTASY_ELEMENT_NONE,
                      final_action ? FANTASY_TRAIT_FINAL_ACTION :
                      FANTASY_TRAIT_COUNTER);
    apply_effect(game, source, &reaction, resolution);
    resolution->depth--;
}

static void maybe_transform_or_spawn(game_state *game,
                                     fantasy_actor_ref actor,
                                     fantasy_resolution *resolution)
{
    int index;
    uint32_t traits;
    (void)resolution;
    if (actor.side != FANTASY_ACTOR_ENEMY ||
        actor_hp(game, actor) <= 0)
        return;
    index = enemy_index_for_actor_id(game, actor.actor_id);
    if (index < 0 || game->enemies[index].phase != 0 ||
        game->enemies[index].hp > game->enemies[index].max_hp / 2)
        return;
    traits = actor_traits(game, actor);
    if ((traits & FANTASY_TRAIT_TRANSFORM) == 0u) return;
    game->enemies[index].phase = 2;
    game->boss_phase = maximum_int(game->boss_phase, 2);
    append_battle_log(game, FANTASY_LOG_TRANSFORM, actor, actor,
                      game->enemies[index].kind, FANTASY_ELEMENT_NONE,
                      FANTASY_TRAIT_TRANSFORM);
    if ((traits & FANTASY_TRAIT_SPAWN_ADD) != 0u)
        (void)spawn_enemy(game,
                          maximum_int(0, game->enemies[index].kind - 1),
                          game->enemies[index].row == 0 ? 1 : 0, actor);
}

static void apply_damage_target(game_state *game, fantasy_actor_ref source,
                                fantasy_actor_ref requested_target,
                                int power, uint32_t elements,
                                uint32_t flags,
                                fantasy_resolution *resolution)
{
    fantasy_actor_ref target = requested_target;
    fantasy_element_outcome outcome = FANTASY_ELEMENT_NORMAL;
    int before;
    int damage;
    bool died;
    if ((flags & FANTASY_EFFECT_FLAG_NO_REACTION) == 0u) {
        fantasy_actor_ref intercepted =
            intercept_target(game, source, target);
        fantasy_actor_ref covered;
        if (intercepted.actor_id != target.actor_id) {
            append_battle_log(game, FANTASY_LOG_REACTION, intercepted,
                              target, 0, FANTASY_ELEMENT_NONE,
                              FANTASY_TRAIT_INTERCEPT);
            target = intercepted;
        }
        covered = cover_target(game, target);
        if (covered.actor_id != target.actor_id) {
            target = covered;
            flags |= FANTASY_EFFECT_FLAG_COVERED;
            append_battle_log(game, FANTASY_LOG_REACTION, target,
                              requested_target, 0,
                              FANTASY_ELEMENT_NONE,
                              FANTASY_TRAIT_COVER);
        }
        if ((flags & FANTASY_EFFECT_FLAG_MAGICAL) != 0u &&
            (flags & FANTASY_EFFECT_FLAG_UNREFLECTABLE) == 0u &&
            has_status(actor_statuses(game, target),
                       FANTASY_STATUS_REFLECT) &&
            actor_hp(game, source) > 0) {
            append_battle_log(game, FANTASY_LOG_REACTION, target,
                              source, 0, first_element(elements),
                              FANTASY_STATUS_BIT(FANTASY_STATUS_REFLECT));
            target = source;
            flags |= FANTASY_EFFECT_FLAG_NO_REACTION;
        }
    }
    if ((flags & FANTASY_EFFECT_FLAG_ATTACK) != 0u &&
        (actor_traits(game, source) &
         FANTASY_TRAIT_REPLACE_ATTACK) != 0u) {
        elements = FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_LIGHTNING);
        flags &= ~(uint32_t)FANTASY_EFFECT_FLAG_PHYSICAL;
        flags |= FANTASY_EFFECT_FLAG_MAGICAL;
        append_battle_log(game, FANTASY_LOG_REACTION, source, target,
                          0, FANTASY_ELEMENT_LIGHTNING,
                          FANTASY_TRAIT_REPLACE_ATTACK);
    }
    before = actor_hp(game, target);
    damage = calculate_damage(game, source, target, power, elements,
                              flags, &outcome);
    if (damage < 0) {
        apply_hp_change(game, target, -damage);
        append_battle_log(game, FANTASY_LOG_HEAL, source, target,
                          -damage, first_element(elements),
                          (uint32_t)outcome <<
                          FANTASY_LOG_ELEMENT_OUTCOME_SHIFT);
        return;
    }
    if ((flags & FANTASY_EFFECT_FLAG_PERCENTAGE) != 0u)
        damage = minimum_int(damage, maximum_int(0, before - 1));
    if (damage > 0) apply_hp_change(game, target, -damage);
    if (damage > 0 &&
        (flags & FANTASY_EFFECT_FLAG_DRAIN) != 0u &&
        actor_hp(game, source) > 0)
        apply_hp_change(
            game, source,
            minimum_int(damage, before - actor_hp(game, target)));
    died = before > 0 && actor_hp(game, target) <= 0;
    append_battle_log(game, FANTASY_LOG_DAMAGE, source, target,
                      damage, first_element(elements),
                      flags |
                      ((uint32_t)outcome <<
                       FANTASY_LOG_ELEMENT_OUTCOME_SHIFT));
    game->flash_ticks = game->accessibility_mode == 2 ? 0 : 5;
    if (!died) maybe_transform_or_spawn(game, target, resolution);
    if ((flags & FANTASY_EFFECT_FLAG_NO_REACTION) == 0u &&
        !died && actor_hp(game, source) > 0 &&
        (actor_traits(game, target) & FANTASY_TRAIT_COUNTER) != 0u)
        apply_reaction_damage(game, target, source,
                              maximum_int(1, actor_max_hp(game, target) / 12),
                              resolution, false);
    if (died &&
        (actor_traits(game, target) & FANTASY_TRAIT_FINAL_ACTION) != 0u)
        apply_reaction_damage(game, target, source,
                              maximum_int(1, actor_max_hp(game, target) / 10),
                              resolution, true);
}

static void apply_non_damage_target(game_state *game,
                                    fantasy_actor_ref source,
                                    fantasy_actor_ref target,
                                    const fantasy_effect *effect)
{
    int index;
    uint32_t *statuses = actor_statuses_address(game, target);
    uint16_t *ticks = actor_status_ticks(game, target);
    if (!statuses || !ticks) return;
    if (effect->kind == FANTASY_EFFECT_HEAL) {
        int amount = maximum_int(1, effect->power);
        int before = actor_hp(game, target);
        apply_hp_change(game, target, amount);
        append_battle_log(game, FANTASY_LOG_HEAL, source, target,
                          actor_hp(game, target) - before,
                          first_element(effect->elements),
                          effect->flags);
    } else if (effect->kind == FANTASY_EFFECT_REVIVE) {
        if (actor_hp(game, target) <= 0) {
            int amount = maximum_int(
                1, scale_clamped_int(actor_max_hp(game, target),
                                     maximum_int(1, effect->power), 100));
            apply_hp_change(game, target, amount);
            index = target.side == FANTASY_ACTOR_PARTY ?
                    party_index_for_actor_id(game, target.actor_id) :
                    enemy_index_for_actor_id(game, target.actor_id);
            if (target.side == FANTASY_ACTOR_PARTY) {
                game->party_atb[index] = (fantasy_atb_actor){
                    0u,
                    game->mode == GAME_MODE_ENCOUNTER ?
                    FANTASY_ATB_FILLING : FANTASY_ATB_REMOVED,
                    0u
                };
            } else {
                game->enemy_atb[index] = (fantasy_atb_actor){
                    0u, FANTASY_ATB_FILLING, 0u
                };
            }
            append_battle_log(game, FANTASY_LOG_HEAL, source, target,
                              amount, FANTASY_ELEMENT_HOLY,
                              FANTASY_EFFECT_REVIVE);
        }
    } else if (effect->kind == FANTASY_EFFECT_ADD_STATUS) {
        bool immune = false;
        if (effect->status <= FANTASY_STATUS_NONE ||
            effect->status >= FANTASY_STATUS_COUNT)
            return;
        if (target.side == FANTASY_ACTOR_ENEMY) {
            index = enemy_index_for_actor_id(game, target.actor_id);
            if (index >= 0)
                immune =
                    (FANTASY_ENEMY_CATALOG[game->enemies[index].kind]
                         .status_immunities &
                     FANTASY_STATUS_BIT(effect->status)) != 0u;
        } else {
            index = party_index_for_actor_id(game, target.actor_id);
            if (index >= 0)
                immune =
                    (game_member_status_immunities(&game->party[index]) &
                     FANTASY_STATUS_BIT(effect->status)) != 0u;
        }
        if (!immune) {
            set_status(statuses, ticks, effect->status,
                       effect->duration_ticks);
            append_battle_log(game, FANTASY_LOG_STATUS, source, target,
                              effect->duration_ticks,
                              FANTASY_ELEMENT_NONE,
                              FANTASY_STATUS_BIT(effect->status));
        }
    } else if (effect->kind == FANTASY_EFFECT_REMOVE_STATUS) {
        uint32_t removed = effect->status == FANTASY_STATUS_NONE ?
                           *statuses :
                           (*statuses & FANTASY_STATUS_BIT(effect->status));
        if (effect->status == FANTASY_STATUS_NONE)
            clear_statuses(statuses, ticks);
        else
            remove_status(statuses, ticks, effect->status);
        if (actor_hp(game, target) <= 0)
            set_status(statuses, ticks, FANTASY_STATUS_KO, 0u);
        append_battle_log(game, FANTASY_LOG_STATUS, source, target,
                          0, FANTASY_ELEMENT_NONE, removed);
    } else if (effect->kind == FANTASY_EFFECT_MODIFY_GAUGE) {
        fantasy_atb_actor *atb;
        index = target.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, target.actor_id) :
                enemy_index_for_actor_id(game, target.actor_id);
        atb = target.side == FANTASY_ACTOR_PARTY ?
              &game->party_atb[index] : &game->enemy_atb[index];
        {
            int64_t gauge = (int64_t)atb->gauge + effect->amount;
            if (gauge < 0)
                atb->gauge = 0u;
            else if (gauge > FANTASY_ATB_GAUGE_MAX)
                atb->gauge = FANTASY_ATB_GAUGE_MAX;
            else
                atb->gauge = (uint32_t)gauge;
        }
    } else if (effect->kind == FANTASY_EFFECT_MODIFY_RESOURCE &&
               target.side == FANTASY_ACTOR_PARTY) {
        index = party_index_for_actor_id(game, target.actor_id);
        if (effect->resource == 1)
            game->party[index].mp =
                minimum_int(game->party[index].max_mp,
                            maximum_int(
                                0, add_clamped_int(game->party[index].mp,
                                                   effect->amount)));
        else
            apply_hp_change(game, target, effect->amount);
    } else if (effect->kind == FANTASY_EFFECT_MOVE_ROW) {
        index = target.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, target.actor_id) :
                enemy_index_for_actor_id(game, target.actor_id);
        if (target.side == FANTASY_ACTOR_PARTY)
            game->party[index].row = effect->amount != 0 ? 1 : 0;
        else
            game->enemies[index].row = effect->amount != 0 ? 1 : 0;
    } else if (effect->kind == FANTASY_EFFECT_ESCAPE) {
        if (game->escape_allowed != 0) {
            game->mode = GAME_MODE_WORLD;
            game->enemy_count = 0;
            game->defend_mask = 0u;
            game->boss_phase = 0;
            clear_battle_runtime(game);
            clear_standard_attack(game);
            set_message(game, "An escape effect safely ends the encounter.");
        }
    } else if (effect->kind == FANTASY_EFFECT_SCAN &&
               target.side == FANTASY_ACTOR_ENEMY) {
        index = enemy_index_for_actor_id(game, target.actor_id);
        if (index >= 0) {
            int kind = game->enemies[index].kind;
            game->bestiary_scanned[(unsigned int)kind / 32u] |=
                UINT32_C(1) << ((unsigned int)kind % 32u);
            append_battle_log(game, FANTASY_LOG_SCAN, source, target,
                              game->enemies[index].hp,
                              FANTASY_ENEMY_CATALOG[kind].element, 0u);
            set_scan_message(game, index);
            if (game->objective == FANTASY_OBJECTIVE_SCRIPTED) {
                uint32_t objective_flag =
                    UINT32_C(1) << (unsigned int)game->objective_value;
                game->battle_flags |= objective_flag;
                append_battle_log(game, FANTASY_LOG_OBJECTIVE,
                                  source, target, game->objective_value,
                                  FANTASY_ELEMENT_NONE, objective_flag);
            }
        }
    } else if (effect->kind == FANTASY_EFFECT_TRANSFORM &&
               target.side == FANTASY_ACTOR_ENEMY) {
        index = enemy_index_for_actor_id(game, target.actor_id);
        if (index >= 0 && effect->amount >= 0 &&
            effect->amount < FANTASY_ENEMY_CATALOG_COUNT) {
            int old_max = game->enemies[index].max_hp;
            game->enemies[index].kind = effect->amount;
            game->enemies[index].max_hp =
                FANTASY_ENEMY_CATALOG[effect->amount].hp +
                game->quest_stage * 3;
            game->enemies[index].hp =
                maximum_int(
                    1, scale_clamped_int(
                           game->enemies[index].hp,
                           game->enemies[index].max_hp,
                           maximum_int(1, old_max)));
            game->enemies[index].phase =
                minimum_int(2, game->enemies[index].phase + 1);
            game->enemies[index].speed =
                36 + FANTASY_ENEMY_CATALOG[effect->amount].ai_pattern * 3 +
                effect->amount % 5;
            game->bestiary_seen[(unsigned int)effect->amount / 32u] |=
                UINT32_C(1) << ((unsigned int)effect->amount % 32u);
            append_battle_log(game, FANTASY_LOG_TRANSFORM, source, target,
                              effect->amount, FANTASY_ELEMENT_NONE,
                              FANTASY_TRAIT_TRANSFORM);
        }
    } else if (effect->kind == FANTASY_EFFECT_SPAWN) {
        (void)spawn_enemy(game, effect->amount,
                          effect->resource != 0 ? 1 : 0, source);
    } else if (effect->kind == FANTASY_EFFECT_REMOVE) {
        apply_hp_change(game, target, -actor_hp(game, target));
    } else if (effect->kind == FANTASY_EFFECT_SET_BATTLE_FLAG) {
        game->battle_flags |= effect->flags;
    }
}

static void apply_effect(game_state *game, fantasy_actor_ref source,
                         const fantasy_effect *effect,
                         fantasy_resolution *resolution)
{
    fantasy_target_set targets = {0};
    int power;
    int index;
    if (!game || !resolution || !effect_valid(effect) ||
        resolution->effect_count >= FANTASY_EFFECT_BUDGET) {
        if (resolution &&
            resolution->effect_count >= FANTASY_EFFECT_BUDGET)
            resolution->capped = true;
        return;
    }
    if (!game_resolve_targets(game, source, &effect->target, &targets))
        return;
    power = effect->power;
    if (targets.count > 1 &&
        effect->target.split_power == FANTASY_SPLIT_DIVIDE_BY_TARGETS)
        power = maximum_int(1, power / targets.count);
    else if (targets.count > 1 &&
             effect->target.split_power == FANTASY_SPLIT_SCALED_GROUP)
        power = maximum_int(1, scale_clamped_int(power, 3, 4));
    for (index = 0; index < targets.count; ++index) {
        uint32_t chance = effect->chance;
        fantasy_actor_ref target = targets.actors[index];
        if (resolution->effect_count >= FANTASY_EFFECT_BUDGET) {
            resolution->capped = true;
            break;
        }
        resolution->effect_count++;
        if ((effect->flags & FANTASY_EFFECT_FLAG_PHYSICAL) != 0u &&
            chance < UINT16_MAX) {
            int accuracy = 92;
            int source_index = source.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(game, source.actor_id) : -1;
            int target_index =
                target.side == FANTASY_ACTOR_PARTY ?
                party_index_for_actor_id(
                    game, target.actor_id) : -1;
            if (source_index >= 0)
                accuracy = minimum_int(
                    100, game_member_hit(&game->party[source_index]));
            if (target_index >= 0)
                accuracy -= game_member_evasion(
                    &game->party[target_index]);
            accuracy = minimum_int(100, maximum_int(5, accuracy));
            chance = chance * (uint32_t)accuracy / UINT32_C(100);
        }
        if (chance == 0u)
            continue;
        if (chance < UINT16_MAX &&
            (next_random(game) & UINT32_C(0xffff)) >
                chance)
            continue;
        if (effect->kind != FANTASY_EFFECT_DAMAGE &&
            (effect->flags & FANTASY_EFFECT_FLAG_MAGICAL) != 0u &&
            (effect->flags & FANTASY_EFFECT_FLAG_UNREFLECTABLE) == 0u &&
            has_status(actor_statuses(game, target),
                       FANTASY_STATUS_REFLECT) &&
            actor_hp(game, source) > 0) {
            append_battle_log(
                game, FANTASY_LOG_REACTION, target, source, 0,
                first_element(effect->elements),
                FANTASY_STATUS_BIT(FANTASY_STATUS_REFLECT));
            target = source;
        }
        if (effect->kind == FANTASY_EFFECT_DAMAGE)
            apply_damage_target(game, source, target,
                                power, effect->elements, effect->flags,
                                resolution);
        else
            apply_non_damage_target(game, source, target,
                                    effect);
    }
}

static void apply_periodic_effects(game_state *game,
                                   fantasy_resolution *resolution)
{
    int side_index;
    for (side_index = 0; side_index < FANTASY_TARGET_CAPACITY;
         ++side_index) {
        fantasy_actor_ref actor;
        uint32_t *statuses;
        uint16_t *ticks;
        int status;
        int hp_before;
        int periodic = 0;
        if (side_index < FANTASY_PARTY_COUNT) {
            if (!game_party_member_participates(game, side_index))
                continue;
            actor = (fantasy_actor_ref){
                FANTASY_ACTOR_PARTY,
                game->party[side_index].actor_id
            };
        } else {
            int enemy = side_index - FANTASY_PARTY_COUNT;
            if (enemy >= game->enemy_count) continue;
            actor = (fantasy_actor_ref){
                FANTASY_ACTOR_ENEMY, game->enemies[enemy].actor_id
            };
        }
        if (actor_hp(game, actor) <= 0) continue;
        statuses = actor_statuses_address(game, actor);
        ticks = actor_status_ticks(game, actor);
        hp_before = actor_hp(game, actor);
        if (has_status(*statuses, FANTASY_STATUS_REGEN))
            periodic += maximum_int(1, actor_max_hp(game, actor) / 20);
        if (has_status(*statuses, FANTASY_STATUS_POISON))
            periodic -= maximum_int(3, actor_max_hp(game, actor) / 24);
        if (has_status(*statuses, FANTASY_STATUS_SAP))
            periodic -= maximum_int(2, actor_max_hp(game, actor) / 32);
        if (periodic != 0 &&
            resolution->effect_count < FANTASY_EFFECT_BUDGET) {
            int hp_after;
            apply_hp_change(game, actor, periodic);
            hp_after = actor_hp(game, actor);
            if (hp_after != hp_before) {
                int applied = hp_after - hp_before;
                resolution->effect_count++;
                append_battle_log(
                    game, applied > 0 ? FANTASY_LOG_HEAL :
                    FANTASY_LOG_DAMAGE, actor, actor,
                    applied > 0 ? applied : -applied,
                    FANTASY_ELEMENT_NONE,
                    FANTASY_EFFECT_FLAG_PERIODIC);
            }
        }
        for (status = FANTASY_STATUS_KO;
             status < FANTASY_STATUS_COUNT; ++status) {
            if (ticks[status] == 0u) continue;
            ticks[status]--;
            if (ticks[status] == 0u) {
                if (status == FANTASY_STATUS_DOOM &&
                    actor_hp(game, actor) > 0)
                    apply_hp_change(game, actor,
                                    -actor_hp(game, actor));
                remove_status(statuses, ticks, (fantasy_status)status);
            }
        }
        if (hp_before > 0 && actor_hp(game, actor) <= 0 &&
            (actor_traits(game, actor) &
             FANTASY_TRAIT_FINAL_ACTION) != 0u)
            apply_reaction_damage(
                game, actor, actor,
                maximum_int(1, actor_max_hp(game, actor) / 10),
                resolution, true);
    }
}

static void finish_resolution(game_state *game,
                              fantasy_resolution *resolution)
{
    apply_periodic_effects(game, resolution);
    if (game->objective_progress < INT_MAX)
        game->objective_progress++;
    game->last_effect_count = resolution->effect_count;
    game->last_reaction_depth = resolution->maximum_depth;
    game->resolution_capped = resolution->capped ? 1 : 0;
    if (!party_alive(game)) {
        recover_party(game);
        return;
    }
    if (game->objective == FANTASY_OBJECTIVE_PROTECT &&
        game->objective_target >= 0 &&
        game->objective_target < game->enemy_count &&
        game->enemies[game->objective_target].hp <= 0) {
        recover_party(game);
        set_message(game,
                    "The protected ward fell; the checkpoint recalls the party.");
        return;
    }
    if ((game->objective == FANTASY_OBJECTIVE_DEFEAT_ALL ||
         game->objective == FANTASY_OBJECTIVE_SURVIVE) &&
        !enemies_alive(game)) {
        complete_battle(game);
        return;
    }
    if (game->objective == FANTASY_OBJECTIVE_SURVIVE &&
        game->objective_progress >= game->objective_value) {
        complete_battle(game);
        return;
    }
    if (game->objective == FANTASY_OBJECTIVE_PROTECT &&
        game->objective_target >= 0 &&
        game->objective_target < game->enemy_count &&
        game->enemies[game->objective_target].hp > 0) {
        int living_others = 0;
        int index;
        for (index = 0; index < game->enemy_count; ++index)
            if (index != game->objective_target &&
                game->enemies[index].hp > 0)
                living_others++;
        if (living_others == 0) complete_battle(game);
    } else if (game->objective == FANTASY_OBJECTIVE_SCRIPTED &&
               (game->battle_flags &
                (UINT32_C(1) << (unsigned int)
                 (game->objective_value % 32))) != 0u) {
        complete_battle(game);
    }
}

static bool damage_enemy(game_state *game, int index, int damage,
                         fantasy_element element)
{
    fantasy_actor_ref source;
    fantasy_effect effect;
    fantasy_resolution resolution = {0};
    if (!game || index < 0 || index >= game->enemy_count ||
        game->enemies[index].hp <= 0)
        return false;
    source = (fantasy_actor_ref){
        FANTASY_ACTOR_PARTY,
        game->party[game->active_member].actor_id
    };
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_DAMAGE,
        .target = {
            .mode = FANTASY_TARGET_SINGLE_ENEMY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .selected_actor_id = game->enemies[index].actor_id
        },
        .power = damage,
        .elements = element == FANTASY_ELEMENT_NONE ? 0u :
                    FANTASY_ELEMENT_BIT(element),
        .chance = UINT16_MAX,
        .flags = FANTASY_EFFECT_FLAG_PHYSICAL | FANTASY_EFFECT_FLAG_NO_REACTION
    };
    apply_effect(game, source, &effect, &resolution);
    finish_resolution(game, &resolution);
    return game->mode != GAME_MODE_ENCOUNTER;
}

typedef enum fantasy_enemy_ai_trigger {
    FANTASY_ENEMY_AI_DEFAULT = 0,
    FANTASY_ENEMY_AI_TIME = 1,
    FANTASY_ENEMY_AI_HP = 2,
    FANTASY_ENEMY_AI_EVENT = 3,
    FANTASY_ENEMY_AI_ELEMENT = 4,
    FANTASY_ENEMY_AI_STATUS = 5,
    FANTASY_ENEMY_AI_PRIOR_ACTION = 6,
    FANTASY_ENEMY_AI_TRIGGER_COUNT = 7
} fantasy_enemy_ai_trigger;

enum { FANTASY_ENEMY_AI_PATTERN_COUNT = 5 };

typedef enum fantasy_enemy_ai_weighted_action {
    FANTASY_ENEMY_AI_STRIKE = 0,
    FANTASY_ENEMY_AI_TACTIC = 1,
    FANTASY_ENEMY_AI_PRESSURE = 2,
    FANTASY_ENEMY_AI_WEIGHTED_ACTION_COUNT = 3
} fantasy_enemy_ai_weighted_action;

static const uint8_t ENEMY_AI_PATTERN_WEIGHTS[
    FANTASY_ENEMY_AI_PATTERN_COUNT][FANTASY_ENEMY_AI_WEIGHTED_ACTION_COUNT] = {
    {70u, 20u, 10u},
    {45u, 40u, 15u},
    {55u, 30u, 15u},
    {40u, 35u, 25u},
    {30u, 30u, 40u}
};

typedef struct fantasy_enemy_ai_decision {
    fantasy_enemy_ai_trigger trigger;
    fantasy_enemy_ai_weighted_action weighted_action;
    fantasy_target_mode target_mode;
    fantasy_target_selection selection;
    int power;
    fantasy_status status;
    uint16_t status_duration;
    bool guard;
    bool release_charge;
    bool coordinated;
} fantasy_enemy_ai_decision;

static fantasy_enemy_ai_weighted_action enemy_ai_weighted_action(
    int pattern, uint32_t roll)
{
    uint32_t total = 0u;
    uint32_t selected;
    int action;
    if (pattern < 0 || pattern >= FANTASY_ENEMY_AI_PATTERN_COUNT)
        return FANTASY_ENEMY_AI_STRIKE;
    for (action = 0;
         action < FANTASY_ENEMY_AI_WEIGHTED_ACTION_COUNT; ++action)
        total += ENEMY_AI_PATTERN_WEIGHTS[pattern][action];
    if (total == 0u) return FANTASY_ENEMY_AI_STRIKE;
    selected = roll % total;
    for (action = 0;
         action < FANTASY_ENEMY_AI_WEIGHTED_ACTION_COUNT; ++action) {
        uint32_t weight =
            ENEMY_AI_PATTERN_WEIGHTS[pattern][action];
        if (selected < weight)
            return (fantasy_enemy_ai_weighted_action)action;
        selected -= weight;
    }
    return FANTASY_ENEMY_AI_STRIKE;
}

static const fantasy_battle_log_entry *enemy_ai_latest_party_action(
    const game_state *game, int enemy_index)
{
    uint32_t target_id;
    int offset;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return NULL;
    target_id = game->enemies[enemy_index].actor_id;
    for (offset = 0; offset < game->battle_log_count; ++offset) {
        const fantasy_battle_log_entry *entry =
            game_battle_log_recent(game, offset);
        if (entry &&
            entry->target_actor_id == target_id &&
            party_index_for_actor_id(game, entry->source_actor_id) >= 0)
            return entry;
    }
    return NULL;
}

static uint32_t enemy_ai_reactive_statuses(void)
{
    return FANTASY_STATUS_BIT(FANTASY_STATUS_POISON) |
           FANTASY_STATUS_BIT(FANTASY_STATUS_SILENCE) |
           FANTASY_STATUS_BIT(FANTASY_STATUS_BLIND) |
           FANTASY_STATUS_BIT(FANTASY_STATUS_SLOW) |
           FANTASY_STATUS_BIT(FANTASY_STATUS_SAP) |
           FANTASY_STATUS_BIT(FANTASY_STATUS_DOOM);
}

static fantasy_enemy_ai_decision select_enemy_ai_decision(
    const game_state *game, int index, uint32_t roll)
{
    const fantasy_enemy *enemy = &game->enemies[index];
    const fantasy_enemy_data *data =
        &FANTASY_ENEMY_CATALOG[enemy->kind];
    const fantasy_battle_log_entry *prior =
        enemy_ai_latest_party_action(game, index);
    fantasy_enemy_ai_decision decision = {
        .trigger = FANTASY_ENEMY_AI_DEFAULT,
        .weighted_action =
            enemy_ai_weighted_action(data->ai_pattern, roll),
        .target_mode = FANTASY_TARGET_SINGLE_ENEMY,
        .selection = FANTASY_SELECTION_MANUAL,
        .power = data->attack,
        .status = FANTASY_STATUS_NONE,
        .status_duration = 0u,
        .guard = false,
        .release_charge = false,
        .coordinated = false
    };

    if (decision.weighted_action == FANTASY_ENEMY_AI_TACTIC) {
        decision.selection = FANTASY_SELECTION_LOWEST_HP;
        decision.power = saturating_add_int(decision.power, 2);
    } else if (decision.weighted_action ==
               FANTASY_ENEMY_AI_PRESSURE) {
        decision.selection = FANTASY_SELECTION_HIGHEST_THREAT;
        decision.power = saturating_add_int(decision.power, 4);
        if (data->ai_pattern >= 3)
            decision.target_mode = FANTASY_TARGET_ALL_ENEMIES;
    }

    if (data->ai_pattern == 3 && game->battle_round % 3 != 0) {
        decision.trigger = FANTASY_ENEMY_AI_TIME;
        decision.guard = true;
    } else if (data->ai_pattern == 3 && enemy->phase == 1) {
        decision.trigger = FANTASY_ENEMY_AI_TIME;
        decision.power = saturating_add_int(decision.power, 9);
        decision.release_charge = true;
    }
    if (data->ai_pattern == 4 && game->battle_round % 3 == 0) {
        decision.trigger = FANTASY_ENEMY_AI_TIME;
        decision.target_mode = FANTASY_TARGET_ALL_ENEMIES;
    }
    if (data->ai_pattern == 1 && game->battle_round % 3 == 0) {
        decision.trigger = FANTASY_ENEMY_AI_TIME;
        decision.status = FANTASY_STATUS_SILENCE;
        decision.status_duration = 3u;
    } else if (data->ai_pattern == 2 &&
               roll % UINT32_C(5) == 0u) {
        decision.status = FANTASY_STATUS_BLIND;
        decision.status_duration = 3u;
    } else if (data->ai_pattern == 4 &&
               roll % UINT32_C(4) == 0u) {
        decision.status = FANTASY_STATUS_POISON;
        decision.status_duration = 4u;
    }

    if (game->battle_flags != 0u) {
        decision.trigger = FANTASY_ENEMY_AI_EVENT;
        decision.target_mode = FANTASY_TARGET_ALL_ENEMIES;
        decision.selection = FANTASY_SELECTION_AUTOMATIC;
        decision.power = saturating_add_int(
            data->attack, maximum_int(4, data->level / 2));
        decision.status = FANTASY_STATUS_NONE;
        decision.status_duration = 0u;
        decision.guard = false;
    } else if (enemy->hp <= maximum_int(1, enemy->max_hp / 4)) {
        decision.trigger = FANTASY_ENEMY_AI_HP;
        decision.target_mode = FANTASY_TARGET_SINGLE_ENEMY;
        decision.selection = FANTASY_SELECTION_LOWEST_HP;
        decision.power = saturating_add_int(
            data->attack, maximum_int(5, data->level / 2));
        decision.status = FANTASY_STATUS_NONE;
        decision.status_duration = 0u;
        decision.guard = false;
    } else if (prior &&
               prior->element > FANTASY_ELEMENT_NONE &&
               (data->weak_elements &
                FANTASY_ELEMENT_BIT(prior->element)) != 0u) {
        decision.trigger = FANTASY_ENEMY_AI_ELEMENT;
        decision.target_mode = FANTASY_TARGET_SINGLE_ENEMY;
        decision.selection = FANTASY_SELECTION_MANUAL;
        decision.power = saturating_add_int(data->attack, 6);
        decision.status = FANTASY_STATUS_SLOW;
        decision.status_duration = 3u;
        decision.guard = false;
    } else if ((enemy->statuses & enemy_ai_reactive_statuses()) != 0u) {
        decision.trigger = FANTASY_ENEMY_AI_STATUS;
        decision.target_mode = FANTASY_TARGET_ALL_ENEMIES;
        decision.selection = FANTASY_SELECTION_AUTOMATIC;
        decision.power = saturating_add_int(data->attack, 3);
        decision.status = FANTASY_STATUS_NONE;
        decision.status_duration = 0u;
        decision.guard = false;
    } else if (prior &&
               (prior->kind == FANTASY_LOG_SCAN ||
                prior->kind == FANTASY_LOG_STATUS)) {
        decision.trigger = FANTASY_ENEMY_AI_PRIOR_ACTION;
        decision.target_mode = FANTASY_TARGET_SINGLE_ENEMY;
        decision.selection = FANTASY_SELECTION_MANUAL;
        decision.power = saturating_add_int(data->attack, 2);
        decision.status = FANTASY_STATUS_SILENCE;
        decision.status_duration = 3u;
        decision.guard = false;
    }
    if (!decision.guard && data->ai_pattern == 3 &&
        enemy->phase == 1 && !decision.release_charge) {
        decision.power = saturating_add_int(decision.power, 9);
        decision.release_charge = true;
    }
    if ((decision.trigger == FANTASY_ENEMY_AI_DEFAULT ||
         decision.trigger == FANTASY_ENEMY_AI_TIME) &&
        game->enemy_count > 1 &&
        (game->formation == FANTASY_FORMATION_PINCER ||
         game->formation == FANTASY_FORMATION_SIDE)) {
        decision.coordinated = true;
        decision.target_mode = FANTASY_TARGET_SINGLE_ENEMY;
        decision.selection =
            ((index + game->battle_round) & 1) == 0 ?
            FANTASY_SELECTION_HIGHEST_THREAT :
            FANTASY_SELECTION_LOWEST_HP;
    }
    if ((decision.trigger == FANTASY_ENEMY_AI_DEFAULT ||
         decision.trigger == FANTASY_ENEMY_AI_TIME) &&
        game->boss_phase > 0 && game->enemy_count > 1) {
        decision.coordinated = true;
        decision.power =
            saturating_add_int(decision.power, enemy->part + 1);
        if (enemy->part > 0)
            decision.selection =
                FANTASY_SELECTION_HIGHEST_THREAT;
    }
    return decision;
}

static const char *enemy_ai_trigger_name(
    fantasy_enemy_ai_trigger trigger)
{
    switch (trigger) {
    case FANTASY_ENEMY_AI_TIME: return "time";
    case FANTASY_ENEMY_AI_HP: return "HP";
    case FANTASY_ENEMY_AI_EVENT: return "event";
    case FANTASY_ENEMY_AI_ELEMENT: return "element";
    case FANTASY_ENEMY_AI_STATUS: return "status";
    case FANTASY_ENEMY_AI_PRIOR_ACTION: return "prior action";
    default: return "default";
    }
}

static void resolve_enemy_action(game_state *game, int index)
{
    fantasy_enemy *enemy;
    const fantasy_enemy_data *data;
    fantasy_actor_ref source;
    fantasy_effect effects[2];
    fantasy_enemy_ai_decision decision;
    fantasy_resolution resolution = {0};
    int effect_count = 1;
    int target_index;
    uint32_t roll;
    int damage;
    if (!game || index < 0 || index >= game->enemy_count ||
        game->enemies[index].hp <= 0 || !party_alive(game))
        return;
    enemy = &game->enemies[index];
    data = &FANTASY_ENEMY_CATALOG[enemy->kind];
    source = (fantasy_actor_ref){FANTASY_ACTOR_ENEMY, enemy->actor_id};
    {
        int controller;
        for (controller = 0;
             controller < FANTASY_PARTY_COUNT; ++controller) {
            fantasy_party_member *member = &game->party[controller];
            int target;
            if (member->controlled_actor_id != enemy->actor_id ||
                member->hp <= 0)
                continue;
            member->controlled_actor_id = 0u;
            for (target = 0; target < game->enemy_count; ++target)
                if (target != index && game->enemies[target].hp > 0)
                    break;
            if (target < game->enemy_count) {
                fantasy_actor_ref controller_source = {
                    FANTASY_ACTOR_PARTY, member->actor_id
                };
                fantasy_effect redirect = {
                    .kind = FANTASY_EFFECT_DAMAGE,
                    .target = {
                        .mode = FANTASY_TARGET_SINGLE_ENEMY,
                        .selection = FANTASY_SELECTION_MANUAL,
                        .side = FANTASY_TARGET_SIDE_OPPOSING,
                        .row = FANTASY_TARGET_ROW_EITHER,
                        .count = 1,
                        .selected_actor_id =
                            game->enemies[target].actor_id
                    },
                    .power = data->attack,
                    .elements =
                        data->element == FANTASY_ELEMENT_NONE ? 0u :
                        FANTASY_ELEMENT_BIT(data->element),
                    .chance = UINT16_MAX,
                    .flags = FANTASY_EFFECT_FLAG_PHYSICAL |
                             FANTASY_EFFECT_FLAG_NO_REACTION
                };
                apply_effect(game, controller_source, &redirect,
                             &resolution);
                set_message(game,
                            "The coordinated creature redirects one action.");
            } else {
                set_message(game,
                            "The coordinated creature yields its hostile action.");
            }
            finish_resolution(game, &resolution);
            return;
        }
    }
    if (has_status(enemy->statuses, FANTASY_STATUS_SLEEP)) {
        remove_status(&enemy->statuses, enemy->status_ticks,
                      FANTASY_STATUS_SLEEP);
        set_message(game, "The sleeping enemy loses its action, then wakes.");
        finish_resolution(game, &resolution);
        return;
    }
    roll = next_random(game);
    target_index = living_target_by_roll(game, roll);
    if (target_index < 0) return;
    decision = select_enemy_ai_decision(game, index, roll);
    damage = decision.power;
    if (decision.guard) {
        enemy->phase = 1;
        (void)snprintf(game->message, sizeof game->message,
                       "%s gathers force behind its guard.", data->name);
        finish_resolution(game, &resolution);
        return;
    }
    if (decision.release_charge)
        enemy->phase = 0;
    effects[0] = (fantasy_effect){
        .kind = FANTASY_EFFECT_DAMAGE,
        .target = {
            .mode = decision.target_mode,
            .selection = decision.selection,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = FANTASY_TARGET_CAPACITY,
            .include_ko = false,
            .allow_empty = false,
            .split_power =
                decision.target_mode == FANTASY_TARGET_ALL_ENEMIES ?
                           FANTASY_SPLIT_SCALED_GROUP :
                           FANTASY_SPLIT_NONE,
            .selected_actor_id = game->party[target_index].actor_id
        },
        .power = damage,
        .elements = data->element == FANTASY_ELEMENT_NONE ? 0u :
                    FANTASY_ELEMENT_BIT(data->element),
        .status = FANTASY_STATUS_NONE,
        .chance = UINT16_MAX,
        .flags = FANTASY_EFFECT_FLAG_PHYSICAL | FANTASY_EFFECT_FLAG_ATTACK
    };
    if (has_status(enemy->statuses, FANTASY_STATUS_CHARM)) {
        effects[0].target.mode = FANTASY_TARGET_RANDOM;
        effects[0].target.selection = FANTASY_SELECTION_RANDOM_STABLE;
        effects[0].target.side = FANTASY_TARGET_SIDE_ALLIED;
        effects[0].target.selected_actor_id = 0u;
    } else if (has_status(enemy->statuses, FANTASY_STATUS_CONFUSION)) {
        effects[0].target.mode = FANTASY_TARGET_RANDOM;
        effects[0].target.selection = FANTASY_SELECTION_RANDOM_STABLE;
        effects[0].target.side = FANTASY_TARGET_SIDE_EITHER;
        effects[0].target.selected_actor_id = 0u;
    }
    if (decision.status != FANTASY_STATUS_NONE) {
        effects[1] = (fantasy_effect){
            .kind = FANTASY_EFFECT_ADD_STATUS,
            .target = effects[0].target,
            .status = decision.status,
            .chance = UINT16_MAX,
            .duration_ticks = decision.status_duration
        };
        effect_count = 2;
    }
    apply_effect(game, source, &effects[0], &resolution);
    if (game->mode == GAME_MODE_ENCOUNTER && effect_count > 1)
        apply_effect(game, source, &effects[1], &resolution);
    if (game->mode == GAME_MODE_ENCOUNTER) {
        int witness;
        for (witness = 0; witness < FANTASY_PARTY_COUNT; ++witness) {
            fantasy_party_member *member = &game->party[witness];
            if (game_party_member_participates(game, witness) &&
                member->hp > 0 &&
                enemy->kind >= 0 && enemy->kind < 32 &&
                member_has_behavior(member,
                                    FANTASY_BEHAVIOR_LEARNED_ART)) {
                member->learned_actions |=
                    UINT32_C(1) << (unsigned int)enemy->kind;
                game->command_witness_mask |=
                    UINT32_C(1) << (unsigned int)member->roster_id;
            }
        }
        if (effects[0].target.mode == FANTASY_TARGET_ALL_ENEMIES) {
            start_enemy_attack(game, index, -2, damage);
            if (decision.trigger == FANTASY_ENEMY_AI_DEFAULT ||
                decision.trigger == FANTASY_ENEMY_AI_TIME)
                set_message(game, "The boss pattern strikes every row.");
            else
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s reacts to %s across every row.", data->name,
                    enemy_ai_trigger_name(decision.trigger));
        } else {
            int actual_target = target_index;
            int dealt = 1;
            int offset;
            for (offset = 0; offset < game->battle_log_count; ++offset) {
                const fantasy_battle_log_entry *entry =
                    game_battle_log_recent(game, offset);
                int party;
                if (!entry || entry->kind != FANTASY_LOG_DAMAGE ||
                    entry->source_actor_id != source.actor_id)
                    continue;
                party = party_index_for_actor_id(
                    game, entry->target_actor_id);
                if (party >= 0) {
                    actual_target = party;
                    dealt = entry->amount;
                    break;
                }
            }
            start_enemy_attack(game, index, actual_target, dealt);
            game->selected_party = actual_target;
            if (decision.trigger == FANTASY_ENEMY_AI_DEFAULT ||
                decision.trigger == FANTASY_ENEMY_AI_TIME)
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s executes pattern %d against %s.", data->name,
                    data->ai_pattern,
                    game_active_party_name(game, actual_target));
            else
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s reacts to %s against %s.", data->name,
                    enemy_ai_trigger_name(decision.trigger),
                    game_active_party_name(game, actual_target));
        }
        finish_resolution(game, &resolution);
    }
}

void game_init(game_state *game)
{
    int index;
    if (!game) return;
    (void)memset(game, 0, sizeof *game);
    game->player_x = FANTASY_START_X;
    game->player_y = FANTASY_START_Y;
    game->zone = FANTASY_START_ZONE;
    game->world_state = FANTASY_START_WORLD;
    game->checkpoint_x = game->player_x;
    game->checkpoint_y = game->player_y;
    game->checkpoint_zone = game->zone;
    game->checkpoint_world = game->world_state;
    game->gil = 80;
    game->inventory[FANTASY_ITEM_POTION] = 3;
    game->inventory[FANTASY_ITEM_ETHER] = 1;
    game->inventory[FANTASY_ITEM_ANTIDOTE] = 1;
    game->rng = UINT32_C(0x0fa17a5e);
    game->mode = GAME_MODE_WORLD;
    game->gear_owned = 0u;
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        const fantasy_roster_data *data = &FANTASY_ROSTER_DATA[index];
        int gear_slot;
        member->actor_id = (uint32_t)index + UINT32_C(1);
        member->roster_id = index;
        member->condition = data->initial_condition;
        member->party_owner = data->initial_party;
        member->party_slot = data->initial_slot;
        member->form = -1;
        member->level = 1;
        member->row = data->initial_row;
        member->weapon = data->initial_weapon;
        member->offhand = data->initial_offhand;
        member->head = data->initial_head;
        member->armor = data->initial_armor;
        member->accessory = data->initial_accessory;
        member->relic2 = data->initial_relic2;
        member->equipped_summon = data->initial_summon;
        member->learned_spells = initial_spells(index);
        member->summon_learned_spells = 0u;
        member->max_hp = expected_member_max_hp(member);
        member->max_mp = expected_member_max_mp(member);
        member->hp = member->max_hp;
        member->mp = member->max_mp;
        clear_statuses(&member->statuses, member->status_ticks);
        member->speed = expected_member_speed(member);
        member->traits = data->traits;
        member->delayed_element = FANTASY_ELEMENT_NONE;
        for (gear_slot = 0;
             gear_slot < FANTASY_LOADOUT_SLOT_COUNT; ++gear_slot) {
            int gear = member_gear_index(member, gear_slot);
            if (gear < 0) continue;
            if (game->gear_inventory[gear] < UINT8_MAX)
                game->gear_inventory[gear]++;
            if (member->condition != FANTASY_ROSTER_UNRECRUITED &&
                member->condition != FANTASY_ROSTER_DEPARTED)
                game->gear_owned |=
                    UINT32_C(1) << (unsigned int)gear;
        }
    }
    game->active_party_group = 0;
    for (index = 0; index < FANTASY_PARTY_GROUP_COUNT; ++index) {
        game->party_minimum[index] = FANTASY_PARTY_COUNT;
        game->party_required[index] = 0u;
        game->party_zone[index] = FANTASY_START_ZONE;
        game->party_x[index] = FANTASY_START_X;
        game->party_y[index] = FANTASY_START_Y;
        game->party_vehicle[index] = 0;
    }
    game->party_position_mask = UINT32_C(1);
    for (index = 0; index < FANTASY_VEHICLE_COUNT; ++index) {
        game->vehicle_zone[index] = FANTASY_VEHICLES[index].start_zone;
        game->vehicle_x[index] = FANTASY_VEHICLES[index].start_x;
        game->vehicle_y[index] = FANTASY_VEHICLES[index].start_y;
    }
    game->vehicle_unlocked = 0u;
    game->vehicle_mode = 0;
    game->encounter_region =
        zone_variant_data(game)->encounter_region;
    game->encounter_meter = 0u;
    game->encounter_target =
        game->encounter_region >= 0 ?
        (uint16_t)FANTASY_ENCOUNTER_REGIONS[
            game->encounter_region].step_min : 0u;
    game->event_script = -1;
    game->event_pc = 0;
    game->event_wait = 0;
    game->event_choice = 0;
    game->event_audio_cue = -1;
    game->event_applied_mask = 0u;
    game->event_camera_x = 0;
    game->event_camera_y = 0;
    for (index = 0; index < FANTASY_PERMANENT_ROSTER_COUNT; ++index)
        if (FANTASY_ROSTER_DATA[index].required)
            game->party_required[0] |=
                UINT32_C(1) << (unsigned int)index;
    game->active_member = 0;
    game->selected_party = 0;
    game->selected_spell = FANTASY_SPELL_CRESCENT;
    game->selected_summon = game->party[0].equipped_summon;
    game->selected_unique = 0;
    game->command_input = 0;
    game->dialogue_event = -1;
    game->shop_id = -1;
    game->menu_slot = 0;
    game->menu_spell = 0;
    game->prompt_device = GAME_PROMPT_KEYBOARD;
    game->input_command_cursor = FANTASY_COMMAND_ATTACK;
    game->input_system_open = 0;
    game->input_system_cursor = 0;
    game->formation_slot = 0;
    game->formation_cursor = FANTASY_ROSTER_ARDEN;
    game->cinematic_id = -1;
    game->cinematic_return_mode = GAME_MODE_WORLD;
    game->atb_mode = FANTASY_ATB_WAIT;
    game->battle_speed = 2;
    game->message_speed = 2;
    game->focused = 1;
    game->pending_event = GAME_EVENT_NONE;
    game->next_actor_id = (uint32_t)FANTASY_ROSTER_COUNT + UINT32_C(1);
    game->last_command_index = -1;
    game->last_command_element = FANTASY_ELEMENT_NONE;
    clear_battle_runtime(game);
    clear_standard_attack(game);
    telemetry_reset(game);
    set_message(game, GAME_PROFILE.objective);
}

static bool action_locks_gauges(const game_state *game);

static bool battle_simulation_is_paused(const game_state *game)
{
    return game && game->mode == GAME_MODE_ENCOUNTER &&
           (game->manual_pause != 0 || game->focused == 0 ||
            game->atb_context == FANTASY_ATB_CONTEXT_SETTINGS);
}

void game_update(game_state *game)
{
    int roster_index;
    if (!game) return;
    if (battle_simulation_is_paused(game)) return;
    telemetry_begin_tick(game);
    game->tick++;
    for (roster_index = 0;
         roster_index < FANTASY_ROSTER_COUNT; ++roster_index) {
        fantasy_party_member *member = &game->party[roster_index];
        if (member->form >= 0 && member->form_ticks > 0u) {
            member->form_ticks--;
            if (member->form_ticks == 0u)
                (void)game_clear_form(game, member->roster_id);
        }
    }
    if (game->flash_ticks > 0) game->flash_ticks--;
    if (game->standard_attack_ticks > 0) {
        game->standard_attack_ticks--;
        if (game->standard_attack_ticks == 0)
            clear_standard_attack(game);
    }
    if (game->enemy_attack_ticks > 0) {
        game->enemy_attack_ticks--;
        if (game->enemy_attack_ticks == 0)
            clear_enemy_attack(game);
    }
    if (game->walk_ticks > 0u) {
        game->walk_ticks--;
        game->walk_phase++;
    }
    if (game->mode == GAME_MODE_EVENT && game->event_wait > 0) {
        game->event_wait--;
        if (game->event_wait == 0)
            (void)run_event_script(game);
    }
    if (game->mode == GAME_MODE_ENCOUNTER) update_battle(game);
    telemetry_capture_knockouts(game);
    telemetry_observe_progress(game);
}

game_event game_begin_encounter_id(game_state *game, int encounter_id)
{
    const fantasy_encounter_data *encounter;
    int cursor_enemy;
    int cursor_party;
    int cursor_spell;
    int cursor_unique;
    int cursor_input;
    int index;
    if (!game || game->mode != GAME_MODE_WORLD || !party_alive(game) ||
        encounter_id < 0 || encounter_id >= FANTASY_ENCOUNTER_COUNT)
        return GAME_EVENT_NONE;
    if (!active_party_contract_valid(game)) {
        set_message(game, "The active formation does not satisfy this scenario.");
        return GAME_EVENT_ERROR;
    }
    cursor_enemy = game->selected_enemy;
    cursor_party = game->selected_party;
    cursor_spell = game->selected_spell;
    cursor_unique = game->selected_unique;
    cursor_input = game->command_input;
    game->party_zone[game->active_party_group] = game->zone;
    game->party_x[game->active_party_group] = game->player_x;
    game->party_y[game->active_party_group] = game->player_y;
    game->party_vehicle[game->active_party_group] = game->vehicle_mode;
    game->party_position_mask |=
        UINT32_C(1) << (unsigned int)game->active_party_group;
    encounter = &FANTASY_ENCOUNTERS[encounter_id];
    game->mode = GAME_MODE_ENCOUNTER;
    clear_standard_attack(game);
    game->battle_round = 0;
    game->defend_mask = 0u;
    game->enemy_count = encounter->enemy_count;
    game->encounter_id = encounter_id;
    game->active_member = first_living_party(game);
    if (game->active_member < 0) {
        recover_party(game);
        return GAME_EVENT_ERROR;
    }
    game->boss_phase = encounter->boss != 0 ? 1 : 0;
    game->formation = encounter->formation;
    game->objective = encounter->objective;
    game->objective_value = encounter->objective_value;
    game->objective_target = encounter->objective_target;
    game->objective_progress = 0;
    game->escape_allowed = encounter->escape_allowed;
    {
        const fantasy_encounter_region_data *region =
            current_encounter_region(game);
        game->battle_terrain =
            region ? (int)region->terrain : FANTASY_ELEMENT_NONE;
    }
    game->last_command_index = -1;
    game->last_command_source_id = 0u;
    game->last_command_target_id = 0u;
    game->last_command_power = 0;
    game->last_command_element = FANTASY_ELEMENT_NONE;
    game->command_witness_mask = 0u;
    game->summon_used_mask = 0u;
    if (!battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT)) {
        game->selected_unique = 0;
        game->command_input = 0;
    }
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        clear_member_command_runtime(game, member);
        if (index < FANTASY_PARTY_COUNT) {
            int gear_slot;
            uint32_t immunities =
                game_member_status_immunities(member);
            fantasy_status immune_status;
            for (immune_status = FANTASY_STATUS_KO;
                 immune_status < FANTASY_STATUS_COUNT;
                 immune_status =
                     (fantasy_status)(immune_status + 1))
                if ((immunities &
                     FANTASY_STATUS_BIT(immune_status)) != 0u)
                    remove_status(
                        &member->statuses, member->status_ticks,
                        immune_status);
            for (gear_slot = 0;
                 gear_slot < FANTASY_LOADOUT_SLOT_COUNT; ++gear_slot) {
                const fantasy_gear_data *gear =
                    member_gear(member, gear_slot);
                if (gear && gear->auto_status > FANTASY_STATUS_NONE)
                    set_status(
                        &member->statuses, member->status_ticks,
                        gear->auto_status, 0u);
            }
        }
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        fantasy_enemy *enemy = &game->enemies[index];
        if (index < encounter->enemy_count) {
            int kind = encounter->enemies[index];
            int rank_bonus = game->quest_stage * 3;
            enemy->actor_id = allocate_actor_id(game);
            if (enemy->actor_id == 0u) {
                recover_party(game);
                return GAME_EVENT_ERROR;
            }
            enemy->kind = kind;
            enemy->max_hp = FANTASY_ENEMY_CATALOG[kind].hp + rank_bonus;
            enemy->hp = enemy->max_hp;
            enemy->phase = 0;
            clear_statuses(&enemy->statuses, enemy->status_ticks);
            enemy->part = encounter->boss != 0 ? index : 0;
            enemy->row = index % 2;
            enemy->speed = 36 + FANTASY_ENEMY_CATALOG[kind].ai_pattern * 3 +
                           kind % 5;
            game->bestiary_seen[(unsigned int)kind / 32u] |=
                UINT32_C(1) << ((unsigned int)kind % 32u);
        } else {
            *enemy = (fantasy_enemy){0};
        }
    }
    initialize_battle_runtime(game);
    if (battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT)) {
        int command_count =
            member_command_count(&game->party[game->active_member]);
        game->selected_enemy =
            cursor_enemy >= 0 && cursor_enemy < game->enemy_count ?
            cursor_enemy : first_living_enemy(game);
        game->selected_party =
            cursor_party >= 0 &&
            cursor_party < FANTASY_PARTY_COUNT &&
            game_party_member_participates(game, cursor_party) ?
            cursor_party : lowest_party_hp(game);
        game->selected_spell = cursor_spell;
        game->selected_unique =
            cursor_unique >= 0 && cursor_unique < command_count ?
            cursor_unique : 0;
        game->command_input =
            cursor_input >= 0 && cursor_input <= 3 ?
            cursor_input : 0;
    } else {
        game->selected_enemy = first_living_enemy(game);
        game->selected_party = lowest_party_hp(game);
    }
    select_default_spell(game);
    game->selected_summon =
        game->active_member >= 0 ?
        game->party[game->active_member].equipped_summon : -1;
    game->flash_ticks = game->accessibility_mode == 2 ? 0 : 8;
    telemetry_increment(&game->telemetry.encounters_started);
    telemetry_sample_build(game);
    (void)snprintf(game->message, sizeof game->message,
                   "Time gauges are filling; ready allies enter the command queue.");
    return GAME_EVENT_ENCOUNTER;
}

game_event game_begin_encounter(game_state *game)
{
    const fantasy_encounter_region_data *region;
    int candidates[FANTASY_ENCOUNTER_COUNT];
    int count = 0;
    int index;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    region = current_encounter_region(game);
    if (region) {
        for (index = 0; index < region->encounter_count; ++index)
            candidates[count++] = region->encounters[index];
    }
    if (count > 0) {
        index = candidates[next_random(game) % (uint32_t)count];
        return game_begin_encounter_id(game, index);
    }
    for (index = 0; index < FANTASY_ENCOUNTER_COUNT; ++index) {
        const fantasy_encounter_data *encounter = &FANTASY_ENCOUNTERS[index];
        if (encounter->zone == game->zone && encounter->boss == 0)
            candidates[count++] = index;
    }
    if (count == 0) return GAME_EVENT_NONE;
    index = candidates[next_random(game) % (uint32_t)count];
    return game_begin_encounter_id(game, index);
}

static bool ready_queue_contains(const game_state *game, int actor)
{
    int index;
    for (index = 0; index < game->ready_count; ++index)
        if (game->ready_queue[index] == actor) return true;
    return false;
}

static void ready_queue_remove(game_state *game, int actor)
{
    int index;
    for (index = 0; index < game->ready_count; ++index) {
        int tail;
        if (game->ready_queue[index] != actor) continue;
        for (tail = index; tail + 1 < game->ready_count; ++tail)
            game->ready_queue[tail] = game->ready_queue[tail + 1];
        game->ready_count--;
        game->ready_queue[game->ready_count] = -1;
        return;
    }
}

static void select_ready_front(game_state *game)
{
    int previous;
    int actor;
    if (!game || game->ready_count < 1) {
        if (game) game->atb_context = FANTASY_ATB_CONTEXT_NONE;
        return;
    }
    actor = game->ready_queue[0];
    previous = game->active_member;
    if (previous >= 0 && previous < FANTASY_PARTY_COUNT &&
        previous != actor &&
        game->party_atb[previous].phase == FANTASY_ATB_SELECTING)
        game->party_atb[previous].phase = FANTASY_ATB_READY;
    game->active_member = actor;
    game->party_atb[actor].phase = FANTASY_ATB_SELECTING;
    game->party_atb[actor].phase_ticks = 0u;
    game->atb_context = FANTASY_ATB_CONTEXT_COMMAND_ROOT;
    game->input_turn_armed = 0;
    game->input_command_cursor =
        battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT) ?
        remembered_command(&game->party[actor]) :
        FANTASY_COMMAND_ATTACK;
    if (battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT)) {
        int command_count =
            member_command_count(&game->party[actor]);
        if (game->selected_unique < 0 ||
            game->selected_unique >= command_count)
            game->selected_unique = 0;
    } else {
        game->selected_unique = 0;
        game->command_input = 0;
    }
    game->selected_summon = game->party[actor].equipped_summon;
    select_default_spell(game);
}

static void party_becomes_ready(game_state *game, int actor)
{
    if (!game_party_member_participates(game, actor)) return;
    if (!ready_queue_contains(game, actor) &&
        game->ready_count < FANTASY_PARTY_COUNT)
        game->ready_queue[game->ready_count++] = actor;
    game->party_atb[actor].phase = FANTASY_ATB_READY;
    game->party_atb[actor].phase_ticks = 0u;
    if (!game->battle_action.active &&
        (game->ready_count == 1 ||
         game->active_member < 0 ||
         game->active_member >= FANTASY_PARTY_COUNT ||
         game->party_atb[game->active_member].phase !=
             FANTASY_ATB_SELECTING))
        select_ready_front(game);
    (void)snprintf(game->message, sizeof game->message,
                   "%s is ready; choose a command.",
                   game_active_party_name(game, actor));
}

game_event game_cycle_ready_actor(game_state *game, int direction)
{
    int previous;
    int next;
    int index;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->ready_count < 1 || game->battle_action.active)
        return GAME_EVENT_NONE;
    previous = game->ready_queue[0];
    if (game->ready_count > 1) {
        if (direction < 0) {
            next = game->ready_queue[game->ready_count - 1];
            for (index = game->ready_count - 1; index > 0; --index)
                game->ready_queue[index] = game->ready_queue[index - 1];
            game->ready_queue[0] = next;
        } else {
            next = game->ready_queue[0];
            for (index = 0; index + 1 < game->ready_count; ++index)
                game->ready_queue[index] = game->ready_queue[index + 1];
            game->ready_queue[game->ready_count - 1] = next;
        }
    }
    if (game->party_atb[previous].phase == FANTASY_ATB_SELECTING)
        game->party_atb[previous].phase = FANTASY_ATB_READY;
    select_ready_front(game);
    (void)snprintf(game->message, sizeof game->message,
                   "Ready focus: %s (%d queued).",
                   game_active_party_name(game, game->active_member),
                   game->ready_count);
    return GAME_EVENT_CONFIRM;
}

game_event game_toggle_atb_mode(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    game->atb_mode = game->atb_mode == FANTASY_ATB_ACTIVE ?
                     FANTASY_ATB_WAIT : FANTASY_ATB_ACTIVE;
    (void)snprintf(game->message, sizeof game->message,
                   "Time mode: %s.",
                   game->atb_mode == FANTASY_ATB_ACTIVE ? "ACTIVE" : "WAIT");
    return GAME_EVENT_CONFIRM;
}

game_event game_adjust_battle_speed(game_state *game, int direction)
{
    if (!game || direction == 0) return GAME_EVENT_NONE;
    game->battle_speed += direction < 0 ? -1 : 1;
    if (game->battle_speed < 0) game->battle_speed = 0;
    if (game->battle_speed >= FANTASY_BATTLE_SPEED_COUNT)
        game->battle_speed = FANTASY_BATTLE_SPEED_COUNT - 1;
    (void)snprintf(game->message, sizeof game->message,
                   "Battle speed: %s.",
                   BATTLE_SPEED_NAMES[game->battle_speed]);
    return GAME_EVENT_CONFIRM;
}

game_event game_adjust_message_speed(game_state *game, int direction)
{
    if (!game || direction == 0) return GAME_EVENT_NONE;
    game->message_speed += direction < 0 ? -1 : 1;
    if (game->message_speed < 0) game->message_speed = 0;
    if (game->message_speed > 4) game->message_speed = 4;
    (void)snprintf(game->message, sizeof game->message,
                   "Message speed: %d/4.", game->message_speed);
    return GAME_EVENT_CONFIRM;
}

game_event game_toggle_battle_pause(game_state *game)
{
    if (!game || game->mode != GAME_MODE_ENCOUNTER)
        return GAME_EVENT_NONE;
    game->manual_pause = game->manual_pause == 0 ? 1 : 0;
    if (game->manual_pause == 0 &&
        (game->atb_context == FANTASY_ATB_CONTEXT_MANUAL_PAUSE ||
         game->atb_context == FANTASY_ATB_CONTEXT_FOCUS_LOST)) {
        game->atb_context =
            action_locks_gauges(game) ?
            FANTASY_ATB_CONTEXT_EXECUTION_LOCK :
            (game->ready_count > 0 ?
             FANTASY_ATB_CONTEXT_COMMAND_ROOT :
             FANTASY_ATB_CONTEXT_NONE);
    }
    set_message(game, game->manual_pause != 0 ?
                "Battle paused; press P to resume." :
                "Battle resumed on the deterministic clock.");
    return GAME_EVENT_CONFIRM;
}

void game_set_focus(game_state *game, bool focused)
{
    if (!game) return;
    game->focused = focused ? 1 : 0;
    if (!focused && game->mode == GAME_MODE_ENCOUNTER) {
        set_message(game, "Focus lost; battle simulation paused.");
    } else if (focused && game->mode == GAME_MODE_ENCOUNTER) {
        if (game->atb_context == FANTASY_ATB_CONTEXT_FOCUS_LOST ||
            (game->manual_pause == 0 &&
             game->atb_context ==
                 FANTASY_ATB_CONTEXT_MANUAL_PAUSE)) {
            game->atb_context =
                action_locks_gauges(game) ?
                FANTASY_ATB_CONTEXT_EXECUTION_LOCK :
                (game->ready_count > 0 ?
                 FANTASY_ATB_CONTEXT_COMMAND_ROOT :
                 FANTASY_ATB_CONTEXT_NONE);
        }
        set_message(game, "Focus restored; battle simulation ready.");
    }
}

game_event game_take_pending_event(game_state *game)
{
    game_event event;
    if (!game) return GAME_EVENT_NONE;
    event = game->pending_event;
    game->pending_event = GAME_EVENT_NONE;
    return event;
}

int game_audio_cue_for_event(const game_state *game, game_event event)
{
    if (event == GAME_EVENT_MAGIC && game) {
        if (game->battle_action.active &&
            game->battle_action.side == FANTASY_ACTOR_PARTY &&
            game->battle_action.command == FANTASY_COMMAND_SKILL)
            return game_spell_audio(game->battle_action.spell);
        if (game->mode != GAME_MODE_ENCOUNTER)
            return game_spell_audio(game->menu_spell);
    }
    switch (event) {
    case GAME_EVENT_CONFIRM: return GAME_AUDIO_CONFIRM;
    case GAME_EVENT_ENCOUNTER: return GAME_AUDIO_ENCOUNTER;
    case GAME_EVENT_SAVE: return GAME_AUDIO_SAVE;
    case GAME_EVENT_PURCHASE: return GAME_AUDIO_PURCHASE;
    case GAME_EVENT_QUEST: return GAME_AUDIO_QUEST;
    case GAME_EVENT_REST: return GAME_AUDIO_REST;
    case GAME_EVENT_EQUIP: return GAME_AUDIO_EQUIP;
    case GAME_EVENT_MENU: return GAME_AUDIO_MENU;
    case GAME_EVENT_ERROR: return GAME_AUDIO_ERROR;
    case GAME_EVENT_ATTACK: return GAME_AUDIO_ATTACK;
    case GAME_EVENT_MAGIC: return GAME_AUDIO_MAGIC;
    case GAME_EVENT_ITEM: return GAME_AUDIO_ITEM;
    case GAME_EVENT_DEFEND: return GAME_AUDIO_DEFEND;
    case GAME_EVENT_ROW: return GAME_AUDIO_ROW;
    case GAME_EVENT_VICTORY: return GAME_AUDIO_VICTORY;
    case GAME_EVENT_DEFEAT: return GAME_AUDIO_DEFEAT;
    case GAME_EVENT_CINEMATIC_START: return GAME_AUDIO_VICTORY;
    case GAME_EVENT_CINEMATIC_COMPLETE: return GAME_AUDIO_QUEST;
    default: return -1;
    }
}

int game_take_event_audio_cue(game_state *game)
{
    int cue;
    if (!game) return -1;
    cue = game->event_audio_cue;
    game->event_audio_cue = -1;
    return cue;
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
         game->mode != GAME_MODE_CHRONICLE &&
         game->mode != GAME_MODE_EVENT))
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
        GAME_MODE_CHRONICLE :
        (!replay && game->event_script >= 0 ?
         GAME_MODE_EVENT : GAME_MODE_WORLD);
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

static bool apply_cinematic_postcondition(game_state *game, int index)
{
    const fantasy_cinematic_data *cinematic = game_cinematic_at(index);
    uint32_t bit = cinematic_bit(index);
    if (!game || !cinematic || bit == 0u ||
        (game->world_flags & cinematic->requires_world_flags) !=
            cinematic->requires_world_flags)
        return false;
    if ((game->cinematic_seen & bit) == 0u) {
        game->world_flags |= cinematic->completion_world_flags;
        game->event_flags |= cinematic->completion_world_flags;
        game->quest_stage = maximum_int(
            game->quest_stage, cinematic->completion_quest_stage);
        game->cinematic_seen |= bit;
        telemetry_increment(&game->telemetry.cinematics_completed);
    }
    return true;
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
    if (!replay && !apply_cinematic_postcondition(
            game, game->cinematic_id))
        return GAME_EVENT_ERROR;
    game->mode =
        replay && return_mode == GAME_MODE_CHRONICLE ?
        GAME_MODE_CHRONICLE :
        (!replay && return_mode == GAME_MODE_EVENT ?
         GAME_MODE_EVENT : GAME_MODE_WORLD);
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
    const fantasy_encounter_region_data *region;
    fantasy_encounter_policy vehicle_policy = FANTASY_ENCOUNTERS_NORMAL;
    uint32_t encounter_hooks = 0u;
    uint32_t effective_target;
    int movement_steps = 1;
    int moved = 0;
    int vehicle;
    int party_index;
    int movement;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_CHRONICLE)
        return move_chronicle(game, dx, dy);
    if (game->mode == GAME_MODE_PROTECTED_LEDGER)
        return game_move_protected_ledger(game, dx, dy);
    if (game->mode == GAME_MODE_FORMATION)
        return dx != 0 ?
               game_formation_select_slot(game, dx) :
               game_formation_move(game, dy);
    if (game->mode == GAME_MODE_MENU)
        return dx != 0 ?
               game_menu_action(game, dx) :
               game_menu_move_slot(game, dy);
    if (game->mode == GAME_MODE_CHOICE) {
        const fantasy_event_data *event = active_script_event(game);
        if (!event || game->event_pc < 0 ||
            game->event_pc >= event->script_count)
            return GAME_EVENT_ERROR;
        game->event_choice = game->event_choice == 0 ? 1 : 0;
        set_message(
            game,
            FANTASY_EVENT_INSTRUCTIONS[
                event->script_start + game->event_pc].text);
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    face_movement(game, dx, dy);
    vehicle = game->vehicle_mode - 1;
    if (vehicle >= 0 && vehicle < FANTASY_VEHICLE_COUNT) {
        const fantasy_vehicle_data *data = &FANTASY_VEHICLES[vehicle];
        uint32_t world_bit =
            UINT32_C(1) << (unsigned int)game->world_state;
        if ((game->vehicle_unlocked &
             (UINT32_C(1) << (unsigned int)vehicle)) == 0u ||
            (data->world_mask & world_bit) == 0u) {
            set_message(game, "The active vehicle is unavailable in this world.");
            return GAME_EVENT_ERROR;
        }
        movement_steps = data->speed;
        vehicle_policy = data->encounters;
    }
    for (movement = 0; movement < movement_steps; ++movement) {
        int next_x = game->player_x + dx;
        int next_y = game->player_y + dy;
        if (!tile_walkable(game, next_x, next_y)) break;
        game->player_x = next_x;
        game->player_y = next_y;
        if (game->steps < UINT32_MAX) game->steps++;
        if (game->encounter_meter < UINT16_MAX)
            game->encounter_meter++;
        moved++;
    }
    if (moved == 0) {
        uint32_t terrain = tile_terrain(
            game_zone_tile(game, game->player_x + dx, game->player_y + dy));
        set_message(
            game,
            terrain == FANTASY_TERRAIN_SHALLOW ||
            terrain == FANTASY_TERRAIN_DEEP ?
            "This water route needs a compatible boarded vessel." :
            (terrain == FANTASY_TERRAIN_MOUNTAIN ?
             "Only a ridge-capable mount or aircraft can cross here." :
             "The party cannot cross that terrain."));
        return GAME_EVENT_ERROR;
    }
    game->walk_ticks = 12u;
    game->party_zone[game->active_party_group] = game->zone;
    game->party_x[game->active_party_group] = game->player_x;
    game->party_y[game->active_party_group] = game->player_y;
    game->party_vehicle[game->active_party_group] = game->vehicle_mode;
    game->party_position_mask |=
        UINT32_C(1) << (unsigned int)game->active_party_group;
    if (event_at_or_near(game) >= 0)
        set_message(game, "An event is nearby. Press Enter to interact.");
    else
        (void)snprintf(game->message, sizeof game->message,
                       "%s // %s route // step %u", game_zone_name(game),
                       game_zone_kind(game),
                       game->steps);
    for (party_index = 0;
         party_index < FANTASY_PARTY_COUNT; ++party_index)
        encounter_hooks |=
            game_member_gear_hooks(&game->party[party_index]);
    if ((encounter_hooks & FANTASY_GEAR_HOOK_ENCOUNTER_NONE) != 0u)
        return GAME_EVENT_CONFIRM;
    if (vehicle_policy == FANTASY_ENCOUNTERS_NONE)
        return GAME_EVENT_CONFIRM;
    region = current_encounter_region(game);
    if (!region || game->encounter_region !=
            zone_variant_data(game)->encounter_region) {
        reset_encounter_cadence(game);
        region = current_encounter_region(game);
    }
    if (!region ||
        (region->terrain_mask &
         tile_terrain(game_zone_tile(
             game, game->player_x, game->player_y))) == 0u)
        return GAME_EVENT_CONFIRM;
    effective_target = game->encounter_target;
    if ((encounter_hooks & FANTASY_GEAR_HOOK_ENCOUNTER_HALF) != 0u ||
        vehicle_policy == FANTASY_ENCOUNTERS_HALF)
        effective_target *= UINT32_C(2);
    if (effective_target > 0u &&
        (uint32_t)game->encounter_meter >= effective_target) {
        game_event result;
        reset_encounter_cadence(game);
        result = game_begin_encounter(game);
        if (result != GAME_EVENT_NONE) return result;
    }
    return GAME_EVENT_CONFIRM;
}

game_event game_cycle_target(game_state *game, int direction)
{
    int offset;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT ||
        game->party_atb[game->active_member].phase !=
            FANTASY_ATB_SELECTING)
        return GAME_EVENT_NONE;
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
    for (offset = 1; offset <= FANTASY_PARTY_COUNT; ++offset) {
        int index = game->selected_party +
                    (direction < 0 ? -offset : offset);
        while (index < 0) index += FANTASY_PARTY_COUNT;
        index %= FANTASY_PARTY_COUNT;
        if (game_party_member_participates(game, index)) {
            game->selected_party = index;
            break;
        }
    }
    game->input_turn_armed = 0;
    game->atb_context = FANTASY_ATB_CONTEXT_TARGET_SELECT;
    (void)snprintf(game->message, sizeof game->message,
                   "Targets: %s / %s.",
                   game_enemy_name(game->enemies[game->selected_enemy].kind),
                   game_active_party_name(game, game->selected_party));
    return GAME_EVENT_CONFIRM;
}

game_event game_cycle_spell(game_state *game, int direction)
{
    const fantasy_party_member *member;
    int offset;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT ||
        game->party_atb[game->active_member].phase !=
            FANTASY_ATB_SELECTING)
        return GAME_EVENT_NONE;
    member = &game->party[game->active_member];
    for (offset = 1; offset <= FANTASY_SPELL_COUNT; ++offset) {
        int spell = game->selected_spell + (direction < 0 ? -offset : offset);
        while (spell < 0) spell += FANTASY_SPELL_COUNT;
        spell %= FANTASY_SPELL_COUNT;
        if (member_spell_available(member, spell)) {
            game->selected_spell = spell;
            break;
        }
    }
    game->input_turn_armed = 0;
    game->atb_context = FANTASY_ATB_CONTEXT_ABILITY_LIST;
    (void)snprintf(game->message, sizeof game->message,
                   "%s prepares %s.",
                   game_active_party_name(game, game->active_member),
                   game_spell_name(game->selected_spell));
    return GAME_EVENT_CONFIRM;
}

game_event game_cycle_summon(game_state *game, int direction)
{
    const fantasy_party_member *member;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT ||
        game->party_atb[game->active_member].phase !=
            FANTASY_ATB_SELECTING ||
        direction == 0)
        return GAME_EVENT_NONE;
    member = &game->party[game->active_member];
    game->selected_summon = member->equipped_summon;
    game->input_turn_armed = 0;
    game->atb_context = FANTASY_ATB_CONTEXT_ABILITY_LIST;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s is %s for this battle.",
        game_summon_name(game->selected_summon),
        member->equipped_summon >= 0 ? "equipped" : "not equipped");
    return member->equipped_summon >= 0 ?
           GAME_EVENT_CONFIRM : GAME_EVENT_ERROR;
}

game_event game_cycle_unique_command(game_state *game, int direction)
{
    const fantasy_party_member *member;
    int count;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT ||
        game->party_atb[game->active_member].phase !=
            FANTASY_ATB_SELECTING ||
        direction == 0)
        return GAME_EVENT_NONE;
    member = &game->party[game->active_member];
    count = member_command_count(member);
    if (count < 1) return GAME_EVENT_ERROR;
    game->selected_unique += direction < 0 ? -1 : 1;
    if (game->selected_unique < 0) game->selected_unique = count - 1;
    game->selected_unique %= count;
    game->input_turn_armed = 0;
    game->atb_context = FANTASY_ATB_CONTEXT_ABILITY_LIST;
    (void)snprintf(game->message, sizeof game->message,
                   "%s selects %s.",
                   game_active_party_name(game, game->active_member),
                   game_unique_command_name(game, game->active_member));
    return GAME_EVENT_CONFIRM;
}

game_event game_set_command_input(game_state *game, int input)
{
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        input < 0 || input > 3)
        return GAME_EVENT_NONE;
    game->command_input = input;
    game->input_turn_armed = 0;
    (void)snprintf(game->message, sizeof game->message,
                   "Signature input %d is armed.", input + 1);
    return GAME_EVENT_CONFIRM;
}

const char *game_command_name(fantasy_command command)
{
    static const char *const names[FANTASY_COMMAND_COUNT] = {
        "ATTACK", "MAGIC", "ITEM", "DEFEND",
        "ROW", "SCAN", "KIT", "SUMMON"
    };

    return command >= FANTASY_COMMAND_ATTACK &&
           command < FANTASY_COMMAND_COUNT ?
           names[(int)command] : "COMMAND";
}

game_event game_select_input_command(game_state *game, int direction)
{
    if (!game || game->mode != GAME_MODE_ENCOUNTER || direction == 0)
        return GAME_EVENT_NONE;
    game->input_command_cursor += direction < 0 ? -1 : 1;
    if (game->input_command_cursor < FANTASY_COMMAND_ATTACK)
        game->input_command_cursor = FANTASY_COMMAND_COUNT - 1;
    game->input_command_cursor %= FANTASY_COMMAND_COUNT;
    game->input_turn_armed = 0;
    game->atb_context = FANTASY_ATB_CONTEXT_COMMAND_ROOT;
    (void)snprintf(
        game->message, sizeof game->message,
        "Controller command: %s (%d/%d).",
        game_command_name(
            (fantasy_command)game->input_command_cursor),
        game->input_command_cursor + 1, FANTASY_COMMAND_COUNT);
    return GAME_EVENT_CONFIRM;
}

void game_set_prompt_device(game_state *game, game_prompt_device device)
{
    if (game != NULL &&
        (device == GAME_PROMPT_KEYBOARD ||
         device == GAME_PROMPT_CONTROLLER))
        game->prompt_device = device;
}

const char *game_system_menu_name(int index)
{
    static const char *const names[GAME_SYSTEM_MENU_COUNT] = {
        "RESUME", "SAVE", "LOAD", "PROTECTED LEDGER",
        "ACCESSIBILITY", "BATTLE SETTINGS", "QUIT"
    };

    return index >= 0 && index < GAME_SYSTEM_MENU_COUNT ?
           names[index] : "SYSTEM";
}

game_event game_open_system_menu(game_state *game)
{
    if (game == NULL || game->mode != GAME_MODE_WORLD)
        return GAME_EVENT_NONE;
    game->input_system_open = GAME_INPUT_OVERLAY_SYSTEM;
    game->input_system_cursor = 0;
    set_message(game, "System menu opened.");
    return GAME_EVENT_MENU;
}

game_event game_close_system_menu(game_state *game)
{
    if (game == NULL ||
        game->input_system_open != GAME_INPUT_OVERLAY_SYSTEM)
        return GAME_EVENT_NONE;
    game->input_system_open = GAME_INPUT_OVERLAY_NONE;
    game->input_system_cursor = 0;
    set_message(game, "System menu closed.");
    return GAME_EVENT_MENU;
}

game_event game_move_system_menu(game_state *game, int direction)
{
    if (game == NULL ||
        game->input_system_open != GAME_INPUT_OVERLAY_SYSTEM ||
        direction == 0)
        return GAME_EVENT_NONE;
    game->input_system_cursor += direction < 0 ? -1 : 1;
    if (game->input_system_cursor < 0)
        game->input_system_cursor = GAME_SYSTEM_MENU_COUNT - 1;
    game->input_system_cursor %= GAME_SYSTEM_MENU_COUNT;
    (void)snprintf(
        game->message, sizeof game->message, "System: %s.",
        game_system_menu_name(game->input_system_cursor));
    return GAME_EVENT_CONFIRM;
}

void game_battle_setting_label(
    const game_state *game, int index, char *text, size_t text_size)
{
    const char *value = "OFF";
    const char *name = "SETTING";
    uint32_t bit = 0u;
    if (!text || text_size == 0u) return;
    if (!game || index < 0 || index >= GAME_BATTLE_SETTING_COUNT) {
        (void)snprintf(text, text_size, "BATTLE SETTING");
        return;
    }
    if (index == FANTASY_BATTLE_SETTING_TIME_MODE) {
        (void)snprintf(
            text, text_size, "TIME MODE: %s",
            game->atb_mode == FANTASY_ATB_ACTIVE ? "ACTIVE" : "WAIT");
        return;
    }
    if (index == FANTASY_BATTLE_SETTING_PAUSE_ON_READY) {
        name = "PAUSE ON READY";
        bit = FANTASY_BATTLE_SETTING_PAUSE_ON_READY_BIT;
    } else if (index == FANTASY_BATTLE_SETTING_COMMAND_MEMORY) {
        name = "COMMAND MEMORY";
        bit = FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT;
    } else if (index == FANTASY_BATTLE_SETTING_CURSOR_MEMORY) {
        name = "CURSOR MEMORY";
        bit = FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT;
    } else if (index == FANTASY_BATTLE_SETTING_TURN_CONFIRMATION) {
        name = "TURN CONFIRM";
        bit = FANTASY_BATTLE_SETTING_TURN_CONFIRMATION_BIT;
    }
    if ((game->battle_settings & bit) != 0u) value = "ON";
    (void)snprintf(text, text_size, "%s: %s", name, value);
}

game_event game_open_battle_settings(game_state *game)
{
    if (!game ||
        (game->mode != GAME_MODE_WORLD &&
         game->mode != GAME_MODE_ENCOUNTER) ||
        game->input_system_open != GAME_INPUT_OVERLAY_NONE)
        return GAME_EVENT_NONE;
    game->input_system_open = GAME_INPUT_OVERLAY_BATTLE_SETTINGS;
    game->input_system_cursor = 0;
    game->input_turn_armed = 0;
    if (game->mode == GAME_MODE_ENCOUNTER) {
        game->input_settings_context = (int)game->atb_context;
        game->atb_context = FANTASY_ATB_CONTEXT_SETTINGS;
    } else {
        game->input_settings_context = FANTASY_ATB_CONTEXT_NONE;
    }
    set_message(
        game,
        "Battle settings opened; simulation is paused while configuring.");
    return GAME_EVENT_MENU;
}

game_event game_close_battle_settings(game_state *game)
{
    fantasy_atb_context restored_context;
    if (!game ||
        game->input_system_open !=
            GAME_INPUT_OVERLAY_BATTLE_SETTINGS)
        return GAME_EVENT_NONE;
    restored_context =
        game->input_settings_context >= FANTASY_ATB_CONTEXT_NONE &&
        game->input_settings_context < FANTASY_ATB_CONTEXT_SETTINGS ?
        (fantasy_atb_context)game->input_settings_context :
        FANTASY_ATB_CONTEXT_NONE;
    game->input_system_open = GAME_INPUT_OVERLAY_NONE;
    game->input_system_cursor = 0;
    game->input_settings_context = FANTASY_ATB_CONTEXT_NONE;
    game->input_turn_armed = 0;
    if (game->mode == GAME_MODE_ENCOUNTER)
        game->atb_context = restored_context;
    set_message(
        game,
        game->mode == GAME_MODE_ENCOUNTER ?
        "Battle settings closed; command context restored." :
        "Battle settings closed.");
    return GAME_EVENT_MENU;
}

game_event game_move_battle_settings(game_state *game, int direction)
{
    char label[48];
    if (!game ||
        game->input_system_open !=
            GAME_INPUT_OVERLAY_BATTLE_SETTINGS ||
        direction == 0)
        return GAME_EVENT_NONE;
    game->input_system_cursor += direction < 0 ? -1 : 1;
    if (game->input_system_cursor < 0)
        game->input_system_cursor = GAME_BATTLE_SETTING_COUNT - 1;
    game->input_system_cursor %= GAME_BATTLE_SETTING_COUNT;
    game_battle_setting_label(
        game, game->input_system_cursor, label, sizeof label);
    (void)snprintf(
        game->message, sizeof game->message, "Battle settings: %s.",
        label);
    return GAME_EVENT_CONFIRM;
}

game_event game_adjust_battle_setting(game_state *game, int direction)
{
    uint32_t bit = 0u;
    char label[48];
    int index;
    if (!game ||
        game->input_system_open !=
            GAME_INPUT_OVERLAY_BATTLE_SETTINGS ||
        direction == 0)
        return GAME_EVENT_NONE;
    index = game->input_system_cursor;
    if (index == FANTASY_BATTLE_SETTING_TIME_MODE) {
        (void)game_toggle_atb_mode(game);
    } else {
        if (index == FANTASY_BATTLE_SETTING_PAUSE_ON_READY)
            bit = FANTASY_BATTLE_SETTING_PAUSE_ON_READY_BIT;
        else if (index == FANTASY_BATTLE_SETTING_COMMAND_MEMORY)
            bit = FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT;
        else if (index == FANTASY_BATTLE_SETTING_CURSOR_MEMORY)
            bit = FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT;
        else if (index == FANTASY_BATTLE_SETTING_TURN_CONFIRMATION)
            bit = FANTASY_BATTLE_SETTING_TURN_CONFIRMATION_BIT;
        else
            return GAME_EVENT_ERROR;
        game->battle_settings ^= bit;
        if (bit == FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT) {
            int roster;
            if ((game->battle_settings & bit) == 0u) {
                for (roster = 0;
                     roster < FANTASY_ROSTER_COUNT; ++roster)
                    game->party[roster].command_state &=
                        ~FANTASY_COMMAND_MEMORY_MASK;
                game->input_command_cursor =
                    FANTASY_COMMAND_ATTACK;
            } else if (game->mode == GAME_MODE_ENCOUNTER &&
                       game->active_member >= 0 &&
                       game->active_member < FANTASY_PARTY_COUNT) {
                remember_command(
                    game, &game->party[game->active_member],
                    (fantasy_command)game->input_command_cursor);
            }
        }
        if (bit == FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT &&
            (game->battle_settings & bit) == 0u) {
            game->selected_unique = 0;
            game->command_input = 0;
        }
        if (bit ==
            FANTASY_BATTLE_SETTING_TURN_CONFIRMATION_BIT)
            game->input_turn_armed = 0;
    }
    game_battle_setting_label(game, index, label, sizeof label);
    (void)snprintf(
        game->message, sizeof game->message, "Battle settings: %s.",
        label);
    return GAME_EVENT_CONFIRM;
}

game_event game_open_protected_ledger(game_state *game)
{
    if (!game || game->mode != GAME_MODE_WORLD)
        return GAME_EVENT_NONE;
    game->input_system_open = GAME_INPUT_OVERLAY_NONE;
    game->input_system_cursor = 0;
    game->mode = GAME_MODE_PROTECTED_LEDGER;
    game->menu_index = 0;
    game->menu_slot = 0;
    set_message(
        game,
        "Protected ledger opened; left/right change records.");
    return GAME_EVENT_MENU;
}

game_event game_move_protected_ledger(game_state *game, int dx, int dy)
{
    fantasy_protected_record_kind kind;
    int count;
    if (!game || game->mode != GAME_MODE_PROTECTED_LEDGER ||
        (dx == 0 && dy == 0))
        return GAME_EVENT_NONE;
    if (dx != 0) {
        game->menu_index += dx < 0 ? -1 : 1;
        if (game->menu_index < 0)
            game->menu_index = FANTASY_PROTECTED_RECORD_KIND_COUNT - 1;
        game->menu_index %= FANTASY_PROTECTED_RECORD_KIND_COUNT;
        game->menu_slot = 0;
    }
    kind = (fantasy_protected_record_kind)game->menu_index;
    count = game_protected_record_count(kind);
    if (dy != 0 && count > 0) {
        game->menu_slot += dy < 0 ? -1 : 1;
        if (game->menu_slot < 0) game->menu_slot = count - 1;
        game->menu_slot %= count;
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "Protected ledger: %s.",
        game_protected_record_owned(game, kind, game->menu_slot) ?
        game_protected_record_name(kind, game->menu_slot) :
        "undiscovered record");
    return GAME_EVENT_CONFIRM;
}

static game_event use_item(game_state *game, fantasy_actor_ref source,
                           uint32_t target_actor_id,
                           fantasy_resolution *resolution)
{
    int target = party_index_for_actor_id(game, target_actor_id);
    fantasy_party_member *member;
    fantasy_effect effect = {
        .target = {
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_ALLIED,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .allow_empty = false,
            .split_power = FANTASY_SPLIT_NONE,
            .selected_actor_id = target_actor_id
        },
        .chance = UINT16_MAX
    };
    if (target < 0 || target >= FANTASY_PARTY_COUNT)
        target = lowest_party_hp(game);
    if (target < 0) return GAME_EVENT_NONE;
    member = &game->party[target];
    if (member->hp <= 0 && game->inventory[FANTASY_ITEM_PHOENIX] > 0) {
        game->inventory[FANTASY_ITEM_PHOENIX]--;
        effect.kind = FANTASY_EFFECT_REVIVE;
        effect.target.mode = FANTASY_TARGET_DEAD_ALLY;
        effect.target.include_ko = true;
        effect.target.selected_actor_id = member->actor_id;
        effect.power = 33;
        apply_effect(game, source, &effect, resolution);
        set_message(game, "A phoenix feather returns an ally to the formation.");
        return GAME_EVENT_CONFIRM;
    }
    if (member->hp < member->max_hp && game->inventory[FANTASY_ITEM_POTION] > 0) {
        game->inventory[FANTASY_ITEM_POTION]--;
        effect.kind = FANTASY_EFFECT_HEAL;
        effect.target.mode = FANTASY_TARGET_SINGLE_ALLY;
        effect.target.selected_actor_id = member->actor_id;
        effect.power = 40;
        apply_effect(game, source, &effect, resolution);
        (void)snprintf(game->message, sizeof game->message,
                       "A potion restores %s.",
                       game_active_party_name(game, target));
        return GAME_EVENT_CONFIRM;
    }
    if (member->mp < member->max_mp && game->inventory[FANTASY_ITEM_ETHER] > 0) {
        game->inventory[FANTASY_ITEM_ETHER]--;
        effect.kind = FANTASY_EFFECT_MODIFY_RESOURCE;
        effect.target.mode = FANTASY_TARGET_SINGLE_ALLY;
        effect.target.selected_actor_id = member->actor_id;
        effect.resource = 1;
        effect.amount = 18;
        apply_effect(game, source, &effect, resolution);
        (void)snprintf(game->message, sizeof game->message,
                       "An ether restores %s's MP.",
                       game_active_party_name(game, target));
        return GAME_EVENT_CONFIRM;
    }
    if (member->statuses != 0u &&
        game->inventory[FANTASY_ITEM_ANTIDOTE] > 0) {
        game->inventory[FANTASY_ITEM_ANTIDOTE]--;
        effect.kind = FANTASY_EFFECT_REMOVE_STATUS;
        effect.target.mode = FANTASY_TARGET_SINGLE_ALLY;
        effect.target.selected_actor_id = member->actor_id;
        effect.status = FANTASY_STATUS_NONE;
        apply_effect(game, source, &effect, resolution);
        set_message(game, "An antidote clears the selected condition.");
        return GAME_EVENT_CONFIRM;
    }
    set_message(game, "No carried item can help the selected ally.");
    return GAME_EVENT_ERROR;
}

static bool target_mode_is_allied(fantasy_target_mode mode)
{
    return mode == FANTASY_TARGET_SELF ||
           mode == FANTASY_TARGET_SINGLE_ALLY ||
           mode == FANTASY_TARGET_ALL_ALLIES ||
           mode == FANTASY_TARGET_DEAD_ALLY;
}

static fantasy_target_request spell_target_request(
    const fantasy_spell_data *spell,
    uint32_t target_enemy_id, uint32_t target_party_id)
{
    bool allied = spell && target_mode_is_allied(spell->target_mode);
    return (fantasy_target_request){
        .mode = spell ? spell->target_mode : FANTASY_TARGET_SELF,
        .selection = FANTASY_SELECTION_MANUAL,
        .side = spell &&
                spell->target_mode == FANTASY_TARGET_EVERYONE ?
                FANTASY_TARGET_SIDE_EITHER :
                (allied ? FANTASY_TARGET_SIDE_ALLIED :
                 FANTASY_TARGET_SIDE_OPPOSING),
        .row = FANTASY_TARGET_ROW_EITHER,
        .count = FANTASY_TARGET_CAPACITY,
        .include_ko =
            spell && spell->target_mode == FANTASY_TARGET_DEAD_ALLY,
        .allow_empty = false,
        .split_power =
            spell && spell->effect == FANTASY_EFFECT_DAMAGE &&
            (spell->target_mode == FANTASY_TARGET_ALL_ENEMIES ||
             spell->target_mode == FANTASY_TARGET_EVERYONE ||
             spell->target_mode == FANTASY_TARGET_ROW) ?
            FANTASY_SPLIT_SCALED_GROUP : FANTASY_SPLIT_NONE,
        .selected_actor_id =
            allied ? target_party_id : target_enemy_id
    };
}

static fantasy_target_request summon_target_request(
    const fantasy_summon_data *summon,
    uint32_t target_enemy_id, uint32_t target_party_id)
{
    bool allied = summon && target_mode_is_allied(summon->target_mode);
    return (fantasy_target_request){
        .mode = summon ? summon->target_mode : FANTASY_TARGET_SELF,
        .selection = FANTASY_SELECTION_MANUAL,
        .side = summon &&
                summon->target_mode == FANTASY_TARGET_EVERYONE ?
                FANTASY_TARGET_SIDE_EITHER :
                (allied ? FANTASY_TARGET_SIDE_ALLIED :
                 FANTASY_TARGET_SIDE_OPPOSING),
        .row = FANTASY_TARGET_ROW_EITHER,
        .count = FANTASY_TARGET_CAPACITY,
        .include_ko =
            summon && summon->target_mode == FANTASY_TARGET_DEAD_ALLY,
        .allow_empty = false,
        .split_power = FANTASY_SPLIT_NONE,
        .selected_actor_id =
            allied ? target_party_id : target_enemy_id
    };
}

static bool target_request_has_candidate(
    game_state *game, fantasy_actor_ref source,
    const fantasy_target_request *request)
{
    fantasy_target_set targets;
    uint32_t rng;
    bool valid;
    if (!game) return false;
    rng = game->rng;
    valid = game_resolve_targets(game, source, request, &targets);
    game->rng = rng;
    return valid && targets.count > 0;
}

static fantasy_effect spell_effect(
    const fantasy_spell_data *spell,
    uint32_t target_enemy_id, uint32_t target_party_id)
{
    if (!spell) return (fantasy_effect){0};
    return (fantasy_effect){
        .kind = spell->effect,
        .target = spell_target_request(
            spell, target_enemy_id, target_party_id),
        .power = spell->power,
        .elements = spell->element == FANTASY_ELEMENT_NONE ? 0u :
                    FANTASY_ELEMENT_BIT(spell->element),
        .status = spell->status,
        .chance = spell->chance,
        .duration_ticks = spell->duration,
        .resource = spell->effect == FANTASY_EFFECT_MODIFY_RESOURCE ? 1 : 0,
        .amount = spell->effect == FANTASY_EFFECT_MODIFY_RESOURCE ?
                  spell->power : 0,
        .flags =
            ((spell->flags & FANTASY_SPELL_FLAG_PHYSICAL) != 0u ?
             FANTASY_EFFECT_FLAG_PHYSICAL : 0u) |
            ((spell->flags & FANTASY_SPELL_FLAG_MAGICAL) != 0u ?
             FANTASY_EFFECT_FLAG_MAGICAL : 0u) |
            ((spell->flags & FANTASY_SPELL_FLAG_REFLECTABLE) == 0u ?
             FANTASY_EFFECT_FLAG_UNREFLECTABLE : 0u) |
            ((spell->flags & FANTASY_SPELL_FLAG_DRAIN) != 0u ?
             FANTASY_EFFECT_FLAG_DRAIN : 0u) |
            ((spell->flags & FANTASY_SPELL_FLAG_PERCENTAGE) != 0u ?
             FANTASY_EFFECT_FLAG_PERCENTAGE : 0u)
    };
}

static game_event cast_selected_spell(game_state *game, int actor_index,
                                      const fantasy_battle_action *action,
                                      fantasy_resolution *resolution)
{
    fantasy_party_member *actor = &game->party[actor_index];
    const fantasy_spell_data *spell;
    int spell_index = action->spell;
    int cost;
    fantasy_actor_ref source = {
        FANTASY_ACTOR_PARTY, actor->actor_id
    };
    fantasy_effect effect;
    if (spell_index < 0 || spell_index >= FANTASY_SPELL_COUNT)
        return GAME_EVENT_ERROR;
    spell = &FANTASY_SPELLS[spell_index];
    cost = game_spell_cost(actor, spell_index);
    effect = spell_effect(
        spell, action->target_enemy_id, action->target_party_id);
    if (!member_spell_available(actor, spell_index) || actor->mp < cost) {
        set_message(game, "That spell is not learned or cannot be cast now.");
        return GAME_EVENT_ERROR;
    }
    actor->mp -= cost;
    if (has_status(actor->statuses, FANTASY_STATUS_SILENCE) &&
        (spell->flags & FANTASY_SPELL_FLAG_MAGICAL) != 0u) {
        set_message(
            game,
            "The committed spell cost is consumed, but silence breaks it.");
        return GAME_EVENT_ERROR;
    }
    if (spell->effect == FANTASY_EFFECT_HEAL)
        effect.power = saturating_add_int(
            effect.power,
            game_member_magic(actor) + actor->level * 3);
    apply_effect(game, source, &effect, resolution);
    (void)snprintf(game->message, sizeof game->message,
                   "%s resolves through the shared effect pipeline.",
                   spell->name);
    return GAME_EVENT_CONFIRM;
}

static bool selected_item_can_help(const game_state *game)
{
    int target = game->selected_party;
    const fantasy_party_member *member;
    if (target < 0 || target >= FANTASY_PARTY_COUNT)
        target = lowest_party_hp(game);
    if (target < 0) return false;
    member = &game->party[target];
    return (member->hp <= 0 &&
            game->inventory[FANTASY_ITEM_PHOENIX] > 0) ||
           (member->hp > 0 && member->hp < member->max_hp &&
            game->inventory[FANTASY_ITEM_POTION] > 0) ||
           (member->hp > 0 && member->mp < member->max_mp &&
            game->inventory[FANTASY_ITEM_ETHER] > 0) ||
           (member->hp > 0 && member->statuses != 0u &&
           game->inventory[FANTASY_ITEM_ANTIDOTE] > 0);
}

static uint32_t signature_effect_flags(
    const fantasy_signature_command_data *command)
{
    uint32_t flags = 0u;
    if ((command->flags & FANTASY_COMMAND_FLAG_PHYSICAL) != 0u)
        flags |= FANTASY_EFFECT_FLAG_PHYSICAL;
    if ((command->flags & FANTASY_COMMAND_FLAG_MAGICAL) != 0u)
        flags |= FANTASY_EFFECT_FLAG_MAGICAL;
    return flags;
}

static fantasy_target_request signature_target(
    const fantasy_signature_command_data *command,
    const fantasy_battle_action *action)
{
    fantasy_target_request target = {
        .mode = command->target_mode,
        .selection = FANTASY_SELECTION_MANUAL,
        .side = FANTASY_TARGET_SIDE_OPPOSING,
        .row = FANTASY_TARGET_ROW_EITHER,
        .count = FANTASY_TARGET_CAPACITY,
        .include_ko = command->target_mode == FANTASY_TARGET_DEAD_ALLY,
        .allow_empty = false,
        .split_power =
            (command->flags & FANTASY_COMMAND_FLAG_ALL) != 0u ?
            FANTASY_SPLIT_SCALED_GROUP : FANTASY_SPLIT_NONE,
        .selected_actor_id = action->target_enemy_id
    };
    if (command->target_mode == FANTASY_TARGET_SELF) {
        target.selection = FANTASY_SELECTION_AUTOMATIC;
        target.side = FANTASY_TARGET_SIDE_SOURCE;
        target.count = 1;
        target.selected_actor_id = 0u;
    } else if (command->target_mode == FANTASY_TARGET_SINGLE_ALLY ||
               command->target_mode == FANTASY_TARGET_ALL_ALLIES ||
               command->target_mode == FANTASY_TARGET_DEAD_ALLY) {
        target.side = FANTASY_TARGET_SIDE_ALLIED;
        target.selected_actor_id = action->target_party_id;
    }
    return target;
}

static void apply_signature_payload(
    game_state *game, fantasy_actor_ref source,
    const fantasy_signature_command_data *command,
    const fantasy_battle_action *action, int power,
    fantasy_resolution *resolution)
{
    fantasy_target_request target = signature_target(command, action);
    uint32_t effect_flags = signature_effect_flags(command);
    if ((command->flags & FANTASY_COMMAND_FLAG_SCAN) != 0u) {
        fantasy_effect scan = {
            .kind = FANTASY_EFFECT_SCAN,
            .target = target,
            .chance = UINT16_MAX
        };
        apply_effect(game, source, &scan, resolution);
    }
    if ((command->flags & FANTASY_COMMAND_FLAG_GAUGE) != 0u &&
        game->mode == GAME_MODE_ENCOUNTER) {
        fantasy_effect gauge = {
            .kind = FANTASY_EFFECT_MODIFY_GAUGE,
            .target = {
                .mode = FANTASY_TARGET_ALL_ALLIES,
                .selection = FANTASY_SELECTION_AUTOMATIC,
                .side = FANTASY_TARGET_SIDE_ALLIED,
                .row = FANTASY_TARGET_ROW_EITHER,
                .count = FANTASY_TARGET_CAPACITY,
                .split_power = FANTASY_SPLIT_NONE
            },
            .chance = UINT16_MAX,
            .amount = (int)(FANTASY_ATB_GAUGE_MAX / UINT32_C(8))
        };
        apply_effect(game, source, &gauge, resolution);
    }
    if ((command->flags & FANTASY_COMMAND_FLAG_CLEANSE) != 0u) {
        fantasy_effect cleanse = {
            .kind = FANTASY_EFFECT_REMOVE_STATUS,
            .target = target,
            .status = FANTASY_STATUS_NONE,
            .chance = UINT16_MAX
        };
        apply_effect(game, source, &cleanse, resolution);
    }
    if (power > 0) {
        fantasy_effect primary = {
            .kind =
                (command->flags & FANTASY_COMMAND_FLAG_HEAL) != 0u ?
                FANTASY_EFFECT_HEAL : FANTASY_EFFECT_DAMAGE,
            .target = target,
            .power = power,
            .elements =
                command->element == FANTASY_ELEMENT_NONE ? 0u :
                FANTASY_ELEMENT_BIT(command->element),
            .chance = UINT16_MAX,
            .flags = effect_flags
        };
        apply_effect(game, source, &primary, resolution);
    }
    if ((command->flags & FANTASY_COMMAND_FLAG_STATUS) != 0u &&
        (command->flags & FANTASY_COMMAND_FLAG_HEAL) == 0u &&
        game->mode == GAME_MODE_ENCOUNTER) {
        fantasy_effect status = {
            .kind = FANTASY_EFFECT_ADD_STATUS,
            .target = target,
            .status = FANTASY_STATUS_SLOW,
            .chance = UINT16_MAX,
            .duration_ticks = (uint16_t)maximum_int(1, command->duration)
        };
        apply_effect(game, source, &status, resolution);
    }
}

static void remember_signature_action(
    game_state *game, const fantasy_party_member *actor,
    const fantasy_signature_command_data *command,
    int command_index, const fantasy_battle_action *action, int power)
{
    game->last_command_index = command_index;
    game->last_command_source_id = actor->actor_id;
    game->last_command_target_id =
        command->target_mode == FANTASY_TARGET_SINGLE_ALLY ||
        command->target_mode == FANTASY_TARGET_ALL_ALLIES ?
        action->target_party_id : action->target_enemy_id;
    game->last_command_power = power;
    game->last_command_element = command->element;
}

static game_event execute_signature_command(
    game_state *game, fantasy_party_member *actor,
    const fantasy_battle_action *action, fantasy_resolution *resolution)
{
    const fantasy_signature_command_data *command;
    fantasy_actor_ref source = {FANTASY_ACTOR_PARTY, actor->actor_id};
    int command_index = action->unique_command;
    int power;
    bool remember = false;
    if (command_index < 0 ||
        command_index >= FANTASY_SIGNATURE_COMMAND_COUNT)
        return GAME_EVENT_ERROR;
    command = &FANTASY_SIGNATURE_COMMANDS[command_index];
    power = command->power > 0 ?
            command->power + actor->level * 2 : 0;
    switch (command->behavior) {
    case FANTASY_BEHAVIOR_STEAL:
        if (actor->command_meter > 0) {
            int borrowed_kind = actor->command_meter - 1;
            power += borrowed_kind >= 0 &&
                     borrowed_kind < FANTASY_ENEMY_CATALOG_COUNT ?
                     FANTASY_ENEMY_CATALOG[borrowed_kind].attack : 0;
            actor->command_meter = 0;
            apply_signature_payload(game, source, command, action, power,
                                    resolution);
            set_message(game, "The borrowed technique is returned through use.");
            remember = true;
        } else {
            int enemy = enemy_index_for_actor_id(
                game, action->target_enemy_id);
            if (enemy < 0) return GAME_EVENT_ERROR;
            if (command->resource >= 0 &&
                game->inventory[command->resource] < 99)
                game->inventory[command->resource]++;
            actor->command_meter = game->enemies[enemy].kind + 1;
            actor->learned_actions |=
                UINT32_C(1) <<
                (unsigned int)game->enemies[enemy].kind;
            apply_signature_payload(game, source, command, action,
                                    maximum_int(1, power / 2), resolution);
            set_message(game,
                        "Borrow secures an item and one explicitly held technique.");
            remember = true;
        }
        break;
    case FANTASY_BEHAVIOR_TOOL:
        if (command->resource >= 0) {
            if (game->inventory[command->resource] <= 0)
                return GAME_EVENT_ERROR;
            game->inventory[command->resource]--;
        }
        apply_signature_payload(game, source, command, action, power,
                                resolution);
        set_message(game, "The authored tool resolves as a bounded field effect.");
        remember = true;
        break;
    case FANTASY_BEHAVIOR_CHARGE_RELEASE:
        if (actor->command_meter == 0) {
            actor->command_meter = maximum_int(1, command->duration);
            set_message(game, "The command stores force for its next release.");
        } else {
            power *= 1 + actor->command_meter;
            actor->command_meter = 0;
            apply_signature_payload(game, source, command, action, power,
                                    resolution);
            set_message(game, "Stored force releases without changing its target rules.");
            remember = true;
        }
        break;
    case FANTASY_BEHAVIOR_INPUT_SEQUENCE:
        {
            unsigned int step = actor->command_state & UINT32_C(0xff);
            if (step >= (unsigned int)command->sequence_length)
                step = 0u;
            if (action->command_input != (int)command->sequence[step]) {
                actor->command_state &= ~UINT32_C(0xff);
                set_message(game, "The signature sequence breaks and resets.");
                break;
            }
            step++;
            actor->command_state =
                (actor->command_state & ~UINT32_C(0xff)) | step;
            if (step < (unsigned int)command->sequence_length) {
                set_message(game, "The signature sequence advances one input.");
                break;
            }
            actor->command_state &= ~UINT32_C(0xff);
            apply_signature_payload(game, source, command, action,
                                    power + command->sequence_length * 4,
                                    resolution);
            set_message(game, "The completed signature sequence resolves.");
            remember = true;
        }
        break;
    case FANTASY_BEHAVIOR_LEARNED_ART:
        {
            int kind = 0;
            while (kind < FANTASY_ENEMY_CATALOG_COUNT &&
                   (actor->learned_actions &
                    (UINT32_C(1) << (unsigned int)kind)) == 0u)
                kind++;
            if (kind >= FANTASY_ENEMY_CATALOG_COUNT) {
                set_message(game, "No witnessed hostile art has been learned.");
                return GAME_EVENT_ERROR;
            }
            power += FANTASY_ENEMY_CATALOG[kind].attack;
            apply_signature_payload(game, source, command, action, power,
                                    resolution);
            set_message(game, "A witnessed hostile art is reproduced safely.");
            remember = true;
        }
        break;
    case FANTASY_BEHAVIOR_STANCE_TERRAIN:
        {
            unsigned int stance =
                ((actor->command_state >> 8) + UINT32_C(1)) % UINT32_C(3);
            uint32_t traits = FANTASY_ROSTER_DATA[actor->roster_id].traits;
            const fantasy_form_data *form = member_form_data(actor);
            actor->command_state =
                (actor->command_state &
                 (UINT32_C(0xff) |
                  FANTASY_COMMAND_MEMORY_MASK)) |
                (stance << 8);
            actor->row = stance == 0u ? 0 : 1;
            if (stance == 1u)
                traits |= FANTASY_TRAIT_COUNTER;
            else if (stance == 2u)
                traits |= FANTASY_TRAIT_COVER |
                          FANTASY_TRAIT_INTERCEPT;
            if ((command->flags & FANTASY_COMMAND_FLAG_COVER) != 0u)
                traits |= FANTASY_TRAIT_COVER;
            if ((command->flags & FANTASY_COMMAND_FLAG_INTERCEPT) != 0u)
                traits |= FANTASY_TRAIT_INTERCEPT;
            if ((command->flags & FANTASY_COMMAND_FLAG_COUNTER) != 0u)
                traits |= FANTASY_TRAIT_COUNTER;
            if (form) traits |= form->traits;
            actor->traits = traits;
            game->battle_terrain = (int)command->element;
            apply_signature_payload(game, source, command, action, power,
                                    resolution);
            set_message(game, "Stance and terrain policy advance together.");
            remember = true;
        }
        break;
    case FANTASY_BEHAVIOR_REPEAT:
        if (game->last_command_index < 0 ||
            game->last_command_power <= 0) {
            set_message(game, "There is no eligible allied action to repeat.");
            return GAME_EVENT_ERROR;
        }
        power = maximum_int(power, game->last_command_power);
        apply_signature_payload(game, source, command, action, power,
                                resolution);
        set_message(game, "The recorded action returns as a bounded refrain.");
        break;
    case FANTASY_BEHAVIOR_CREATURE_CONTROL:
        if (enemy_index_for_actor_id(game, action->target_enemy_id) < 0)
            return GAME_EVENT_ERROR;
        actor->controlled_actor_id = action->target_enemy_id;
        apply_signature_payload(game, source, command, action,
                                maximum_int(1, power / 2), resolution);
        set_message(game, "The creature agrees to one redirected action.");
        remember = true;
        break;
    case FANTASY_BEHAVIOR_JUMP_DELAY:
        actor->delayed_target_id = action->target_enemy_id;
        actor->delayed_ticks = maximum_int(1, command->duration);
        actor->delayed_power = power;
        actor->delayed_element = command->element;
        set_message(game, "The actor leaves the field for a delayed return.");
        remember = true;
        break;
    case FANTASY_BEHAVIOR_DIRECT:
        if ((command->flags &
             (FANTASY_COMMAND_FLAG_COVER |
              FANTASY_COMMAND_FLAG_INTERCEPT |
              FANTASY_COMMAND_FLAG_COUNTER)) != 0u) {
            fantasy_party_member *protected_member = actor;
            if ((command->flags & FANTASY_COMMAND_FLAG_COVER) != 0u)
                protected_member->traits |= FANTASY_TRAIT_COVER;
            if ((command->flags & FANTASY_COMMAND_FLAG_INTERCEPT) != 0u)
                protected_member->traits |= FANTASY_TRAIT_INTERCEPT;
            if ((command->flags & FANTASY_COMMAND_FLAG_COUNTER) != 0u)
                protected_member->traits |= FANTASY_TRAIT_COUNTER;
        }
        apply_signature_payload(game, source, command, action, power,
                                resolution);
        set_message(game, command->description);
        remember = true;
        break;
    default:
        return GAME_EVENT_ERROR;
    }
    if (remember)
        remember_signature_action(game, actor, command, command_index,
                                  action, power);
    return GAME_EVENT_MAGIC;
}

static game_event invoke_summon(game_state *game, int actor_index,
                                const fantasy_battle_action *action,
                                fantasy_resolution *resolution)
{
    fantasy_party_member *actor = &game->party[actor_index];
    int summon_index = action->summon;
    const fantasy_summon_data *summon;
    uint32_t used_bit;
    fantasy_actor_ref source = {
        FANTASY_ACTOR_PARTY, actor->actor_id
    };
    fantasy_effect effect;
    if (summon_index < 0 || summon_index >= FANTASY_SUMMON_COUNT ||
        summon_index != actor->equipped_summon)
        return GAME_EVENT_ERROR;
    summon = &FANTASY_SUMMONS[summon_index];
    used_bit = UINT32_C(1) << (unsigned int)actor->roster_id;
    if ((game->summon_used_mask & used_bit) != 0u ||
        actor->mp < summon->cost)
        return GAME_EVENT_ERROR;
    effect = (fantasy_effect){
        .kind = summon->effect,
        .target = summon_target_request(
            summon, action->target_enemy_id, action->target_party_id),
        .power = summon->power,
        .elements = summon->element == FANTASY_ELEMENT_NONE ? 0u :
                    FANTASY_ELEMENT_BIT(summon->element),
        .status = summon->status,
        .chance = summon->chance,
        .duration_ticks = summon->duration,
        .resource =
            summon->effect == FANTASY_EFFECT_MODIFY_RESOURCE ? 1 : 0,
        .amount =
            summon->effect == FANTASY_EFFECT_MODIFY_RESOURCE ?
            summon->power : 0,
        .flags = FANTASY_EFFECT_FLAG_MAGICAL |
                 FANTASY_EFFECT_FLAG_UNREFLECTABLE
    };
    actor->mp -= summon->cost;
    game->summon_used_mask |= used_bit;
    if (summon->effect == FANTASY_EFFECT_HEAL)
        effect.power = saturating_add_int(
            effect.power,
            game_member_magic(actor) + actor->level * 3);
    apply_effect(game, source, &effect, resolution);
    (void)snprintf(game->message, sizeof game->message,
                   "%s invokes %s once for this battle.",
                   game_active_party_name(game, actor_index),
                   summon->name);
    return GAME_EVENT_MAGIC;
}

static game_event command_event(fantasy_command command)
{
    switch (command) {
    case FANTASY_COMMAND_ATTACK: return GAME_EVENT_ATTACK;
    case FANTASY_COMMAND_SKILL: return GAME_EVENT_MAGIC;
    case FANTASY_COMMAND_ITEM: return GAME_EVENT_ITEM;
    case FANTASY_COMMAND_DEFEND: return GAME_EVENT_DEFEND;
    case FANTASY_COMMAND_ROW: return GAME_EVENT_ROW;
    case FANTASY_COMMAND_SCAN: return GAME_EVENT_MAGIC;
    case FANTASY_COMMAND_UNIQUE: return GAME_EVENT_MAGIC;
    case FANTASY_COMMAND_SUMMON: return GAME_EVENT_MAGIC;
    default: return GAME_EVENT_NONE;
    }
}

game_event game_confirm_battle_command(game_state *game)
{
    fantasy_command command;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT ||
        game->party_atb[game->active_member].phase !=
            FANTASY_ATB_SELECTING ||
        game->input_command_cursor < FANTASY_COMMAND_ATTACK ||
        game->input_command_cursor >= FANTASY_COMMAND_COUNT)
        return GAME_EVENT_NONE;
    command = (fantasy_command)game->input_command_cursor;
    if (battle_setting_enabled(
            game,
            FANTASY_BATTLE_SETTING_TURN_CONFIRMATION_BIT) &&
        game->input_turn_armed == 0) {
        game->input_turn_armed = 1;
        (void)snprintf(
            game->message, sizeof game->message,
            "Confirm %s again to commit this turn.",
            game_command_name(command));
        return GAME_EVENT_CONFIRM;
    }
    game->input_turn_armed = 0;
    return game_battle_command(game, command);
}

game_event game_battle_command(game_state *game, fantasy_command command)
{
    fantasy_party_member *actor;
    const char *queued_name = "?";
    int unique_command = -1;
    int actor_index;
    int target;
    if (!game || command < FANTASY_COMMAND_ATTACK ||
        command >= FANTASY_COMMAND_COUNT ||
        game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT ||
        game->battle_action.active || game->manual_pause != 0 ||
        game->focused == 0)
        return GAME_EVENT_NONE;
    actor_index = game->active_member;
    actor = &game->party[actor_index];
    if (actor->hp <= 0 ||
        game->party_atb[actor_index].phase != FANTASY_ATB_SELECTING ||
        !ready_queue_contains(game, actor_index))
        return GAME_EVENT_NONE;
    target = game->selected_enemy;
    if (target < 0 || target >= game->enemy_count ||
        game->enemies[target].hp <= 0)
        target = first_living_enemy(game);
    if ((command == FANTASY_COMMAND_ATTACK ||
         command == FANTASY_COMMAND_SCAN) &&
        target < 0)
        return GAME_EVENT_NONE;
    if (command == FANTASY_COMMAND_SKILL) {
        const fantasy_spell_data *spell;
        fantasy_actor_ref source = {
            FANTASY_ACTOR_PARTY, actor->actor_id
        };
        fantasy_target_request request;
        if (game->selected_spell < 0 ||
            game->selected_spell >= FANTASY_SPELL_COUNT)
            return GAME_EVENT_ERROR;
        spell = &FANTASY_SPELLS[game->selected_spell];
        if (!member_spell_available(actor, game->selected_spell) ||
            actor->mp < game_spell_cost(actor, game->selected_spell) ||
            (has_status(actor->statuses, FANTASY_STATUS_SILENCE) &&
             (spell->flags & FANTASY_SPELL_FLAG_MAGICAL) != 0u)) {
            set_message(game, "That spell is not learned or cannot be cast now.");
            game->atb_context = FANTASY_ATB_CONTEXT_ABILITY_LIST;
            return GAME_EVENT_ERROR;
        }
        request = spell_target_request(
            spell,
            target >= 0 ? game->enemies[target].actor_id : 0u,
            game->selected_party >= 0 &&
            game->selected_party < FANTASY_PARTY_COUNT ?
            game->party[game->selected_party].actor_id : 0u);
        if (!target_request_has_candidate(game, source, &request)) {
            set_message(game, "That spell has no valid target.");
            game->atb_context = FANTASY_ATB_CONTEXT_TARGET_SELECT;
            return GAME_EVENT_ERROR;
        }
    } else if (command == FANTASY_COMMAND_ITEM) {
        if (!selected_item_can_help(game)) {
            set_message(game, "No carried item can help the selected ally.");
            game->atb_context = FANTASY_ATB_CONTEXT_ITEM_LIST;
            return GAME_EVENT_ERROR;
        }
    } else if (command == FANTASY_COMMAND_ROW &&
               (game->world_flags & GAME_WORLD_FLAG_FORMATION) == 0u) {
        set_message(game, "The formation command has not been unlocked.");
        return GAME_EVENT_ERROR;
    } else if (command == FANTASY_COMMAND_UNIQUE) {
        fantasy_actor_ref source = {
            FANTASY_ACTOR_PARTY, actor->actor_id
        };
        fantasy_battle_action pending;
        fantasy_target_request request;
        int count = member_command_count(actor);
        if (count < 1) {
            set_message(game, "This actor has no signature command.");
            return GAME_EVENT_ERROR;
        }
        if (game->selected_unique < 0) game->selected_unique = 0;
        game->selected_unique %= count;
        unique_command =
            member_command_index(actor, game->selected_unique);
        if (unique_command < 0 ||
            unique_command >= FANTASY_SIGNATURE_COMMAND_COUNT)
            return GAME_EVENT_ERROR;
        pending = (fantasy_battle_action){
            .target_enemy_id =
                target >= 0 ? game->enemies[target].actor_id : 0u,
            .target_party_id =
                game->selected_party >= 0 &&
                game->selected_party < FANTASY_PARTY_COUNT ?
                game->party[game->selected_party].actor_id : 0u
        };
        request = signature_target(
            &FANTASY_SIGNATURE_COMMANDS[unique_command], &pending);
        if (!target_request_has_candidate(game, source, &request)) {
            set_message(
                game, "That signature command has no valid target.");
            game->atb_context = FANTASY_ATB_CONTEXT_TARGET_SELECT;
            return GAME_EVENT_ERROR;
        }
    } else if (command == FANTASY_COMMAND_SUMMON) {
        fantasy_actor_ref source = {
            FANTASY_ACTOR_PARTY, actor->actor_id
        };
        fantasy_target_request request;
        uint32_t used_bit =
            UINT32_C(1) << (unsigned int)actor->roster_id;
        game->selected_summon = actor->equipped_summon;
        if (game->selected_summon < 0 ||
            game->selected_summon >= FANTASY_SUMMON_COUNT) {
            set_message(game, "This actor has no summon equipped.");
            return GAME_EVENT_ERROR;
        }
        if ((game->summon_used_mask & used_bit) != 0u) {
            set_message(game, "That summon has already answered this actor.");
            return GAME_EVENT_ERROR;
        }
        if (actor->mp <
            FANTASY_SUMMONS[game->selected_summon].cost) {
            set_message(game, "There is not enough MP to invoke that summon.");
            return GAME_EVENT_ERROR;
        }
        request = summon_target_request(
            &FANTASY_SUMMONS[game->selected_summon],
            target >= 0 ? game->enemies[target].actor_id : 0u,
            game->selected_party >= 0 &&
            game->selected_party < FANTASY_PARTY_COUNT ?
            game->party[game->selected_party].actor_id : 0u);
        if (!target_request_has_candidate(game, source, &request)) {
            set_message(game, "That summon has no valid target.");
            game->atb_context = FANTASY_ATB_CONTEXT_TARGET_SELECT;
            return GAME_EVENT_ERROR;
        }
    }
    game->input_turn_armed = 0;
    game->input_command_cursor = (int)command;
    remember_command(game, actor, command);
    game->defend_mask &=
        ~(UINT32_C(1) << (unsigned int)actor_index);
    ready_queue_remove(game, actor_index);
    game->party_atb[actor_index].phase = FANTASY_ATB_QUEUED;
    game->party_atb[actor_index].phase_ticks = 0u;
    game->battle_action = (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_PARTY,
        .actor = actor_index,
        .command = command,
        .target_enemy = target,
        .target_party = game->selected_party,
        .target_enemy_id =
            target >= 0 ? game->enemies[target].actor_id : 0u,
        .target_party_id =
            game->selected_party >= 0 &&
            game->selected_party < FANTASY_PARTY_COUNT ?
            game->party[game->selected_party].actor_id : 0u,
        .spell = game->selected_spell,
        .summon = command == FANTASY_COMMAND_SUMMON ?
                  game->selected_summon : -1,
        .unique_command = unique_command,
        .command_input = game->command_input,
        .phase = FANTASY_ACTION_SELECTED,
        .phase_ticks = 0u
    };
    game->atb_context = FANTASY_ATB_CONTEXT_NONE;
    switch (command) {
    case FANTASY_COMMAND_ATTACK: queued_name = "ATTACK"; break;
    case FANTASY_COMMAND_SKILL:
        queued_name = game_spell_name(game->selected_spell); break;
    case FANTASY_COMMAND_ITEM: queued_name = "ITEM"; break;
    case FANTASY_COMMAND_DEFEND: queued_name = "DEFEND"; break;
    case FANTASY_COMMAND_ROW: queued_name = "ROW"; break;
    case FANTASY_COMMAND_SCAN: queued_name = "SCAN"; break;
    case FANTASY_COMMAND_SUMMON:
        queued_name = game_summon_name(game->selected_summon); break;
    case FANTASY_COMMAND_UNIQUE:
        queued_name = FANTASY_SIGNATURE_COMMANDS[unique_command].name;
        break;
    default: break;
    }
    (void)snprintf(game->message, sizeof game->message,
                   "%s queues %s.",
                   game_active_party_name(game, actor_index), queued_name);
    telemetry_increment(
        &game->telemetry.party_commands[(int)command]);
    return command_event(command);
}

game_event game_battle_command_record(game_state *game,
                                      fantasy_command command,
                                      fantasy_battle_input *record)
{
    fantasy_battle_input captured;
    game_event result;
    if (!game) return GAME_EVENT_NONE;
    captured = (fantasy_battle_input){
        .tick = game->atb_tick,
        .actor = game->active_member,
        .command = command,
        .target_enemy = game->selected_enemy,
        .target_party = game->selected_party,
        .target_enemy_id =
            game->selected_enemy >= 0 &&
            game->selected_enemy < game->enemy_count ?
            game->enemies[game->selected_enemy].actor_id : 0u,
        .target_party_id =
            game->selected_party >= 0 &&
            game->selected_party < FANTASY_PARTY_COUNT ?
            game->party[game->selected_party].actor_id : 0u,
        .spell = game->selected_spell,
        .summon = command == FANTASY_COMMAND_SUMMON ?
                  game->selected_summon : -1,
        .unique_command =
            command == FANTASY_COMMAND_UNIQUE ?
            member_command_index(
                &game->party[game->active_member],
                game->selected_unique) : -1,
        .command_input = game->command_input
    };
    result = game_battle_command(game, command);
    if (record) {
        if (result != GAME_EVENT_NONE && result != GAME_EVENT_ERROR)
            *record = captured;
        else
            *record = (fantasy_battle_input){
                .actor = -1, .command = command,
                .target_enemy = -1, .target_party = -1, .spell = -1,
                .summon = -1,
                .unique_command = -1
            };
    }
    return result;
}

static void resolve_party_action(game_state *game,
                                 const fantasy_battle_action *action)
{
    fantasy_party_member *actor = &game->party[action->actor];
    fantasy_actor_ref source = {
        FANTASY_ACTOR_PARTY, actor->actor_id
    };
    fantasy_resolution resolution = {0};
    fantasy_command command = action->command;
    if (has_status(actor->statuses, FANTASY_STATUS_SLEEP)) {
        remove_status(&actor->statuses, actor->status_ticks,
                      FANTASY_STATUS_SLEEP);
        set_message(game, "The sleeping ally loses an action, then wakes.");
        finish_resolution(game, &resolution);
        return;
    }
    if (has_status(actor->statuses, FANTASY_STATUS_BERSERK) ||
        has_status(actor->statuses, FANTASY_STATUS_CONFUSION) ||
        has_status(actor->statuses, FANTASY_STATUS_CHARM))
        command = FANTASY_COMMAND_ATTACK;
    game->selected_enemy = action->target_enemy;
    game->selected_party = action->target_party;
    game->selected_spell = action->spell;
    game->selected_summon = action->summon;
    game->command_input = action->command_input;
    if (command == FANTASY_COMMAND_SKILL) {
        (void)cast_selected_spell(game, action->actor, action, &resolution);
    } else if (command == FANTASY_COMMAND_ITEM) {
        (void)use_item(game, source, action->target_party_id, &resolution);
    } else if (command == FANTASY_COMMAND_DEFEND) {
        game->defend_mask |=
            UINT32_C(1) << (unsigned int)action->actor;
        (void)snprintf(game->message, sizeof game->message,
                       "%s braces in the %s row.",
                       game_active_party_name(game, action->actor),
                       actor->row == 0 ? "front" : "back");
    } else if (command == FANTASY_COMMAND_ROW) {
        fantasy_effect move = {
            .kind = FANTASY_EFFECT_MOVE_ROW,
            .target = {
                .mode = FANTASY_TARGET_SELF,
                .selection = FANTASY_SELECTION_AUTOMATIC,
                .side = FANTASY_TARGET_SIDE_SOURCE,
                .row = FANTASY_TARGET_ROW_EITHER,
                .count = 1
            },
            .chance = UINT16_MAX,
            .amount = actor->row == 0 ? 1 : 0
        };
        apply_effect(game, source, &move, &resolution);
        (void)snprintf(game->message, sizeof game->message,
                       "%s moves to the %s row.",
                       game_active_party_name(game, action->actor),
                       actor->row == 0 ? "front" : "back");
    } else if (command == FANTASY_COMMAND_SCAN) {
        fantasy_effect scan = {
            .kind = FANTASY_EFFECT_SCAN,
            .target = {
                .mode = FANTASY_TARGET_SINGLE_ENEMY,
                .selection = FANTASY_SELECTION_MANUAL,
                .side = FANTASY_TARGET_SIDE_OPPOSING,
                .row = FANTASY_TARGET_ROW_EITHER,
                .count = 1,
                .selected_actor_id = action->target_enemy_id
            },
            .chance = UINT16_MAX
        };
        apply_effect(game, source, &scan, &resolution);
    } else if (command == FANTASY_COMMAND_UNIQUE) {
        (void)execute_signature_command(game, actor, action, &resolution);
    } else if (command == FANTASY_COMMAND_SUMMON) {
        (void)invoke_summon(
            game, action->actor, action, &resolution);
    } else {
        fantasy_effect attack = {
            .kind = FANTASY_EFFECT_DAMAGE,
            .target = {
                .mode = FANTASY_TARGET_SINGLE_ENEMY,
                .selection = FANTASY_SELECTION_MANUAL,
                .side = FANTASY_TARGET_SIDE_OPPOSING,
                .row = FANTASY_TARGET_ROW_EITHER,
                .count = 1,
                .split_power = FANTASY_SPLIT_NONE,
                .selected_actor_id = action->target_enemy_id
            },
            .power = 13,
            .chance = UINT16_MAX,
            .flags = FANTASY_EFFECT_FLAG_PHYSICAL | FANTASY_EFFECT_FLAG_ATTACK
        };
        int target = enemy_index_for_actor_id(game, action->target_enemy_id);
        if (has_status(actor->statuses, FANTASY_STATUS_CHARM)) {
            attack.target.mode = FANTASY_TARGET_RANDOM;
            attack.target.selection = FANTASY_SELECTION_RANDOM_STABLE;
            attack.target.side = FANTASY_TARGET_SIDE_ALLIED;
            attack.target.selected_actor_id = 0u;
        } else if (has_status(actor->statuses,
                              FANTASY_STATUS_CONFUSION)) {
            attack.target.mode = FANTASY_TARGET_RANDOM;
            attack.target.selection = FANTASY_SELECTION_RANDOM_STABLE;
            attack.target.side = FANTASY_TARGET_SIDE_EITHER;
            attack.target.selected_actor_id = 0u;
        }
        game->standard_attack_ticks = FANTASY_STANDARD_ATTACK_TICKS;
        game->standard_attack_actor = action->actor;
        game->standard_attack_target = target;
        apply_effect(game, source, &attack, &resolution);
        if (game->mode == GAME_MODE_ENCOUNTER)
            (void)snprintf(game->message, sizeof game->message,
                           "%s attacks selected %s.",
                           game_active_party_name(game, action->actor),
                           target >= 0 ?
                           game_enemy_name(game->enemies[target].kind) :
                           "target");
    }
    if (game->mode == GAME_MODE_ENCOUNTER)
        finish_resolution(game, &resolution);
}

game_event game_scan_target(game_state *game)
{
    return game_battle_command(game, FANTASY_COMMAND_SCAN);
}

static uint32_t time_status_numerator(fantasy_time_status status)
{
    if (status == FANTASY_TIME_HASTE) return 3u;
    if (status == FANTASY_TIME_SLOW) return 2u;
    if (status == FANTASY_TIME_STOP) return 0u;
    return 1u;
}

static uint32_t time_status_denominator(fantasy_time_status status)
{
    return status == FANTASY_TIME_HASTE ? 2u :
           (status == FANTASY_TIME_SLOW ? 3u : 1u);
}

static uint32_t atb_increment(int speed, fantasy_time_status status,
                              int battle_speed)
{
    uint64_t numerator;
    uint64_t denominator;
    if (speed < 1 || speed > 255 ||
        battle_speed < 0 ||
        battle_speed >= FANTASY_BATTLE_SPEED_COUNT)
        return 0u;
    numerator = (uint64_t)(unsigned int)speed *
                FANTASY_ATB_UNITS_PER_SPEED *
                time_status_numerator(status) *
                BATTLE_SPEED_NUMERATOR[battle_speed];
    denominator = (uint64_t)time_status_denominator(status) *
                  BATTLE_SPEED_DENOMINATOR[battle_speed];
    return denominator == 0u ? 0u : (uint32_t)(numerator / denominator);
}

static void fill_atb_gauge(fantasy_atb_actor *actor, uint32_t increment)
{
    if (increment >= FANTASY_ATB_GAUGE_MAX - actor->gauge)
        actor->gauge = FANTASY_ATB_GAUGE_MAX;
    else
        actor->gauge += increment;
}

static bool action_locks_gauges(const game_state *game)
{
    return game->battle_action.active &&
           (game->battle_action.phase == FANTASY_ACTION_EXECUTING ||
            game->battle_action.phase == FANTASY_ACTION_RESOLVING);
}

static bool wait_context_pauses_gauges(const game_state *game)
{
    if (battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_PAUSE_ON_READY_BIT) &&
        game->ready_count > 0)
        return true;
    if (game->atb_mode != FANTASY_ATB_WAIT) return false;
    return game->atb_context == FANTASY_ATB_CONTEXT_ABILITY_LIST ||
           game->atb_context == FANTASY_ATB_CONTEXT_ITEM_LIST ||
           game->atb_context == FANTASY_ATB_CONTEXT_TARGET_SELECT;
}

static void begin_enemy_action(game_state *game, int enemy)
{
    telemetry_increment(&game->telemetry.enemy_actions);
    game->enemy_atb[enemy].phase = FANTASY_ATB_QUEUED;
    game->enemy_atb[enemy].phase_ticks = 0u;
    game->battle_action = (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_ENEMY,
        .actor = enemy,
        .command = FANTASY_COMMAND_ATTACK,
        .target_enemy = -1,
        .target_party = -1,
        .spell = -1,
        .summon = -1,
        .unique_command = -1,
        .phase = FANTASY_ACTION_SELECTED
    };
    (void)snprintf(game->message, sizeof game->message,
                   "%s commits an action.",
                   game_enemy_name(game->enemies[enemy].kind));
}

static void start_ready_enemy(game_state *game)
{
    int index;
    if (game->battle_action.active) return;
    for (index = 0; index < game->enemy_count; ++index) {
        if (game->enemies[index].hp > 0 &&
            game->enemy_atb[index].phase == FANTASY_ATB_READY) {
            begin_enemy_action(game, index);
            return;
        }
    }
}

static void set_action_actor_phase(game_state *game,
                                   fantasy_atb_phase phase)
{
    fantasy_battle_action *action = &game->battle_action;
    fantasy_atb_actor *actor =
        action->side == FANTASY_ACTOR_PARTY ?
        &game->party_atb[action->actor] :
        &game->enemy_atb[action->actor];
    actor->phase = phase;
    actor->phase_ticks = 0u;
}

static void settle_battle_action(
    game_state *game, fantasy_action_phase outcome)
{
    fantasy_battle_action completed = game->battle_action;
    fantasy_atb_actor *actor =
        completed.side == FANTASY_ACTOR_PARTY ?
        &game->party_atb[completed.actor] :
        &game->enemy_atb[completed.actor];
    bool alive =
        completed.side == FANTASY_ACTOR_PARTY ?
        game->party[completed.actor].hp > 0 :
        game->enemies[completed.actor].hp > 0;
    actor->gauge = 0u;
    actor->phase =
        alive && !(completed.side == FANTASY_ACTOR_PARTY &&
                   game->party[completed.actor].delayed_ticks > 0) ?
        FANTASY_ATB_FILLING : FANTASY_ATB_REMOVED;
    actor->phase_ticks = 0u;
    game->battle_action = (fantasy_battle_action){
        .active = false,
        .side = FANTASY_ACTOR_PARTY,
        .actor = -1,
        .command = FANTASY_COMMAND_ATTACK,
        .target_enemy = -1,
        .target_party = -1,
        .spell = -1,
        .summon = -1,
        .unique_command = -1,
        .phase = outcome
    };
    if (game->battle_round < INT_MAX) game->battle_round++;
    if (!battle_setting_enabled(
            game, FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT))
        game->selected_party = lowest_party_hp(game);
    if (game->ready_count > 0)
        select_ready_front(game);
    else
        game->atb_context = FANTASY_ATB_CONTEXT_NONE;
}

static void finish_battle_action(game_state *game)
{
    settle_battle_action(game, FANTASY_ACTION_COMPLETE);
}

static bool battle_action_actor_alive(const game_state *game)
{
    const fantasy_battle_action *action =
        game ? &game->battle_action : NULL;
    if (!action || !action->active) return false;
    if (action->side == FANTASY_ACTOR_PARTY)
        return action->actor >= 0 &&
               action->actor < FANTASY_PARTY_COUNT &&
               game->party[action->actor].hp > 0;
    return action->side == FANTASY_ACTOR_ENEMY &&
           action->actor >= 0 &&
           action->actor < game->enemy_count &&
           game->enemies[action->actor].hp > 0;
}

static uint32_t battle_action_execute_ticks(
    const fantasy_battle_action *action)
{
    if (action && action->side == FANTASY_ACTOR_PARTY &&
        action->command == FANTASY_COMMAND_SKILL &&
        action->spell >= 0 &&
        action->spell < FANTASY_SPELL_COUNT &&
        (FANTASY_SPELLS[action->spell].flags &
         FANTASY_SPELL_FLAG_INSTANT) != 0u)
        return UINT32_C(1);
    return FANTASY_ACTION_EXECUTE_TICKS;
}

static void cancel_battle_action(game_state *game)
{
    fantasy_battle_action interrupted = game->battle_action;
    const char *name =
        interrupted.side == FANTASY_ACTOR_PARTY ?
        game_active_party_name(game, interrupted.actor) :
        game_enemy_name(game->enemies[interrupted.actor].kind);
    settle_battle_action(game, FANTASY_ACTION_CANCELLED);
    (void)snprintf(
        game->message, sizeof game->message,
        "%s is removed before resolution; the action is cancelled.",
        name);
}

static void update_battle_action(game_state *game)
{
    fantasy_battle_action snapshot;
    if (!game->battle_action.active) return;
    if (game->battle_action.phase <= FANTASY_ACTION_RESOLVING &&
        !battle_action_actor_alive(game)) {
        cancel_battle_action(game);
        return;
    }
    if (game->battle_action.phase == FANTASY_ACTION_SELECTED) {
        game->battle_action.phase = FANTASY_ACTION_PREPARING;
        game->battle_action.phase_ticks = 0u;
        set_action_actor_phase(game, FANTASY_ATB_PREPARING);
        return;
    }
    if (game->battle_action.phase == FANTASY_ACTION_PREPARING) {
        game->battle_action.phase_ticks++;
        if (game->battle_action.phase_ticks >=
            FANTASY_ACTION_PREPARE_TICKS) {
            game->battle_action.phase = FANTASY_ACTION_EXECUTING;
            game->battle_action.phase_ticks = 0u;
            set_action_actor_phase(game, FANTASY_ATB_EXECUTING);
            game->atb_context = FANTASY_ATB_CONTEXT_EXECUTION_LOCK;
        }
        return;
    }
    if (game->battle_action.phase == FANTASY_ACTION_EXECUTING) {
        game->battle_action.phase_ticks++;
        if (game->battle_action.phase_ticks >=
            battle_action_execute_ticks(&game->battle_action)) {
            game->battle_action.phase = FANTASY_ACTION_RESOLVING;
            game->battle_action.phase_ticks = 0u;
        }
        return;
    }
    if (game->battle_action.phase == FANTASY_ACTION_RESOLVING) {
        snapshot = game->battle_action;
        if (snapshot.side == FANTASY_ACTOR_PARTY)
            resolve_party_action(game, &snapshot);
        else
            resolve_enemy_action(game, snapshot.actor);
        if (game->mode != GAME_MODE_ENCOUNTER) return;
        if ((snapshot.side == FANTASY_ACTOR_PARTY &&
             game->party[snapshot.actor].hp <= 0) ||
            (snapshot.side == FANTASY_ACTOR_ENEMY &&
             game->enemies[snapshot.actor].hp <= 0)) {
            finish_battle_action(game);
            return;
        }
        game->battle_action.phase = FANTASY_ACTION_RECOVERING;
        game->battle_action.phase_ticks = 0u;
        set_action_actor_phase(game, FANTASY_ATB_RECOVERY);
        game->atb_context = game->ready_count > 0 ?
            FANTASY_ATB_CONTEXT_COMMAND_ROOT :
            FANTASY_ATB_CONTEXT_NONE;
        return;
    }
    if (game->battle_action.phase == FANTASY_ACTION_RECOVERING) {
        game->battle_action.phase_ticks++;
        if (game->battle_action.phase_ticks >=
            FANTASY_ACTION_RECOVERY_TICKS)
            finish_battle_action(game);
    }
}

static void update_delayed_party_actions(game_state *game)
{
    int index;
    if (!game || game->battle_action.active) return;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        fantasy_resolution resolution = {0};
        fantasy_actor_ref source;
        fantasy_effect effect;
        if (!game_party_member_participates(game, index) ||
            member->delayed_ticks <= 0 ||
            game->party_atb[index].phase != FANTASY_ATB_REMOVED)
            continue;
        if (member->hp <= 0) {
            member->delayed_ticks = 0;
            member->delayed_target_id = 0u;
            member->delayed_power = 0;
            member->delayed_element = FANTASY_ELEMENT_NONE;
            continue;
        }
        member->delayed_ticks--;
        if (member->delayed_ticks > 0) continue;
        source = (fantasy_actor_ref){
            FANTASY_ACTOR_PARTY, member->actor_id
        };
        effect = (fantasy_effect){
            .kind = FANTASY_EFFECT_DAMAGE,
            .target = {
                .mode = FANTASY_TARGET_SINGLE_ENEMY,
                .selection = FANTASY_SELECTION_MANUAL,
                .side = FANTASY_TARGET_SIDE_OPPOSING,
                .row = FANTASY_TARGET_ROW_EITHER,
                .count = 1,
                .selected_actor_id = member->delayed_target_id
            },
            .power = member->delayed_power,
            .elements =
                member->delayed_element == FANTASY_ELEMENT_NONE ? 0u :
                FANTASY_ELEMENT_BIT(member->delayed_element),
            .chance = UINT16_MAX,
            .flags = FANTASY_EFFECT_FLAG_PHYSICAL
        };
        member->delayed_target_id = 0u;
        member->delayed_power = 0;
        member->delayed_element = FANTASY_ELEMENT_NONE;
        game->party_atb[index].gauge = 0u;
        game->party_atb[index].phase = FANTASY_ATB_FILLING;
        game->party_atb[index].phase_ticks = 0u;
        apply_effect(game, source, &effect, &resolution);
        if (game->mode == GAME_MODE_ENCOUNTER) {
            (void)snprintf(game->message, sizeof game->message,
                           "%s returns from the delayed route.",
                           game_active_party_name(game, index));
            finish_resolution(game, &resolution);
        }
        return;
    }
}

static void update_battle(game_state *game)
{
    int index;
    bool pause_gauges;
    if (battle_simulation_is_paused(game)) return;
    game->atb_tick++;
    update_delayed_party_actions(game);
    if (game->mode != GAME_MODE_ENCOUNTER) return;
    pause_gauges = action_locks_gauges(game) ||
                   wait_context_pauses_gauges(game);
    if (!pause_gauges) {
        for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
            fantasy_atb_actor *atb = &game->party_atb[index];
            if (!game_party_member_participates(game, index) ||
                game->party[index].hp <= 0) {
                ready_queue_remove(game, index);
                atb->gauge = 0u;
                atb->phase = FANTASY_ATB_REMOVED;
                continue;
            }
            if (atb->phase != FANTASY_ATB_FILLING) continue;
            fill_atb_gauge(
                atb, atb_increment(game->party[index].speed,
                                   time_status_for(
                                       game->party[index].statuses),
                                   game->battle_speed));
            if (atb->gauge == FANTASY_ATB_GAUGE_MAX)
                party_becomes_ready(game, index);
        }
        for (index = 0; index < game->enemy_count; ++index) {
            fantasy_atb_actor *atb = &game->enemy_atb[index];
            if (game->enemies[index].hp <= 0) {
                atb->gauge = 0u;
                atb->phase = FANTASY_ATB_REMOVED;
                continue;
            }
            if (atb->phase != FANTASY_ATB_FILLING) continue;
            fill_atb_gauge(
                atb, atb_increment(game->enemies[index].speed,
                                   time_status_for(
                                       game->enemies[index].statuses),
                                   game->battle_speed));
            if (atb->gauge == FANTASY_ATB_GAUGE_MAX) {
                atb->phase = FANTASY_ATB_READY;
                atb->phase_ticks = 0u;
            }
        }
    }
    update_battle_action(game);
    if (game->mode == GAME_MODE_ENCOUNTER &&
        !game->battle_action.active &&
        game->ready_count > 0 &&
        game->active_member >= 0 &&
        game->active_member < FANTASY_PARTY_COUNT &&
        member_control(&game->party[game->active_member]) ==
            FANTASY_CONTROL_AI) {
        int count =
            member_command_count(&game->party[game->active_member]);
        if (count > 0) {
            game->selected_unique =
                game->battle_round % count;
            (void)game_battle_command(game, FANTASY_COMMAND_UNIQUE);
        } else {
            (void)game_battle_command(game, FANTASY_COMMAND_ATTACK);
        }
        return;
    }
    if (game->mode == GAME_MODE_ENCOUNTER &&
        !game->battle_action.active &&
        !wait_context_pauses_gauges(game))
        start_ready_enemy(game);
}

static bool replay_select_actor(game_state *game, int actor)
{
    int attempts;
    if (actor < 0 || actor >= FANTASY_PARTY_COUNT) return false;
    for (attempts = 0; attempts < game->ready_count; ++attempts) {
        if (game->ready_queue[0] == actor) {
            select_ready_front(game);
            return true;
        }
        (void)game_cycle_ready_actor(game, 1);
    }
    return false;
}

bool game_battle_replay(game_state *game,
                        const fantasy_battle_input *inputs,
                        size_t input_count, uint32_t through_tick)
{
    size_t cursor = 0u;
    if (!game || (input_count > 0u && !inputs) ||
        game->mode != GAME_MODE_ENCOUNTER ||
        through_tick < game->atb_tick)
        return false;
    while (game->mode == GAME_MODE_ENCOUNTER) {
        while (cursor < input_count &&
               inputs[cursor].tick == game->atb_tick) {
            const fantasy_battle_input *input = &inputs[cursor];
            game_event result;
            if (!replay_select_actor(game, input->actor)) return false;
            game->selected_enemy =
                input->target_enemy_id != 0u ?
                enemy_index_for_actor_id(game, input->target_enemy_id) :
                input->target_enemy;
            game->selected_party =
                input->target_party_id != 0u ?
                party_index_for_actor_id(game, input->target_party_id) :
                input->target_party;
            game->selected_spell = input->spell;
            game->selected_summon = input->summon;
            game->command_input = input->command_input;
            if (input->command == FANTASY_COMMAND_UNIQUE) {
                int slot;
                int count =
                    member_command_count(&game->party[game->active_member]);
                game->selected_unique = -1;
                for (slot = 0; slot < count; ++slot)
                    if (member_command_index(
                            &game->party[game->active_member], slot) ==
                        input->unique_command) {
                        game->selected_unique = slot;
                        break;
                    }
                if (game->selected_unique < 0) return false;
            }
            result = game_battle_command(game, input->command);
            if (result == GAME_EVENT_NONE || result == GAME_EVENT_ERROR)
                return false;
            cursor++;
        }
        if (cursor < input_count &&
            inputs[cursor].tick < game->atb_tick)
            return false;
        if (game->atb_tick == through_tick) break;
        game_update(game);
    }
    return cursor == input_count &&
           (game->mode != GAME_MODE_ENCOUNTER ||
            game->atb_tick == through_tick);
}

static void grant_gear(game_state *game, int gear)
{
    bool acquired;
    if (!game || gear < 0 || gear >= FANTASY_GEAR_COUNT) return;
    acquired = game->gear_inventory[gear] == 0u;
    game->gear_owned |= UINT32_C(1) << (unsigned int)gear;
    if (game->gear_inventory[gear] == 0u)
        game->gear_inventory[gear] = 1u;
    if (acquired)
        telemetry_increment(&game->telemetry.gear_acquired);
}

static void apply_event_reward(game_state *game, const fantasy_event_data *event)
{
    int gil_before;
    if (!game || !event || event->flag < 0 ||
        story_flag_index_is_set(game, event->flag) ||
        !story_flag_assign(game, event->flag, true))
        return;
    telemetry_increment(&game->telemetry.events_completed);
    gil_before = game->gil;
    if (event->flag == 0)
        game->quest_stage = maximum_int(game->quest_stage, 1);
    if (event->flag == 2) {
        fantasy_party_member *mira =
            game_roster_member_mut(game, FANTASY_ROSTER_MIRA);
        fantasy_party_member *sol =
            game_roster_member_mut(game, FANTASY_ROSTER_SOL);
        if (mira)
            mira->learned_spells |=
                UINT32_C(1) << FANTASY_SPELL_BLIZZARD;
        if (sol)
            sol->learned_spells |=
                UINT32_C(1) << FANTASY_SPELL_ESUNA;
        game->quest_stage = maximum_int(game->quest_stage, 3);
    }
    if (event->flag == 3) grant_gear(game, 3);
    if (event->flag == 4) {
        fantasy_party_member *mira =
            game_roster_member_mut(game, FANTASY_ROSTER_MIRA);
        if (mira)
            mira->learned_spells |=
                UINT32_C(1) << FANTASY_SPELL_THUNDER;
        grant_gear(game, 8);
        game->quest_stage = maximum_int(game->quest_stage, 5);
    }
    if (event->flag == 9) {
        grant_gear(game, 7);
        game->quest_stage = maximum_int(game->quest_stage, 6);
    }
    if (event->flag == 11)
        game->quest_stage = maximum_int(game->quest_stage, 7);
    if (event->kind == FANTASY_EVENT_DIALOGUE ||
        event->kind == FANTASY_EVENT_CUTSCENE)
        game->gil = saturating_add_int(game->gil, 12);
    telemetry_record_gil_change(game, gil_before);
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
    return event->flag >= 0 ? GAME_EVENT_QUEST : GAME_EVENT_CONFIRM;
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

static game_event use_service(game_state *game, int service_index)
{
    const fantasy_service_data *service;
    uint32_t world_bit;
    if (!game || service_index < 0 ||
        service_index >= FANTASY_SERVICE_COUNT)
        return GAME_EVENT_ERROR;
    service = &FANTASY_SERVICES[service_index];
    world_bit = UINT32_C(1) << (unsigned int)game->world_state;
    if ((service->world_mask & world_bit) == 0u) {
        set_message(game, "That service is closed in the current world state.");
        return GAME_EVENT_ERROR;
    }
    if (service->kind == FANTASY_SERVICE_SHOP) {
        game->mode = GAME_MODE_SHOP;
        game->shop_id = service_index;
        game->menu_index = 0;
        set_message(game, service->message);
        return GAME_EVENT_CONFIRM;
    }
    if (service->kind == FANTASY_SERVICE_INN) {
        int gil_before = game->gil;
        if (game->gil < service->cost) {
            set_message(game, "The party cannot afford this inn.");
            return GAME_EVENT_ERROR;
        }
        game->gil -= service->cost;
        telemetry_record_gil_change(game, gil_before);
        telemetry_increment(&game->telemetry.inn_visits);
        restore_party(game, true);
        game->checkpoint_world = game->world_state;
        game->checkpoint_zone = game->zone;
        game->checkpoint_x = game->player_x;
        game->checkpoint_y = game->player_y;
        set_message(game, service->message);
        return GAME_EVENT_REST;
    }
    if (service->kind == FANTASY_SERVICE_INFORMATION) {
        set_message(game, service->message);
        return GAME_EVENT_CONFIRM;
    }
    if (service->kind == FANTASY_SERVICE_FORMATION) {
        game_event result = game_open_formation(game);
        if (result != GAME_EVENT_ERROR)
            set_message(game, service->message);
        return result;
    }
    restore_party(game, true);
    game->checkpoint_world = game->world_state;
    game->checkpoint_zone = game->zone;
    game->checkpoint_x = game->player_x;
    game->checkpoint_y = game->player_y;
    set_message(game, service->message);
    return GAME_EVENT_REST;
}

static const fantasy_event_data *active_script_event(
    const game_state *game)
{
    if (!game || game->event_script < 0 ||
        game->event_script >= FANTASY_EVENT_COUNT)
        return NULL;
    if (FANTASY_EVENTS[game->event_script].kind !=
        FANTASY_EVENT_SCRIPT)
        return NULL;
    return &FANTASY_EVENTS[game->event_script];
}

static void clear_event_runtime(game_state *game)
{
    int index;
    if (!game) return;
    game->event_script = -1;
    game->event_pc = 0;
    game->event_wait = 0;
    game->event_choice = 0;
    game->event_audio_cue = -1;
    game->event_applied_mask = 0u;
    game->event_camera_x = 0;
    game->event_camera_y = 0;
    for (index = 0; index < FANTASY_EVENT_ACTOR_COUNT; ++index)
        game->event_actors[index] = (fantasy_event_actor){0, 0, 0, 0};
    for (index = 0; index < FANTASY_EVENT_VARIABLE_COUNT; ++index)
        game->event_variables[index] = 0;
    game->dialogue_event = -1;
    game->dialogue_line = 0;
    game->shop_id = -1;
}

static void mark_event_step(game_state *game, int step)
{
    if (game && step >= 0 && step < 32)
        game->event_applied_mask |=
            UINT32_C(1) << (unsigned int)step;
}

static bool event_step_was_applied(const game_state *game, int step)
{
    return game && step >= 0 && step < 32 &&
           (game->event_applied_mask &
            (UINT32_C(1) << (unsigned int)step)) != 0u;
}

static bool same_event_instruction(
    const fantasy_event_instruction *left,
    const fantasy_event_instruction *right)
{
    return left && right && left->op == right->op &&
           left->a == right->a && left->b == right->b &&
           left->c == right->c;
}

static bool skip_mutation_was_applied(
    const game_state *game, const fantasy_event_data *event,
    const fantasy_event_instruction *instruction)
{
    int step;
    if (!game || !event || !instruction)
        return false;
    if (instruction->op != FANTASY_EVENT_OP_GOODS &&
        instruction->op != FANTASY_EVENT_OP_MONEY &&
        instruction->op != FANTASY_EVENT_OP_WAGER &&
        !(instruction->op == FANTASY_EVENT_OP_VARIABLE &&
          instruction->a == 1) &&
        !(instruction->op == FANTASY_EVENT_OP_FLAG &&
          instruction->a == 2))
        return false;
    for (step = 0; step < event->script_count && step < 32; ++step)
        if (event_step_was_applied(game, step) &&
            same_event_instruction(
                instruction,
                &FANTASY_EVENT_INSTRUCTIONS[
                    event->script_start + step]))
            return true;
    return false;
}

static bool board_script_vehicle(game_state *game, int vehicle)
{
    const fantasy_vehicle_data *data;
    uint32_t bit;
    uint32_t world_bit;
    int distance;
    if (!game || vehicle < 0 || vehicle >= FANTASY_VEHICLE_COUNT ||
        game->vehicle_mode != 0)
        return false;
    data = &FANTASY_VEHICLES[vehicle];
    bit = UINT32_C(1) << (unsigned int)vehicle;
    world_bit = UINT32_C(1) << (unsigned int)game->world_state;
    distance =
        (game->vehicle_x[vehicle] > game->player_x ?
         game->vehicle_x[vehicle] - game->player_x :
         game->player_x - game->vehicle_x[vehicle]) +
        (game->vehicle_y[vehicle] > game->player_y ?
         game->vehicle_y[vehicle] - game->player_y :
         game->player_y - game->vehicle_y[vehicle]);
    if ((game->vehicle_unlocked & bit) == 0u ||
        (data->world_mask & world_bit) == 0u ||
        game->vehicle_zone[vehicle] != game->zone ||
        distance > 1)
        return false;
    game->vehicle_mode = vehicle + 1;
    game->player_x = game->vehicle_x[vehicle];
    game->player_y = game->vehicle_y[vehicle];
    game->party_zone[game->active_party_group] = game->zone;
    game->party_x[game->active_party_group] = game->player_x;
    game->party_y[game->active_party_group] = game->player_y;
    game->party_vehicle[game->active_party_group] =
        game->vehicle_mode;
    game->party_position_mask |=
        UINT32_C(1) << (unsigned int)game->active_party_group;
    reset_encounter_cadence(game);
    return true;
}

static bool inspect_event_state(
    game_state *game, const fantasy_event_instruction *instruction)
{
    const fantasy_party_member *member;
    int event;
    int flag;
    int step;
    int value;
    if (!game || !instruction ||
        instruction->a < 0 ||
        instruction->a >= FANTASY_EVENT_VARIABLE_COUNT)
        return false;
    switch ((fantasy_event_state_kind)instruction->b) {
    case FANTASY_EVENT_STATE_INVENTORY:
        if (instruction->c < 0 ||
            instruction->c >= FANTASY_INVENTORY_COUNT)
            return false;
        value = game->inventory[instruction->c];
        break;
    case FANTASY_EVENT_STATE_PARTY_OWNER:
        member = game_roster_member(game, instruction->c);
        if (!member) return false;
        value = member->party_owner;
        break;
    case FANTASY_EVENT_STATE_ROSTER_STATE:
        if (instruction->c < 0 ||
            instruction->c >= FANTASY_ROSTER_COUNT)
            return false;
        value = (int)game_roster_state(game, instruction->c);
        break;
    case FANTASY_EVENT_STATE_BOSS_STATE:
        if (instruction->c < 0 ||
            instruction->c >= FANTASY_ENCOUNTER_COUNT)
            return false;
        flag = -1;
        for (event = 0; event < FANTASY_EVENT_COUNT; ++event) {
            const fantasy_event_data *candidate =
                &FANTASY_EVENTS[event];
            if (candidate->kind == FANTASY_EVENT_BOSS &&
                candidate->arg == instruction->c &&
                candidate->flag >= 0) {
                flag = candidate->flag;
                break;
            }
            if (candidate->kind != FANTASY_EVENT_SCRIPT ||
                candidate->flag < 0)
                continue;
            for (step = 0;
                 step < candidate->script_count; ++step) {
                const fantasy_event_instruction *operation =
                    &FANTASY_EVENT_INSTRUCTIONS[
                        candidate->script_start + step];
                if (operation->op == FANTASY_EVENT_OP_BATTLE &&
                    operation->a == instruction->c) {
                    flag = candidate->flag;
                    break;
                }
            }
            if (flag >= 0) break;
        }
        if (flag < 0) return false;
        value = story_flag_index_is_set(game, flag) ? 1 : 0;
        break;
    case FANTASY_EVENT_STATE_WORLD_STATE:
        if (instruction->c != 0) return false;
        value = (int)game->world_state;
        break;
    case FANTASY_EVENT_STATE_OBJECTIVE:
        if (instruction->c != 0) return false;
        value = game->quest_stage;
        break;
    default:
        return false;
    }
    game->event_variables[instruction->a] = value;
    return true;
}

static bool apply_event_operation(
    game_state *game, const fantasy_event_instruction *instruction)
{
    uint32_t bit;
    int index;
    if (!game || !instruction) return false;
    switch (instruction->op) {
    case FANTASY_EVENT_OP_ACTOR_SPAWN:
        game->event_actors[instruction->a] =
            (fantasy_event_actor){
                instruction->b, instruction->c, 0, 1
            };
        return true;
    case FANTASY_EVENT_OP_ACTOR_MOVE:
        game->event_actors[instruction->a].x = instruction->b;
        game->event_actors[instruction->a].y = instruction->c;
        return true;
    case FANTASY_EVENT_OP_ACTOR_POSE:
        game->event_actors[instruction->a].pose = instruction->b;
        game->event_actors[instruction->a].visible = instruction->c;
        return true;
    case FANTASY_EVENT_OP_PARTY:
        return game_party_assign_owner(
            game, instruction->a, instruction->b, instruction->c);
    case FANTASY_EVENT_OP_ROSTER:
        return game_roster_set_condition(
            game, instruction->a,
            (fantasy_roster_condition)instruction->b);
    case FANTASY_EVENT_OP_CAMERA:
        game->event_camera_x = instruction->a;
        game->event_camera_y = instruction->b;
        return true;
    case FANTASY_EVENT_OP_AUDIO:
        game->event_audio_cue = instruction->a;
        return true;
    case FANTASY_EVENT_OP_EFFECT:
        game->flash_ticks =
            maximum_int(game->flash_ticks, instruction->a);
        return true;
    case FANTASY_EVENT_OP_FLAG:
        return story_flag_assign(
            game, instruction->b,
            instruction->a == 0 ? true :
            (instruction->a == 1 ? false :
             !story_flag_index_is_set(game, instruction->b)));
    case FANTASY_EVENT_OP_VARIABLE:
        if (instruction->a == 0)
            game->event_variables[instruction->b] = instruction->c;
        else
            game->event_variables[instruction->b] =
                add_clamped_int(
                    game->event_variables[instruction->b],
                    instruction->c);
        return true;
    case FANTASY_EVENT_OP_GOODS:
        if (instruction->a == 0) {
            int before = game->inventory[instruction->b];
            game->inventory[instruction->b] =
                minimum_int(
                    99,
                    saturating_add_int(
                        game->inventory[instruction->b],
                        instruction->c));
            if (game->inventory[instruction->b] > before)
                telemetry_add_u32(
                    &game->telemetry.items_acquired,
                    (uint32_t)(
                        game->inventory[instruction->b] - before));
        } else {
            uint8_t before = game->gear_inventory[instruction->b];
            int quantity =
                (int)game->gear_inventory[instruction->b] +
                instruction->c;
            game->gear_inventory[instruction->b] =
                (uint8_t)minimum_int(99, quantity);
            game->gear_owned |=
                UINT32_C(1) << (unsigned int)instruction->b;
            if (game->gear_inventory[instruction->b] > before)
                telemetry_add_u32(
                    &game->telemetry.gear_acquired,
                    (uint32_t)(
                        game->gear_inventory[instruction->b] - before));
        }
        return true;
    case FANTASY_EVENT_OP_MONEY:
        index = game->gil;
        game->gil = saturating_add_int(game->gil, instruction->a);
        if (game->gil < 0) game->gil = 0;
        telemetry_record_gil_change(game, index);
        return true;
    case FANTASY_EVENT_OP_WAGER:
        if (game->gil < instruction->b) {
            game->event_variables[instruction->a] = 0;
            set_message(game, "The party cannot cover the posted stake.");
            return true;
        }
        index = game->gil;
        game->gil -= instruction->b;
        game->event_variables[instruction->a] = 1;
        telemetry_record_gil_change(game, index);
        set_message(game, "The witness ledger holds the posted stake.");
        return true;
    case FANTASY_EVENT_OP_TRANSITION:
        game->zone = instruction->a;
        game->player_x = instruction->b;
        game->player_y = instruction->c;
        game->vehicle_mode = 0;
        game->party_zone[game->active_party_group] = game->zone;
        game->party_x[game->active_party_group] = game->player_x;
        game->party_y[game->active_party_group] = game->player_y;
        game->party_vehicle[game->active_party_group] = 0;
        game->party_position_mask |=
            UINT32_C(1) << (unsigned int)game->active_party_group;
        reset_encounter_cadence(game);
        return tile_terrain(game_zone_tile(
                   game, game->player_x, game->player_y)) ==
               FANTASY_TERRAIN_LAND;
    case FANTASY_EVENT_OP_VEHICLE:
        index = instruction->b;
        bit = UINT32_C(1) << (unsigned int)index;
        if (instruction->a == 0) {
            game->vehicle_unlocked |= bit;
            if (index == 0) game->world_flags |= WORLD_FLAG_SKIFF;
            return true;
        }
        if (instruction->a == 1)
            return board_script_vehicle(game, index);
        if (game->vehicle_mode != index + 1) return false;
        {
            game_mode old_mode = game->mode;
            game_event result;
            game->mode = GAME_MODE_WORLD;
            result = game_vehicle_action(game);
            game->mode = old_mode;
            return result != GAME_EVENT_ERROR &&
                   result != GAME_EVENT_NONE;
        }
    case FANTASY_EVENT_OP_WORLD:
        return game_set_world_state(
            game, (fantasy_world_state)instruction->a,
            instruction->b, instruction->c / 256,
            instruction->c % 256);
    case FANTASY_EVENT_OP_PARTY_SWITCH:
        return game_switch_party_group(game, instruction->a);
    case FANTASY_EVENT_OP_CHECKPOINT:
        if (instruction->a == 0) {
            game->world_state = game->checkpoint_world;
            game->zone = game->checkpoint_zone;
            game->player_x = game->checkpoint_x;
            game->player_y = game->checkpoint_y;
            game->vehicle_mode = 0;
            game->party_zone[game->active_party_group] = game->zone;
            game->party_x[game->active_party_group] = game->player_x;
            game->party_y[game->active_party_group] = game->player_y;
            game->party_vehicle[game->active_party_group] = 0;
            reset_encounter_cadence(game);
        } else {
            game->checkpoint_world = game->world_state;
            game->checkpoint_zone = game->zone;
            game->checkpoint_x = game->player_x;
            game->checkpoint_y = game->player_y;
        }
        return true;
    case FANTASY_EVENT_OP_OBJECTIVE:
        game->quest_stage = maximum_int(
            game->quest_stage, instruction->a);
        set_message(game, instruction->text);
        return true;
    case FANTASY_EVENT_OP_CINEMATIC:
        {
            const fantasy_cinematic_data *cinematic;
            index = game_cinematic_find(instruction->text);
            cinematic = game_cinematic_at(index);
            if (!cinematic ||
                !apply_cinematic_postcondition(game, index))
                return false;
            set_message(game, cinematic->completion_message);
            return true;
        }
    case FANTASY_EVENT_OP_FORM:
        {
            fantasy_party_member *member =
                game_roster_member_mut(game, instruction->a);
            if (!member) return false;
            if (instruction->b < 0)
                return member->form < 0 ||
                       game_clear_form(game, instruction->a);
            return member->form == instruction->b ||
                   game_apply_form(
                       game, instruction->a, instruction->b);
        }
    case FANTASY_EVENT_OP_INSPECT:
        return inspect_event_state(game, instruction);
    default:
        return false;
    }
}

static bool event_branch_condition(
    const game_state *game,
    const fantasy_event_instruction *instruction)
{
    if (!game || !instruction) return false;
    if (instruction->op == FANTASY_EVENT_OP_BRANCH)
        return instruction->a >= 0 &&
               instruction->a < FANTASY_EVENT_VARIABLE_COUNT &&
               game->event_variables[instruction->a] ==
                   instruction->b;
    if (instruction->op == FANTASY_EVENT_OP_BRANCH_FLAG)
        return (instruction->a == 0 || instruction->a == 1) &&
               instruction->b >= 0 &&
               instruction->b < FANTASY_STORY_FLAG_COUNT &&
               story_flag_index_is_set(game, instruction->b) ==
                   (instruction->a == 1);
    return false;
}

static game_event finish_event_script(game_state *game)
{
    const fantasy_event_data *event = active_script_event(game);
    bool completed_before_reward;
    int flag;
    if (!event) {
        clear_event_runtime(game);
        game->mode = GAME_MODE_WORLD;
        set_message(game, "The invalid event continuation was closed safely.");
        return GAME_EVENT_ERROR;
    }
    flag = event->flag;
    completed_before_reward =
        flag >= 0 && story_flag_index_is_set(game, flag);
    apply_event_reward(game, event);
    if (completed_before_reward)
        telemetry_increment(&game->telemetry.events_completed);
    game->flash_ticks = 0;
    clear_event_runtime(game);
    game->mode = GAME_MODE_WORLD;
    set_message(game, "The authored scene settles into the world state.");
    return flag >= 0 ? GAME_EVENT_QUEST : GAME_EVENT_CONFIRM;
}

static game_event event_script_fault(game_state *game)
{
    if (game) {
        game->mode = GAME_MODE_EVENT;
        set_message(game, "The authored event reached an invalid runtime boundary.");
    }
    return GAME_EVENT_ERROR;
}

static game_event run_event_script(game_state *game)
{
    const fantasy_event_data *event;
    if (!game) return GAME_EVENT_NONE;
    event = active_script_event(game);
    if (!event) return event_script_fault(game);
    if (game->event_wait > 0) {
        game->mode = GAME_MODE_EVENT;
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_DIALOGUE) {
        game->dialogue_event = -1;
        game->dialogue_line = 0;
    }
    game->mode = GAME_MODE_EVENT;
    while (game->event_script >= 0) {
        const fantasy_event_instruction *instruction;
        int step = game->event_pc;
        if (step < 0 || step >= event->script_count ||
            event->script_start + step < 0 ||
            event->script_start + step >=
                FANTASY_EVENT_INSTRUCTION_COUNT)
            return event_script_fault(game);
        instruction =
            &FANTASY_EVENT_INSTRUCTIONS[event->script_start + step];
        switch (instruction->op) {
        case FANTASY_EVENT_OP_DIALOGUE:
            mark_event_step(game, step);
            game->event_pc++;
            game->mode = GAME_MODE_DIALOGUE;
            game->dialogue_event = game->event_script;
            game->dialogue_line = 0;
            set_message(game, instruction->text);
            return GAME_EVENT_CONFIRM;
        case FANTASY_EVENT_OP_CHOICE:
            game->mode = GAME_MODE_CHOICE;
            game->event_choice = 0;
            set_message(game, instruction->text);
            return GAME_EVENT_CONFIRM;
        case FANTASY_EVENT_OP_CAMERA:
            if (!apply_event_operation(game, instruction))
                return event_script_fault(game);
            mark_event_step(game, step);
            game->event_pc++;
            if (instruction->c > 0) {
                game->event_wait = instruction->c;
                return GAME_EVENT_CONFIRM;
            }
            break;
        case FANTASY_EVENT_OP_WAIT:
            mark_event_step(game, step);
            game->event_pc++;
            game->event_wait = instruction->a;
            return GAME_EVENT_CONFIRM;
        case FANTASY_EVENT_OP_BATTLE:
            mark_event_step(game, step);
            game->event_pc++;
            game->mode = GAME_MODE_WORLD;
            {
                game_event result =
                    game_begin_encounter_id(game, instruction->a);
                if (result == GAME_EVENT_NONE ||
                    result == GAME_EVENT_ERROR) {
                    game->mode = GAME_MODE_EVENT;
                    return event_script_fault(game);
                }
                return result;
            }
        case FANTASY_EVENT_OP_BRANCH:
            mark_event_step(game, step);
            game->event_pc =
                event_branch_condition(game, instruction) ?
                instruction->c : step + 1;
            break;
        case FANTASY_EVENT_OP_BRANCH_FLAG:
            mark_event_step(game, step);
            game->event_pc =
                event_branch_condition(game, instruction) ?
                instruction->c : step + 1;
            break;
        case FANTASY_EVENT_OP_SERVICE:
            mark_event_step(game, step);
            game->event_pc++;
            game->mode = GAME_MODE_WORLD;
            {
                game_event result = use_service(game, instruction->a);
                if (result == GAME_EVENT_ERROR ||
                    result == GAME_EVENT_NONE) {
                    game->mode = GAME_MODE_EVENT;
                    return result;
                }
                if (game->mode == GAME_MODE_WORLD)
                    game->mode = GAME_MODE_EVENT;
                return result;
            }
        case FANTASY_EVENT_OP_CINEMATIC:
            {
                game_event result;
                mark_event_step(game, step);
                game->event_pc++;
                result = game_begin_cinematic_id(
                    game, instruction->text);
                if (game->mode == GAME_MODE_CINEMATIC)
                    return result;
                if (result != GAME_EVENT_CONFIRM)
                    return event_script_fault(game);
                game->mode = GAME_MODE_EVENT;
                break;
            }
        case FANTASY_EVENT_OP_END:
            mark_event_step(game, step);
            return finish_event_script(game);
        default:
            if (!apply_event_operation(game, instruction))
                return event_script_fault(game);
            mark_event_step(game, step);
            game->event_pc++;
            game->mode = GAME_MODE_EVENT;
            break;
        }
    }
    return GAME_EVENT_NONE;
}

static game_event continue_event_choice(game_state *game)
{
    const fantasy_event_data *event = active_script_event(game);
    const fantasy_event_instruction *instruction;
    int step;
    if (!event || game->mode != GAME_MODE_CHOICE)
        return GAME_EVENT_NONE;
    step = game->event_pc;
    if (step < 0 || step >= event->script_count)
        return event_script_fault(game);
    instruction =
        &FANTASY_EVENT_INSTRUCTIONS[event->script_start + step];
    if (instruction->op != FANTASY_EVENT_OP_CHOICE)
        return event_script_fault(game);
    game->event_variables[instruction->a] =
        game->event_choice == 0 ? instruction->b : instruction->c;
    mark_event_step(game, step);
    game->event_pc++;
    game->mode = GAME_MODE_EVENT;
    return run_event_script(game);
}

static game_event start_event_script(game_state *game, int event_index)
{
    const fantasy_event_data *event;
    if (!game || event_index < 0 || event_index >= FANTASY_EVENT_COUNT)
        return GAME_EVENT_ERROR;
    event = &FANTASY_EVENTS[event_index];
    if (event->kind != FANTASY_EVENT_SCRIPT ||
        event->script_start < 0 || event->script_count < 1)
        return GAME_EVENT_ERROR;
    clear_event_runtime(game);
    game->event_script = event_index;
    game->event_pc = 0;
    game->mode = GAME_MODE_EVENT;
    clear_standard_attack(game);
    return run_event_script(game);
}

static game_event skip_event_script(game_state *game)
{
    const fantasy_event_data *event = active_script_event(game);
    int index = 0;
    int guard = 0;
    if (!event || event->skip_start < 0 || event->skip_count < 1)
        return event_script_fault(game);
    game->mode = GAME_MODE_EVENT;
    game->event_wait = 0;
    game->dialogue_event = -1;
    game->dialogue_line = 0;
    game->shop_id = -1;
    while (index >= 0 && index < event->skip_count &&
           guard++ <= event->skip_count) {
        const fantasy_event_instruction *instruction =
            &FANTASY_EVENT_INSTRUCTIONS[event->skip_start + index];
        if (instruction->op == FANTASY_EVENT_OP_END)
            return finish_event_script(game);
        if (instruction->op == FANTASY_EVENT_OP_BRANCH) {
            index =
                event_branch_condition(game, instruction) ?
                instruction->c : index + 1;
            continue;
        }
        if (instruction->op == FANTASY_EVENT_OP_BRANCH_FLAG) {
            index =
                event_branch_condition(game, instruction) ?
                instruction->c : index + 1;
            continue;
        }
        if (skip_mutation_was_applied(game, event, instruction))
            index++;
        else if (!apply_event_operation(game, instruction))
            return event_script_fault(game);
        else
            index++;
    }
    return event_script_fault(game);
}

game_event game_action(game_state *game)
{
    const fantasy_event_data *event;
    int event_index;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_confirm_battle_command(game);
    if (game->mode == GAME_MODE_CINEMATIC)
        return continue_cinematic(game);
    if (game->mode == GAME_MODE_CHRONICLE)
        return begin_cinematic(game, game->chronicle_cursor, true);
    if (game->mode == GAME_MODE_PROTECTED_LEDGER) {
        fantasy_protected_record_kind kind =
            (fantasy_protected_record_kind)game->menu_index;
        set_message(
            game,
            game_protected_record_owned(game, kind, game->menu_slot) ?
            game_protected_record_description(
                kind, game->menu_slot) :
            "That protected record has not been discovered.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_DIALOGUE)
        return game->event_script >= 0 ?
               run_event_script(game) : continue_dialogue(game);
    if (game->mode == GAME_MODE_EVENT) return run_event_script(game);
    if (game->mode == GAME_MODE_CHOICE)
        return continue_event_choice(game);
    if (game->mode == GAME_MODE_MENU) return game_menu_action(game, 0);
    if (game->mode == GAME_MODE_FORMATION)
        return game_formation_assign_selected(game);
    if (game->mode == GAME_MODE_SHOP) {
        set_message(game, "Choose a listed good, or close the shop.");
        return GAME_EVENT_CONFIRM;
    }
    game->party_zone[game->active_party_group] = game->zone;
    game->party_x[game->active_party_group] = game->player_x;
    game->party_y[game->active_party_group] = game->player_y;
    game->party_vehicle[game->active_party_group] = game->vehicle_mode;
    game->party_position_mask |=
        UINT32_C(1) << (unsigned int)game->active_party_group;
    event_index = event_at_or_near(game);
    if (event_index < 0) {
        set_message(game, "There is nothing to interact with here.");
        return GAME_EVENT_ERROR;
    }
    event = &FANTASY_EVENTS[event_index];
    if (!story_mask_satisfied(game, event->requires)) {
        set_message(game, "A missing quest flag seals this route or event.");
        return GAME_EVENT_ERROR;
    }
    if (story_mask_overlaps(game, event->forbids)) {
        set_message(game, "A completed world change closes this event.");
        return GAME_EVENT_ERROR;
    }
    if (event->kind == FANTASY_EVENT_TRANSITION) {
        game->zone = event->next_zone;
        game->player_x = event->next_x;
        game->player_y = event->next_y;
        game->vehicle_mode = 0;
        game->party_zone[game->active_party_group] = game->zone;
        game->party_x[game->active_party_group] = game->player_x;
        game->party_y[game->active_party_group] = game->player_y;
        game->party_vehicle[game->active_party_group] = 0;
        reset_encounter_cadence(game);
        set_message(game, event->lines[0]);
        return GAME_EVENT_CONFIRM;
    }
    if (event->kind == FANTASY_EVENT_SHOP) {
        return use_service(game, event->arg);
    }
    if (event->kind == FANTASY_EVENT_SAVE_POINT) {
        return use_service(game, event->arg);
    }
    if (event->kind == FANTASY_EVENT_SERVICE) {
        return use_service(game, event->arg);
    }
    if (event->kind == FANTASY_EVENT_VEHICLE) {
        uint32_t bit =
            UINT32_C(1) << (unsigned int)event->arg;
        if (!story_flag_index_is_set(game, event->flag))
            apply_event_reward(game, event);
        game->vehicle_unlocked |= bit;
        if (event->arg == 0) game->world_flags |= WORLD_FLAG_SKIFF;
        return game_vehicle_action(game);
    }
    if (event->kind == FANTASY_EVENT_CHEST) {
        int before;
        if (story_flag_index_is_set(game, event->flag)) {
            set_message(game, "The authored chest is already empty.");
            return GAME_EVENT_CONFIRM;
        }
        apply_event_reward(game, event);
        if (event->arg >= 0 && event->arg < FANTASY_INVENTORY_COUNT) {
            before = game->inventory[event->arg];
            game->inventory[event->arg] = minimum_int(99,
                game->inventory[event->arg] + (event->arg == 1 ? 2 : 1));
            if (game->inventory[event->arg] > before)
                telemetry_add_u32(
                    &game->telemetry.items_acquired,
                    (uint32_t)(game->inventory[event->arg] - before));
        }
        set_message(game, event->lines[0]);
        return GAME_EVENT_QUEST;
    }
    if (event->kind == FANTASY_EVENT_BOSS) {
        if (story_flag_index_is_set(game, event->flag)) {
            set_message(game, "Only a quiet crystal scar remains here.");
            return GAME_EVENT_CONFIRM;
        }
        return game_begin_encounter_id(game, event->arg);
    }
    if (event->kind == FANTASY_EVENT_SCRIPT) {
        if (story_flag_index_is_set(game, event->flag)) {
            set_message(game, "This authored scene is already complete.");
            return GAME_EVENT_CONFIRM;
        }
        return start_event_script(game, event_index);
    }
    if (story_flag_index_is_set(game, event->flag)) {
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
    int entry_index;
    int gil_before;
    if (!game || game->mode != GAME_MODE_SHOP)
        return GAME_EVENT_NONE;
    entry_index = service_shop_entry(game, slot);
    if (entry_index < 0 || entry_index >= FANTASY_SHOP_COUNT)
        return GAME_EVENT_NONE;
    entry = &FANTASY_SHOP[entry_index];
    if (game->gil < entry->price) {
        set_message(game, "The party does not have enough gil.");
        return GAME_EVENT_ERROR;
    }
    if (entry->item >= 0 && game->inventory[entry->item] >= 99) {
        set_message(game, "That inventory stack is full.");
        return GAME_EVENT_ERROR;
    }
    if (entry->gear >= 0 &&
        game->gear_inventory[entry->gear] >= 99u) {
        set_message(game, "That equipment stack is full.");
        return GAME_EVENT_ERROR;
    }
    gil_before = game->gil;
    game->gil -= entry->price;
    telemetry_record_gil_change(game, gil_before);
    telemetry_increment(&game->telemetry.purchases);
    if (entry->item >= 0) {
        game->inventory[entry->item]++;
        telemetry_increment(&game->telemetry.items_acquired);
    }
    if (entry->gear >= 0) {
        game->gear_owned |= UINT32_C(1) << (unsigned int)entry->gear;
        game->gear_inventory[entry->gear]++;
        telemetry_increment(&game->telemetry.gear_acquired);
    }
    (void)snprintf(game->message, sizeof game->message,
                   "Purchased %s for %d gil.", entry->name, entry->price);
    return GAME_EVENT_PURCHASE;
}

game_event game_shop_move(game_state *game, int direction)
{
    int count;

    if (!game || game->mode != GAME_MODE_SHOP || direction == 0)
        return GAME_EVENT_NONE;
    count = game_service_shop_count(game);
    if (count < 1) return GAME_EVENT_ERROR;
    game->menu_index += direction < 0 ? -1 : 1;
    if (game->menu_index < 0) game->menu_index = count - 1;
    game->menu_index %= count;
    (void)snprintf(
        game->message, sizeof game->message,
        "Shop focus: %s for %d gil.",
        game_service_shop_name(game, game->menu_index),
        game_service_shop_price(game, game->menu_index));
    return GAME_EVENT_CONFIRM;
}

static bool gear_compatible(const fantasy_party_member *member, int gear)
{
    const fantasy_roster_data *data = member_roster_data(member);
    if (!data || gear < 0 || gear >= FANTASY_GEAR_COUNT)
        return false;
    return (data->equipment_mask &
            (UINT32_C(1) << (unsigned int)gear)) != 0u;
}

static bool member_loadout_locked(const fantasy_party_member *member)
{
    const fantasy_roster_data *data = member_roster_data(member);
    const fantasy_form_data *form = member_form_data(member);
    return !data || data->equipment_locked ||
           (form && form->equipment_locked);
}

static int equipped_gear_count(const game_state *game, int gear)
{
    int count = 0;
    int roster;
    int slot;
    if (!game || gear < 0 || gear >= FANTASY_GEAR_COUNT) return 0;
    for (roster = 0; roster < FANTASY_ROSTER_COUNT; ++roster)
        for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot)
            if (member_gear_index(&game->party[roster], slot) == gear)
                count++;
    return count;
}

static bool gear_slot_accepts(const fantasy_party_member *member,
                              int slot, int gear)
{
    const fantasy_gear_data *item;
    if (slot < 0 || slot >= FANTASY_LOADOUT_SLOT_COUNT ||
        gear < 0 || gear >= FANTASY_GEAR_COUNT ||
        !gear_compatible(member, gear))
        return false;
    item = &FANTASY_GEAR[gear];
    if (slot == 0) return item->slot == FANTASY_GEAR_SLOT_WEAPON;
    if (slot == 1)
        return item->slot == FANTASY_GEAR_SLOT_OFFHAND ||
               (item->slot == FANTASY_GEAR_SLOT_WEAPON &&
                (game_member_gear_hooks(member) &
                 FANTASY_GEAR_HOOK_DUAL_WIELD) != 0u);
    if (slot == 2) return item->slot == FANTASY_GEAR_SLOT_HEAD;
    if (slot == 3) return item->slot == FANTASY_GEAR_SLOT_BODY;
    return item->slot == FANTASY_GEAR_SLOT_RELIC;
}

bool game_gear_eligible(
    const game_state *game, int roster_id, int slot, int gear)
{
    const fantasy_party_member *member =
        game_roster_member(game, roster_id);
    if (!member || slot < 0 ||
        slot >= FANTASY_LOADOUT_SLOT_COUNT ||
        gear < FANTASY_GEAR_NONE || gear >= FANTASY_GEAR_COUNT ||
        member_loadout_locked(member))
        return false;
    if (gear == FANTASY_GEAR_NONE) return true;
    if (slot == 1 && member->weapon >= 0 &&
        (FANTASY_GEAR[member->weapon].hooks &
         FANTASY_GEAR_HOOK_TWO_HAND) != 0u)
        return false;
    return gear_slot_accepts(member, slot, gear);
}

bool game_next_eligible_gear(
    const game_state *game, int roster_id, int slot, int *gear)
{
    const fantasy_party_member *member =
        game_roster_member(game, roster_id);
    int current;
    int offset;
    if (!game || !member || !gear ||
        slot < 0 || slot >= FANTASY_LOADOUT_SLOT_COUNT ||
        member_loadout_locked(member))
        return false;
    current = member_gear_index(member, slot);
    for (offset = 1; offset < FANTASY_GEAR_COUNT + 1; ++offset) {
        int candidate =
            ((current + 1 + offset) %
             (FANTASY_GEAR_COUNT + 1)) - 1;
        if (!game_gear_eligible(
                game, roster_id, slot, candidate))
            continue;
        if (candidate >= 0) {
            uint32_t bit =
                UINT32_C(1) << (unsigned int)candidate;
            if ((game->gear_owned & bit) == 0u ||
                game->gear_inventory[candidate] == 0u ||
                equipped_gear_count(game, candidate) >=
                    (int)game->gear_inventory[candidate])
                continue;
        }
        *gear = candidate;
        return true;
    }
    return false;
}

bool game_gear_preview(
    const game_state *game, int roster_id, int slot, int gear,
    fantasy_gear_preview *preview)
{
    game_state candidate;
    const fantasy_party_member *before;
    const fantasy_party_member *after;
    if (!game || !preview ||
        !game_gear_eligible(game, roster_id, slot, gear))
        return false;
    before = game_roster_member(game, roster_id);
    candidate = *game;
    if (!game_equip_gear(&candidate, roster_id, slot, gear))
        return false;
    after = game_roster_member(&candidate, roster_id);
    if (!before || !after) return false;
    *preview = (fantasy_gear_preview){
        .gear = gear,
        .attack_delta =
            game_member_attack(after) - game_member_attack(before),
        .defense_delta =
            game_member_defense(after) - game_member_defense(before),
        .magic_delta =
            game_member_magic(after) - game_member_magic(before),
        .magic_defense_delta =
            game_member_magic_defense(after) -
            game_member_magic_defense(before),
        .speed_delta = after->speed - before->speed,
        .hit_delta =
            game_member_hit(after) - game_member_hit(before),
        .evasion_delta =
            game_member_evasion(after) - game_member_evasion(before),
        .weapon_style = game_weapon_style(after),
        .clears_offhand =
            before->offhand >= 0 && after->offhand < 0
    };
    return true;
}

static void refresh_member_loadout(fantasy_party_member *member)
{
    uint32_t immunities;
    fantasy_status status;
    if (!member) return;
    if (member->offhand >= 0 &&
        member->offhand < FANTASY_GEAR_COUNT &&
        FANTASY_GEAR[member->offhand].slot ==
            FANTASY_GEAR_SLOT_WEAPON &&
        (game_member_gear_hooks(member) &
         FANTASY_GEAR_HOOK_DUAL_WIELD) == 0u)
        member->offhand = -1;
    if (member->weapon >= 0 &&
        member->weapon < FANTASY_GEAR_COUNT &&
        (FANTASY_GEAR[member->weapon].hooks &
         FANTASY_GEAR_HOOK_TWO_HAND) != 0u)
        member->offhand = -1;
    member->max_hp = expected_member_max_hp(member);
    member->max_mp = expected_member_max_mp(member);
    member->hp = minimum_int(member->hp, member->max_hp);
    member->mp = minimum_int(member->mp, member->max_mp);
    member->speed = expected_member_speed(member);
    immunities = game_member_status_immunities(member);
    for (status = FANTASY_STATUS_KO;
         status < FANTASY_STATUS_COUNT;
         status = (fantasy_status)(status + 1))
        if ((immunities & FANTASY_STATUS_BIT(status)) != 0u)
            remove_status(&member->statuses, member->status_ticks, status);
}

bool game_equip_gear(game_state *game, int roster_id, int slot, int gear)
{
    fantasy_party_member *member;
    int *address;
    if (!game || game->mode == GAME_MODE_ENCOUNTER ||
        slot < 0 || slot >= FANTASY_LOADOUT_SLOT_COUNT ||
        gear < FANTASY_GEAR_NONE || gear >= FANTASY_GEAR_COUNT)
        return false;
    member = game_roster_member_mut(game, roster_id);
    address = member_gear_address(member, slot);
    if (!member || !address || member_loadout_locked(member)) return false;
    if (*address == gear) return true;
    if (gear >= 0) {
        uint32_t bit = UINT32_C(1) << (unsigned int)gear;
        if ((game->gear_owned & bit) == 0u ||
            game->gear_inventory[gear] == 0u ||
            !game_gear_eligible(
                game, roster_id, slot, gear) ||
            equipped_gear_count(game, gear) >=
                (int)game->gear_inventory[gear])
            return false;
        if (slot == 1 && member->weapon >= 0 &&
            (FANTASY_GEAR[member->weapon].hooks &
             FANTASY_GEAR_HOOK_TWO_HAND) != 0u)
            return false;
    }
    *address = gear;
    refresh_member_loadout(member);
    return true;
}

bool game_equip_summon(game_state *game, int roster_id, int summon)
{
    fantasy_party_member *member;
    const fantasy_roster_data *data;
    if (!game || game->mode == GAME_MODE_ENCOUNTER ||
        summon < -1 || summon >= FANTASY_SUMMON_COUNT)
        return false;
    member = game_roster_member_mut(game, roster_id);
    data = member_roster_data(member);
    if (!member || !data || member_loadout_locked(member) ||
        (summon >= 0 &&
         (data->summon_mask &
          (UINT32_C(1) << (unsigned int)summon)) == 0u))
        return false;
    member->equipped_summon = summon;
    return true;
}

bool game_remove_all_gear(game_state *game, int roster_id)
{
    fantasy_party_member *member;
    int slot;
    if (!game || game->mode == GAME_MODE_ENCOUNTER) return false;
    member = game_roster_member_mut(game, roster_id);
    if (!member || member_loadout_locked(member)) return false;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot)
        *member_gear_address(member, slot) = -1;
    refresh_member_loadout(member);
    return true;
}

static int gear_optimize_score(const fantasy_gear_data *gear, int slot)
{
    int score;
    if (!gear) return INT_MIN;
    score = gear->attack * (slot == 0 || slot == 1 ? 5 : 2) +
            gear->magic_power * 4 + gear->defense * 4 +
            gear->magic_defense * 3 + gear->speed * 3 +
            gear->max_hp / 4 + gear->max_mp / 2 +
            gear->hit + gear->evasion;
    if (gear->hooks != 0u) score += 8;
    if (gear->status_immunities != 0u) score += 6;
    if (gear->resist_elements != 0u ||
        gear->immune_elements != 0u ||
        gear->absorb_elements != 0u)
        score += 6;
    return score;
}

bool game_optimize_gear(game_state *game, int roster_id)
{
    fantasy_party_member *member;
    int slot;
    if (!game || game->mode == GAME_MODE_ENCOUNTER) return false;
    member = game_roster_member_mut(game, roster_id);
    if (!member || member_loadout_locked(member)) return false;
    if (!game_remove_all_gear(game, roster_id)) return false;
    for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
        int best = -1;
        int best_score = INT_MIN;
        int gear;
        for (gear = 0; gear < FANTASY_GEAR_COUNT; ++gear) {
            int score;
            if (!gear_slot_accepts(member, slot, gear) ||
                (game->gear_owned &
                 (UINT32_C(1) << (unsigned int)gear)) == 0u ||
                equipped_gear_count(game, gear) >=
                    (int)game->gear_inventory[gear])
                continue;
            score = gear_optimize_score(&FANTASY_GEAR[gear], slot);
            if (score > best_score) {
                best = gear;
                best_score = score;
            }
        }
        if (best >= 0)
            (void)game_equip_gear(game, roster_id, slot, best);
    }
    return true;
}

game_event game_menu_move_slot(game_state *game, int direction)
{
    if (!game || game->mode != GAME_MODE_MENU || direction == 0)
        return GAME_EVENT_NONE;
    game->menu_slot += direction < 0 ? -1 : 1;
    if (game->menu_slot < 0)
        game->menu_slot = FANTASY_LOADOUT_SLOT_COUNT;
    game->menu_slot %= FANTASY_LOADOUT_SLOT_COUNT + 1;
    (void)snprintf(
        game->message, sizeof game->message,
        "Loadout focus: %s.",
        game->menu_slot == FANTASY_LOADOUT_SLOT_COUNT ?
        "SUMMON" : game_gear_slot_name(game->menu_slot));
    return GAME_EVENT_CONFIRM;
}

game_event game_menu_cycle_spell(game_state *game, int direction)
{
    fantasy_party_member *member;
    int offset;
    if (!game || game->mode != GAME_MODE_MENU || direction == 0)
        return GAME_EVENT_NONE;
    member = &game->party[game->menu_index];
    for (offset = 1; offset <= FANTASY_SPELL_COUNT; ++offset) {
        int spell = game->menu_spell +
                    (direction < 0 ? -offset : offset);
        while (spell < 0) spell += FANTASY_SPELL_COUNT;
        spell %= FANTASY_SPELL_COUNT;
        if (game_spell_sources(member, spell) != 0u ||
            member->spell_progress[spell] > 0u) {
            game->menu_spell = spell;
            break;
        }
    }
    return GAME_EVENT_CONFIRM;
}

static int field_spell_target_index(
    const game_state *game, const fantasy_spell_data *spell, int caster)
{
    int best = -1;
    int index;
    if (!game || !spell || caster < 0 ||
        caster >= FANTASY_PARTY_COUNT)
        return -1;
    if (spell->target_mode == FANTASY_TARGET_SELF)
        return caster;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        if (spell->effect == FANTASY_EFFECT_HEAL) {
            if (member->hp <= 0 || member->hp >= member->max_hp)
                continue;
            if (best < 0 ||
                (int64_t)member->hp *
                    game->party[best].max_hp <
                (int64_t)game->party[best].hp *
                    member->max_hp)
                best = index;
        } else if (spell->effect == FANTASY_EFFECT_REVIVE) {
            if (member->hp <= 0) return index;
        } else if (spell->effect == FANTASY_EFFECT_REMOVE_STATUS) {
            if (member->hp > 0 && member->statuses != 0u)
                return index;
        } else if (spell->effect == FANTASY_EFFECT_MODIFY_RESOURCE) {
            int missing = member->max_mp - member->mp;
            int best_missing =
                best >= 0 ?
                game->party[best].max_mp - game->party[best].mp : -1;
            if (member->hp > 0 && missing > best_missing && missing > 0)
                best = index;
        }
    }
    return best;
}

static void clear_field_effect_log(game_state *game)
{
    if (!game) return;
    game->battle_log_head = 0;
    game->battle_log_count = 0;
    game->last_effect_count = 0;
    game->last_reaction_depth = 0;
    game->resolution_capped = 0;
    (void)memset(game->battle_log, 0, sizeof game->battle_log);
}

game_event game_menu_cast_spell(game_state *game)
{
    fantasy_party_member *caster;
    const fantasy_spell_data *spell;
    fantasy_actor_ref source;
    fantasy_effect effect;
    fantasy_resolution resolution = {0};
    int spell_index;
    int target;
    int cost;
    if (!game || game->mode != GAME_MODE_MENU ||
        game->menu_index < 0 ||
        game->menu_index >= FANTASY_PARTY_COUNT ||
        game->menu_spell < 0 ||
        game->menu_spell >= FANTASY_SPELL_COUNT)
        return GAME_EVENT_NONE;
    spell_index = game->menu_spell;
    spell = &FANTASY_SPELLS[spell_index];
    caster = &game->party[game->menu_index];
    cost = game_spell_cost(caster, spell_index);
    if ((spell->flags & FANTASY_SPELL_FLAG_FIELD) == 0u) {
        set_message(game, "That spell can only be used during an encounter.");
        return GAME_EVENT_ERROR;
    }
    if (!member_spell_available(caster, spell_index) ||
        caster->mp < cost ||
        (has_status(caster->statuses, FANTASY_STATUS_SILENCE) &&
         (spell->flags & FANTASY_SPELL_FLAG_MAGICAL) != 0u)) {
        set_message(game, "That field spell is not learned or cannot be cast.");
        return GAME_EVENT_ERROR;
    }
    if (spell->effect == FANTASY_EFFECT_ESCAPE) {
        if (game->world_state == game->checkpoint_world &&
            game->zone == game->checkpoint_zone &&
            game->player_x == game->checkpoint_x &&
            game->player_y == game->checkpoint_y) {
            set_message(game, "The party is already at its recorded safe route.");
            return GAME_EVENT_ERROR;
        }
        caster->mp -= cost;
        if (!game_set_world_state(
                game, game->checkpoint_world, game->checkpoint_zone,
                game->checkpoint_x, game->checkpoint_y)) {
            caster->mp += cost;
            set_message(game, "The recorded safe route cannot be reached.");
            return GAME_EVENT_ERROR;
        }
        game->mode = GAME_MODE_WORLD;
        (void)snprintf(
            game->message, sizeof game->message,
            "%s returns the party to the recorded safe route.",
            spell->name);
        return GAME_EVENT_MAGIC;
    }
    target = field_spell_target_index(game, spell, game->menu_index);
    if (target < 0) {
        set_message(game, "That field spell has no useful target.");
        return GAME_EVENT_ERROR;
    }
    source = (fantasy_actor_ref){
        FANTASY_ACTOR_PARTY, caster->actor_id
    };
    effect = spell_effect(
        spell, 0u, game->party[target].actor_id);
    if (spell->effect == FANTASY_EFFECT_HEAL)
        effect.power = saturating_add_int(
            effect.power,
            game_member_magic(caster) + caster->level * 3);
    caster->mp -= cost;
    apply_effect(game, source, &effect, &resolution);
    clear_field_effect_log(game);
    (void)snprintf(
        game->message, sizeof game->message,
        "%s uses %s in the field.",
        game_active_party_name(game, game->menu_index), spell->name);
    return GAME_EVENT_MAGIC;
}

game_event game_menu_action(game_state *game, int direction)
{
    int next_gear;
    fantasy_party_member *member;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_WORLD) {
        game->mode = GAME_MODE_MENU;
        game->menu_index = 0;
        game->menu_slot = 0;
        game->menu_spell = 0;
        set_message(
            game,
            "Loadout opened; left/right choose ally, up/down choose slot.");
        return GAME_EVENT_MENU;
    }
    if (game->mode != GAME_MODE_MENU) return GAME_EVENT_NONE;
    if (direction != 0) {
        game->menu_index += direction < 0 ? -1 : 1;
        if (game->menu_index < 0) game->menu_index = FANTASY_PARTY_COUNT - 1;
        game->menu_index %= FANTASY_PARTY_COUNT;
        (void)snprintf(game->message, sizeof game->message,
                       "Equipment focus: %s.",
                       game_active_party_name(game, game->menu_index));
        return GAME_EVENT_CONFIRM;
    }
    member = &game->party[game->menu_index];
    if (member_loadout_locked(member)) {
        set_message(game, "This guest or form has locked equipment.");
        return GAME_EVENT_ERROR;
    }
    if (game->menu_slot == FANTASY_LOADOUT_SLOT_COUNT) {
        const fantasy_roster_data *data = member_roster_data(member);
        int offset;
        for (offset = 1; offset <= FANTASY_SUMMON_COUNT; ++offset) {
            int summon =
                (member->equipped_summon < 0 ? -1 :
                 member->equipped_summon) + offset;
            summon %= FANTASY_SUMMON_COUNT;
            if ((data->summon_mask &
                 (UINT32_C(1) << (unsigned int)summon)) != 0u &&
                game_equip_summon(
                    game, member->roster_id, summon)) {
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s equips %s.",
                    game_active_party_name(game, game->menu_index),
                    game_summon_name(summon));
                return GAME_EVENT_EQUIP;
            }
        }
        set_message(game, "No other eligible summon is available.");
        return GAME_EVENT_ERROR;
    }
    if (game_next_eligible_gear(
            game, member->roster_id, game->menu_slot,
            &next_gear) &&
        game_equip_gear(
            game, member->roster_id, game->menu_slot,
            next_gear)) {
        if (next_gear == FANTASY_GEAR_NONE)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s clears %s.",
                game_active_party_name(game, game->menu_index),
                game_gear_slot_name(game->menu_slot));
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s equips %s in %s.",
                game_active_party_name(game, game->menu_index),
                game_gear_name(next_gear),
                game_gear_slot_name(game->menu_slot));
        return GAME_EVENT_EQUIP;
    }
    set_message(game, "No other compatible owned equipment is available.");
    return GAME_EVENT_ERROR;
}

game_event game_open_formation(game_state *game)
{
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    if ((game->world_flags & GAME_WORLD_FLAG_FORMATION) == 0u) {
        set_message(game, "The formation ledger has not been unlocked.");
        return GAME_EVENT_ERROR;
    }
    game->mode = GAME_MODE_FORMATION;
    game->formation_slot = 0;
    game->formation_cursor = game->party[0].roster_id;
    set_message(game,
                "Formation: arrows choose member and slot; Enter assigns, R changes row.");
    return GAME_EVENT_MENU;
}

game_event game_formation_move(game_state *game, int direction)
{
    int offset;
    if (!game || game->mode != GAME_MODE_FORMATION || direction == 0)
        return GAME_EVENT_NONE;
    for (offset = 1; offset <= FANTASY_ROSTER_COUNT; ++offset) {
        int roster_id = game->formation_cursor +
                        (direction < 0 ? -offset : offset);
        const fantasy_party_member *member;
        while (roster_id < 0) roster_id += FANTASY_ROSTER_COUNT;
        roster_id %= FANTASY_ROSTER_COUNT;
        member = game_roster_member(game, roster_id);
        if (member && member->party_owner == game->active_party_group &&
            (member->condition == FANTASY_ROSTER_READY ||
             member->condition == FANTASY_ROSTER_GUEST) &&
            roster_member_can_battle(member)) {
            game->formation_cursor = roster_id;
            (void)snprintf(game->message, sizeof game->message,
                           "%s // %s // target slot %d.",
                           game_party_name(roster_id),
                           game_roster_state_name(
                               game_roster_state(game, roster_id)),
                           game->formation_slot + 1);
            return GAME_EVENT_CONFIRM;
        }
    }
    set_message(game, "No eligible roster member is available.");
    return GAME_EVENT_ERROR;
}

game_event game_formation_select_slot(game_state *game, int direction)
{
    if (!game || game->mode != GAME_MODE_FORMATION || direction == 0)
        return GAME_EVENT_NONE;
    game->formation_slot += direction < 0 ? -1 : 1;
    if (game->formation_slot < 0)
        game->formation_slot = FANTASY_PARTY_COUNT - 1;
    game->formation_slot %= FANTASY_PARTY_COUNT;
    (void)snprintf(game->message, sizeof game->message,
                   "Formation slot %d: %s.",
                   game->formation_slot + 1,
                   game_active_party_name(game, game->formation_slot));
    return GAME_EVENT_CONFIRM;
}

game_event game_formation_assign_selected(game_state *game)
{
    if (!game || game->mode != GAME_MODE_FORMATION)
        return GAME_EVENT_NONE;
    if (!game_formation_assign(game, game->formation_slot,
                               game->formation_cursor)) {
        set_message(game,
                    "That assignment violates a lock, scenario, or availability rule.");
        return GAME_EVENT_ERROR;
    }
    game->formation_cursor = game->party[game->formation_slot].roster_id;
    (void)snprintf(game->message, sizeof game->message,
                   "%s now holds slot %d in the %s row.",
                   game_active_party_name(game, game->formation_slot),
                   game->formation_slot + 1,
                   game->party[game->formation_slot].row == 0 ?
                   "front" : "back");
    return GAME_EVENT_CONFIRM;
}

game_event game_formation_toggle_row(game_state *game)
{
    fantasy_party_member *member;
    if (!game || game->mode != GAME_MODE_FORMATION ||
        game->formation_slot < 0 ||
        game->formation_slot >= FANTASY_PARTY_COUNT)
        return GAME_EVENT_NONE;
    member = &game->party[game->formation_slot];
    member->row = member->row == 0 ? 1 : 0;
    (void)snprintf(game->message, sizeof game->message,
                   "%s moves to the %s row.",
                   game_active_party_name(game, game->formation_slot),
                   member->row == 0 ? "front" : "back");
    return GAME_EVENT_ROW;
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

static int escape_speed(int speed, uint32_t statuses)
{
    fantasy_time_status time_status = time_status_for(statuses);
    return speed * (int)time_status_numerator(time_status) /
           (int)time_status_denominator(time_status);
}

static int required_escape_attempts(const game_state *game)
{
    int party_speed = 0;
    int enemy_speed = 0;
    int party_count = 0;
    int enemy_count = 0;
    int required;
    int index;
    if (game->formation == FANTASY_FORMATION_PREEMPTIVE)
        required = 1;
    else if (game->formation == FANTASY_FORMATION_SIDE)
        required = 2;
    else if (game->formation == FANTASY_FORMATION_BACK)
        required = FANTASY_ESCAPE_ATTEMPTS + 1;
    else if (game->formation == FANTASY_FORMATION_PINCER)
        required = FANTASY_ESCAPE_ATTEMPTS + 2;
    else
        required = FANTASY_ESCAPE_ATTEMPTS;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game_party_member_participates(game, index) &&
            game->party[index].hp > 0) {
            party_speed += escape_speed(game->party[index].speed,
                                        game->party[index].statuses);
            party_count++;
        }
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].hp > 0) {
            enemy_speed += escape_speed(game->enemies[index].speed,
                                        game->enemies[index].statuses);
            enemy_count++;
        }
    if (party_count > 0 && enemy_count > 0) {
        party_speed /= party_count;
        enemy_speed /= enemy_count;
        if (party_speed >= enemy_speed + 8)
            required--;
        else if (enemy_speed >= party_speed + 8)
            required++;
    }
    if (required < 1) required = 1;
    if (required >= FANTASY_ESCAPE_ATTEMPT_LIMIT)
        required = FANTASY_ESCAPE_ATTEMPT_LIMIT - 1;
    return required;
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
    if (game->event_script >= 0 &&
        (game->mode == GAME_MODE_SHOP ||
         game->mode == GAME_MODE_FORMATION)) {
        game->shop_id = -1;
        game->mode = GAME_MODE_EVENT;
        set_message(game, "The service closes and the authored scene resumes.");
        return run_event_script(game);
    }
    if (game->event_script >= 0 &&
        (game->mode == GAME_MODE_DIALOGUE ||
         game->mode == GAME_MODE_CHOICE ||
         game->mode == GAME_MODE_EVENT))
        return skip_event_script(game);
    if (game->mode == GAME_MODE_DIALOGUE)
        return finish_dialogue(game);
    if (game->mode == GAME_MODE_CHRONICLE) {
        game->mode = GAME_MODE_WORLD;
        game->chronicle_page = 0;
        set_message(game, "Chronicle closed; exploration resumed.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_PROTECTED_LEDGER) {
        game->mode = GAME_MODE_WORLD;
        game->menu_index = 0;
        game->menu_slot = 0;
        set_message(game, "Protected ledger closed; exploration resumed.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        int required_attempts = required_escape_attempts(game);
        int gil_before;
        game->input_turn_armed = 0;
        if (game->escape_allowed == 0) {
            set_message(game, "This encounter's objective locks the escape route.");
            return GAME_EVENT_ERROR;
        }
        if (game->battle_action.active || game->active_member < 0 ||
            game->active_member >= FANTASY_PARTY_COUNT ||
            game->party_atb[game->active_member].phase !=
                FANTASY_ATB_SELECTING) {
            set_message(game, "Escape requires a ready ally.");
            return GAME_EVENT_ERROR;
        }
        ready_queue_remove(game, game->active_member);
        game->party_atb[game->active_member].gauge = 0u;
        game->party_atb[game->active_member].phase = FANTASY_ATB_FILLING;
        game->party_atb[game->active_member].phase_ticks = 0u;
        game->escape_progress++;
        if (game->escape_progress < required_attempts) {
            if (game->battle_round < INT_MAX) game->battle_round++;
            if (game->ready_count > 0)
                select_ready_front(game);
            else
                game->atb_context = FANTASY_ATB_CONTEXT_NONE;
            (void)snprintf(game->message, sizeof game->message,
                           "Escape route %d/%d; another ready ally must commit.",
                           game->escape_progress, required_attempts);
            return GAME_EVENT_CONFIRM;
        }
        game->mode = GAME_MODE_WORLD;
        game->enemy_count = 0;
        game->defend_mask = 0u;
        game->boss_phase = 0;
        clear_battle_runtime(game);
        clear_standard_attack(game);
        gil_before = game->gil;
        game->gil = game->gil > 8 ? game->gil - 8 : 0;
        telemetry_record_gil_change(game, gil_before);
        telemetry_increment(&game->telemetry.escapes);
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

static bool select_autopilot_spell(game_state *game)
{
    fantasy_party_member *member;
    fantasy_actor_ref source;
    int best_spell = -1;
    int best_score = -1;
    int best_party = -1;
    int best_enemy = -1;
    int spell_index;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT)
        return false;
    member = &game->party[game->active_member];
    source = (fantasy_actor_ref){
        FANTASY_ACTOR_PARTY, member->actor_id
    };
    for (spell_index = 0;
         spell_index < FANTASY_SPELL_COUNT; ++spell_index) {
        const fantasy_spell_data *spell = &FANTASY_SPELLS[spell_index];
        fantasy_target_request request;
        int party_target = game->selected_party;
        int enemy_target = first_living_enemy(game);
        bool useful = true;
        if (!member_spell_available(member, spell_index) ||
            member->mp < game_spell_cost(member, spell_index) ||
            (has_status(member->statuses, FANTASY_STATUS_SILENCE) &&
             (spell->flags & FANTASY_SPELL_FLAG_MAGICAL) != 0u))
            continue;
        if (spell->effect == FANTASY_EFFECT_HEAL ||
            spell->effect == FANTASY_EFFECT_REVIVE ||
            spell->effect == FANTASY_EFFECT_REMOVE_STATUS ||
            spell->effect == FANTASY_EFFECT_MODIFY_RESOURCE) {
            party_target = field_spell_target_index(
                game, spell, game->active_member);
            useful = party_target >= 0;
            if (useful && spell->effect == FANTASY_EFFECT_HEAL) {
                const fantasy_party_member *target =
                    &game->party[party_target];
                useful =
                    (target->max_hp - target->hp) * 4 >= target->max_hp;
            }
        } else if (spell->effect == FANTASY_EFFECT_ADD_STATUS) {
            int index;
            if (target_mode_is_allied(spell->target_mode)) {
                party_target = -1;
                if (spell->target_mode == FANTASY_TARGET_SELF) {
                    if (!has_status(member->statuses, spell->status))
                        party_target = game->active_member;
                } else {
                    for (index = 0;
                         index < FANTASY_PARTY_COUNT; ++index)
                        if (game->party[index].hp > 0 &&
                            !has_status(
                                game->party[index].statuses,
                                spell->status)) {
                            party_target = index;
                            break;
                        }
                }
                useful = party_target >= 0;
            } else {
                enemy_target = -1;
                for (index = 0; index < game->enemy_count; ++index)
                    if (game->enemies[index].hp > 0 &&
                        !has_status(
                            game->enemies[index].statuses,
                            spell->status)) {
                        enemy_target = index;
                        break;
                    }
                useful = enemy_target >= 0;
            }
        } else if (spell->effect == FANTASY_EFFECT_SCAN) {
            int index;
            enemy_target = -1;
            for (index = 0; index < game->enemy_count; ++index)
                if (game->enemies[index].hp > 0 &&
                    !game_enemy_scanned(
                        game, game->enemies[index].kind)) {
                    enemy_target = index;
                    break;
                }
            useful = enemy_target >= 0;
        } else if (spell->effect == FANTASY_EFFECT_ESCAPE) {
            useful = false;
        }
        if (!useful) continue;
        request = spell_target_request(
            spell,
            enemy_target >= 0 ?
            game->enemies[enemy_target].actor_id : 0u,
            party_target >= 0 ?
            game->party[party_target].actor_id : 0u);
        if (!target_request_has_candidate(game, source, &request))
            continue;
        if (spell->ai_value > best_score) {
            best_spell = spell_index;
            best_score = spell->ai_value;
            best_party = party_target;
            best_enemy = enemy_target;
        }
    }
    if (best_spell < 0) return false;
    game->selected_spell = best_spell;
    if (best_party >= 0) game->selected_party = best_party;
    if (best_enemy >= 0) game->selected_enemy = best_enemy;
    return true;
}

void game_autopilot(game_state *game)
{
    static const int directions[][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    unsigned int direction;
    unsigned int attempt;
    if (!game) return;
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (!game->battle_action.active &&
            game->active_member >= 0 &&
            game->active_member < FANTASY_PARTY_COUNT &&
            game->party_atb[game->active_member].phase ==
                FANTASY_ATB_SELECTING) {
            if (game->objective == FANTASY_OBJECTIVE_SCRIPTED) {
                (void)game_battle_command(game, FANTASY_COMMAND_SCAN);
            } else if (game->objective == FANTASY_OBJECTIVE_PROTECT) {
                int target;
                for (target = 0; target < game->enemy_count; ++target)
                    if (target != game->objective_target &&
                        game->enemies[target].hp > 0) {
                        game->selected_enemy = target;
                        break;
                    }
                (void)game_battle_command(game, FANTASY_COMMAND_ATTACK);
            } else if (game->party[game->selected_party].hp <
                    game->party[game->selected_party].max_hp / 3 &&
                game->inventory[FANTASY_ITEM_POTION] > 0)
                (void)game_battle_command(game, FANTASY_COMMAND_ITEM);
            else if (select_autopilot_spell(game)) {
                game_event result =
                    game_battle_command(game, FANTASY_COMMAND_SKILL);
                if (result == GAME_EVENT_ERROR)
                    (void)game_battle_command(
                        game, FANTASY_COMMAND_ATTACK);
            }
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
    uint32_t ready_mask = 0u;
    int index;
    int row;
    int world;
    int status_index;
    if (!game) message = "state pointer is null";
    if (!message && (game->zone < 0 || game->zone >= FANTASY_ZONE_COUNT))
        message = "zone is invalid";
    for (world = 0; !message &&
         world < FANTASY_WORLD_STATE_COUNT; ++world)
        for (index = 0; !message && index < FANTASY_ZONE_COUNT; ++index)
            for (row = 0; !message && row < GAME_WORLD_ROWS; ++row)
                if (strlen(
                        FANTASY_ZONES[index].variants[world].rows[row]) !=
                    GAME_WORLD_COLUMNS)
                    message = "compiled zone dimensions are invalid";
    if (!message &&
        (game->world_state < FANTASY_WORLD_CROWNED ||
         game->world_state > FANTASY_WORLD_MANYROAD ||
         game->checkpoint_world < FANTASY_WORLD_CROWNED ||
         game->checkpoint_world > FANTASY_WORLD_MANYROAD))
        message = "world state is invalid";
    if (!message &&
        (game->active_party_group < 0 ||
         game->active_party_group >= FANTASY_PARTY_GROUP_COUNT))
        message = "active party group is invalid";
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
        tile_terrain(
            FANTASY_ZONES[game->checkpoint_zone]
                .variants[game->checkpoint_world]
                .rows[game->checkpoint_y][game->checkpoint_x]) !=
            FANTASY_TERRAIN_LAND)
        message = "checkpoint occupies a blocked tile";
    if (!message &&
        (game->vehicle_unlocked &
         ~((UINT32_C(1) << FANTASY_VEHICLE_COUNT) -
           UINT32_C(1))) != 0u)
        message = "vehicle unlock mask is invalid";
    if (!message &&
        (game->vehicle_mode < 0 ||
         game->vehicle_mode > FANTASY_VEHICLE_COUNT))
        message = "active vehicle index is invalid";
    if (!message && game->vehicle_mode > 0) {
        int vehicle = game->vehicle_mode - 1;
        uint32_t vehicle_bit =
            UINT32_C(1) << (unsigned int)vehicle;
        uint32_t world_bit =
            UINT32_C(1) << (unsigned int)game->world_state;
        if ((game->vehicle_unlocked & vehicle_bit) == 0u ||
            (FANTASY_VEHICLES[vehicle].world_mask & world_bit) == 0u)
            message = "active vehicle is unavailable";
    }
    for (index = 0; !message && index < FANTASY_VEHICLE_COUNT;
         ++index) {
        uint32_t world_bit =
            UINT32_C(1) << (unsigned int)game->world_state;
        if (game->vehicle_zone[index] < 0 ||
            game->vehicle_zone[index] >= FANTASY_ZONE_COUNT ||
            game->vehicle_x[index] < 0 ||
            game->vehicle_x[index] >= GAME_WORLD_COLUMNS ||
            game->vehicle_y[index] < 0 ||
            game->vehicle_y[index] >= GAME_WORLD_ROWS)
            message = "parked vehicle position is invalid";
        else if ((FANTASY_VEHICLES[index].world_mask & world_bit) != 0u &&
                 tile_terrain(
                     FANTASY_ZONES[game->vehicle_zone[index]]
                         .variants[game->world_state]
                         .rows[game->vehicle_y[index]]
                              [game->vehicle_x[index]]) == 0u)
            message = "parked vehicle occupies a blocked tile";
    }
    if (!message &&
        ((game->party_position_mask &
          ~((UINT32_C(1) << FANTASY_PARTY_GROUP_COUNT) -
            UINT32_C(1))) != 0u ||
         (game->party_position_mask &
          (UINT32_C(1) <<
           (unsigned int)game->active_party_group)) == 0u))
        message = "party position mask is invalid";
    for (index = 0;
         !message && index < FANTASY_PARTY_GROUP_COUNT; ++index) {
        uint32_t position_bit =
            UINT32_C(1) << (unsigned int)index;
        if (game->party_zone[index] < 0 ||
            game->party_zone[index] >= FANTASY_ZONE_COUNT ||
            game->party_x[index] < 0 ||
            game->party_x[index] >= GAME_WORLD_COLUMNS ||
            game->party_y[index] < 0 ||
            game->party_y[index] >= GAME_WORLD_ROWS ||
            game->party_vehicle[index] < 0 ||
            game->party_vehicle[index] > FANTASY_VEHICLE_COUNT)
            message = "party route position is invalid";
        else if ((game->party_position_mask & position_bit) != 0u &&
                 tile_terrain(
                     FANTASY_ZONES[game->party_zone[index]]
                         .variants[game->world_state]
                         .rows[game->party_y[index]]
                              [game->party_x[index]]) == 0u)
            message = "party route occupies a blocked tile";
    }
    if (!message &&
        (game->party_zone[game->active_party_group] != game->zone ||
         game->party_x[game->active_party_group] != game->player_x ||
         game->party_y[game->active_party_group] != game->player_y ||
         game->party_vehicle[game->active_party_group] !=
             game->vehicle_mode))
        message = "active party route position is inconsistent";
    if (!message &&
        game->encounter_region !=
            zone_variant_data(game)->encounter_region)
        message = "encounter region is inconsistent";
    if (!message && game->encounter_region < 0) {
        if (game->encounter_meter != 0u ||
            game->encounter_target != 0u)
            message = "encounter-free region has an active cadence";
    } else if (!message &&
               game->encounter_region >=
                   FANTASY_ENCOUNTER_REGION_COUNT) {
        message = "encounter region is invalid";
    } else if (!message) {
        const fantasy_encounter_region_data *region =
            &FANTASY_ENCOUNTER_REGIONS[game->encounter_region];
        uint32_t world_bit =
            UINT32_C(1) << (unsigned int)game->world_state;
        if (region->zone != game->zone ||
            (region->world_mask & world_bit) == 0u ||
            game->encounter_target < (uint16_t)region->step_min ||
            game->encounter_target > (uint16_t)region->step_max)
            message = "encounter cadence is invalid";
    }
    if (!message && (game->gil < 0 || game->quest_stage < 0 ||
                     game->quest_stage > 99))
        message = "campaign counters are invalid";
    for (index =
             (FANTASY_STORY_FLAG_COUNT + 31) / 32;
         !message && index < FANTASY_STORY_FLAG_WORD_COUNT; ++index)
        if (story_flag_word(game, index) != 0u)
            message = "unused story flag words are not clear";
    if (!message && FANTASY_STORY_FLAG_COUNT % 32 != 0) {
        int word = FANTASY_STORY_FLAG_COUNT / 32;
        uint32_t allowed =
            (UINT32_C(1) <<
             (unsigned int)(FANTASY_STORY_FLAG_COUNT % 32)) -
            UINT32_C(1);
        if ((story_flag_word(game, word) & ~allowed) != 0u)
            message = "unused story flag bits are not clear";
    }
    if (!message && (game->mode < GAME_MODE_WORLD ||
                     game->mode > GAME_MODE_PROTECTED_LEDGER))
        message = "game mode is invalid";
    if (!message &&
        (game->prompt_device < GAME_PROMPT_KEYBOARD ||
         game->prompt_device > GAME_PROMPT_CONTROLLER ||
         game->input_command_cursor < FANTASY_COMMAND_ATTACK ||
         game->input_command_cursor >= FANTASY_COMMAND_COUNT ||
         game->input_system_open < GAME_INPUT_OVERLAY_NONE ||
         game->input_system_open >
             GAME_INPUT_OVERLAY_BATTLE_SETTINGS ||
         game->input_system_cursor < 0 ||
         game->input_system_cursor >= GAME_SYSTEM_MENU_COUNT ||
         game->input_settings_context <
             FANTASY_ATB_CONTEXT_NONE ||
         game->input_settings_context >
             FANTASY_ATB_CONTEXT_FOCUS_LOST ||
         (game->input_system_open == GAME_INPUT_OVERLAY_SYSTEM &&
          game->mode != GAME_MODE_WORLD) ||
         (game->input_system_open ==
              GAME_INPUT_OVERLAY_BATTLE_SETTINGS &&
          (game->input_system_cursor >=
               GAME_BATTLE_SETTING_COUNT ||
           (game->mode != GAME_MODE_WORLD &&
            game->mode != GAME_MODE_ENCOUNTER) ||
           (game->mode == GAME_MODE_ENCOUNTER &&
            game->atb_context !=
                FANTASY_ATB_CONTEXT_SETTINGS) ||
           (game->mode == GAME_MODE_WORLD &&
            game->input_settings_context !=
                FANTASY_ATB_CONTEXT_NONE))) ||
         (game->input_system_open !=
              GAME_INPUT_OVERLAY_BATTLE_SETTINGS &&
          game->input_settings_context !=
              FANTASY_ATB_CONTEXT_NONE) ||
         game->input_turn_armed < 0 ||
         game->input_turn_armed > 1 ||
         (game->input_turn_armed != 0 &&
          (game->mode != GAME_MODE_ENCOUNTER ||
           game->input_system_open != GAME_INPUT_OVERLAY_NONE ||
           game->active_member < 0 ||
           game->active_member >= FANTASY_PARTY_COUNT ||
           game->party_atb[game->active_member].phase !=
               FANTASY_ATB_SELECTING ||
           game->battle_action.active ||
           (game->battle_settings &
            FANTASY_BATTLE_SETTING_TURN_CONFIRMATION_BIT) == 0u))))
        message = "input presentation state is invalid";
    if (!message &&
        (game->player_facing < GAME_PLAYER_DOWN ||
         game->player_facing > GAME_PLAYER_UP ||
         game->walk_ticks > 12u))
        message = "player movement presentation is invalid";
    if (!message && (game->enemy_count < 0 ||
                     game->enemy_count > FANTASY_ENEMY_COUNT))
        message = "enemy count is invalid";
    if (!message && (game->defend_mask & ~UINT32_C(0xf)) != 0u)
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
    if (!message &&
        (game->enemy_attack_ticks < 0 ||
         game->enemy_attack_ticks > FANTASY_ENEMY_ATTACK_TICKS ||
         (game->enemy_attack_ticks == 0 &&
          (game->enemy_attack_actor != -1 ||
           game->enemy_attack_target != -1 ||
           game->enemy_attack_damage != 0)) ||
         (game->enemy_attack_ticks > 0 &&
          (game->mode != GAME_MODE_ENCOUNTER ||
           game->enemy_attack_actor < 0 ||
           game->enemy_attack_actor >= game->enemy_count ||
           !((game->enemy_attack_target >= 0 &&
              game->enemy_attack_target < FANTASY_PARTY_COUNT) ||
             game->enemy_attack_target == -2) ||
	           game->enemy_attack_damage < 0))))
        message = "enemy attack presentation is invalid";
    for (index = 0; !message && index < FANTASY_INVENTORY_COUNT; ++index)
        if (game->inventory[index] < 0 || game->inventory[index] > 99)
            message = "inventory count is invalid";
    if (!message && (game->gear_owned & ~FANTASY_GEAR_MASK_ALL) != 0u)
        message = "gear ownership mask is invalid";
    for (index = 0; !message && index < FANTASY_GEAR_COUNT; ++index)
        if (game->gear_inventory[index] > 99u ||
            (((game->gear_owned &
               (UINT32_C(1) << (unsigned int)index)) != 0u) &&
             game->gear_inventory[index] == 0u))
            message = "gear inventory count is invalid";
    for (index = 0; !message && index < FANTASY_ROSTER_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        const fantasy_roster_data *data = member_roster_data(member);
        const fantasy_form_data *form = member_form_data(member);
        int other;
        if (!data || member->roster_id < 0 ||
            member->roster_id >= FANTASY_ROSTER_COUNT ||
            member->actor_id !=
                (uint32_t)member->roster_id + UINT32_C(1))
            message = "roster identity is invalid";
        for (other = 0; !message && other < index; ++other)
            if (game->party[other].roster_id == member->roster_id ||
                game->party[other].actor_id == member->actor_id)
                message = "roster identities are not unique";
        if (!message &&
            (member->condition < FANTASY_ROSTER_UNRECRUITED ||
             member->condition >= FANTASY_ROSTER_CONDITION_COUNT ||
             member->party_owner < -1 ||
             member->party_owner >= FANTASY_PARTY_GROUP_COUNT ||
             member->party_slot < -1 ||
             member->party_slot >= FANTASY_PARTY_COUNT ||
             (member->condition == FANTASY_ROSTER_GUEST &&
              data->role != FANTASY_ROSTER_ROLE_GUEST) ||
             (data->role == FANTASY_ROSTER_ROLE_GUEST &&
              member->condition == FANTASY_ROSTER_READY)))
            message = "roster lifecycle is invalid";
        if (!message &&
            (((member->condition == FANTASY_ROSTER_UNRECRUITED ||
               member->condition == FANTASY_ROSTER_DEPARTED) &&
              (member->party_owner != -1 ||
               member->party_slot != -1)) ||
             (member->condition == FANTASY_ROSTER_READY &&
              member->party_owner != game->active_party_group) ||
             (member->condition == FANTASY_ROSTER_GUEST &&
              member->party_owner < 0) ||
             (member->condition == FANTASY_ROSTER_SEPARATED &&
              (member->party_owner < 0 ||
               member->party_owner == game->active_party_group)) ||
             (index < FANTASY_PARTY_COUNT &&
              (member->party_owner != game->active_party_group ||
               member->party_slot != index ||
               (member->condition != FANTASY_ROSTER_READY &&
                member->condition != FANTASY_ROSTER_GUEST))) ||
             (index >= FANTASY_PARTY_COUNT &&
              member->party_owner == game->active_party_group &&
              member->party_slot != -1)))
            message = "roster ownership is inconsistent";
        for (other = 0; !message && other < index; ++other)
            if (member->party_owner >= 0 &&
                member->party_slot >= 0 &&
                game->party[other].party_owner ==
                    member->party_owner &&
                game->party[other].party_slot ==
                    member->party_slot)
                message = "party ownership slots are not unique";
        if (!message &&
            ((member->form < -1 || member->form >= FANTASY_FORM_COUNT) ||
             (member->form < 0 && member->form_ticks != 0u) ||
             (member->form >= 0 &&
              (!form || member->form_ticks == 0u ||
               (member->condition != FANTASY_ROSTER_READY &&
                member->condition != FANTASY_ROSTER_GUEST &&
                member->condition != FANTASY_ROSTER_SEPARATED)))))
            message = "roster form state is invalid";
        if (!message &&
            (member->level < 1 || member->level > FANTASY_LEVEL_CAP ||
             member->xp < 0))
            message = "party progression is invalid";
        else if (member->max_hp != expected_member_max_hp(member) ||
                 member->max_mp != expected_member_max_mp(member) ||
                 member->hp < 0 || member->hp > member->max_hp ||
                 member->mp < 0 || member->mp > member->max_mp)
            message = "party HP or MP is invalid";
        else if ((member->statuses & ~FANTASY_STATUS_MASK_ALL) != 0u ||
                 ((member->hp <= 0) !=
                  has_status(member->statuses, FANTASY_STATUS_KO)) ||
                 member->row < 0 || member->row > 1 ||
                 member->speed != expected_member_speed(member) ||
                 (member->traits & ~FANTASY_TRAIT_MASK_ALL) != 0u)
            message = "party condition or row is invalid";
        if (!message &&
            ((member->learned_spells &
              ~allowed_spells(member->roster_id)) != 0u ||
             (member->summon_learned_spells &
              ~member->learned_spells) != 0u ||
             (initial_spells(member->roster_id) != 0u &&
              (member->learned_spells &
               initial_spells(member->roster_id)) == 0u) ||
             member->equipped_summon < -1 ||
             member->equipped_summon >= FANTASY_SUMMON_COUNT ||
             (member->equipped_summon >= 0 &&
              (data->summon_mask &
               (UINT32_C(1) <<
                (unsigned int)member->equipped_summon)) == 0u) ||
             member->bonus_hp < 0 || member->bonus_mp < 0 ||
             member->bonus_attack < 0 || member->bonus_magic < 0 ||
             member->bonus_speed < 0 ||
             member->bonus_hp > UINT16_MAX ||
             member->bonus_mp > UINT16_MAX ||
             member->bonus_attack > UINT16_MAX ||
             member->bonus_magic > UINT16_MAX ||
             member->bonus_speed > UINT16_MAX))
            message = "party magic or summon loadout is invalid";
        for (other = 0;
             !message && other < FANTASY_SPELL_COUNT; ++other)
            if (member->spell_progress[other] >
                    FANTASY_SPELL_PROGRESS_MAX ||
                ((member->summon_learned_spells &
                  (UINT32_C(1) << (unsigned int)other)) != 0u &&
                 member->spell_progress[other] !=
                    FANTASY_SPELL_PROGRESS_MAX))
                message = "party spell-learning progress is invalid";
        for (other = 0;
             !message && other < FANTASY_LOADOUT_SLOT_COUNT; ++other) {
            int gear = member_gear_index(member, other);
            if (gear < -1 || gear >= FANTASY_GEAR_COUNT)
                message = "party gear index is invalid";
            else if (gear >= 0 &&
                     !gear_slot_accepts(member, other, gear))
                message = "party gear is in an incompatible slot";
            else if (gear >= 0 &&
                     member->condition != FANTASY_ROSTER_UNRECRUITED &&
                     member->condition != FANTASY_ROSTER_DEPARTED &&
                     (game->gear_owned &
                      (UINT32_C(1) << (unsigned int)gear)) == 0u)
                message = "equipped gear is not owned";
        }
        if (!message && member->weapon >= 0 &&
            (FANTASY_GEAR[member->weapon].hooks &
             FANTASY_GEAR_HOOK_TWO_HAND) != 0u &&
            member->offhand >= 0)
            message = "two-handed weapon has an occupied offhand";
        if (!message &&
            (member->command_meter < 0 ||
             member->command_meter > 10000 ||
             (member->command_state &
              ~(FANTASY_COMMAND_RUNTIME_STATE_MASK |
                (battle_setting_enabled(
                    game,
                    FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT) ?
                 FANTASY_COMMAND_MEMORY_MASK : 0u))) != 0u ||
             (member->command_state & UINT32_C(0xff)) >
                 FANTASY_COMMAND_SEQUENCE_CAPACITY ||
             ((member->command_state >> 8) & UINT32_C(3)) >
                 UINT32_C(2) ||
             (game->mode != GAME_MODE_ENCOUNTER &&
              (member->command_meter != 0 ||
               (member->command_state &
                FANTASY_COMMAND_RUNTIME_STATE_MASK) != 0u)) ||
             (member->learned_actions &
              ~((UINT32_C(1) << FANTASY_ENEMY_CATALOG_COUNT) -
                UINT32_C(1))) != 0u ||
             member->delayed_ticks < 0 ||
             member->delayed_power < 0 ||
             member->delayed_element < FANTASY_ELEMENT_NONE ||
             member->delayed_element >= FANTASY_ELEMENT_COUNT ||
             ((member->delayed_ticks == 0) !=
              (member->delayed_target_id == 0u &&
               member->delayed_power == 0 &&
               member->delayed_element == FANTASY_ELEMENT_NONE)) ||
             (member->controlled_actor_id != 0u &&
              (game->mode != GAME_MODE_ENCOUNTER ||
               enemy_index_for_actor_id(
                   game, member->controlled_actor_id) < 0))))
            message = "roster command state is invalid";
        for (status_index = FANTASY_STATUS_KO;
             !message && status_index < FANTASY_STATUS_COUNT;
             ++status_index)
            if (!has_status(member->statuses,
                            (fantasy_status)status_index) &&
                member->status_ticks[status_index] != 0u)
                message = "inactive party status has a duration";
    }
    for (index = 0; !message && index < FANTASY_GEAR_COUNT; ++index)
        if (equipped_gear_count(game, index) >
            (int)game->gear_inventory[index])
            message = "equipped gear exceeds the owned quantity";
    for (index = 0; !message && index < FANTASY_ROSTER_COUNT; ++index)
        if (!game_roster_member(game, index))
            message = "roster catalog member is missing";
    if (!message &&
        (game->active_party_group < 0 ||
         game->active_party_group >= FANTASY_PARTY_GROUP_COUNT ||
         game->formation_cursor < 0 ||
         game->formation_cursor >= FANTASY_ROSTER_COUNT ||
         game->formation_slot < 0 ||
         game->formation_slot >= FANTASY_PARTY_COUNT))
        message = "party formation cursor is invalid";
    for (index = 0;
         !message && index < FANTASY_PARTY_GROUP_COUNT; ++index) {
        uint32_t allowed_roster =
            (UINT32_C(1) << FANTASY_ROSTER_COUNT) - UINT32_C(1);
        if (game->party_minimum[index] < 1 ||
            game->party_minimum[index] > FANTASY_PARTY_COUNT ||
            (game->party_required[index] & ~allowed_roster) != 0u)
            message = "party scenario contract is invalid";
    }
    if (!message && !active_party_contract_valid(game))
        message = "active party violates its scenario contract";
    if (!message && !party_alive(game)) message = "the party is defeated";
    if (!message && (game->active_member < 0 ||
                     game->active_member >= FANTASY_PARTY_COUNT ||
                     game->selected_party < 0 ||
                     game->selected_party >= FANTASY_PARTY_COUNT ||
                     (game->mode == GAME_MODE_ENCOUNTER &&
                      (!game_party_member_participates(
                           game, game->active_member) ||
                       !game_party_member_participates(
                           game, game->selected_party))) ||
                     game->selected_spell < 0 ||
                     game->selected_spell >= FANTASY_SPELL_COUNT ||
                     game->selected_summon < -1 ||
                     game->selected_summon >= FANTASY_SUMMON_COUNT ||
                     game->selected_unique < 0 ||
                     game->selected_unique >=
                         FANTASY_RUNTIME_COMMAND_CAPACITY ||
                     game->selected_unique >=
                         member_command_count(
                             &game->party[game->active_member]) ||
                     game->command_input < 0 || game->command_input > 3))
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
    if (!message && game->mode == GAME_MODE_SHOP &&
        (game->shop_id < 0 ||
         game->shop_id >= FANTASY_SERVICE_COUNT ||
         FANTASY_SERVICES[game->shop_id].kind !=
             FANTASY_SERVICE_SHOP ||
         game->menu_index < 0 ||
         game->menu_index >= game_service_shop_count(game)))
        message = "shop service cursor is invalid";
    if (!message && game->mode == GAME_MODE_MENU &&
        (game->menu_index < 0 ||
         game->menu_index >= FANTASY_PARTY_COUNT ||
         game->menu_slot < 0 ||
         game->menu_slot > FANTASY_LOADOUT_SLOT_COUNT ||
         game->menu_spell < 0 ||
         game->menu_spell >= FANTASY_SPELL_COUNT))
        message = "equipment menu cursor is invalid";
    if (!message && game->mode == GAME_MODE_PROTECTED_LEDGER &&
        (game->menu_index < 0 ||
         game->menu_index >= FANTASY_PROTECTED_RECORD_KIND_COUNT ||
         game->menu_slot < 0 ||
         game->menu_slot >= game_protected_record_count(
             (fantasy_protected_record_kind)game->menu_index)))
        message = "protected ledger cursor is invalid";
    if (!message && game->mode == GAME_MODE_FORMATION &&
        (game->world_flags & GAME_WORLD_FLAG_FORMATION) == 0u)
        message = "formation menu is locked";
    if (!message && game->event_script >= 0) {
        const fantasy_event_data *event =
            active_script_event(game);
        uint32_t allowed_applied;
        if (!event ||
            game->event_pc < 0 ||
            game->event_pc >= event->script_count ||
            game->event_wait < 0 || game->event_wait > UINT16_MAX ||
            game->event_choice < 0 || game->event_choice > 1 ||
            game->event_audio_cue < -1 ||
            game->event_audio_cue >= (int)GAME_AUDIO_CUE_COUNT ||
            (game->mode != GAME_MODE_EVENT &&
             game->mode != GAME_MODE_CHOICE &&
             game->mode != GAME_MODE_DIALOGUE &&
             game->mode != GAME_MODE_SHOP &&
             game->mode != GAME_MODE_FORMATION &&
             game->mode != GAME_MODE_ENCOUNTER &&
             game->mode != GAME_MODE_CINEMATIC)) {
            message = "active event continuation is invalid";
        } else {
            allowed_applied =
                event->script_count >= 32 ?
                UINT32_MAX :
                ((UINT32_C(1) <<
                  (unsigned int)event->script_count) -
                 UINT32_C(1));
            if ((game->event_applied_mask & ~allowed_applied) != 0u ||
                (game->event_wait > 0 &&
                 game->mode != GAME_MODE_EVENT))
                message = "active event progress is invalid";
        }
        if (!message && game->mode == GAME_MODE_DIALOGUE &&
            game->dialogue_event != game->event_script)
            message = "event dialogue cursor is invalid";
        if (!message && game->mode == GAME_MODE_CHOICE &&
            FANTASY_EVENT_INSTRUCTIONS[
                event->script_start + game->event_pc].op !=
                FANTASY_EVENT_OP_CHOICE)
            message = "event choice cursor is invalid";
    } else if (!message &&
               (game->mode == GAME_MODE_EVENT ||
                game->mode == GAME_MODE_CHOICE ||
                game->event_pc != 0 ||
                game->event_wait != 0 ||
                game->event_choice != 0 ||
                game->event_audio_cue != -1 ||
                game->event_applied_mask != 0u ||
                game->event_camera_x != 0 ||
                game->event_camera_y != 0)) {
        message = "inactive event continuation is not clear";
    }
    for (index = 0;
         !message && index < FANTASY_EVENT_ACTOR_COUNT; ++index) {
        const fantasy_event_actor *actor = &game->event_actors[index];
        if (actor->x < 0 || actor->x >= GAME_WORLD_COLUMNS ||
            actor->y < 0 || actor->y >= GAME_WORLD_ROWS ||
            actor->pose < 0 || actor->pose > 15 ||
            (actor->visible != 0 && actor->visible != 1))
            message = "event actor state is invalid";
    }
    if (!message &&
        (game->event_camera_x < -GAME_WORLD_COLUMNS ||
         game->event_camera_x > GAME_WORLD_COLUMNS ||
         game->event_camera_y < -GAME_WORLD_ROWS ||
         game->event_camera_y > GAME_WORLD_ROWS))
        message = "event camera state is invalid";
    for (index = 0;
         !message && index < FANTASY_EVENT_VARIABLE_COUNT; ++index)
        if (game->event_variables[index] < INT16_MIN ||
            game->event_variables[index] > INT16_MAX)
            message = "event variable state is invalid";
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
                 game->cinematic_return_mode != GAME_MODE_CHRONICLE &&
                 game->cinematic_return_mode != GAME_MODE_EVENT) ||
                (game->cinematic_replay != 0 &&
                 game->cinematic_replay != 1) ||
                (game->cinematic_return_mode == GAME_MODE_EVENT &&
                 (game->cinematic_replay != 0 ||
                  game->event_script < 0)) ||
                (game->event_script >= 0 &&
                 game->cinematic_return_mode != GAME_MODE_EVENT) ||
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
        int other;
        if (enemy->kind < 0 || enemy->kind >= FANTASY_ENEMY_CATALOG_COUNT ||
            enemy->max_hp < 1 || enemy->hp < 0 || enemy->hp > enemy->max_hp ||
            enemy->phase < 0 || enemy->phase > 2 ||
            enemy->part < 0 || enemy->part >= FANTASY_ENEMY_COUNT ||
            enemy->row < 0 || enemy->row > 1 ||
            enemy->actor_id <= (uint32_t)FANTASY_ROSTER_COUNT ||
            (enemy->statuses & ~FANTASY_STATUS_MASK_ALL) != 0u ||
            ((enemy->hp <= 0) !=
             has_status(enemy->statuses, FANTASY_STATUS_KO)) ||
            enemy->speed < 1 || enemy->speed > 255)
            message = "enemy state is invalid";
        for (other = 0; !message && other < index; ++other)
            if (game->enemies[other].actor_id == enemy->actor_id)
                message = "enemy actor IDs are not unique";
        for (status_index = FANTASY_STATUS_KO;
             !message && status_index < FANTASY_STATUS_COUNT;
             ++status_index)
            if (!has_status(enemy->statuses,
                            (fantasy_status)status_index) &&
                enemy->status_ticks[status_index] != 0u)
                message = "inactive enemy status has a duration";
    }
    for (index = 0; !message && index < FANTASY_BESTIARY_WORDS; ++index) {
        int remaining = FANTASY_ENEMY_CATALOG_COUNT - index * 32;
        uint32_t allowed =
            remaining >= 32 ? UINT32_MAX :
            (remaining <= 0 ? 0u :
             ((UINT32_C(1) << (unsigned int)remaining) - UINT32_C(1)));
        if ((game->bestiary_seen[index] & ~allowed) != 0u ||
            (game->bestiary_scanned[index] & ~allowed) != 0u ||
            (game->bestiary_scanned[index] &
             ~game->bestiary_seen[index]) != 0u)
            message = "bestiary discovery masks are invalid";
    }
    if (!message &&
        (game->formation < FANTASY_FORMATION_NORMAL ||
         game->formation >= FANTASY_FORMATION_COUNT ||
         game->objective < FANTASY_OBJECTIVE_DEFEAT_ALL ||
         game->objective >= FANTASY_OBJECTIVE_COUNT ||
         game->objective_value < 0 || game->objective_target < -1 ||
         game->objective_target >= FANTASY_ENEMY_COUNT ||
         game->objective_progress < 0 ||
         (game->escape_allowed != 0 && game->escape_allowed != 1) ||
         game->next_actor_id <= (uint32_t)FANTASY_ROSTER_COUNT ||
         game->battle_log_head < 0 ||
         game->battle_log_head >= FANTASY_BATTLE_LOG_CAPACITY ||
         game->battle_log_count < 0 ||
         game->battle_log_count > FANTASY_BATTLE_LOG_CAPACITY ||
         game->last_effect_count < 0 ||
         game->last_effect_count > FANTASY_EFFECT_BUDGET ||
         game->last_reaction_depth < 0 ||
         game->last_reaction_depth > FANTASY_REACTION_DEPTH_LIMIT ||
         game->battle_terrain < FANTASY_ELEMENT_NONE ||
         game->battle_terrain >= FANTASY_ELEMENT_COUNT ||
         game->last_command_index < -1 ||
         game->last_command_index >= FANTASY_SIGNATURE_COMMAND_COUNT ||
         game->last_command_power < 0 ||
         game->last_command_element < FANTASY_ELEMENT_NONE ||
         game->last_command_element >= FANTASY_ELEMENT_COUNT ||
         (game->command_witness_mask &
          ~((UINT32_C(1) << FANTASY_ROSTER_COUNT) -
            UINT32_C(1))) != 0u ||
         (game->summon_used_mask &
          ~((UINT32_C(1) << FANTASY_ROSTER_COUNT) -
            UINT32_C(1))) != 0u ||
         (game->resolution_capped != 0 &&
          game->resolution_capped != 1)))
        message = "tactical battle state is invalid";
    if (!message &&
        ((game->last_command_index < 0 &&
          (game->last_command_source_id != 0u ||
           game->last_command_target_id != 0u ||
           game->last_command_power != 0 ||
           game->last_command_element != FANTASY_ELEMENT_NONE)) ||
         (game->last_command_index >= 0 &&
          (game->mode != GAME_MODE_ENCOUNTER ||
           party_index_for_actor_id(
               game, game->last_command_source_id) < 0 ||
           (party_index_for_actor_id(
                game, game->last_command_target_id) < 0 &&
            enemy_index_for_actor_id(
                game, game->last_command_target_id) < 0) ||
           game->last_command_element !=
               FANTASY_SIGNATURE_COMMANDS[
                   game->last_command_index].element))))
        message = "remembered command state is inconsistent";
    if (!message &&
        ((game->objective == FANTASY_OBJECTIVE_DEFEAT_ALL &&
          (game->objective_value != 0 || game->objective_target != -1)) ||
         (game->objective == FANTASY_OBJECTIVE_SURVIVE &&
          (game->objective_value < 1 || game->objective_target != -1)) ||
         (game->objective == FANTASY_OBJECTIVE_PROTECT &&
          (game->objective_value != 0 ||
           game->objective_target < 0 ||
           game->objective_target >= game->enemy_count)) ||
         (game->objective == FANTASY_OBJECTIVE_SCRIPTED &&
          (game->objective_value < 0 || game->objective_value >= 32 ||
           game->objective_target != -1))))
        message = "battle objective parameters are invalid";
    if (!message && game->battle_log_count < FANTASY_BATTLE_LOG_CAPACITY &&
        game->battle_log_head != 0)
        message = "partial battle log has a nonzero head";
    for (index = 0;
         !message && index < FANTASY_BATTLE_LOG_CAPACITY;
         ++index) {
        const fantasy_battle_log_entry *entry = &game->battle_log[index];
        bool active =
            game->battle_log_count == FANTASY_BATTLE_LOG_CAPACITY ||
            index < game->battle_log_count;
        if (!active) {
            if (entry->tick != 0u ||
                entry->kind != FANTASY_LOG_DAMAGE ||
                entry->source_actor_id != 0u ||
                entry->target_actor_id != 0u ||
                entry->amount != 0 ||
                entry->element != FANTASY_ELEMENT_NONE ||
                entry->flags != 0u)
                message = "unused battle log slot is not clear";
            continue;
        }
        if (entry->kind < FANTASY_LOG_DAMAGE ||
            entry->kind >= FANTASY_LOG_KIND_COUNT ||
            entry->source_actor_id == 0u ||
            entry->target_actor_id == 0u ||
            entry->amount < 0 ||
            entry->element < FANTASY_ELEMENT_NONE ||
            entry->element >= FANTASY_ELEMENT_COUNT) {
            message = "battle log entry is invalid";
            continue;
        }
        if (entry->kind == FANTASY_LOG_DAMAGE ||
            entry->kind == FANTASY_LOG_HEAL) {
            uint32_t outcome =
                (entry->flags >> FANTASY_LOG_ELEMENT_OUTCOME_SHIFT) &
                UINT32_C(0xff);
            uint32_t allowed =
                FANTASY_EFFECT_FLAG_MASK_ALL |
                (UINT32_C(0xff) <<
                 FANTASY_LOG_ELEMENT_OUTCOME_SHIFT);
            if (outcome > (uint32_t)FANTASY_ELEMENT_ABSORB ||
                (entry->flags & ~allowed) != 0u)
                message = "battle damage log flags are invalid";
        } else if (entry->kind == FANTASY_LOG_STATUS) {
            if ((entry->flags & ~FANTASY_STATUS_MASK_ALL) != 0u)
                message = "battle status log flags are invalid";
        } else if (entry->kind == FANTASY_LOG_REACTION) {
            uint32_t allowed =
                FANTASY_TRAIT_COVER | FANTASY_TRAIT_COUNTER |
                FANTASY_TRAIT_FINAL_ACTION |
                FANTASY_TRAIT_REPLACE_ATTACK |
                FANTASY_TRAIT_INTERCEPT |
                FANTASY_STATUS_BIT(FANTASY_STATUS_REFLECT);
            if ((entry->flags & ~allowed) != 0u || entry->flags == 0u)
                message = "battle reaction log flags are invalid";
        } else if (entry->kind == FANTASY_LOG_SCAN &&
                   entry->flags != 0u) {
            message = "battle scan log flags are invalid";
        } else if (entry->kind == FANTASY_LOG_TRANSFORM &&
                   (entry->flags &
                    ~(uint32_t)(FANTASY_TRAIT_TRANSFORM |
                                FANTASY_TRAIT_SPAWN_ADD)) != 0u) {
            message = "battle transform log flags are invalid";
        }
    }
    if (!message && game->mode == GAME_MODE_ENCOUNTER) {
        const fantasy_encounter_data *encounter =
            &FANTASY_ENCOUNTERS[game->encounter_id];
        if (game->formation != encounter->formation ||
            game->objective != encounter->objective ||
            game->objective_value != encounter->objective_value ||
            game->objective_target != encounter->objective_target ||
            game->escape_allowed != encounter->escape_allowed)
            message = "encounter contract state is inconsistent";
    }
    if (!message && game->mode != GAME_MODE_ENCOUNTER &&
        (game->formation != FANTASY_FORMATION_NORMAL ||
         game->objective != FANTASY_OBJECTIVE_DEFEAT_ALL ||
         game->objective_value != 0 ||
         game->objective_target != -1 ||
         game->objective_progress != 0 ||
         game->escape_allowed != 1 ||
         game->battle_flags != 0u ||
         game->battle_log_head != 0 ||
         game->battle_log_count != 0 ||
         game->last_effect_count != 0 ||
         game->last_reaction_depth != 0 ||
         game->resolution_capped != 0 ||
         game->battle_terrain != 0 ||
         game->last_command_index != -1 ||
         game->last_command_source_id != 0u ||
         game->last_command_target_id != 0u ||
         game->last_command_power != 0 ||
         game->last_command_element != FANTASY_ELEMENT_NONE ||
         game->command_witness_mask != 0u ||
         game->summon_used_mask != 0u))
        message = "inactive tactical battle state is not clear";
    if (!message &&
        (game->atb_mode < FANTASY_ATB_ACTIVE ||
         game->atb_mode > FANTASY_ATB_WAIT ||
         game->battle_speed < 0 ||
         game->battle_speed >= FANTASY_BATTLE_SPEED_COUNT ||
         game->message_speed < 0 || game->message_speed > 4 ||
         (game->battle_settings &
          ~FANTASY_BATTLE_SETTING_MASK_ALL) != 0u ||
         game->atb_context < FANTASY_ATB_CONTEXT_NONE ||
         game->atb_context > FANTASY_ATB_CONTEXT_SETTINGS ||
         (game->manual_pause != 0 && game->manual_pause != 1) ||
         (game->focused != 0 && game->focused != 1) ||
         game->ready_count < 0 ||
         game->ready_count > FANTASY_PARTY_COUNT ||
         game->escape_progress < 0 ||
         game->escape_progress >= FANTASY_ESCAPE_ATTEMPT_LIMIT ||
         game->pending_event < GAME_EVENT_NONE ||
         game->pending_event > GAME_EVENT_CINEMATIC_COMPLETE))
        message = "battle timing settings are invalid";
    for (index = 0; !message && index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_atb_actor *atb = &game->party_atb[index];
        if (atb->gauge > FANTASY_ATB_GAUGE_MAX ||
            atb->phase < FANTASY_ATB_FILLING ||
            atb->phase > FANTASY_ATB_REMOVED)
            message = "party time gauge is invalid";
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 !game_party_member_participates(game, index) &&
                 (atb->phase != FANTASY_ATB_REMOVED ||
                  atb->gauge != 0u))
            message = "nonparticipating party actor remains on the time line";
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 game->party[index].hp <= 0 &&
                 atb->phase != FANTASY_ATB_REMOVED)
            message = "defeated party actor remains on the time line";
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 atb->phase == FANTASY_ATB_FILLING &&
                 atb->gauge == FANTASY_ATB_GAUGE_MAX)
            message = "full party gauge is not queued";
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 (atb->phase == FANTASY_ATB_READY ||
                  atb->phase == FANTASY_ATB_SELECTING) &&
                 atb->gauge != FANTASY_ATB_GAUGE_MAX)
            message = "queued party gauge is not full";
    }
    for (index = 0; !message && index < FANTASY_ENEMY_COUNT; ++index) {
        const fantasy_atb_actor *atb = &game->enemy_atb[index];
        if (atb->gauge > FANTASY_ATB_GAUGE_MAX ||
            atb->phase < FANTASY_ATB_FILLING ||
            atb->phase > FANTASY_ATB_REMOVED)
            message = "enemy time gauge is invalid";
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 index < game->enemy_count &&
                 game->enemies[index].hp <= 0 &&
                 atb->phase != FANTASY_ATB_REMOVED)
            message = "defeated enemy remains on the time line";
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 atb->phase == FANTASY_ATB_FILLING &&
                 atb->gauge == FANTASY_ATB_GAUGE_MAX)
            message = "full enemy gauge is not ready";
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 atb->phase == FANTASY_ATB_READY &&
                 atb->gauge != FANTASY_ATB_GAUGE_MAX)
            message = "ready enemy gauge is not full";
    }
    for (index = 0; !message && index < FANTASY_PARTY_COUNT; ++index) {
        int actor = game->ready_queue[index];
        if (index < game->ready_count) {
            uint32_t bit;
            if (actor < 0 || actor >= FANTASY_PARTY_COUNT) {
                message = "ready queue actor is invalid";
                break;
            }
            bit = UINT32_C(1) << (unsigned int)actor;
            if (!game_party_member_participates(game, actor) ||
                (ready_mask & bit) != 0u ||
                (game->party_atb[actor].phase != FANTASY_ATB_READY &&
                 game->party_atb[actor].phase != FANTASY_ATB_SELECTING)) {
                message = "ready queue order is inconsistent";
                break;
            }
            ready_mask |= bit;
        } else if (actor != -1) {
            message = "unused ready queue slot is not clear";
        }
    }
    if (!message && game->ready_count > 0 &&
        !game->battle_action.active &&
        (game->ready_queue[0] != game->active_member ||
         game->party_atb[game->active_member].phase !=
             FANTASY_ATB_SELECTING))
        message = "ready queue focus is inconsistent";
    if (!message && game->battle_action.active) {
        const fantasy_battle_action *action = &game->battle_action;
        const fantasy_atb_actor *actor_atb;
        fantasy_atb_phase expected_phase;
        int actor_limit = action->side == FANTASY_ACTOR_PARTY ?
                          FANTASY_PARTY_COUNT : game->enemy_count;
        if (action->side < FANTASY_ACTOR_PARTY ||
            action->side > FANTASY_ACTOR_ENEMY ||
            action->actor < 0 || action->actor >= actor_limit ||
            action->command < FANTASY_COMMAND_ATTACK ||
            action->command >= FANTASY_COMMAND_COUNT ||
            (action->side == FANTASY_ACTOR_ENEMY &&
             action->command != FANTASY_COMMAND_ATTACK) ||
            action->phase < FANTASY_ACTION_SELECTED ||
            action->phase > FANTASY_ACTION_RECOVERING ||
            action->target_enemy < -1 ||
            action->target_enemy >= game->enemy_count ||
            action->target_party < -1 ||
            action->target_party >= FANTASY_PARTY_COUNT ||
            (action->target_party >= 0 &&
             !game_party_member_participates(
                 game, action->target_party)) ||
            action->spell < -1 || action->spell >= FANTASY_SPELL_COUNT ||
            action->summon < -1 ||
            action->summon >= FANTASY_SUMMON_COUNT ||
            action->unique_command < -1 ||
            action->unique_command >= FANTASY_SIGNATURE_COMMAND_COUNT ||
            action->command_input < 0 || action->command_input > 3 ||
            ((action->command == FANTASY_COMMAND_UNIQUE) !=
             (action->unique_command >= 0)) ||
            ((action->command == FANTASY_COMMAND_SUMMON) !=
             (action->summon >= 0)) ||
            (action->command == FANTASY_COMMAND_SUMMON &&
             action->side == FANTASY_ACTOR_PARTY &&
             game->party[action->actor].equipped_summon !=
                 action->summon) ||
            (action->side == FANTASY_ACTOR_PARTY &&
             action->command == FANTASY_COMMAND_UNIQUE &&
             !member_has_command(
                 &game->party[action->actor],
                 action->unique_command)) ||
            (action->target_enemy >= 0 &&
             action->target_enemy_id == 0u) ||
            (action->target_party >= 0 &&
             action->target_party_id == 0u) ||
            (action->target_enemy < 0 &&
             action->target_enemy_id != 0u) ||
            (action->target_party < 0 &&
             action->target_party_id != 0u) ||
            (action->target_enemy_id != 0u &&
             action->target_enemy_id <=
                 (uint32_t)FANTASY_ROSTER_COUNT) ||
            (action->target_party >= 0 &&
             action->target_party_id !=
                 game->party[action->target_party].actor_id))
            message = "active battle action is invalid";
        if (!message &&
            (((action->phase == FANTASY_ACTION_SELECTED ||
               action->phase == FANTASY_ACTION_RESOLVING) &&
              action->phase_ticks != 0u) ||
             (action->phase == FANTASY_ACTION_PREPARING &&
              action->phase_ticks >= FANTASY_ACTION_PREPARE_TICKS) ||
             (action->phase == FANTASY_ACTION_EXECUTING &&
              action->phase_ticks >= FANTASY_ACTION_EXECUTE_TICKS) ||
             (action->phase == FANTASY_ACTION_RECOVERING &&
              action->phase_ticks >= FANTASY_ACTION_RECOVERY_TICKS)))
            message = "battle action timing is invalid";
        if (!message) {
            actor_atb =
                action->side == FANTASY_ACTOR_PARTY ?
                &game->party_atb[action->actor] :
                &game->enemy_atb[action->actor];
            expected_phase =
                action->phase == FANTASY_ACTION_SELECTED ?
                FANTASY_ATB_QUEUED :
                (action->phase == FANTASY_ACTION_PREPARING ?
                 FANTASY_ATB_PREPARING :
                 (action->phase == FANTASY_ACTION_RECOVERING ?
                  FANTASY_ATB_RECOVERY : FANTASY_ATB_EXECUTING));
            if (actor_atb->phase != expected_phase ||
                actor_atb->gauge != FANTASY_ATB_GAUGE_MAX ||
                (action->side == FANTASY_ACTOR_PARTY &&
                 (game->party[action->actor].hp <= 0 ||
                  (ready_mask &
                   (UINT32_C(1) <<
                    (unsigned int)action->actor)) != 0u)) ||
                (action->side == FANTASY_ACTOR_ENEMY &&
                 game->enemies[action->actor].hp <= 0))
                message = "battle action actor state is inconsistent";
        }
    } else if (!message &&
               (game->battle_action.side != FANTASY_ACTOR_PARTY ||
                game->battle_action.actor != -1 ||
                game->battle_action.command != FANTASY_COMMAND_ATTACK ||
                game->battle_action.target_enemy != -1 ||
                game->battle_action.target_party != -1 ||
                game->battle_action.target_enemy_id != 0u ||
                game->battle_action.target_party_id != 0u ||
                game->battle_action.spell != -1 ||
                game->battle_action.summon != -1 ||
                game->battle_action.unique_command != -1 ||
                game->battle_action.command_input != 0 ||
                (game->battle_action.phase != FANTASY_ACTION_COMPLETE &&
                 game->battle_action.phase != FANTASY_ACTION_CANCELLED) ||
                game->battle_action.phase_ticks != 0u)) {
        message = "inactive battle action is not clear";
    }
    for (index = 0; !message && index < FANTASY_PARTY_COUNT; ++index)
        if (game->party_atb[index].phase >= FANTASY_ATB_QUEUED &&
            game->party_atb[index].phase <= FANTASY_ATB_RECOVERY &&
            (!game->battle_action.active ||
             game->battle_action.side != FANTASY_ACTOR_PARTY ||
             game->battle_action.actor != index))
            message = "party action phase has no matching action";
    for (index = 0; !message && index < game->enemy_count; ++index)
        if (game->enemy_atb[index].phase >= FANTASY_ATB_QUEUED &&
            game->enemy_atb[index].phase <= FANTASY_ATB_RECOVERY &&
            (!game->battle_action.active ||
             game->battle_action.side != FANTASY_ACTOR_ENEMY ||
             game->battle_action.actor != index))
            message = "enemy action phase has no matching action";
    if (!message && game->mode != GAME_MODE_ENCOUNTER &&
        (game->ready_count != 0 || game->battle_action.active ||
         game->atb_context != FANTASY_ATB_CONTEXT_NONE ||
         game->manual_pause != 0 || game->atb_tick != 0u ||
         game->escape_progress != 0))
        message = "inactive battle timeline is not clear";
    if (!message && (game->accessibility_mode < 0 ||
                     game->accessibility_mode > 2 ||
                     game->vehicle_mode < 0 ||
                     game->vehicle_mode > FANTASY_VEHICLE_COUNT))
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

static void write_u8(uint8_t *payload, size_t *offset, uint8_t value)
{
    payload[*offset] = value;
    *offset += 1u;
}

static uint8_t read_u8(const uint8_t *payload, size_t *offset)
{
    uint8_t value = payload[*offset];
    *offset += 1u;
    return value;
}

static void write_u16(uint8_t *payload, size_t *offset, uint16_t value)
{
    payload[*offset] = (uint8_t)value;
    payload[*offset + 1u] = (uint8_t)(value >> 8);
    *offset += 2u;
}

static uint16_t read_u16(const uint8_t *payload, size_t *offset)
{
    uint16_t value =
        (uint16_t)payload[*offset] |
        (uint16_t)((uint16_t)payload[*offset + 1u] << 8);
    *offset += 2u;
    return value;
}

static void write_i8(uint8_t *payload, size_t *offset, int value)
{
    write_u8(payload, offset, (uint8_t)(int8_t)value);
}

static int read_i8(const uint8_t *payload, size_t *offset)
{
    uint8_t raw = read_u8(payload, offset);
    return raw < UINT8_C(128) ? (int)raw : (int)raw - 256;
}

static void write_i16(uint8_t *payload, size_t *offset, int value)
{
    write_u16(payload, offset, (uint16_t)(int16_t)value);
}

static int read_i16(const uint8_t *payload, size_t *offset)
{
    uint16_t raw = read_u16(payload, offset);
    return raw < UINT16_C(32768) ? (int)raw : (int)raw - 65536;
}

static void write_signed_u8(uint8_t *payload, size_t *offset, int value)
{
    write_u8(payload, offset,
             value < 0 ? UINT8_MAX : (uint8_t)value);
}

static bool read_signed_u8(const uint8_t *payload, size_t *offset,
                           int *value)
{
    uint8_t raw = read_u8(payload, offset);
    *value = raw == UINT8_MAX ? -1 : (int)raw;
    return true;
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

static size_t encode_save_version(
    const game_state *game, uint8_t payload[GAME_SAVE_BYTES],
    uint32_t version)
{
    size_t offset = 0u;
    int index;
    if (!game || !payload ||
        (version != UINT32_C(8) && version != UINT32_C(9) &&
         version != UINT32_C(10) && version != UINT32_C(11)) ||
        game->input_system_open != GAME_INPUT_OVERLAY_NONE ||
        !game_validate(game, NULL, 0u))
        return 0u;
    (void)memset(payload, 0, GAME_SAVE_BYTES);
    write_field(payload, &offset, GAME_SAVE_MAGIC);
    write_field(payload, &offset, version);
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
    if (version >= UINT32_C(9))
        for (index = 0; index < FANTASY_GEAR_COUNT; ++index)
            write_u8(payload, &offset, game->gear_inventory[index]);
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        int status_index;
        int spell_index;
        write_field(payload, &offset, member->actor_id);
        write_field(payload, &offset, (uint32_t)member->roster_id);
        write_field(payload, &offset, (uint32_t)member->condition);
        write_signed_field(payload, &offset, member->party_owner);
        write_signed_field(payload, &offset, member->party_slot);
        write_signed_field(payload, &offset, member->form);
        write_field(payload, &offset, member->form_ticks);
        write_field(payload, &offset, (uint32_t)member->hp);
        write_field(payload, &offset, (uint32_t)member->mp);
        write_field(payload, &offset, (uint32_t)member->level);
        write_field(payload, &offset, (uint32_t)member->xp);
        write_field(payload, &offset, member->statuses);
        write_field(payload, &offset, (uint32_t)member->row);
        write_signed_field(payload, &offset, member->weapon);
        write_signed_field(payload, &offset, member->armor);
        write_signed_field(payload, &offset, member->accessory);
        if (version >= UINT32_C(9)) {
            write_signed_u8(payload, &offset, member->offhand);
            write_signed_u8(payload, &offset, member->head);
            write_signed_u8(payload, &offset, member->relic2);
            write_signed_u8(
                payload, &offset, member->equipped_summon);
        }
        write_field(payload, &offset, member->learned_spells);
        if (version >= UINT32_C(9)) {
            write_field(
                payload, &offset, member->summon_learned_spells);
            for (spell_index = 0;
                 spell_index < FANTASY_SPELL_COUNT; ++spell_index)
                write_u8(payload, &offset,
                         member->spell_progress[spell_index]);
            write_u16(payload, &offset, (uint16_t)member->bonus_hp);
            write_u16(payload, &offset, (uint16_t)member->bonus_mp);
            write_u16(payload, &offset, (uint16_t)member->bonus_attack);
            write_u16(payload, &offset, (uint16_t)member->bonus_magic);
            write_u16(payload, &offset, (uint16_t)member->bonus_speed);
        }
        write_field(payload, &offset, (uint32_t)member->speed);
        write_field(payload, &offset, member->traits);
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index) {
            if (version >= UINT32_C(9))
                write_u16(payload, &offset,
                          member->status_ticks[status_index]);
            else
                write_field(payload, &offset,
                            member->status_ticks[status_index]);
        }
        write_field(payload, &offset, (uint32_t)member->command_meter);
        write_field(
            payload, &offset,
            version >= UINT32_C(11) ?
            member->command_state :
            member->command_state & ~FANTASY_COMMAND_MEMORY_MASK);
        write_field(payload, &offset, member->learned_actions);
        write_field(payload, &offset, member->delayed_target_id);
        write_field(payload, &offset, (uint32_t)member->delayed_ticks);
        write_field(payload, &offset, (uint32_t)member->delayed_power);
        write_field(payload, &offset, (uint32_t)member->delayed_element);
        write_field(payload, &offset, member->controlled_actor_id);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        const fantasy_enemy *enemy = &game->enemies[index];
        int status_index;
        write_field(payload, &offset, enemy->actor_id);
        write_field(payload, &offset, (uint32_t)enemy->hp);
        write_field(payload, &offset, (uint32_t)enemy->max_hp);
        write_field(payload, &offset, (uint32_t)enemy->kind);
        write_field(payload, &offset, (uint32_t)enemy->phase);
        write_field(payload, &offset, enemy->statuses);
        write_field(payload, &offset, (uint32_t)enemy->part);
        write_field(payload, &offset, (uint32_t)enemy->row);
        write_field(payload, &offset, (uint32_t)enemy->speed);
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index) {
            if (version >= UINT32_C(9))
                write_u16(payload, &offset,
                          enemy->status_ticks[status_index]);
            else
                write_field(payload, &offset,
                            enemy->status_ticks[status_index]);
        }
    }
    write_field(payload, &offset, (uint32_t)game->active_member);
    write_field(payload, &offset, (uint32_t)game->enemy_count);
    write_field(payload, &offset, (uint32_t)game->battle_round);
    write_field(payload, &offset, game->defend_mask);
    write_field(payload, &offset, (uint32_t)game->selected_enemy);
    write_field(payload, &offset, (uint32_t)game->selected_party);
    write_field(payload, &offset, (uint32_t)game->selected_spell);
    if (version >= UINT32_C(9))
        write_signed_field(payload, &offset, game->selected_summon);
    write_field(payload, &offset, (uint32_t)game->selected_unique);
    write_field(payload, &offset, (uint32_t)game->command_input);
    write_field(payload, &offset, (uint32_t)game->encounter_id);
    write_field(payload, &offset, (uint32_t)game->boss_phase);
    write_signed_field(payload, &offset, game->dialogue_event);
    write_field(payload, &offset, (uint32_t)game->dialogue_line);
    write_signed_field(payload, &offset, game->shop_id);
    write_field(payload, &offset, (uint32_t)game->menu_index);
    if (version >= UINT32_C(9)) {
        write_field(payload, &offset, (uint32_t)game->menu_slot);
        write_field(payload, &offset, (uint32_t)game->menu_spell);
    }
    write_field(payload, &offset, (uint32_t)game->formation_cursor);
    write_field(payload, &offset, (uint32_t)game->formation_slot);
    write_field(payload, &offset, (uint32_t)game->active_party_group);
    for (index = 0; index < FANTASY_PARTY_GROUP_COUNT; ++index) {
        write_field(payload, &offset, game->party_required[index]);
        write_field(payload, &offset,
                    (uint32_t)game->party_minimum[index]);
    }
    write_field(payload, &offset, (uint32_t)game->vehicle_mode);
    write_field(
        payload, &offset,
        (uint32_t)game->accessibility_mode |
        (version >= UINT32_C(11) ?
         game->battle_settings << 8u |
         (uint32_t)game->input_turn_armed << 12u |
         (game->input_turn_armed != 0 ?
          (uint32_t)game->input_command_cursor << 13u : 0u) :
         0u));
    write_field(payload, &offset, (uint32_t)game->flash_ticks);
    write_field(payload, &offset, game->cinematic_seen);
    write_signed_field(payload, &offset, game->cinematic_id);
    write_field(payload, &offset, (uint32_t)game->cinematic_page);
    write_field(payload, &offset, (uint32_t)game->cinematic_return_mode);
    write_field(payload, &offset, (uint32_t)game->cinematic_replay);
    write_field(payload, &offset, (uint32_t)game->chronicle_cursor);
    write_field(payload, &offset, (uint32_t)game->chronicle_page);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        write_field(payload, &offset, game->party_atb[index].gauge);
        write_field(payload, &offset, (uint32_t)game->party_atb[index].phase);
        write_field(payload, &offset, game->party_atb[index].phase_ticks);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        write_field(payload, &offset, game->enemy_atb[index].gauge);
        write_field(payload, &offset, (uint32_t)game->enemy_atb[index].phase);
        write_field(payload, &offset, game->enemy_atb[index].phase_ticks);
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        write_signed_field(payload, &offset, game->ready_queue[index]);
    write_field(payload, &offset, (uint32_t)game->ready_count);
    write_field(payload, &offset, game->battle_action.active ? 1u : 0u);
    write_field(payload, &offset, (uint32_t)game->battle_action.side);
    write_signed_field(payload, &offset, game->battle_action.actor);
    write_field(payload, &offset, (uint32_t)game->battle_action.command);
    write_signed_field(payload, &offset, game->battle_action.target_enemy);
    write_signed_field(payload, &offset, game->battle_action.target_party);
    write_field(payload, &offset, game->battle_action.target_enemy_id);
    write_field(payload, &offset, game->battle_action.target_party_id);
    write_signed_field(payload, &offset, game->battle_action.spell);
    if (version >= UINT32_C(9))
        write_signed_field(payload, &offset,
                           game->battle_action.summon);
    write_signed_field(payload, &offset,
                       game->battle_action.unique_command);
    write_field(payload, &offset,
                (uint32_t)game->battle_action.command_input);
    write_field(payload, &offset, (uint32_t)game->battle_action.phase);
    write_field(payload, &offset, game->battle_action.phase_ticks);
    write_field(payload, &offset, (uint32_t)game->atb_mode);
    write_field(payload, &offset, (uint32_t)game->battle_speed);
    write_field(payload, &offset, (uint32_t)game->message_speed);
    write_field(payload, &offset, (uint32_t)game->atb_context);
    write_field(payload, &offset, (uint32_t)game->manual_pause);
    write_field(payload, &offset, game->atb_tick);
    write_field(payload, &offset, (uint32_t)game->escape_progress);
    write_field(payload, &offset, (uint32_t)game->formation);
    write_field(payload, &offset, (uint32_t)game->objective);
    write_field(payload, &offset, (uint32_t)game->objective_value);
    write_signed_field(payload, &offset, game->objective_target);
    write_field(payload, &offset, (uint32_t)game->objective_progress);
    write_field(payload, &offset, (uint32_t)game->escape_allowed);
    write_field(payload, &offset, game->next_actor_id);
    write_field(payload, &offset, game->battle_flags);
    write_field(payload, &offset, (uint32_t)game->battle_terrain);
    write_signed_field(payload, &offset, game->last_command_index);
    write_field(payload, &offset, game->last_command_source_id);
    write_field(payload, &offset, game->last_command_target_id);
    write_field(payload, &offset, (uint32_t)game->last_command_power);
    write_field(payload, &offset, (uint32_t)game->last_command_element);
    write_field(payload, &offset, game->command_witness_mask);
    if (version >= UINT32_C(9))
        write_field(payload, &offset, game->summon_used_mask);
    for (index = 0; index < FANTASY_BESTIARY_WORDS; ++index) {
        write_field(payload, &offset, game->bestiary_seen[index]);
        write_field(payload, &offset, game->bestiary_scanned[index]);
    }
    for (index = 0; index < FANTASY_BATTLE_LOG_CAPACITY; ++index) {
        const fantasy_battle_log_entry *entry = &game->battle_log[index];
        write_field(payload, &offset, entry->tick);
        write_field(payload, &offset, (uint32_t)entry->kind);
        write_field(payload, &offset, entry->source_actor_id);
        write_field(payload, &offset, entry->target_actor_id);
        write_signed_field(payload, &offset, entry->amount);
        write_field(payload, &offset, (uint32_t)entry->element);
        write_field(payload, &offset, entry->flags);
    }
    write_field(payload, &offset, (uint32_t)game->battle_log_head);
    write_field(payload, &offset, (uint32_t)game->battle_log_count);
    write_field(payload, &offset, (uint32_t)game->last_effect_count);
    write_field(payload, &offset, (uint32_t)game->last_reaction_depth);
    write_field(payload, &offset, (uint32_t)game->resolution_capped);
    if (version >= UINT32_C(10)) {
        write_u8(payload, &offset, (uint8_t)game->checkpoint_world);
        write_u8(payload, &offset, (uint8_t)game->world_state);
        write_u8(payload, &offset, (uint8_t)game->vehicle_unlocked);
        for (index = 0; index < FANTASY_VEHICLE_COUNT; ++index) {
            write_u8(payload, &offset,
                     (uint8_t)game->vehicle_zone[index]);
            write_u8(payload, &offset,
                     (uint8_t)game->vehicle_x[index]);
            write_u8(payload, &offset,
                     (uint8_t)game->vehicle_y[index]);
        }
        for (index = 0; index < FANTASY_PARTY_GROUP_COUNT; ++index) {
            write_u8(payload, &offset,
                     (uint8_t)game->party_zone[index]);
            write_u8(payload, &offset,
                     (uint8_t)game->party_x[index]);
            write_u8(payload, &offset,
                     (uint8_t)game->party_y[index]);
            write_u8(payload, &offset,
                     (uint8_t)game->party_vehicle[index]);
        }
        write_u8(payload, &offset,
                 (uint8_t)game->party_position_mask);
        write_signed_u8(payload, &offset, game->encounter_region);
        write_u16(payload, &offset, game->encounter_meter);
        write_u16(payload, &offset, game->encounter_target);
        write_signed_u8(payload, &offset, game->event_script);
        write_u8(payload, &offset, (uint8_t)game->event_pc);
        write_u16(payload, &offset, (uint16_t)game->event_wait);
        write_u8(payload, &offset, (uint8_t)game->event_choice);
        write_signed_u8(payload, &offset, game->event_audio_cue);
        write_field(payload, &offset, game->event_applied_mask);
        for (index = 0; index < FANTASY_EVENT_ACTOR_COUNT; ++index) {
            write_u8(payload, &offset,
                     (uint8_t)game->event_actors[index].x);
            write_u8(payload, &offset,
                     (uint8_t)game->event_actors[index].y);
            write_u8(payload, &offset,
                     (uint8_t)game->event_actors[index].pose);
            write_u8(payload, &offset,
                     (uint8_t)game->event_actors[index].visible);
        }
        write_i8(payload, &offset, game->event_camera_x);
        write_i8(payload, &offset, game->event_camera_y);
        for (index = 0; index < FANTASY_EVENT_VARIABLE_COUNT; ++index)
            write_i16(payload, &offset, game->event_variables[index]);
    }
    if (version >= UINT32_C(11))
        for (index = 0;
             index < FANTASY_STORY_FLAG_WORD_COUNT - 1; ++index)
            write_field(
                payload, &offset, game->extended_flags[index]);
    return offset == (version >= UINT32_C(11) ?
                      GAME_V11_FIELDS_BYTES :
                      (version >= UINT32_C(10) ?
                       GAME_V10_FIELDS_BYTES :
                      (version >= UINT32_C(9) ?
                       GAME_V9_FIELDS_BYTES : GAME_V8_FIELDS_BYTES))) ?
           GAME_SAVE_BYTES : 0u;
}

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES])
{
    return encode_save_version(game, payload, GAME_SAVE_VERSION);
}

static void normalize_legacy_gear_inventory(game_state *game);

static void initialize_legacy_world_extensions(game_state *game)
{
    const fantasy_zone_variant_data *variant;
    int index;
    if (!game) return;
    game->world_state = FANTASY_WORLD_CROWNED;
    game->checkpoint_world = FANTASY_WORLD_CROWNED;
    game->vehicle_unlocked =
        (game->world_flags & WORLD_FLAG_SKIFF) != 0u ||
        game->vehicle_mode == 1 ?
        UINT32_C(1) : 0u;
    if (game->vehicle_mode == 1)
        game->world_flags |= WORLD_FLAG_SKIFF;
    for (index = 0; index < FANTASY_VEHICLE_COUNT; ++index) {
        game->vehicle_zone[index] = FANTASY_VEHICLES[index].start_zone;
        game->vehicle_x[index] = FANTASY_VEHICLES[index].start_x;
        game->vehicle_y[index] = FANTASY_VEHICLES[index].start_y;
    }
    game->party_position_mask =
        (UINT32_C(1) << FANTASY_PARTY_GROUP_COUNT) - UINT32_C(1);
    for (index = 0; index < FANTASY_PARTY_GROUP_COUNT; ++index) {
        game->party_zone[index] = game->zone;
        game->party_x[index] = game->player_x;
        game->party_y[index] = game->player_y;
        game->party_vehicle[index] =
            index == game->active_party_group ?
            game->vehicle_mode : 0;
    }
    variant = zone_variant_data(game);
    game->encounter_region = variant->encounter_region;
    game->encounter_meter = 0u;
    game->encounter_target =
        game->encounter_region >= 0 ?
        (uint16_t)FANTASY_ENCOUNTER_REGIONS[
            game->encounter_region].step_min : 0u;
    game->event_script = -1;
    game->event_pc = 0;
    game->event_wait = 0;
    game->event_choice = 0;
    game->event_audio_cue = -1;
    game->event_applied_mask = 0u;
    game->event_camera_x = 0;
    game->event_camera_y = 0;
    (void)memset(game->event_actors, 0, sizeof game->event_actors);
    (void)memset(game->event_variables, 0, sizeof game->event_variables);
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
    normalize_legacy_ko_state(&restored);
    initialize_legacy_world_extensions(&restored);
    set_message(&restored, "Version-1 chronicle migrated into the Crystal Road.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static void initialize_migrated_battle(game_state *game)
{
    int index;
    normalize_legacy_ko_state(game);
    if (game->mode != GAME_MODE_ENCOUNTER) {
        clear_battle_runtime(game);
        return;
    }
    if (game->encounter_id >= 0 &&
        game->encounter_id < FANTASY_ENCOUNTER_COUNT) {
        const fantasy_encounter_data *encounter =
            &FANTASY_ENCOUNTERS[game->encounter_id];
        game->formation = encounter->formation;
        game->objective = encounter->objective;
        game->objective_value = encounter->objective_value;
        game->objective_target = encounter->objective_target;
        game->escape_allowed = encounter->escape_allowed;
    }
    game->next_actor_id =
            (uint32_t)FANTASY_ROSTER_COUNT + UINT32_C(1);
    for (index = 0;
         index < game->enemy_count && index < FANTASY_ENEMY_COUNT;
         ++index) {
        int kind = game->enemies[index].kind;
        game->enemies[index].actor_id = game->next_actor_id++;
        game->enemies[index].row = index % 2;
        game->enemies[index].speed =
            kind >= 0 && kind < FANTASY_ENEMY_CATALOG_COUNT ?
            36 + FANTASY_ENEMY_CATALOG[kind].ai_pattern * 3 + kind % 5 :
            1;
        game->bestiary_seen[(unsigned int)kind / 32u] |=
            UINT32_C(1) << ((unsigned int)kind % 32u);
    }
    initialize_battle_runtime(game);
    if (game->active_member < 0 ||
        game->active_member >= FANTASY_PARTY_COUNT ||
        game->party[game->active_member].hp <= 0)
        game->active_member = first_living_party(game);
    if (game->active_member >= 0) {
        game->party_atb[game->active_member].gauge =
            FANTASY_ATB_GAUGE_MAX;
        game->party_atb[game->active_member].phase =
            FANTASY_ATB_SELECTING;
        game->ready_queue[0] = game->active_member;
        game->ready_count = 1;
        game->atb_context = FANTASY_ATB_CONTEXT_COMMAND_ROOT;
    }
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
    for (index = 0; index < FANTASY_LEGACY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &restored.party[index];
        int status;
        if (!read_int_field(payload, &offset, &member->hp) ||
            !read_int_field(payload, &offset, &member->mp) ||
            !read_int_field(payload, &offset, &member->level) ||
            !read_int_field(payload, &offset, &member->xp) ||
            !read_int_field(payload, &offset, &status))
            return false;
        if (member->level < 1 || member->level > 20) return false;
        refresh_member_loadout(member);
        member->statuses = legacy_status_mask(status);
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
    initialize_migrated_battle(&restored);
    select_default_spell(&restored);
    normalize_legacy_gear_inventory(&restored);
    initialize_legacy_world_extensions(&restored);
    set_message(&restored, "Version-2 party save migrated with loadouts inferred.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static bool decode_v3_to_v5(game_state *game, const uint8_t *payload,
                            size_t size, uint32_t version)
{
    game_state restored;
    size_t expected_size =
        version == UINT32_C(5) ? GAME_V5_BYTES : GAME_V4_BYTES;
    size_t offset = 8u;
    size_t reserve;
    const char *message;
    int mode;
    int index;
    if (!game || !payload) return false;
    if (size != expected_size || get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != version ||
        (version != UINT32_C(3) && version != UINT32_C(4) &&
         version != UINT32_C(5)))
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
    for (index = 0; index < FANTASY_LEGACY_PARTY_COUNT; ++index) {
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
        member->statuses = legacy_status_mask(status);
        member->learned_spells = get_u32(payload + offset); offset += 4u;
        if (member->level < 1 || member->level > 30) return false;
        refresh_member_loadout(member);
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
        enemy->statuses = legacy_status_mask(status);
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
    restored.gear_owned |= UINT32_C(1) << 3;
    initialize_migrated_battle(&restored);
    normalize_legacy_gear_inventory(&restored);
    restored.quit = false;
    restored.focused = 1;
    restored.pending_event = GAME_EVENT_NONE;
    initialize_legacy_world_extensions(&restored);
    if (version == UINT32_C(5))
        message = "Version-5 Crystal Road chronicle migrated.";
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
    return decode_v3_to_v5(game, payload, size, UINT32_C(3));
}

static bool decode_v4(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v3_to_v5(game, payload, size, UINT32_C(4));
}

static bool decode_v5(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v3_to_v5(game, payload, size, UINT32_C(5));
}

static bool upgrade_v6_tactical_state(game_state *game)
{
    int index;
    normalize_legacy_ko_state(game);
    game->next_actor_id =
        (uint32_t)FANTASY_ROSTER_COUNT + UINT32_C(1);
    if (game->mode == GAME_MODE_ENCOUNTER) {
        const fantasy_encounter_data *encounter;
        if (game->encounter_id < 0 ||
            game->encounter_id >= FANTASY_ENCOUNTER_COUNT)
            return false;
        encounter = &FANTASY_ENCOUNTERS[game->encounter_id];
        game->formation = encounter->formation;
        game->objective = encounter->objective;
        game->objective_value = encounter->objective_value;
        game->objective_target = encounter->objective_target;
        game->escape_allowed = encounter->escape_allowed;
    }
    for (index = 0; index < game->enemy_count; ++index) {
        int kind = game->enemies[index].kind;
        if (kind < 0 || kind >= FANTASY_ENEMY_CATALOG_COUNT) return false;
        game->enemies[index].actor_id = game->next_actor_id++;
        game->enemies[index].row = index % 2;
        game->bestiary_seen[(unsigned int)kind / 32u] |=
            UINT32_C(1) << ((unsigned int)kind % 32u);
    }
    if (game->battle_action.active) {
        int enemy = game->battle_action.target_enemy;
        int party = game->battle_action.target_party;
        if (enemy >= 0 && enemy < game->enemy_count)
            game->battle_action.target_enemy_id =
                game->enemies[enemy].actor_id;
        if (party >= 0 && party < FANTASY_PARTY_COUNT)
            game->battle_action.target_party_id =
                game->party[party].actor_id;
    }
    return true;
}

static bool decode_v6(game_state *game, const uint8_t *payload, size_t size)
{
    game_state restored;
    size_t offset = 8u;
    size_t reserve;
    int mode;
    int index;
    int value;
    if (!game || !payload || size != GAME_SAVE_BYTES ||
        get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != UINT32_C(6))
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
        if (!read_int_field(payload, &offset, &restored.inventory[index]))
            return false;
    restored.gear_owned = get_u32(payload + offset); offset += 4u;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &restored.party[index];
        int status;
        int time_status;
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
        member->learned_spells = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->speed) ||
            !read_int_field(payload, &offset, &time_status) ||
            member->level < 1 || member->level > 30)
            return false;
        member->statuses = legacy_status_mask(status) |
                           legacy_time_status_mask(time_status);
        refresh_member_loadout(member);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        fantasy_enemy *enemy = &restored.enemies[index];
        int status;
        int time_status;
        if (!read_int_field(payload, &offset, &enemy->hp) ||
            !read_int_field(payload, &offset, &enemy->max_hp) ||
            !read_int_field(payload, &offset, &enemy->kind) ||
            !read_int_field(payload, &offset, &enemy->phase) ||
            !read_int_field(payload, &offset, &status) ||
            !read_int_field(payload, &offset, &enemy->part) ||
            !read_int_field(payload, &offset, &enemy->speed) ||
            !read_int_field(payload, &offset, &time_status))
            return false;
        enemy->statuses = legacy_status_mask(status) |
                          legacy_time_status_mask(time_status);
    }
    if (!read_int_field(payload, &offset, &restored.active_member) ||
        !read_int_field(payload, &offset, &restored.enemy_count) ||
        !read_int_field(payload, &offset, &restored.battle_round))
        return false;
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
    restored.cinematic_seen = get_u32(payload + offset); offset += 4u;
    if (!read_signed_field(payload, &offset, &restored.cinematic_id) ||
        !read_int_field(payload, &offset, &restored.cinematic_page) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.cinematic_return_mode = (game_mode)value;
    if (!read_int_field(payload, &offset, &restored.cinematic_replay) ||
        !read_int_field(payload, &offset, &restored.chronicle_cursor) ||
        !read_int_field(payload, &offset, &restored.chronicle_page))
        return false;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        int phase;
        restored.party_atb[index].gauge = get_u32(payload + offset);
        offset += 4u;
        if (!read_int_field(payload, &offset, &phase)) return false;
        restored.party_atb[index].phase = (fantasy_atb_phase)phase;
        restored.party_atb[index].phase_ticks = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        int phase;
        restored.enemy_atb[index].gauge = get_u32(payload + offset);
        offset += 4u;
        if (!read_int_field(payload, &offset, &phase)) return false;
        restored.enemy_atb[index].phase = (fantasy_atb_phase)phase;
        restored.enemy_atb[index].phase_ticks = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (!read_signed_field(payload, &offset,
                               &restored.ready_queue[index]))
            return false;
    if (!read_int_field(payload, &offset, &restored.ready_count) ||
        !read_int_field(payload, &offset, &value))
        return false;
    if (value != 0 && value != 1) return false;
    restored.battle_action.active = value != 0;
    if (!read_int_field(payload, &offset, &value)) return false;
    restored.battle_action.side = (fantasy_actor_side)value;
    if (!read_signed_field(payload, &offset, &restored.battle_action.actor) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.battle_action.command = (fantasy_command)value;
    if (!read_signed_field(payload, &offset,
                           &restored.battle_action.target_enemy) ||
        !read_signed_field(payload, &offset,
                           &restored.battle_action.target_party) ||
        !read_signed_field(payload, &offset, &restored.battle_action.spell) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.battle_action.phase = (fantasy_action_phase)value;
    restored.battle_action.phase_ticks = get_u32(payload + offset);
    offset += 4u;
    if (!read_int_field(payload, &offset, &value)) return false;
    restored.atb_mode = (fantasy_atb_mode)value;
    if (!read_int_field(payload, &offset, &restored.battle_speed) ||
        !read_int_field(payload, &offset, &restored.message_speed) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.atb_context = (fantasy_atb_context)value;
    if (!read_int_field(payload, &offset, &restored.manual_pause))
        return false;
    restored.atb_tick = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &restored.escape_progress) ||
        offset != GAME_V6_FIELDS_BYTES)
        return false;
    for (reserve = offset; reserve < GAME_SAVE_BYTES; ++reserve)
        if (payload[reserve] != 0u) return false;
    restored.focused = 1;
    restored.pending_event = GAME_EVENT_NONE;
    restored.quit = false;
    if (restored.atb_context == FANTASY_ATB_CONTEXT_FOCUS_LOST)
        restored.atb_context = restored.manual_pause != 0 ?
            FANTASY_ATB_CONTEXT_MANUAL_PAUSE :
            (restored.ready_count > 0 ?
             FANTASY_ATB_CONTEXT_COMMAND_ROOT :
             FANTASY_ATB_CONTEXT_NONE);
    if (!upgrade_v6_tactical_state(&restored)) return false;
    normalize_legacy_gear_inventory(&restored);
    initialize_legacy_world_extensions(&restored);
    set_message(&restored, "Version-6 Crystal Road chronicle restored.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static uint32_t remap_v7_actor_id(uint32_t old_id,
                                  uint32_t old_ids[40],
                                  uint32_t new_ids[40], int *count)
{
    int index;
    if (old_id == 0u || old_id <= (uint32_t)FANTASY_PARTY_COUNT)
        return old_id;
    for (index = 0; index < *count; ++index)
        if (old_ids[index] == old_id) return new_ids[index];
    if (*count >= 40) return 0u;
    old_ids[*count] = old_id;
    new_ids[*count] =
        (uint32_t)FANTASY_ROSTER_COUNT + UINT32_C(1) +
        (uint32_t)*count;
    (*count)++;
    return new_ids[*count - 1];
}

static bool upgrade_v7_actor_ids(game_state *game)
{
    uint32_t old_ids[40] = {0};
    uint32_t new_ids[40] = {0};
    int count = 0;
    int index;
    if (!game) return false;
    for (index = 0; index < game->enemy_count; ++index) {
        uint32_t mapped = remap_v7_actor_id(
            game->enemies[index].actor_id, old_ids, new_ids, &count);
        if (mapped == 0u) return false;
        game->enemies[index].actor_id = mapped;
    }
    if (game->battle_action.target_enemy_id != 0u) {
        game->battle_action.target_enemy_id = remap_v7_actor_id(
            game->battle_action.target_enemy_id,
            old_ids, new_ids, &count);
        if (game->battle_action.target_enemy_id == 0u) return false;
    }
    for (index = 0; index < FANTASY_BATTLE_LOG_CAPACITY; ++index) {
        fantasy_battle_log_entry *entry = &game->battle_log[index];
        if (entry->source_actor_id >
            (uint32_t)FANTASY_PARTY_COUNT)
            entry->source_actor_id = remap_v7_actor_id(
                entry->source_actor_id, old_ids, new_ids, &count);
        if (entry->target_actor_id >
            (uint32_t)FANTASY_PARTY_COUNT)
            entry->target_actor_id = remap_v7_actor_id(
                entry->target_actor_id, old_ids, new_ids, &count);
        if ((entry->source_actor_id == 0u ||
             entry->target_actor_id == 0u) &&
            (game->battle_log_count == FANTASY_BATTLE_LOG_CAPACITY ||
             index < game->battle_log_count))
            return false;
    }
    game->next_actor_id =
        (uint32_t)FANTASY_ROSTER_COUNT + UINT32_C(1) +
        (uint32_t)count;
    return true;
}

static bool decode_v7(game_state *game, const uint8_t *payload, size_t size)
{
    game_state restored;
    size_t offset = 8u;
    size_t reserve;
    int mode;
    int index;
    int value;
    if (!game || !payload || size != GAME_SAVE_BYTES ||
        get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != UINT32_C(7))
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
        if (!read_int_field(payload, &offset, &restored.inventory[index]))
            return false;
    restored.gear_owned = get_u32(payload + offset); offset += 4u;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &restored.party[index];
        int status_index;
        member->actor_id = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->hp) ||
            !read_int_field(payload, &offset, &member->mp) ||
            !read_int_field(payload, &offset, &member->level) ||
            !read_int_field(payload, &offset, &member->xp))
            return false;
        member->statuses = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->row) ||
            !read_signed_field(payload, &offset, &member->weapon) ||
            !read_signed_field(payload, &offset, &member->armor) ||
            !read_signed_field(payload, &offset, &member->accessory))
            return false;
        member->learned_spells = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->speed))
            return false;
        member->traits = get_u32(payload + offset); offset += 4u;
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index) {
            uint32_t raw = get_u32(payload + offset);
            offset += 4u;
            if (raw > UINT16_MAX) return false;
            member->status_ticks[status_index] = (uint16_t)raw;
        }
        if (member->level < 1 || member->level > 30) return false;
        refresh_member_loadout(member);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        fantasy_enemy *enemy = &restored.enemies[index];
        int status_index;
        enemy->actor_id = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &enemy->hp) ||
            !read_int_field(payload, &offset, &enemy->max_hp) ||
            !read_int_field(payload, &offset, &enemy->kind) ||
            !read_int_field(payload, &offset, &enemy->phase))
            return false;
        enemy->statuses = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &enemy->part) ||
            !read_int_field(payload, &offset, &enemy->row) ||
            !read_int_field(payload, &offset, &enemy->speed))
            return false;
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index) {
            uint32_t raw = get_u32(payload + offset);
            offset += 4u;
            if (raw > UINT16_MAX) return false;
            enemy->status_ticks[status_index] = (uint16_t)raw;
        }
    }
    if (!read_int_field(payload, &offset, &restored.active_member) ||
        !read_int_field(payload, &offset, &restored.enemy_count) ||
        !read_int_field(payload, &offset, &restored.battle_round))
        return false;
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
    restored.cinematic_seen = get_u32(payload + offset); offset += 4u;
    if (!read_signed_field(payload, &offset, &restored.cinematic_id) ||
        !read_int_field(payload, &offset, &restored.cinematic_page) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.cinematic_return_mode = (game_mode)value;
    if (!read_int_field(payload, &offset, &restored.cinematic_replay) ||
        !read_int_field(payload, &offset, &restored.chronicle_cursor) ||
        !read_int_field(payload, &offset, &restored.chronicle_page))
        return false;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        int phase;
        restored.party_atb[index].gauge = get_u32(payload + offset);
        offset += 4u;
        if (!read_int_field(payload, &offset, &phase)) return false;
        restored.party_atb[index].phase = (fantasy_atb_phase)phase;
        restored.party_atb[index].phase_ticks = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        int phase;
        restored.enemy_atb[index].gauge = get_u32(payload + offset);
        offset += 4u;
        if (!read_int_field(payload, &offset, &phase)) return false;
        restored.enemy_atb[index].phase = (fantasy_atb_phase)phase;
        restored.enemy_atb[index].phase_ticks = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (!read_signed_field(payload, &offset,
                               &restored.ready_queue[index]))
            return false;
    if (!read_int_field(payload, &offset, &restored.ready_count) ||
        !read_int_field(payload, &offset, &value))
        return false;
    if (value != 0 && value != 1) return false;
    restored.battle_action.active = value != 0;
    if (!read_int_field(payload, &offset, &value)) return false;
    restored.battle_action.side = (fantasy_actor_side)value;
    if (!read_signed_field(payload, &offset, &restored.battle_action.actor) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.battle_action.command = (fantasy_command)value;
    if (!read_signed_field(payload, &offset,
                           &restored.battle_action.target_enemy) ||
        !read_signed_field(payload, &offset,
                           &restored.battle_action.target_party))
        return false;
    restored.battle_action.target_enemy_id = get_u32(payload + offset);
    offset += 4u;
    restored.battle_action.target_party_id = get_u32(payload + offset);
    offset += 4u;
    if (!read_signed_field(payload, &offset, &restored.battle_action.spell) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.battle_action.phase = (fantasy_action_phase)value;
    restored.battle_action.phase_ticks = get_u32(payload + offset);
    offset += 4u;
    if (!read_int_field(payload, &offset, &value)) return false;
    restored.atb_mode = (fantasy_atb_mode)value;
    if (!read_int_field(payload, &offset, &restored.battle_speed) ||
        !read_int_field(payload, &offset, &restored.message_speed) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.atb_context = (fantasy_atb_context)value;
    if (!read_int_field(payload, &offset, &restored.manual_pause))
        return false;
    restored.atb_tick = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &restored.escape_progress) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.formation = (fantasy_formation)value;
    if (!read_int_field(payload, &offset, &value))
        return false;
    restored.objective = (fantasy_objective)value;
    if (!read_int_field(payload, &offset, &restored.objective_value) ||
        !read_signed_field(payload, &offset, &restored.objective_target) ||
        !read_int_field(payload, &offset, &restored.objective_progress) ||
        !read_int_field(payload, &offset, &restored.escape_allowed))
        return false;
    restored.next_actor_id = get_u32(payload + offset); offset += 4u;
    restored.battle_flags = get_u32(payload + offset); offset += 4u;
    for (index = 0; index < FANTASY_BESTIARY_WORDS; ++index) {
        restored.bestiary_seen[index] = get_u32(payload + offset);
        offset += 4u;
        restored.bestiary_scanned[index] = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_BATTLE_LOG_CAPACITY; ++index) {
        fantasy_battle_log_entry *entry = &restored.battle_log[index];
        entry->tick = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &value)) return false;
        entry->kind = (fantasy_battle_log_kind)value;
        entry->source_actor_id = get_u32(payload + offset); offset += 4u;
        entry->target_actor_id = get_u32(payload + offset); offset += 4u;
        if (!read_signed_field(payload, &offset, &entry->amount) ||
            !read_int_field(payload, &offset, &value))
            return false;
        entry->element = (fantasy_element)value;
        entry->flags = get_u32(payload + offset); offset += 4u;
    }
    if (!read_int_field(payload, &offset, &restored.battle_log_head) ||
        !read_int_field(payload, &offset, &restored.battle_log_count) ||
        !read_int_field(payload, &offset, &restored.last_effect_count) ||
        !read_int_field(payload, &offset, &restored.last_reaction_depth) ||
        !read_int_field(payload, &offset, &restored.resolution_capped) ||
        offset != GAME_V7_FIELDS_BYTES)
        return false;
    for (reserve = offset; reserve < GAME_SAVE_BYTES; ++reserve)
        if (payload[reserve] != 0u) return false;
    restored.focused = 1;
    restored.pending_event = GAME_EVENT_NONE;
    restored.quit = false;
    if (restored.atb_context == FANTASY_ATB_CONTEXT_FOCUS_LOST)
        restored.atb_context = restored.manual_pause != 0 ?
            FANTASY_ATB_CONTEXT_MANUAL_PAUSE :
            (restored.ready_count > 0 ?
             FANTASY_ATB_CONTEXT_COMMAND_ROOT :
             FANTASY_ATB_CONTEXT_NONE);
    if (!upgrade_v7_actor_ids(&restored)) return false;
    normalize_legacy_gear_inventory(&restored);
    initialize_legacy_world_extensions(&restored);
    set_message(&restored, "Version-7 tactical chronicle migrated.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static void initialize_v8_member_extensions(
    fantasy_party_member *member)
{
    const fantasy_roster_data *data = member_roster_data(member);
    if (!member || !data) return;
    member->offhand = data->initial_offhand;
    member->head = data->initial_head;
    member->relic2 = data->initial_relic2;
    member->equipped_summon = data->initial_summon;
    if (member->weapon >= 0 &&
        (FANTASY_GEAR[member->weapon].hooks &
         FANTASY_GEAR_HOOK_TWO_HAND) != 0u)
        member->offhand = -1;
    member->summon_learned_spells = 0u;
    (void)memset(member->spell_progress, 0,
                 sizeof member->spell_progress);
    member->bonus_hp = 0;
    member->bonus_mp = 0;
    member->bonus_attack = 0;
    member->bonus_magic = 0;
    member->bonus_speed = 0;
}

static void normalize_legacy_gear_inventory(game_state *game)
{
    int gear;
    int member_index;
    for (member_index = 0;
         member_index < FANTASY_ROSTER_COUNT; ++member_index) {
        fantasy_party_member *member = &game->party[member_index];
        int slot;
        for (slot = 0; slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot) {
            gear = member_gear_index(member, slot);
            if (gear < 0 || gear >= FANTASY_GEAR_COUNT) continue;
            if (member->condition != FANTASY_ROSTER_UNRECRUITED &&
                member->condition != FANTASY_ROSTER_DEPARTED)
                game->gear_owned |=
                    UINT32_C(1) << (unsigned int)gear;
        }
    }
    for (gear = 0; gear < FANTASY_GEAR_COUNT; ++gear) {
        int equipped = equipped_gear_count(game, gear);
        if ((int)game->gear_inventory[gear] < equipped)
            game->gear_inventory[gear] = (uint8_t)equipped;
        if ((game->gear_owned &
             (UINT32_C(1) << (unsigned int)gear)) != 0u &&
            game->gear_inventory[gear] == 0u)
            game->gear_inventory[gear] = 1u;
    }
}

static void restore_event_boundary_message(game_state *game)
{
    const fantasy_event_data *event = active_script_event(game);
    if (!game || !event) return;
    if (game->mode == GAME_MODE_DIALOGUE && game->event_pc > 0) {
        set_message(
            game,
            FANTASY_EVENT_INSTRUCTIONS[
                event->script_start + game->event_pc - 1].text);
    } else if (game->mode == GAME_MODE_CHOICE) {
        set_message(
            game,
            FANTASY_EVENT_INSTRUCTIONS[
                event->script_start + game->event_pc].text);
    } else if (game->mode == GAME_MODE_SHOP &&
               game->shop_id >= 0 &&
               game->shop_id < FANTASY_SERVICE_COUNT) {
        set_message(game, FANTASY_SERVICES[game->shop_id].message);
    } else if (game->mode == GAME_MODE_FORMATION) {
        set_message(game, "Formation service continuation restored.");
    } else if (game->mode == GAME_MODE_ENCOUNTER) {
        set_message(game, "Authored encounter continuation restored.");
    } else {
        set_message(game, "Authored event continuation restored.");
    }
}

static bool decode_v8_to_v11(game_state *game, const uint8_t *payload,
                             size_t size, uint32_t version)
{
    game_state restored;
    size_t offset = 8u;
    size_t reserve;
    int mode;
    int index;
    int value;
    if (!game || !payload || size != GAME_SAVE_BYTES ||
        get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != version ||
        (version != UINT32_C(8) && version != UINT32_C(9) &&
         version != UINT32_C(10) && version != UINT32_C(11)))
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
        if (!read_int_field(payload, &offset, &restored.inventory[index]))
            return false;
    restored.gear_owned = get_u32(payload + offset); offset += 4u;
    if (version >= UINT32_C(9))
        for (index = 0; index < FANTASY_GEAR_COUNT; ++index)
            restored.gear_inventory[index] =
                read_u8(payload, &offset);
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        fantasy_party_member *member = &restored.party[index];
        int status_index;
        int spell_index;
        member->actor_id = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->roster_id) ||
            !read_int_field(payload, &offset, &value))
            return false;
        member->condition = (fantasy_roster_condition)value;
        if (!read_signed_field(payload, &offset, &member->party_owner) ||
            !read_signed_field(payload, &offset, &member->party_slot) ||
            !read_signed_field(payload, &offset, &member->form))
            return false;
        member->form_ticks = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->hp) ||
            !read_int_field(payload, &offset, &member->mp) ||
            !read_int_field(payload, &offset, &member->level) ||
            !read_int_field(payload, &offset, &member->xp))
            return false;
        member->statuses = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->row) ||
            !read_signed_field(payload, &offset, &member->weapon) ||
            !read_signed_field(payload, &offset, &member->armor) ||
            !read_signed_field(payload, &offset, &member->accessory))
            return false;
        if (version >= UINT32_C(9)) {
            if (!read_signed_u8(payload, &offset, &member->offhand) ||
                !read_signed_u8(payload, &offset, &member->head) ||
                !read_signed_u8(payload, &offset, &member->relic2) ||
                !read_signed_u8(
                    payload, &offset, &member->equipped_summon))
                return false;
        } else {
            initialize_v8_member_extensions(member);
        }
        member->learned_spells = get_u32(payload + offset); offset += 4u;
        if (version >= UINT32_C(9)) {
            member->summon_learned_spells =
                get_u32(payload + offset);
            offset += 4u;
            for (spell_index = 0;
                 spell_index < FANTASY_SPELL_COUNT; ++spell_index)
                member->spell_progress[spell_index] =
                    read_u8(payload, &offset);
            member->bonus_hp = (int)read_u16(payload, &offset);
            member->bonus_mp = (int)read_u16(payload, &offset);
            member->bonus_attack = (int)read_u16(payload, &offset);
            member->bonus_magic = (int)read_u16(payload, &offset);
            member->bonus_speed = (int)read_u16(payload, &offset);
        }
        if (!read_int_field(payload, &offset, &member->speed))
            return false;
        member->traits = get_u32(payload + offset); offset += 4u;
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index) {
            if (version >= UINT32_C(9)) {
                member->status_ticks[status_index] =
                    read_u16(payload, &offset);
            } else {
                uint32_t raw = get_u32(payload + offset);
                offset += 4u;
                if (raw > UINT16_MAX) return false;
                member->status_ticks[status_index] =
                    (uint16_t)raw;
            }
        }
        if (!read_int_field(payload, &offset, &member->command_meter))
            return false;
        member->command_state = get_u32(payload + offset); offset += 4u;
        member->learned_actions = get_u32(payload + offset); offset += 4u;
        member->delayed_target_id = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &member->delayed_ticks) ||
            !read_int_field(payload, &offset, &member->delayed_power) ||
            !read_int_field(payload, &offset, &value))
            return false;
        member->delayed_element = (fantasy_element)value;
        member->controlled_actor_id = get_u32(payload + offset);
        offset += 4u;
        if (member->level < 1 || member->level > FANTASY_LEVEL_CAP ||
            member->roster_id < 0 ||
            member->roster_id >= FANTASY_ROSTER_COUNT)
            return false;
        member->max_hp = expected_member_max_hp(member);
        member->max_mp = expected_member_max_mp(member);
        if (version == UINT32_C(8)) {
            member->hp = minimum_int(member->hp, member->max_hp);
            member->mp = minimum_int(member->mp, member->max_mp);
            member->speed = expected_member_speed(member);
        }
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        fantasy_enemy *enemy = &restored.enemies[index];
        int status_index;
        enemy->actor_id = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &enemy->hp) ||
            !read_int_field(payload, &offset, &enemy->max_hp) ||
            !read_int_field(payload, &offset, &enemy->kind) ||
            !read_int_field(payload, &offset, &enemy->phase))
            return false;
        enemy->statuses = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &enemy->part) ||
            !read_int_field(payload, &offset, &enemy->row) ||
            !read_int_field(payload, &offset, &enemy->speed))
            return false;
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index) {
            if (version >= UINT32_C(9)) {
                enemy->status_ticks[status_index] =
                    read_u16(payload, &offset);
            } else {
                uint32_t raw = get_u32(payload + offset);
                offset += 4u;
                if (raw > UINT16_MAX) return false;
                enemy->status_ticks[status_index] =
                    (uint16_t)raw;
            }
        }
    }
    if (!read_int_field(payload, &offset, &restored.active_member) ||
        !read_int_field(payload, &offset, &restored.enemy_count) ||
        !read_int_field(payload, &offset, &restored.battle_round))
        return false;
    restored.defend_mask = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &restored.selected_enemy) ||
        !read_int_field(payload, &offset, &restored.selected_party) ||
        !read_int_field(payload, &offset, &restored.selected_spell))
        return false;
    if (version >= UINT32_C(9) &&
        !read_signed_field(
            payload, &offset, &restored.selected_summon))
        return false;
    if (!read_int_field(payload, &offset, &restored.selected_unique) ||
        !read_int_field(payload, &offset, &restored.command_input) ||
        !read_int_field(payload, &offset, &restored.encounter_id) ||
        !read_int_field(payload, &offset, &restored.boss_phase) ||
        !read_signed_field(payload, &offset, &restored.dialogue_event) ||
        !read_int_field(payload, &offset, &restored.dialogue_line) ||
        !read_signed_field(payload, &offset, &restored.shop_id) ||
        !read_int_field(payload, &offset, &restored.menu_index))
        return false;
    if (version >= UINT32_C(9) &&
        (!read_int_field(payload, &offset, &restored.menu_slot) ||
         !read_int_field(payload, &offset, &restored.menu_spell)))
        return false;
    if (!read_int_field(payload, &offset, &restored.formation_cursor) ||
        !read_int_field(payload, &offset, &restored.formation_slot) ||
        !read_int_field(payload, &offset, &restored.active_party_group))
        return false;
    for (index = 0; index < FANTASY_PARTY_GROUP_COUNT; ++index) {
        restored.party_required[index] = get_u32(payload + offset);
        offset += 4u;
        if (!read_int_field(payload, &offset,
                            &restored.party_minimum[index]))
            return false;
    }
    if (!read_int_field(payload, &offset, &restored.vehicle_mode) ||
        !read_int_field(payload, &offset, &value))
        return false;
    if (version >= UINT32_C(11)) {
        uint32_t settings_word = (uint32_t)value;
        if ((settings_word & ~UINT32_C(0xffff)) != 0u ||
            ((settings_word >> 13u) != 0u &&
             ((settings_word >> 12u) & UINT32_C(1)) == 0u))
            return false;
        restored.accessibility_mode = value & 0xff;
        restored.battle_settings =
            (settings_word >> 8u) &
            FANTASY_BATTLE_SETTING_MASK_ALL;
        restored.input_turn_armed =
            (int)((settings_word >> 12u) & UINT32_C(1));
        if (restored.input_turn_armed != 0)
            restored.input_command_cursor =
                (int)((settings_word >> 13u) & UINT32_C(7));
    } else {
        restored.accessibility_mode = value;
        restored.battle_settings = 0u;
    }
    if (!read_int_field(payload, &offset, &restored.flash_ticks))
        return false;
    restored.cinematic_seen = get_u32(payload + offset); offset += 4u;
    if (!read_signed_field(payload, &offset, &restored.cinematic_id) ||
        !read_int_field(payload, &offset, &restored.cinematic_page) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.cinematic_return_mode = (game_mode)value;
    if (!read_int_field(payload, &offset, &restored.cinematic_replay) ||
        !read_int_field(payload, &offset, &restored.chronicle_cursor) ||
        !read_int_field(payload, &offset, &restored.chronicle_page))
        return false;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        int phase;
        restored.party_atb[index].gauge = get_u32(payload + offset);
        offset += 4u;
        if (!read_int_field(payload, &offset, &phase)) return false;
        restored.party_atb[index].phase = (fantasy_atb_phase)phase;
        restored.party_atb[index].phase_ticks = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        int phase;
        restored.enemy_atb[index].gauge = get_u32(payload + offset);
        offset += 4u;
        if (!read_int_field(payload, &offset, &phase)) return false;
        restored.enemy_atb[index].phase = (fantasy_atb_phase)phase;
        restored.enemy_atb[index].phase_ticks = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (!read_signed_field(payload, &offset,
                               &restored.ready_queue[index]))
            return false;
    if (!read_int_field(payload, &offset, &restored.ready_count) ||
        !read_int_field(payload, &offset, &value))
        return false;
    if (value != 0 && value != 1) return false;
    restored.battle_action.active = value != 0;
    if (!read_int_field(payload, &offset, &value)) return false;
    restored.battle_action.side = (fantasy_actor_side)value;
    if (!read_signed_field(payload, &offset, &restored.battle_action.actor) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.battle_action.command = (fantasy_command)value;
    if (!read_signed_field(payload, &offset,
                           &restored.battle_action.target_enemy) ||
        !read_signed_field(payload, &offset,
                           &restored.battle_action.target_party))
        return false;
    restored.battle_action.target_enemy_id = get_u32(payload + offset);
    offset += 4u;
    restored.battle_action.target_party_id = get_u32(payload + offset);
    offset += 4u;
    if (!read_signed_field(payload, &offset,
                           &restored.battle_action.spell))
        return false;
    if (version >= UINT32_C(9) &&
        !read_signed_field(
            payload, &offset, &restored.battle_action.summon))
        return false;
    if (!read_signed_field(payload, &offset,
                           &restored.battle_action.unique_command) ||
        !read_int_field(payload, &offset,
                        &restored.battle_action.command_input) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.battle_action.phase = (fantasy_action_phase)value;
    restored.battle_action.phase_ticks = get_u32(payload + offset);
    offset += 4u;
    if (!read_int_field(payload, &offset, &value)) return false;
    restored.atb_mode = (fantasy_atb_mode)value;
    if (!read_int_field(payload, &offset, &restored.battle_speed) ||
        !read_int_field(payload, &offset, &restored.message_speed) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.atb_context = (fantasy_atb_context)value;
    if (!read_int_field(payload, &offset, &restored.manual_pause))
        return false;
    restored.atb_tick = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &restored.escape_progress) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.formation = (fantasy_formation)value;
    if (!read_int_field(payload, &offset, &value)) return false;
    restored.objective = (fantasy_objective)value;
    if (!read_int_field(payload, &offset, &restored.objective_value) ||
        !read_signed_field(payload, &offset, &restored.objective_target) ||
        !read_int_field(payload, &offset, &restored.objective_progress) ||
        !read_int_field(payload, &offset, &restored.escape_allowed))
        return false;
    restored.next_actor_id = get_u32(payload + offset); offset += 4u;
    restored.battle_flags = get_u32(payload + offset); offset += 4u;
    if (!read_int_field(payload, &offset, &restored.battle_terrain) ||
        !read_signed_field(payload, &offset,
                           &restored.last_command_index))
        return false;
    restored.last_command_source_id = get_u32(payload + offset);
    offset += 4u;
    restored.last_command_target_id = get_u32(payload + offset);
    offset += 4u;
    if (!read_int_field(payload, &offset, &restored.last_command_power) ||
        !read_int_field(payload, &offset, &value))
        return false;
    restored.last_command_element = (fantasy_element)value;
    restored.command_witness_mask = get_u32(payload + offset); offset += 4u;
    if (version >= UINT32_C(9)) {
        restored.summon_used_mask = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_BESTIARY_WORDS; ++index) {
        restored.bestiary_seen[index] = get_u32(payload + offset);
        offset += 4u;
        restored.bestiary_scanned[index] = get_u32(payload + offset);
        offset += 4u;
    }
    for (index = 0; index < FANTASY_BATTLE_LOG_CAPACITY; ++index) {
        fantasy_battle_log_entry *entry = &restored.battle_log[index];
        entry->tick = get_u32(payload + offset); offset += 4u;
        if (!read_int_field(payload, &offset, &value)) return false;
        entry->kind = (fantasy_battle_log_kind)value;
        entry->source_actor_id = get_u32(payload + offset); offset += 4u;
        entry->target_actor_id = get_u32(payload + offset); offset += 4u;
        if (!read_signed_field(payload, &offset, &entry->amount) ||
            !read_int_field(payload, &offset, &value))
            return false;
        entry->element = (fantasy_element)value;
        entry->flags = get_u32(payload + offset); offset += 4u;
    }
    if (!read_int_field(payload, &offset, &restored.battle_log_head) ||
        !read_int_field(payload, &offset, &restored.battle_log_count) ||
        !read_int_field(payload, &offset, &restored.last_effect_count) ||
        !read_int_field(payload, &offset, &restored.last_reaction_depth) ||
        !read_int_field(payload, &offset, &restored.resolution_capped))
        return false;
    if (version >= UINT32_C(10)) {
        restored.checkpoint_world =
            (fantasy_world_state)read_u8(payload, &offset);
        restored.world_state =
            (fantasy_world_state)read_u8(payload, &offset);
        restored.vehicle_unlocked =
            (uint32_t)read_u8(payload, &offset);
        for (index = 0; index < FANTASY_VEHICLE_COUNT; ++index) {
            restored.vehicle_zone[index] =
                (int)read_u8(payload, &offset);
            restored.vehicle_x[index] =
                (int)read_u8(payload, &offset);
            restored.vehicle_y[index] =
                (int)read_u8(payload, &offset);
        }
        for (index = 0; index < FANTASY_PARTY_GROUP_COUNT; ++index) {
            restored.party_zone[index] =
                (int)read_u8(payload, &offset);
            restored.party_x[index] =
                (int)read_u8(payload, &offset);
            restored.party_y[index] =
                (int)read_u8(payload, &offset);
            restored.party_vehicle[index] =
                (int)read_u8(payload, &offset);
        }
        restored.party_position_mask =
            (uint32_t)read_u8(payload, &offset);
        if (!read_signed_u8(
                payload, &offset, &restored.encounter_region))
            return false;
        restored.encounter_meter = read_u16(payload, &offset);
        restored.encounter_target = read_u16(payload, &offset);
        if (!read_signed_u8(
                payload, &offset, &restored.event_script))
            return false;
        restored.event_pc = (int)read_u8(payload, &offset);
        restored.event_wait = (int)read_u16(payload, &offset);
        restored.event_choice = (int)read_u8(payload, &offset);
        if (!read_signed_u8(
                payload, &offset, &restored.event_audio_cue))
            return false;
        restored.event_applied_mask = get_u32(payload + offset);
        offset += 4u;
        for (index = 0; index < FANTASY_EVENT_ACTOR_COUNT; ++index) {
            restored.event_actors[index].x =
                (int)read_u8(payload, &offset);
            restored.event_actors[index].y =
                (int)read_u8(payload, &offset);
            restored.event_actors[index].pose =
                (int)read_u8(payload, &offset);
            restored.event_actors[index].visible =
                (int)read_u8(payload, &offset);
        }
        restored.event_camera_x = read_i8(payload, &offset);
        restored.event_camera_y = read_i8(payload, &offset);
        for (index = 0; index < FANTASY_EVENT_VARIABLE_COUNT; ++index)
            restored.event_variables[index] =
                read_i16(payload, &offset);
    } else {
        initialize_legacy_world_extensions(&restored);
    }
    if (version >= UINT32_C(11))
        for (index = 0;
             index < FANTASY_STORY_FLAG_WORD_COUNT - 1; ++index) {
            restored.extended_flags[index] =
                get_u32(payload + offset);
            offset += 4u;
        }
    if (offset != (version >= UINT32_C(11) ?
                   GAME_V11_FIELDS_BYTES :
                   (version >= UINT32_C(10) ?
                    GAME_V10_FIELDS_BYTES :
                   (version >= UINT32_C(9) ?
                    GAME_V9_FIELDS_BYTES : GAME_V8_FIELDS_BYTES))))
        return false;
    for (reserve = offset; reserve < GAME_SAVE_BYTES; ++reserve)
        if (payload[reserve] != 0u) return false;
    restored.focused = 1;
    restored.input_system_open = GAME_INPUT_OVERLAY_NONE;
    restored.input_system_cursor = 0;
    restored.input_settings_context = FANTASY_ATB_CONTEXT_NONE;
    restored.pending_event = GAME_EVENT_NONE;
    restored.quit = false;
    if (restored.atb_context == FANTASY_ATB_CONTEXT_FOCUS_LOST)
        restored.atb_context = restored.manual_pause != 0 ?
            FANTASY_ATB_CONTEXT_MANUAL_PAUSE :
            (restored.ready_count > 0 ?
             FANTASY_ATB_CONTEXT_COMMAND_ROOT :
             FANTASY_ATB_CONTEXT_NONE);
    if (restored.atb_context == FANTASY_ATB_CONTEXT_SETTINGS)
        restored.atb_context =
            action_locks_gauges(&restored) ?
            FANTASY_ATB_CONTEXT_EXECUTION_LOCK :
            (restored.ready_count > 0 ?
             FANTASY_ATB_CONTEXT_COMMAND_ROOT :
             FANTASY_ATB_CONTEXT_NONE);
    if (battle_setting_enabled(
            &restored,
            FANTASY_BATTLE_SETTING_COMMAND_MEMORY_BIT) &&
        restored.input_turn_armed == 0 &&
        restored.mode == GAME_MODE_ENCOUNTER &&
        restored.active_member >= 0 &&
        restored.active_member < FANTASY_PARTY_COUNT)
        restored.input_command_cursor =
            remembered_command(
                &restored.party[restored.active_member]);
    if (version == UINT32_C(8)) {
        restored.selected_summon =
            restored.active_member >= 0 &&
            restored.active_member < FANTASY_PARTY_COUNT ?
            restored.party[restored.active_member].equipped_summon : -1;
        restored.menu_slot = 0;
        restored.menu_spell = 0;
        restored.battle_action.summon = -1;
        restored.summon_used_mask = 0u;
        normalize_legacy_gear_inventory(&restored);
        set_message(
            &restored,
            "Version-8 roster chronicle migrated with authored loadouts.");
    } else if (version == UINT32_C(9)) {
        set_message(&restored, "Version-9 loadout chronicle restored.");
    } else if (restored.event_script >= 0) {
        restore_event_boundary_message(&restored);
    } else {
        set_message(
            &restored,
            version == UINT32_C(10) ?
            "Version-10 world chronicle migrated." :
            "Version-11 story chronicle restored.");
    }
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static bool decode_v8(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v8_to_v11(
        game, payload, size, UINT32_C(8));
}

static bool decode_v9(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v8_to_v11(
        game, payload, size, UINT32_C(9));
}

static bool decode_v10(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v8_to_v11(
        game, payload, size, UINT32_C(10));
}

static bool decode_v11(game_state *game, const uint8_t *payload, size_t size)
{
    return decode_v8_to_v11(
        game, payload, size, UINT32_C(11));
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

static bool migrate_v6(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v6(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v7(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v7(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v8(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v8(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v9(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v9(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v10(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v10(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v11(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v11(decode->game, decode->payload, decode->payload_size));
}

bool game_save_decode(game_state *game, const uint8_t *payload, size_t size)
{
    static const kilixstate_migration migrations[] = {
        {UINT32_C(1), GAME_LEGACY_BYTES - 4u, false, migrate_v1},
        {UINT32_C(2), GAME_V2_BYTES - 4u, false, migrate_v2},
        {UINT32_C(3), GAME_V4_BYTES - 4u, false, migrate_v3},
        {UINT32_C(4), GAME_V4_BYTES - 4u, false, migrate_v4},
        {UINT32_C(5), GAME_V5_BYTES - 4u, false, migrate_v5},
        {UINT32_C(6), GAME_SAVE_BYTES - 4u, false, migrate_v6},
        {UINT32_C(7), GAME_SAVE_BYTES - 4u, false, migrate_v7},
        {UINT32_C(8), GAME_SAVE_BYTES - 4u, false, migrate_v8},
        {UINT32_C(9), GAME_SAVE_BYTES - 4u, false, migrate_v9},
        {UINT32_C(10), GAME_SAVE_BYTES - 4u, false, migrate_v10},
        {GAME_SAVE_VERSION, GAME_SAVE_BYTES - 4u, false, migrate_v11}
    };
    save_decode_context context = {game, payload, size};
    bool decoded;
    if (!game || !payload || size < 8u) return false;
    decoded =
        kilixstate_migrate(
            payload + 4u, size - 4u,
            migrations, sizeof migrations / sizeof migrations[0],
            &context, NULL) == KILIXSTATE_CODEC_OK;
    if (decoded) telemetry_reset(game);
    return decoded;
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
    for (index = 0; index < FANTASY_LEGACY_PARTY_COUNT; ++index) {
        write_field(payload, &offset, (uint32_t)member_max_hp(index, 1));
        write_field(payload, &offset, (uint32_t)member_max_mp(index, 1));
        write_field(payload, &offset, UINT32_C(1));
        write_field(payload, &offset, UINT32_C(0));
        write_field(payload, &offset, UINT32_C(0));
    }
    write_field(payload, &offset, UINT32_C(0));
    write_field(payload, &offset, UINT32_C(0));
}

static bool make_v5_fixture(const game_state *game,
                            uint8_t payload[GAME_V5_BYTES])
{
    size_t offset = 0u;
    int index;
    if (!game || !payload) return false;
    (void)memset(payload, 0, GAME_V5_BYTES);
    write_field(payload, &offset, GAME_SAVE_MAGIC);
    write_field(payload, &offset, UINT32_C(5));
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
    for (index = 0; index < FANTASY_LEGACY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        write_field(payload, &offset, (uint32_t)member->hp);
        write_field(payload, &offset, (uint32_t)member->mp);
        write_field(payload, &offset, (uint32_t)member->level);
        write_field(payload, &offset, (uint32_t)member->xp);
        write_field(payload, &offset,
                    (uint32_t)legacy_status_value(member->statuses));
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
        write_field(payload, &offset,
                    (uint32_t)legacy_status_value(enemy->statuses));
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
    return offset == GAME_V5_FIELDS_BYTES;
}

static bool make_v6_fixture(const game_state *game,
                            uint8_t payload[GAME_SAVE_BYTES])
{
    size_t offset = 0u;
    int index;
    if (!game || !payload) return false;
    (void)memset(payload, 0, GAME_SAVE_BYTES);
    write_field(payload, &offset, GAME_SAVE_MAGIC);
    write_field(payload, &offset, UINT32_C(6));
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
        write_field(payload, &offset,
                    (uint32_t)legacy_status_value(member->statuses));
        write_field(payload, &offset, (uint32_t)member->row);
        write_signed_field(payload, &offset, member->weapon);
        write_signed_field(payload, &offset, member->armor);
        write_signed_field(payload, &offset, member->accessory);
        write_field(payload, &offset, member->learned_spells);
        write_field(payload, &offset, (uint32_t)member->speed);
        write_field(payload, &offset,
                    (uint32_t)time_status_for(member->statuses));
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        const fantasy_enemy *enemy = &game->enemies[index];
        write_field(payload, &offset, (uint32_t)enemy->hp);
        write_field(payload, &offset, (uint32_t)enemy->max_hp);
        write_field(payload, &offset, (uint32_t)enemy->kind);
        write_field(payload, &offset, (uint32_t)enemy->phase);
        write_field(payload, &offset,
                    (uint32_t)legacy_status_value(enemy->statuses));
        write_field(payload, &offset, (uint32_t)enemy->part);
        write_field(payload, &offset, (uint32_t)enemy->speed);
        write_field(payload, &offset,
                    (uint32_t)time_status_for(enemy->statuses));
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
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        write_field(payload, &offset, game->party_atb[index].gauge);
        write_field(payload, &offset,
                    (uint32_t)game->party_atb[index].phase);
        write_field(payload, &offset, game->party_atb[index].phase_ticks);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        write_field(payload, &offset, game->enemy_atb[index].gauge);
        write_field(payload, &offset,
                    (uint32_t)game->enemy_atb[index].phase);
        write_field(payload, &offset, game->enemy_atb[index].phase_ticks);
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        write_signed_field(payload, &offset, game->ready_queue[index]);
    write_field(payload, &offset, (uint32_t)game->ready_count);
    write_field(payload, &offset, game->battle_action.active ? 1u : 0u);
    write_field(payload, &offset, (uint32_t)game->battle_action.side);
    write_signed_field(payload, &offset, game->battle_action.actor);
    write_field(payload, &offset, (uint32_t)game->battle_action.command);
    write_signed_field(payload, &offset, game->battle_action.target_enemy);
    write_signed_field(payload, &offset, game->battle_action.target_party);
    write_signed_field(payload, &offset, game->battle_action.spell);
    write_field(payload, &offset, (uint32_t)game->battle_action.phase);
    write_field(payload, &offset, game->battle_action.phase_ticks);
    write_field(payload, &offset, (uint32_t)game->atb_mode);
    write_field(payload, &offset, (uint32_t)game->battle_speed);
    write_field(payload, &offset, (uint32_t)game->message_speed);
    write_field(payload, &offset, (uint32_t)game->atb_context);
    write_field(payload, &offset, (uint32_t)game->manual_pause);
    write_field(payload, &offset, game->atb_tick);
    write_field(payload, &offset, (uint32_t)game->escape_progress);
    return offset == GAME_V6_FIELDS_BYTES;
}

static bool make_v7_fixture(const game_state *game,
                            uint8_t payload[GAME_SAVE_BYTES])
{
    size_t offset = 0u;
    int index;
    if (!game || !payload) return false;
    (void)memset(payload, 0, GAME_SAVE_BYTES);
    write_field(payload, &offset, GAME_SAVE_MAGIC);
    write_field(payload, &offset, UINT32_C(7));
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
        int status_index;
        write_field(payload, &offset, member->actor_id);
        write_field(payload, &offset, (uint32_t)member->hp);
        write_field(payload, &offset, (uint32_t)member->mp);
        write_field(payload, &offset, (uint32_t)member->level);
        write_field(payload, &offset, (uint32_t)member->xp);
        write_field(payload, &offset, member->statuses);
        write_field(payload, &offset, (uint32_t)member->row);
        write_signed_field(payload, &offset, member->weapon);
        write_signed_field(payload, &offset, member->armor);
        write_signed_field(payload, &offset, member->accessory);
        write_field(payload, &offset, member->learned_spells);
        write_field(payload, &offset, (uint32_t)member->speed);
        write_field(payload, &offset, member->traits);
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index)
            write_field(payload, &offset,
                        member->status_ticks[status_index]);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        const fantasy_enemy *enemy = &game->enemies[index];
        int status_index;
        write_field(payload, &offset, enemy->actor_id);
        write_field(payload, &offset, (uint32_t)enemy->hp);
        write_field(payload, &offset, (uint32_t)enemy->max_hp);
        write_field(payload, &offset, (uint32_t)enemy->kind);
        write_field(payload, &offset, (uint32_t)enemy->phase);
        write_field(payload, &offset, enemy->statuses);
        write_field(payload, &offset, (uint32_t)enemy->part);
        write_field(payload, &offset, (uint32_t)enemy->row);
        write_field(payload, &offset, (uint32_t)enemy->speed);
        for (status_index = 0;
             status_index < FANTASY_STATUS_COUNT; ++status_index)
            write_field(payload, &offset,
                        enemy->status_ticks[status_index]);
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
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        write_field(payload, &offset, game->party_atb[index].gauge);
        write_field(payload, &offset, (uint32_t)game->party_atb[index].phase);
        write_field(payload, &offset, game->party_atb[index].phase_ticks);
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index) {
        write_field(payload, &offset, game->enemy_atb[index].gauge);
        write_field(payload, &offset, (uint32_t)game->enemy_atb[index].phase);
        write_field(payload, &offset, game->enemy_atb[index].phase_ticks);
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        write_signed_field(payload, &offset, game->ready_queue[index]);
    write_field(payload, &offset, (uint32_t)game->ready_count);
    write_field(payload, &offset, game->battle_action.active ? 1u : 0u);
    write_field(payload, &offset, (uint32_t)game->battle_action.side);
    write_signed_field(payload, &offset, game->battle_action.actor);
    write_field(payload, &offset, (uint32_t)game->battle_action.command);
    write_signed_field(payload, &offset, game->battle_action.target_enemy);
    write_signed_field(payload, &offset, game->battle_action.target_party);
    write_field(payload, &offset, game->battle_action.target_enemy_id);
    write_field(payload, &offset, game->battle_action.target_party_id);
    write_signed_field(payload, &offset, game->battle_action.spell);
    write_field(payload, &offset, (uint32_t)game->battle_action.phase);
    write_field(payload, &offset, game->battle_action.phase_ticks);
    write_field(payload, &offset, (uint32_t)game->atb_mode);
    write_field(payload, &offset, (uint32_t)game->battle_speed);
    write_field(payload, &offset, (uint32_t)game->message_speed);
    write_field(payload, &offset, (uint32_t)game->atb_context);
    write_field(payload, &offset, (uint32_t)game->manual_pause);
    write_field(payload, &offset, game->atb_tick);
    write_field(payload, &offset, (uint32_t)game->escape_progress);
    write_field(payload, &offset, (uint32_t)game->formation);
    write_field(payload, &offset, (uint32_t)game->objective);
    write_field(payload, &offset, (uint32_t)game->objective_value);
    write_signed_field(payload, &offset, game->objective_target);
    write_field(payload, &offset, (uint32_t)game->objective_progress);
    write_field(payload, &offset, (uint32_t)game->escape_allowed);
    write_field(payload, &offset, game->next_actor_id);
    write_field(payload, &offset, game->battle_flags);
    for (index = 0; index < FANTASY_BESTIARY_WORDS; ++index) {
        write_field(payload, &offset, game->bestiary_seen[index]);
        write_field(payload, &offset, game->bestiary_scanned[index]);
    }
    for (index = 0; index < FANTASY_BATTLE_LOG_CAPACITY; ++index) {
        const fantasy_battle_log_entry *entry = &game->battle_log[index];
        write_field(payload, &offset, entry->tick);
        write_field(payload, &offset, (uint32_t)entry->kind);
        write_field(payload, &offset, entry->source_actor_id);
        write_field(payload, &offset, entry->target_actor_id);
        write_signed_field(payload, &offset, entry->amount);
        write_field(payload, &offset, (uint32_t)entry->element);
        write_field(payload, &offset, entry->flags);
    }
    write_field(payload, &offset, (uint32_t)game->battle_log_head);
    write_field(payload, &offset, (uint32_t)game->battle_log_count);
    write_field(payload, &offset, (uint32_t)game->last_effect_count);
    write_field(payload, &offset, (uint32_t)game->last_reaction_depth);
    write_field(payload, &offset, (uint32_t)game->resolution_capped);
    return offset == GAME_V7_FIELDS_BYTES;
}

static bool test_ready_party_actor(game_state *game, int actor)
{
    uint32_t increment;
    int attempts;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        actor < 0 || actor >= FANTASY_PARTY_COUNT ||
        game->party[actor].hp <= 0)
        return false;
    if (!ready_queue_contains(game, actor)) {
        if (game->party_atb[actor].phase != FANTASY_ATB_FILLING)
            return false;
        increment = atb_increment(game->party[actor].speed,
                                  time_status_for(
                                      game->party[actor].statuses),
                                  game->battle_speed);
        if (increment == 0u) return false;
        game->party_atb[actor].gauge =
            FANTASY_ATB_GAUGE_MAX -
            (increment < FANTASY_ATB_GAUGE_MAX ?
             increment : FANTASY_ATB_GAUGE_MAX);
        game_update(game);
    }
    for (attempts = 0; attempts < FANTASY_PARTY_COUNT; ++attempts) {
        if (game->active_member == actor &&
            game->party_atb[actor].phase == FANTASY_ATB_SELECTING)
            return true;
        (void)game_cycle_ready_actor(game, 1);
    }
    return false;
}

static bool test_finish_battle_action(game_state *game, int limit)
{
    int ticks = 0;
    while (game->mode == GAME_MODE_ENCOUNTER &&
           game->battle_action.active && ticks < limit) {
        game_update(game);
        ticks++;
    }
    return ticks < limit && !game->battle_action.active;
}

static fantasy_actor_ref test_party_actor(const game_state *game, int index)
{
    return (fantasy_actor_ref){
        FANTASY_ACTOR_PARTY, game->party[index].actor_id
    };
}

static fantasy_actor_ref test_enemy_actor(const game_state *game, int index)
{
    return (fantasy_actor_ref){
        FANTASY_ACTOR_ENEMY, game->enemies[index].actor_id
    };
}

static fantasy_target_request test_target_request(fantasy_target_mode mode)
{
    return (fantasy_target_request){
        .mode = mode,
        .selection = FANTASY_SELECTION_MANUAL,
        .side = FANTASY_TARGET_SIDE_OPPOSING,
        .row = FANTASY_TARGET_ROW_EITHER,
        .count = FANTASY_TARGET_CAPACITY,
        .include_ko = false,
        .allow_empty = false,
        .split_power = FANTASY_SPLIT_NONE,
        .selected_actor_id = 0u
    };
}

static bool test_phase2_target_matrix(char *error, size_t error_size)
{
    game_state game;
    game_state mirror;
    fantasy_actor_ref source;
    fantasy_target_request request;
    fantasy_target_set targets;
    fantasy_target_set mirror_targets;
    uint32_t removed_enemy_id;
    int index;

    game_init(&game);
    if (game_begin_encounter_id(&game, 2) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "target matrix encounter setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);

    request = test_target_request(FANTASY_TARGET_SELF);
    request.selection = FANTASY_SELECTION_AUTOMATIC;
    request.side = FANTASY_TARGET_SIDE_SOURCE;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != 1 ||
        targets.actors[0].actor_id != source.actor_id)
        return fail_test(error, error_size, "self target mode failed");

    request = test_target_request(FANTASY_TARGET_SINGLE_ALLY);
    request.side = FANTASY_TARGET_SIDE_ALLIED;
    request.selected_actor_id =
        game.party[FANTASY_JOB_WHITE_MAGE].actor_id;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != 1 ||
        targets.actors[0].actor_id != request.selected_actor_id)
        return fail_test(error, error_size, "single ally target mode failed");

    request = test_target_request(FANTASY_TARGET_ALL_ALLIES);
    request.side = FANTASY_TARGET_SIDE_ALLIED;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != FANTASY_PARTY_COUNT)
        return fail_test(error, error_size, "all ally target mode failed");

    request = test_target_request(FANTASY_TARGET_ALL_ENEMIES);
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != game.enemy_count)
        return fail_test(error, error_size, "all enemy target mode failed");
    for (index = 1; index < targets.count; ++index)
        if (targets.actors[index - 1].actor_id >=
            targets.actors[index].actor_id)
            return fail_test(error, error_size,
                             "group target order is not stable");

    request = test_target_request(FANTASY_TARGET_SIDE);
    request.side = FANTASY_TARGET_SIDE_ALLIED;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != FANTASY_PARTY_COUNT)
        return fail_test(error, error_size, "allied side target mode failed");
    request.side = FANTASY_TARGET_SIDE_OPPOSING;
    request.count = 1;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != 1 ||
        targets.actors[0].actor_id != game.enemies[0].actor_id)
        return fail_test(error, error_size,
                         "bounded opposing side target mode failed");

    request = test_target_request(FANTASY_TARGET_ROW);
    request.side = FANTASY_TARGET_SIDE_OPPOSING;
    request.row = FANTASY_TARGET_ROW_FRONT;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != 2 ||
        targets.actors[0].actor_id != game.enemies[0].actor_id ||
        targets.actors[1].actor_id != game.enemies[2].actor_id)
        return fail_test(error, error_size, "row target mode failed");

    request = test_target_request(FANTASY_TARGET_EVERYONE);
    request.side = FANTASY_TARGET_SIDE_EITHER;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != FANTASY_TARGET_CAPACITY)
        return fail_test(error, error_size, "everyone target mode failed");

    game.objective_target = 1;
    request = test_target_request(FANTASY_TARGET_OBJECTIVE);
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != 1 ||
        targets.actors[0].actor_id != game.enemies[1].actor_id)
        return fail_test(error, error_size, "objective target mode failed");
    game.objective_target = -1;

    request = test_target_request(FANTASY_TARGET_RANDOM);
    request.selection = FANTASY_SELECTION_RANDOM_STABLE;
    request.side = FANTASY_TARGET_SIDE_EITHER;
    mirror = game;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        !game_resolve_targets(&mirror, source, &request, &mirror_targets) ||
        targets.count != 1 || mirror_targets.count != 1 ||
        targets.actors[0].actor_id !=
            mirror_targets.actors[0].actor_id ||
        game.rng != mirror.rng)
        return fail_test(error, error_size,
                         "random-stable target mode diverged");

    game.party[FANTASY_JOB_RIGGER].hp = 1;
    request = test_target_request(FANTASY_TARGET_SINGLE_ALLY);
    request.side = FANTASY_TARGET_SIDE_ALLIED;
    request.selection = FANTASY_SELECTION_LOWEST_HP;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.actors[0].actor_id !=
            game.party[FANTASY_JOB_RIGGER].actor_id)
        return fail_test(error, error_size,
                         "lowest-HP target selection failed");

    apply_hp_change(
        &game, test_party_actor(&game, FANTASY_JOB_BLACK_MAGE),
        -game.party[FANTASY_JOB_BLACK_MAGE].hp);
    request = test_target_request(FANTASY_TARGET_DEAD_ALLY);
    request.side = FANTASY_TARGET_SIDE_ALLIED;
    request.include_ko = true;
    request.selected_actor_id =
        game.party[FANTASY_JOB_BLACK_MAGE].actor_id;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != 1 ||
        targets.actors[0].actor_id != request.selected_actor_id)
        return fail_test(error, error_size, "dead ally target mode failed");

    request = test_target_request(FANTASY_TARGET_SINGLE_ALLY);
    request.side = FANTASY_TARGET_SIDE_ALLIED;
    request.selected_actor_id =
        game.party[FANTASY_JOB_BLACK_MAGE].actor_id;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.actors[0].actor_id !=
            game.party[FANTASY_JOB_WHITE_MAGE].actor_id)
        return fail_test(error, error_size,
                         "stable ally retarget policy failed");

    removed_enemy_id = game.enemies[1].actor_id;
    apply_hp_change(&game, test_enemy_actor(&game, 1),
                    -game.enemies[1].hp);
    request = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    request.selected_actor_id = removed_enemy_id;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.actors[0].actor_id != game.enemies[2].actor_id)
        return fail_test(error, error_size,
                         "stable enemy retarget policy failed");

    apply_hp_change(&game, test_enemy_actor(&game, 0),
                    -game.enemies[0].hp);
    apply_hp_change(&game, test_enemy_actor(&game, 2),
                    -game.enemies[2].hp);
    request = test_target_request(FANTASY_TARGET_ALL_ENEMIES);
    request.allow_empty = true;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.count != 0)
        return fail_test(error, error_size,
                         "allow-empty target policy failed");
    request.allow_empty = false;
    if (game_resolve_targets(&game, source, &request, &targets))
        return fail_test(error, error_size,
                         "empty required target side was accepted");

    game_init(&game);
    if (game_begin_encounter_id(&game, 7) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "threat target setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    request = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    request.selection = FANTASY_SELECTION_HIGHEST_THREAT;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.actors[0].actor_id != game.enemies[1].actor_id)
        return fail_test(error, error_size,
                         "highest-threat target selection failed");

    request.side = (fantasy_target_side)4;
    if (game_resolve_targets(&game, source, &request, &targets))
        return fail_test(error, error_size,
                         "invalid target side was accepted");
    request = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    request.count = FANTASY_TARGET_RECORD_COUNT_LIMIT + 1;
    if (game_resolve_targets(&game, source, &request, &targets))
        return fail_test(error, error_size,
                         "oversized target record was accepted");
    request = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    request.split_power = (fantasy_split_power)3;
    if (game_resolve_targets(&game, source, &request, &targets))
        return fail_test(error, error_size,
                         "invalid split-power policy was accepted");
    source.side = (fantasy_actor_side)2;
    if (game_resolve_targets(&game, source, &request, &targets))
        return fail_test(error, error_size,
                         "invalid source side was accepted");
    return true;
}

static bool test_phase2_formation_matrix(char *error, size_t error_size)
{
    static const int encounters[FANTASY_FORMATION_COUNT] = {0, 1, 3, 2, 4};
    static const uint32_t party_gauges[FANTASY_FORMATION_COUNT] = {
        0u,
        FANTASY_ATB_GAUGE_MAX * UINT32_C(3) / UINT32_C(4),
        0u,
        FANTASY_ATB_GAUGE_MAX / UINT32_C(8),
        FANTASY_ATB_GAUGE_MAX / UINT32_C(3)
    };
    static const uint32_t enemy_gauges[FANTASY_FORMATION_COUNT] = {
        0u,
        0u,
        FANTASY_ATB_GAUGE_MAX / UINT32_C(2),
        FANTASY_ATB_GAUGE_MAX * UINT32_C(3) / UINT32_C(4),
        FANTASY_ATB_GAUGE_MAX / UINT32_C(3)
    };
    static const int escape_attempts[FANTASY_FORMATION_COUNT] = {
        2, 1, 4, 4, 1
    };
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    int formation;
    int index;

    for (formation = FANTASY_FORMATION_NORMAL;
         formation < FANTASY_FORMATION_COUNT; ++formation) {
        fantasy_target_request request =
            test_target_request(FANTASY_TARGET_ALL_ENEMIES);
        fantasy_target_set targets;
        game_init(&game);
        if (game_begin_encounter_id(&game, encounters[formation]) !=
                GAME_EVENT_ENCOUNTER ||
            game.formation != (fantasy_formation)formation ||
            game.party_atb[0].gauge != party_gauges[formation] ||
            game.enemy_atb[0].gauge != enemy_gauges[formation] ||
            required_escape_attempts(&game) !=
                escape_attempts[formation] ||
            game_formation_name(game.formation)[0] == '\0' ||
            !game_validate(&game, NULL, 0u))
            return fail_test(error, error_size,
                             "formation setup matrix failed");
        for (index = 0; index < game.enemy_count; ++index) {
            if (game.enemies[index].row != index % 2 ||
                game.enemies[index].actor_id <=
                    (uint32_t)FANTASY_PARTY_COUNT ||
                (index > 0 &&
                 game.enemies[index - 1].actor_id >=
                     game.enemies[index].actor_id))
                return fail_test(error, error_size,
                                 "formation row or actor ID setup failed");
        }
        if (!game_resolve_targets(
                &game, test_party_actor(&game, 0), &request, &targets) ||
            targets.count != game.enemy_count)
            return fail_test(error, error_size,
                             "formation target order failed");
        if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            restored.formation != game.formation ||
            restored.objective != game.objective ||
            restored.escape_allowed != game.escape_allowed)
            return fail_test(error, error_size,
                             "formation save boundary failed");
    }

    game_init(&game);
    if (game_begin_encounter_id(&game, 3) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "formation escape-speed setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        set_status(&game.party[index].statuses,
                   game.party[index].status_ticks,
                   FANTASY_STATUS_HASTE, 0u);
    if (required_escape_attempts(&game) != 3)
        return fail_test(error, error_size,
                         "party speed did not improve escape");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        remove_status(&game.party[index].statuses,
                      game.party[index].status_ticks,
                      FANTASY_STATUS_HASTE);
        set_status(&game.party[index].statuses,
                   game.party[index].status_ticks,
                   FANTASY_STATUS_SLOW, 0u);
    }
    for (index = 0; index < game.enemy_count; ++index)
        set_status(&game.enemies[index].statuses,
                   game.enemies[index].status_ticks,
                   FANTASY_STATUS_HASTE, 0u);
    if (required_escape_attempts(&game) != 5)
        return fail_test(error, error_size,
                         "enemy speed did not impede escape");

    game_init(&game);
    if (game_begin_encounter_id(&game, 1) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_back(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size,
                         "preemptive escape advantage failed");
    game_init(&game);
    if (game_begin_encounter_id(&game, 7) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_back(&game) != GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ENCOUNTER)
        return fail_test(error, error_size,
                         "locked formation escape failed");
    return true;
}

static bool test_log_has_reaction(const game_state *game, uint32_t flag)
{
    int offset;
    for (offset = 0; offset < game->battle_log_count; ++offset) {
        const fantasy_battle_log_entry *entry =
            game_battle_log_recent(game, offset);
        if (entry && entry->kind == FANTASY_LOG_REACTION &&
            (entry->flags & flag) != 0u)
            return true;
    }
    return false;
}

static bool test_phase2_damage_and_reactions(char *error,
                                             size_t error_size)
{
    static const fantasy_element_outcome golem_element_outcomes[
        FANTASY_ELEMENT_COUNT] = {
        FANTASY_ELEMENT_NORMAL,
        FANTASY_ELEMENT_NORMAL,
        FANTASY_ELEMENT_RESIST,
        FANTASY_ELEMENT_WEAK,
        FANTASY_ELEMENT_IMMUNE,
        FANTASY_ELEMENT_RESIST,
        FANTASY_ELEMENT_NORMAL,
        FANTASY_ELEMENT_NORMAL,
        FANTASY_ELEMENT_NORMAL
    };
    const uint32_t magical =
        FANTASY_EFFECT_FLAG_MAGICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION;
    const uint32_t physical =
        FANTASY_EFFECT_FLAG_PHYSICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION;
    game_state game;
    game_state variant;
    fantasy_actor_ref source;
    fantasy_actor_ref target;
    fantasy_element_outcome outcome;
    fantasy_element_outcome multi_outcome;
    fantasy_effect effect;
    fantasy_resolution resolution;
    fantasy_target_request request;
    fantasy_target_set targets;
    uint32_t old_actor_id;
    uint32_t core_actor_id;
    int normal;
    int weak;
    int resist;
    int immune;
    int multi;
    int front;
    int back;
    int guarded;
    int index;
    int hp_before;
    int party_hp_before;
    int party_hp_after;

    game_init(&game);
    if (game_begin_encounter_id(&game, 3) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "element matrix setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    game.rng = UINT32_C(0x10203040);
    variant = game;
    normal = calculate_damage(&variant, source, target, 30, 0u,
                              magical, &outcome);
    variant = game;
    weak = calculate_damage(
        &variant, source, target, 30,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_LIGHTNING),
        magical, &outcome);
    if (outcome != FANTASY_ELEMENT_WEAK)
        return fail_test(error, error_size,
                         "weak element outcome was not reported");
    variant = game;
    resist = calculate_damage(
        &variant, source, target, 30,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_ICE),
        magical, &outcome);
    if (outcome != FANTASY_ELEMENT_RESIST)
        return fail_test(error, error_size,
                         "resisted element outcome was not reported");
    variant = game;
    immune = calculate_damage(
        &variant, source, target, 30,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_WATER),
        magical, &outcome);
    if (outcome != FANTASY_ELEMENT_IMMUNE)
        return fail_test(error, error_size,
                         "immune element outcome was not reported");
    variant = game;
    multi = calculate_damage(
        &variant, source, target, 30,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_LIGHTNING) |
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_ICE),
        magical, &multi_outcome);
    if (!(weak > multi && multi > normal && normal > resist &&
          resist > 0 && immune == 0 &&
          multi_outcome == FANTASY_ELEMENT_WEAK) ||
        game_enemy_affinity(4, FANTASY_ELEMENT_LIGHTNING) !=
            FANTASY_ELEMENT_WEAK ||
        game_enemy_affinity(4, FANTASY_ELEMENT_ICE) !=
            FANTASY_ELEMENT_RESIST ||
        game_enemy_affinity(4, FANTASY_ELEMENT_WATER) !=
            FANTASY_ELEMENT_IMMUNE ||
        FANTASY_ELEMENT_COUNT != 9)
        return fail_test(error, error_size,
                         "element multiplier matrix failed");
    for (index = FANTASY_ELEMENT_NONE;
         index < FANTASY_ELEMENT_COUNT; ++index) {
        variant = game;
        variant.rng = UINT32_C(0x10203040);
        multi = calculate_damage(
            &variant, source, target, 30,
            FANTASY_ELEMENT_BIT((fantasy_element)index),
            magical, &outcome);
        if (outcome != golem_element_outcomes[index] ||
            multi < -9999 || multi > 9999 ||
            (outcome == FANTASY_ELEMENT_IMMUNE && multi != 0) ||
            (outcome != FANTASY_ELEMENT_IMMUNE &&
             outcome != FANTASY_ELEMENT_ABSORB && multi <= 0))
            return fail_test(error, error_size,
                             "all-element outcome matrix failed");
    }

    game_init(&game);
    if (game_begin_encounter_id(&game, 4) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "absorb matrix setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    game.rng = UINT32_C(0x55667788);
    variant = game;
    normal = calculate_damage(&variant, source, target, 30, 0u,
                              magical, &outcome);
    variant = game;
    resist = calculate_damage(
        &variant, source, target, 30,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_FIRE),
        magical, &outcome);
    if (resist >= 0 || outcome != FANTASY_ELEMENT_ABSORB)
        return fail_test(error, error_size,
                         "absorbed element did not become healing");
    variant = game;
    multi = calculate_damage(
        &variant, source, target, 30,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_FIRE) |
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_ICE),
        magical, &multi_outcome);
    if (!(multi > 0 && multi < normal) ||
        multi_outcome != FANTASY_ELEMENT_RESIST ||
        game_enemy_affinity(3, FANTASY_ELEMENT_FIRE) !=
            FANTASY_ELEMENT_ABSORB)
        return fail_test(error, error_size,
                         "multi-element absorb resolution failed");
    game.enemies[0].hp = game.enemies[0].max_hp / 2;
    hp_before = game.enemies[0].hp;
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_DAMAGE,
        .target = {
            .mode = FANTASY_TARGET_SINGLE_ENEMY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .selected_actor_id = target.actor_id
        },
        .power = 30,
        .elements = FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_FIRE),
        .chance = UINT16_MAX,
        .flags = magical
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.enemies[0].hp <= hp_before ||
        !game_battle_log_recent(&game, 0) ||
        game_battle_log_recent(&game, 0)->kind != FANTASY_LOG_HEAL)
        return fail_test(error, error_size,
                         "absorbed damage was not logged as healing");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "damage pipeline setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    game.rng = UINT32_C(0x31415926);
    variant = game;
    variant.party[0].row = 0;
    front = calculate_damage(&variant, source, target, 40, 0u,
                             physical, &outcome);
    variant = game;
    variant.party[0].row = 1;
    back = calculate_damage(&variant, source, target, 40, 0u,
                            physical, &outcome);
    if (front <= back)
        return fail_test(error, error_size,
                         "source row did not reduce physical damage");
    variant = game;
    variant.party[0].row = 0;
    front = calculate_damage(&variant, source, target, 40, 0u,
                             magical, &outcome);
    variant = game;
    variant.party[0].row = 1;
    back = calculate_damage(&variant, source, target, 40, 0u,
                            magical, &outcome);
    if (front != back)
        return fail_test(error, error_size,
                         "source row incorrectly changed magic");

    source = test_enemy_actor(&game, 0);
    target = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    variant = game;
    variant.rng = UINT32_C(0x27182818);
    variant.party[0].row = 0;
    front = calculate_damage(&variant, source, target, 50, 0u,
                             physical, &outcome);
    normal = front;
    variant = game;
    variant.rng = UINT32_C(0x27182818);
    variant.party[0].row = 1;
    back = calculate_damage(&variant, source, target, 50, 0u,
                            physical, &outcome);
    if (front <= back)
        return fail_test(error, error_size,
                         "target row did not reduce physical damage");
    variant = game;
    variant.rng = UINT32_C(0x27182818);
    variant.party[0].row = 0;
    front = calculate_damage(&variant, source, target, 50, 0u,
                             magical, &outcome);
    variant = game;
    variant.rng = UINT32_C(0x27182818);
    variant.party[0].row = 1;
    back = calculate_damage(&variant, source, target, 50, 0u,
                            magical, &outcome);
    if (front != back)
        return fail_test(error, error_size,
                         "target row incorrectly changed magic");
    variant = game;
    variant.rng = UINT32_C(0x27182818);
    variant.defend_mask = UINT32_C(1);
    guarded = calculate_damage(&variant, source, target, 50, 0u,
                               physical, &outcome);
    if (guarded >= normal)
        return fail_test(error, error_size,
                         "guard did not reduce damage");

    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    variant = game;
    variant.rng = UINT32_C(0xabcdef01);
    normal = calculate_damage(&variant, source, target, 40, 0u,
                              physical, &outcome);
    variant = game;
    variant.rng = UINT32_C(0xabcdef01);
    set_status(&variant.party[0].statuses,
               variant.party[0].status_ticks,
               FANTASY_STATUS_BLIND, 0u);
    resist = calculate_damage(&variant, source, target, 40, 0u,
                              physical, &outcome);
    variant = game;
    variant.rng = UINT32_C(0xabcdef01);
    set_status(&variant.party[0].statuses,
               variant.party[0].status_ticks,
               FANTASY_STATUS_BERSERK, 0u);
    weak = calculate_damage(&variant, source, target, 40, 0u,
                            physical, &outcome);
    if (!(weak > normal && normal > resist))
        return fail_test(error, error_size,
                         "source conditions did not modify damage");
    variant = game;
    variant.rng = UINT32_C(0xabcdef01);
    variant.formation = FANTASY_FORMATION_BACK;
    back = calculate_damage(&variant, source, target, 40, 0u,
                            physical, &outcome);
    if (back >= normal)
        return fail_test(error, error_size,
                         "back attack formation modifier failed");
    variant = game;
    variant.rng = UINT32_C(0xabcdef01);
    if (calculate_damage(&variant, source, target, INT_MAX, 0u,
                         physical, &outcome) != 9999)
        return fail_test(error, error_size,
                         "damage cap or integer saturation failed");
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 0;
    variant.rng = UINT32_C(1);
    normal = calculate_damage(&variant, source, target, 40, 0u,
                              physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 0;
    variant.rng = UINT32_C(98);
    weak = calculate_damage(&variant, source, target, 40, 0u,
                            physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 0;
    variant.rng = UINT32_C(17);
    resist = calculate_damage(&variant, source, target, 40, 0u,
                              physical, &outcome);
    if (!(weak > normal && resist > weak))
        return fail_test(error, error_size,
                         "variance or critical modifier failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "equipment affinity setup failed");
    source = test_enemy_actor(&game, 0);
    target = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    variant = game;
    variant.rng = UINT32_C(0x44556677);
    variant.party[FANTASY_JOB_KNIGHT].armor = 6;
    normal = calculate_damage(
        &variant, source, target, 50,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_FIRE),
        magical, &outcome);
    if (outcome != FANTASY_ELEMENT_NORMAL)
        return fail_test(error, error_size,
                         "ordinary armor changed elemental affinity");
    variant = game;
    variant.rng = UINT32_C(0x44556677);
    variant.gear_owned |= UINT32_C(1) << 7;
    variant.party[FANTASY_JOB_KNIGHT].armor = 7;
    resist = calculate_damage(
        &variant, source, target, 50,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_FIRE),
        magical, &outcome);
    if (outcome != FANTASY_ELEMENT_RESIST || resist >= normal)
        return fail_test(error, error_size,
                         "Prism Mail affinity did not reduce damage");
    target = test_party_actor(&game, FANTASY_JOB_WHITE_MAGE);
    variant = game;
    variant.rng = UINT32_C(0x44556677);
    immune = calculate_damage(
        &variant, source, target, 50,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_SHADOW),
        magical, &outcome);
    if (outcome != FANTASY_ELEMENT_IMMUNE || immune != 0)
        return fail_test(error, error_size,
                         "Ward Charm affinity did not prevent damage");
    start_enemy_attack(&game, 0, FANTASY_JOB_WHITE_MAGE, immune);
    if (game.enemy_attack_damage != 0 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "immune hit presentation was not zero damage");
    clear_enemy_attack(&game);

    game_init(&game);
    if (game_begin_encounter_id(&game, 2) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "split-power setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_DAMAGE,
        .target = {
            .mode = FANTASY_TARGET_ALL_ENEMIES,
            .selection = FANTASY_SELECTION_AUTOMATIC,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = FANTASY_TARGET_CAPACITY,
            .split_power = FANTASY_SPLIT_NONE
        },
        .power = 30,
        .chance = UINT16_MAX,
        .flags = physical
    };
    variant = game;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    effect.target.split_power = FANTASY_SPLIT_DIVIDE_BY_TARGETS;
    {
        fantasy_resolution divided = {0};
        apply_effect(&variant, source, &effect, &divided);
    }
    front = 0;
    back = 0;
    for (index = 0; index < game.enemy_count; ++index) {
        front += game.enemies[index].max_hp - game.enemies[index].hp;
        back += variant.enemies[index].max_hp -
                variant.enemies[index].hp;
    }
    if (front <= back)
        return fail_test(error, error_size,
                         "split-power damage was not reduced");

    target = test_enemy_actor(&variant, 0);
    hp_before = variant.enemies[0].hp;
    effect.target = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    effect.target.selected_actor_id = target.actor_id;
    effect.chance = 0u;
    resolution = (fantasy_resolution){0};
    apply_effect(&variant, source, &effect, &resolution);
    if (variant.enemies[0].hp != hp_before)
        return fail_test(error, error_size,
                         "zero-chance effect was applied");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "intercept/cover setup failed");
    source = test_enemy_actor(&game, 0);
    game.party[FANTASY_JOB_RIGGER].hp = 1;
    hp_before = game.party[FANTASY_JOB_KNIGHT].hp;
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_DAMAGE,
        .target = {
            .mode = FANTASY_TARGET_SINGLE_ENEMY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .selected_actor_id =
                game.party[FANTASY_JOB_BLACK_MAGE].actor_id
        },
        .power = 20,
        .chance = UINT16_MAX,
        .flags = FANTASY_EFFECT_FLAG_PHYSICAL
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.party[FANTASY_JOB_KNIGHT].hp >= hp_before ||
        game.party[FANTASY_JOB_BLACK_MAGE].hp !=
            game.party[FANTASY_JOB_BLACK_MAGE].max_hp ||
        game.party[FANTASY_JOB_RIGGER].hp != 1 ||
        !test_log_has_reaction(&game, FANTASY_TRAIT_INTERCEPT) ||
        !test_log_has_reaction(&game, FANTASY_TRAIT_COVER))
        return fail_test(error, error_size,
                         "intercept/cover priority failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "reflection setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        game.party[index].traits = 0u;
    set_status(&game.party[FANTASY_JOB_BLACK_MAGE].statuses,
               game.party[FANTASY_JOB_BLACK_MAGE].status_ticks,
               FANTASY_STATUS_REFLECT, 0u);
    source = test_enemy_actor(&game, 0);
    hp_before = game.enemies[0].hp;
    normal = game.party[FANTASY_JOB_BLACK_MAGE].hp;
    effect.target.selected_actor_id =
        game.party[FANTASY_JOB_BLACK_MAGE].actor_id;
    effect.flags = FANTASY_EFFECT_FLAG_MAGICAL;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.enemies[0].hp >= hp_before ||
        game.party[FANTASY_JOB_BLACK_MAGE].hp != normal ||
        !test_log_has_reaction(
            &game, FANTASY_STATUS_BIT(FANTASY_STATUS_REFLECT)))
        return fail_test(error, error_size,
                         "reflection priority failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 3) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "attack replacement setup failed");
    source = test_party_actor(&game, FANTASY_JOB_BLACK_MAGE);
    target = test_enemy_actor(&game, 0);
    effect.target = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    effect.target.selected_actor_id = target.actor_id;
    effect.power = 24;
    effect.chance = UINT16_MAX;
    effect.flags = FANTASY_EFFECT_FLAG_PHYSICAL |
                   FANTASY_EFFECT_FLAG_ATTACK |
                   FANTASY_EFFECT_FLAG_NO_REACTION;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (!test_log_has_reaction(&game, FANTASY_TRAIT_REPLACE_ATTACK) ||
        !game_battle_log_recent(&game, 0) ||
        game_battle_log_recent(&game, 0)->element !=
            FANTASY_ELEMENT_LIGHTNING)
        return fail_test(error, error_size,
                         "attack replacement priority failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "counter setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    hp_before = game.party[FANTASY_JOB_KNIGHT].hp;
    effect.target = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    effect.target.selected_actor_id = target.actor_id;
    effect.power = 1;
    effect.chance = UINT16_MAX;
    effect.flags = FANTASY_EFFECT_FLAG_PHYSICAL;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.party[FANTASY_JOB_KNIGHT].hp >= hp_before ||
        resolution.maximum_depth != 1 ||
        !test_log_has_reaction(&game, FANTASY_TRAIT_COUNTER))
        return fail_test(error, error_size,
                         "counter reaction failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 7) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "final-action setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    party_hp_before = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        party_hp_before += game.party[index].hp;
    effect.target = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    effect.target.selected_actor_id = target.actor_id;
    effect.power = INT_MAX;
    effect.chance = UINT16_MAX;
    effect.flags = FANTASY_EFFECT_FLAG_PHYSICAL;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    party_hp_after = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        party_hp_after += game.party[index].hp;
    if (game.enemies[0].hp != 0 ||
        party_hp_after >= party_hp_before ||
        resolution.maximum_depth < 1 ||
        !test_log_has_reaction(&game, FANTASY_TRAIT_FINAL_ACTION))
        return fail_test(error, error_size,
                         "final-action reaction failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 7) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "transform/add setup failed");
    old_actor_id = game.enemies[0].actor_id;
    core_actor_id = game.enemies[1].actor_id;
    apply_hp_change(&game, test_enemy_actor(&game, 0),
                    -game.enemies[0].hp);
    game.enemies[1].hp = game.enemies[1].max_hp / 2 + 1;
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    effect.target = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    effect.target.selected_actor_id = core_actor_id;
    effect.power = 20;
    effect.chance = UINT16_MAX;
    effect.flags = physical;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.enemies[1].actor_id != core_actor_id ||
        game.enemies[1].phase != 2 ||
        game.enemies[0].hp <= 0 ||
        game.enemies[0].actor_id == old_actor_id ||
        game.enemies[0].kind != 6 ||
        game.enemies[0].actor_id <= game.enemies[2].actor_id)
        return fail_test(error, error_size,
                         "dynamic transform/add actor identity failed");
    request = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    request.selected_actor_id = old_actor_id;
    if (!game_resolve_targets(&game, source, &request, &targets) ||
        targets.actors[0].actor_id != core_actor_id)
        return fail_test(error, error_size,
                         "removed dynamic actor retarget failed");

    resolution = (fantasy_resolution){
        .depth = FANTASY_REACTION_DEPTH_LIMIT
    };
    apply_reaction_damage(&game, source, target, 1, &resolution, false);
    if (!resolution.capped ||
        resolution.effect_count != 0 ||
        resolution.depth != FANTASY_REACTION_DEPTH_LIMIT)
        return fail_test(error, error_size,
                         "reaction recursion limit failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 2) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "effect budget setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_SCAN,
        .target = {
            .mode = FANTASY_TARGET_ALL_ENEMIES,
            .selection = FANTASY_SELECTION_AUTOMATIC,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = FANTASY_TARGET_CAPACITY
        },
        .chance = UINT16_MAX
    };
    resolution = (fantasy_resolution){0};
    for (index = 0; index < 24; ++index)
        apply_effect(&game, source, &effect, &resolution);
    if (resolution.effect_count != FANTASY_EFFECT_BUDGET ||
        !resolution.capped ||
        game.battle_log_count != FANTASY_BATTLE_LOG_CAPACITY ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "effect budget or circular log limit failed");
    return true;
}

static bool test_phase2_effect_status_objective_matrix(
    char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    game_state variant;
    fantasy_actor_ref source;
    fantasy_actor_ref target;
    fantasy_effect effect;
    fantasy_resolution resolution;
    fantasy_battle_action action;
    fantasy_element_outcome outcome;
    uint8_t payload[GAME_SAVE_BYTES];
    uint32_t actor_id;
    int before;
    int after;
    int party_hp_before;
    int party_hp_after;
    int index;
    int status;

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "condition persistence setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_party_actor(&game, FANTASY_JOB_BLACK_MAGE);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_ADD_STATUS,
        .target = {
            .mode = FANTASY_TARGET_SINGLE_ALLY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_ALLIED,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .selected_actor_id = target.actor_id
        },
        .chance = UINT16_MAX
    };
    resolution = (fantasy_resolution){0};
    for (status = FANTASY_STATUS_POISON;
         status < FANTASY_STATUS_COUNT; ++status) {
        effect.status = (fantasy_status)status;
        effect.duration_ticks = (uint16_t)(status + 2);
        apply_effect(&game, source, &effect, &resolution);
        if (!has_status(game.party[FANTASY_JOB_BLACK_MAGE].statuses,
                        (fantasy_status)status) ||
            game.party[FANTASY_JOB_BLACK_MAGE].status_ticks[status] !=
                (uint16_t)(status + 2) ||
            strcmp(game_status_name((fantasy_status)status), "OK") == 0)
            return fail_test(error, error_size,
                             "condition apply/UI matrix failed");
    }
    if (!game_validate(&game, NULL, 0u) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.party[FANTASY_JOB_BLACK_MAGE].statuses !=
            game.party[FANTASY_JOB_BLACK_MAGE].statuses ||
        memcmp(restored.party[FANTASY_JOB_BLACK_MAGE].status_ticks,
               game.party[FANTASY_JOB_BLACK_MAGE].status_ticks,
               sizeof game.party[FANTASY_JOB_BLACK_MAGE].status_ticks) != 0)
        return fail_test(error, error_size,
                         "condition persistence matrix failed");
    effect.kind = FANTASY_EFFECT_REMOVE_STATUS;
    effect.status = FANTASY_STATUS_NONE;
    effect.duration_ticks = 0u;
    apply_effect(&game, source, &effect, &resolution);
    if (game.party[FANTASY_JOB_BLACK_MAGE].statuses != 0u)
        return fail_test(error, error_size,
                         "condition clear effect failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 4) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "condition immunity setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_ADD_STATUS,
        .target = {
            .mode = FANTASY_TARGET_SINGLE_ENEMY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .selected_actor_id = target.actor_id
        },
        .status = FANTASY_STATUS_POISON,
        .chance = UINT16_MAX,
        .duration_ticks = 4u
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (has_status(game.enemies[0].statuses, FANTASY_STATUS_POISON))
        return fail_test(error, error_size,
                         "enemy condition immunity failed");
    effect.status = FANTASY_STATUS_SLOW;
    apply_effect(&game, source, &effect, &resolution);
    if (!has_status(game.enemies[0].statuses, FANTASY_STATUS_SLOW))
        return fail_test(error, error_size,
                         "nonimmune enemy condition was rejected");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "revival effect setup failed");
    source = test_party_actor(&game, FANTASY_JOB_WHITE_MAGE);
    target = test_party_actor(&game, FANTASY_JOB_BLACK_MAGE);
    apply_hp_change(&game, target,
                    -game.party[FANTASY_JOB_BLACK_MAGE].hp);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_REVIVE,
        .target = {
            .mode = FANTASY_TARGET_DEAD_ALLY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_ALLIED,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .include_ko = true,
            .selected_actor_id = target.actor_id
        },
        .power = 25,
        .chance = UINT16_MAX
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.party[FANTASY_JOB_BLACK_MAGE].hp <= 0 ||
        has_status(game.party[FANTASY_JOB_BLACK_MAGE].statuses,
                   FANTASY_STATUS_KO) ||
        game.party_atb[FANTASY_JOB_BLACK_MAGE].phase !=
            FANTASY_ATB_FILLING)
        return fail_test(error, error_size, "revival effect failed");
    apply_hp_change(&game, target, -5);
    before = game.party[FANTASY_JOB_BLACK_MAGE].hp;
    effect.kind = FANTASY_EFFECT_HEAL;
    effect.target.mode = FANTASY_TARGET_SINGLE_ALLY;
    effect.target.include_ko = false;
    effect.power = 12;
    apply_effect(&game, source, &effect, &resolution);
    if (game.party[FANTASY_JOB_BLACK_MAGE].hp - before != 12)
        return fail_test(error, error_size, "healing effect failed");

    target = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    game.party_atb[FANTASY_JOB_KNIGHT].gauge = 100u;
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_MODIFY_GAUGE,
        .target = {
            .mode = FANTASY_TARGET_SELF,
            .selection = FANTASY_SELECTION_AUTOMATIC,
            .side = FANTASY_TARGET_SIDE_SOURCE,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1
        },
        .chance = UINT16_MAX,
        .amount = INT_MAX
    };
    source = target;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.party_atb[FANTASY_JOB_KNIGHT].gauge !=
        FANTASY_ATB_GAUGE_MAX)
        return fail_test(error, error_size,
                         "positive gauge clamp failed");
    effect.amount = INT_MIN;
    apply_effect(&game, source, &effect, &resolution);
    if (game.party_atb[FANTASY_JOB_KNIGHT].gauge != 0u)
        return fail_test(error, error_size,
                         "negative gauge clamp failed");

    game.party[FANTASY_JOB_KNIGHT].mp = 0;
    effect.kind = FANTASY_EFFECT_MODIFY_RESOURCE;
    effect.resource = 1;
    effect.amount = 5;
    apply_effect(&game, source, &effect, &resolution);
    if (game.party[FANTASY_JOB_KNIGHT].mp != 5)
        return fail_test(error, error_size,
                         "resource modification effect failed");
    effect.kind = FANTASY_EFFECT_MOVE_ROW;
    effect.resource = 0;
    effect.amount = 1;
    apply_effect(&game, source, &effect, &resolution);
    if (game.party[FANTASY_JOB_KNIGHT].row != 1)
        return fail_test(error, error_size, "row movement effect failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "periodic condition setup failed");
    target = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    game.party[FANTASY_JOB_KNIGHT].hp =
        game.party[FANTASY_JOB_KNIGHT].max_hp / 2;
    set_status(&game.party[0].statuses, game.party[0].status_ticks,
               FANTASY_STATUS_REGEN, 2u);
    set_status(&game.party[0].statuses, game.party[0].status_ticks,
               FANTASY_STATUS_POISON, 2u);
    set_status(&game.party[0].statuses, game.party[0].status_ticks,
               FANTASY_STATUS_SAP, 2u);
    before = game.party[0].hp;
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    after = game.party[0].hp;
    if (after != before +
        maximum_int(1, game.party[0].max_hp / 20) -
        maximum_int(3, game.party[0].max_hp / 24) -
        maximum_int(2, game.party[0].max_hp / 32) ||
        game.party[0].status_ticks[FANTASY_STATUS_REGEN] != 1u)
        return fail_test(error, error_size,
                         "periodic condition ordering failed");
    set_status(&game.party[FANTASY_JOB_BLACK_MAGE].statuses,
               game.party[FANTASY_JOB_BLACK_MAGE].status_ticks,
               FANTASY_STATUS_DOOM, 1u);
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    if (game.party[FANTASY_JOB_BLACK_MAGE].hp != 0 ||
        !has_status(game.party[FANTASY_JOB_BLACK_MAGE].statuses,
                    FANTASY_STATUS_KO) ||
        has_status(game.party[FANTASY_JOB_BLACK_MAGE].statuses,
                   FANTASY_STATUS_DOOM))
        return fail_test(error, error_size,
                         "doom condition expiration failed");

    source = test_enemy_actor(&game, 0);
    target = test_party_actor(&game, FANTASY_JOB_WHITE_MAGE);
    set_status(&game.party[FANTASY_JOB_WHITE_MAGE].statuses,
               game.party[FANTASY_JOB_WHITE_MAGE].status_ticks,
               FANTASY_STATUS_VANISH, 0u);
    variant = game;
    before = calculate_damage(
        &variant, source, target, 40, 0u,
        FANTASY_EFFECT_FLAG_PHYSICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION, &outcome);
    variant = game;
    after = calculate_damage(
        &variant, source, target, 40, 0u,
        FANTASY_EFFECT_FLAG_MAGICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION, &outcome);
    if (before != 0 || after <= 0)
        return fail_test(error, error_size,
                         "vanish condition interaction failed");
    remove_status(&game.party[FANTASY_JOB_WHITE_MAGE].statuses,
                  game.party[FANTASY_JOB_WHITE_MAGE].status_ticks,
                  FANTASY_STATUS_VANISH);
    set_status(&game.party[FANTASY_JOB_WHITE_MAGE].statuses,
               game.party[FANTASY_JOB_WHITE_MAGE].status_ticks,
               FANTASY_STATUS_FLOAT, 0u);
    variant = game;
    before = calculate_damage(
        &variant, source, target, 40,
        FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_EARTH),
        FANTASY_EFFECT_FLAG_MAGICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION, &outcome);
    if (before != 0 || outcome != FANTASY_ELEMENT_IMMUNE)
        return fail_test(error, error_size,
                         "float condition interaction failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "forced condition command setup failed");
    action = (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_PARTY,
        .actor = FANTASY_JOB_KNIGHT,
        .command = FANTASY_COMMAND_DEFEND,
        .target_enemy = 0,
        .target_party = 0,
        .target_enemy_id = game.enemies[0].actor_id,
        .target_party_id = game.party[0].actor_id,
        .spell = FANTASY_SPELL_CRESCENT,
        .phase = FANTASY_ACTION_RESOLVING
    };
    set_status(&game.party[0].statuses, game.party[0].status_ticks,
               FANTASY_STATUS_SLEEP, 2u);
    resolve_party_action(&game, &action);
    if (has_status(game.party[0].statuses, FANTASY_STATUS_SLEEP) ||
        (game.defend_mask & UINT32_C(1)) != 0u)
        return fail_test(error, error_size,
                         "sleep action loss failed");
    set_status(&game.party[0].statuses, game.party[0].status_ticks,
               FANTASY_STATUS_BERSERK, 0u);
    before = game.enemies[0].hp;
    resolve_party_action(&game, &action);
    if (game.enemies[0].hp >= before ||
        (game.defend_mask & UINT32_C(1)) != 0u)
        return fail_test(error, error_size,
                         "berserk forced attack failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "charm targeting setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        game.party[index].traits = 0u;
    set_status(&game.party[0].statuses, game.party[0].status_ticks,
               FANTASY_STATUS_CHARM, 0u);
    action = (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_PARTY,
        .actor = 0,
        .command = FANTASY_COMMAND_ATTACK,
        .target_enemy = 0,
        .target_party = 0,
        .target_enemy_id = game.enemies[0].actor_id,
        .target_party_id = game.party[0].actor_id,
        .spell = FANTASY_SPELL_CRESCENT,
        .phase = FANTASY_ACTION_RESOLVING
    };
    before = game.enemies[0].hp;
    party_hp_before = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        party_hp_before += game.party[index].hp;
    resolve_party_action(&game, &action);
    party_hp_after = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        party_hp_after += game.party[index].hp;
    if (game.enemies[0].hp != before ||
        party_hp_after >= party_hp_before)
        return fail_test(error, error_size,
                         "charm allied targeting failed");
    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "confusion targeting setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        game.party[index].traits = 0u;
    set_status(&game.party[0].statuses, game.party[0].status_ticks,
               FANTASY_STATUS_CONFUSION, 0u);
    action.target_enemy_id = game.enemies[0].actor_id;
    action.target_party_id = game.party[0].actor_id;
    before = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        before += game.party[index].hp;
    for (index = 0; index < game.enemy_count; ++index)
        before += game.enemies[index].hp;
    resolve_party_action(&game, &action);
    after = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        after += game.party[index].hp;
    for (index = 0; index < game.enemy_count; ++index)
        after += game.enemies[index].hp;
    if (after >= before)
        return fail_test(error, error_size,
                         "confusion random-side targeting failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 3) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_scan_target(&game) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64) ||
        !game_enemy_scanned(&game, 4) ||
        strstr(game.message, "SCAN Glass Golem L4 HP") == NULL ||
        game_battle_log_recent(&game, 0) == NULL ||
        game_battle_log_recent(&game, 0)->kind != FANTASY_LOG_SCAN ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !game_enemy_scanned(&restored, 4) ||
        restored.battle_log_count != game.battle_log_count)
        return fail_test(error, error_size,
                         "scan/bestiary/log persistence failed");

    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    actor_id = target.actor_id;
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_TRANSFORM,
        .target = {
            .mode = FANTASY_TARGET_SINGLE_ENEMY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .selected_actor_id = actor_id
        },
        .chance = UINT16_MAX,
        .amount = 3
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.enemies[0].kind != 3 ||
        game.enemies[0].actor_id != actor_id)
        return fail_test(error, error_size,
                         "explicit transform effect failed");
    effect.kind = FANTASY_EFFECT_SPAWN;
    effect.target = test_target_request(FANTASY_TARGET_SELF);
    effect.target.selection = FANTASY_SELECTION_AUTOMATIC;
    effect.target.side = FANTASY_TARGET_SIDE_SOURCE;
    effect.amount = 2;
    apply_effect(&game, source, &effect, &resolution);
    if (game.enemy_count != 2 ||
        game.enemies[1].kind != 2 ||
        game.enemies[1].actor_id == actor_id)
        return fail_test(error, error_size,
                         "explicit spawn effect failed");
    effect.kind = FANTASY_EFFECT_REMOVE;
    effect.target = test_target_request(FANTASY_TARGET_SINGLE_ENEMY);
    effect.target.selected_actor_id = game.enemies[1].actor_id;
    apply_effect(&game, source, &effect, &resolution);
    if (game.enemies[1].hp != 0 ||
        !has_status(game.enemies[1].statuses, FANTASY_STATUS_KO))
        return fail_test(error, error_size,
                         "forced removal effect failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "survival objective setup failed");
    if (game.objective != FANTASY_OBJECTIVE_SURVIVE ||
        game.objective_value != 3)
        return fail_test(error, error_size,
                         "survival objective content binding failed");
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    if (game.mode != GAME_MODE_ENCOUNTER ||
        game.objective_progress != 1 ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.objective_progress != 1)
        return fail_test(error, error_size,
                         "survival objective save boundary failed");
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    if (game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_VICTORY)
        return fail_test(error, error_size,
                         "survival objective completion failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 4) != GAME_EVENT_ENCOUNTER ||
        game.objective != FANTASY_OBJECTIVE_PROTECT ||
        game.objective_target != 1)
        return fail_test(error, error_size,
                         "protect objective setup failed");
    apply_hp_change(&game, test_enemy_actor(&game, 0),
                    -game.enemies[0].hp);
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    if (game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_VICTORY)
        return fail_test(error, error_size,
                         "protect objective completion failed");
    game_init(&game);
    if (game_begin_encounter_id(&game, 4) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "protect failure setup failed");
    apply_hp_change(&game, test_enemy_actor(&game, 1),
                    -game.enemies[1].hp);
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    if (game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_DEFEAT)
        return fail_test(error, error_size,
                         "protect objective failure failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 6) != GAME_EVENT_ENCOUNTER ||
        game.objective != FANTASY_OBJECTIVE_SCRIPTED)
        return fail_test(error, error_size,
                         "scripted objective setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_SET_BATTLE_FLAG,
        .target = {
            .mode = FANTASY_TARGET_SELF,
            .selection = FANTASY_SELECTION_AUTOMATIC,
            .side = FANTASY_TARGET_SIDE_SOURCE,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1
        },
        .chance = UINT16_MAX,
        .flags = UINT32_C(1) <<
                 (unsigned int)game.objective_value
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    finish_resolution(&game, &resolution);
    if (game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_VICTORY)
        return fail_test(error, error_size,
                         "scripted objective flag completion failed");
    game_init(&game);
    if (game_begin_encounter_id(&game, 6) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_scan_target(&game) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64) ||
        game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_VICTORY)
        return fail_test(error, error_size,
                         "scripted scan objective completion failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "escape effect setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_ESCAPE,
        .target = {
            .mode = FANTASY_TARGET_SELF,
            .selection = FANTASY_SELECTION_AUTOMATIC,
            .side = FANTASY_TARGET_SIDE_SOURCE,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1
        },
        .chance = UINT16_MAX
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size,
                         "escape effect failed");
    return true;
}

static int test_prepare_roster_encounter(game_state *game, int roster_id,
                                         int form_id)
{
    fantasy_party_member *member;
    const fantasy_roster_data *data;
    int position;
    int enemy;
    if (!game || roster_id < 0 || roster_id >= FANTASY_ROSTER_COUNT)
        return -1;
    game_init(game);
    member = game_roster_member_mut(game, roster_id);
    data = member_roster_data(member);
    if (!member || !data) return -1;
    if (member->condition == FANTASY_ROSTER_UNRECRUITED) {
        fantasy_roster_condition condition =
            data->role == FANTASY_ROSTER_ROLE_GUEST ?
            FANTASY_ROSTER_GUEST : FANTASY_ROSTER_READY;
        if (!game_roster_set_condition(game, roster_id, condition))
            return -1;
    }
    position = roster_position(game, roster_id);
    if (position >= FANTASY_PARTY_COUNT) {
        if (!game_formation_assign(game, FANTASY_PARTY_COUNT - 1,
                                   roster_id))
            return -1;
        position = FANTASY_PARTY_COUNT - 1;
    }
    if (form_id >= 0 && !game_apply_form(game, roster_id, form_id))
        return -1;
    if (game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return -1;
    for (enemy = 0; enemy < game->enemy_count; ++enemy) {
        game->enemies[enemy].max_hp = 2000;
        game->enemies[enemy].hp = 2000;
        set_status(&game->enemies[enemy].statuses,
                   game->enemies[enemy].status_ticks,
                   FANTASY_STATUS_STOP, 0u);
        game->enemy_atb[enemy].gauge = 0u;
        game->enemy_atb[enemy].phase = FANTASY_ATB_FILLING;
        game->enemy_atb[enemy].phase_ticks = 0u;
    }
    game->selected_enemy = 0;
    return roster_position(game, roster_id);
}

static bool test_run_unique_input(game_state *game, int actor,
                                  int kit_slot, int input)
{
    if (!test_ready_party_actor(game, actor)) return false;
    game->selected_unique = kit_slot;
    game->command_input = input;
    return game_battle_command(game, FANTASY_COMMAND_UNIQUE) ==
               GAME_EVENT_MAGIC &&
           test_finish_battle_action(game, 64);
}

static bool test_phase3_roster_and_formation(char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    fantasy_party_member *nyra;
    uint8_t payload[GAME_SAVE_BYTES];
    int saved_hp;
    int saved_row;
    int index;

    game_init(&game);
    if (FANTASY_ROSTER_COUNT <= FANTASY_PARTY_COUNT ||
        game_roster_state(&game, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_UNRECRUITED ||
        !game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY) ||
        game_roster_state(&game, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_RESERVE)
        return fail_test(error, error_size,
                         "persistent reserve recruitment failed");
    nyra = game_roster_member_mut(&game, FANTASY_ROSTER_NYRA);
    if (!nyra) return fail_test(error, error_size, "Nyra is absent");
    nyra->hp -= 7;
    nyra->xp = 9;
    nyra->learned_actions |= UINT32_C(1);
    saved_hp = nyra->hp;
    if (!game_formation_assign(&game, 3, FANTASY_ROSTER_NYRA) ||
        game.party[3].roster_id != FANTASY_ROSTER_NYRA ||
        game_roster_state(&game, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_ACTIVE ||
        game_roster_state(&game, FANTASY_ROSTER_TAMSIN) !=
            FANTASY_ROSTER_STATE_RESERVE)
        return fail_test(error, error_size,
                         "ordinary active/reserve formation failed");
    if (game_formation_assign(&game, 0, FANTASY_ROSTER_TAMSIN) ||
        game.party[0].roster_id != FANTASY_ROSTER_ARDEN ||
        game_roster_set_condition(
            &game, FANTASY_ROSTER_ARDEN, FANTASY_ROSTER_UNAVAILABLE) ||
        game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_SEPARATED) ||
        game_party_assign_owner(
            &game, FANTASY_ROSTER_ARDEN, 1, 0))
        return fail_test(error, error_size,
                         "required-character formation lock failed");
    if (game_formation_assign(&game, 2, FANTASY_ROSTER_MAYOR_PELL))
        return fail_test(error, error_size,
                         "noncombatant formation candidate accepted");
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    if (game_open_formation(&game) != GAME_EVENT_MENU)
        return fail_test(error, error_size, "formation UI did not open");
    game.formation_cursor = FANTASY_ROSTER_NYRA;
    game.formation_slot = 3;
    saved_row = game.party[3].row;
    if (game_formation_toggle_row(&game) != GAME_EVENT_ROW ||
        game.party[3].row == saved_row ||
        game_back(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size,
                         "formation row controller failed");
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_UNAVAILABLE) ||
        game.party[3].roster_id != FANTASY_ROSTER_TAMSIN ||
        game_roster_state(&game, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_UNAVAILABLE)
        return fail_test(error, error_size,
                         "active unavailability replacement failed");
    nyra = game_roster_member_mut(&game, FANTASY_ROSTER_NYRA);
    if (!nyra || nyra->hp != saved_hp || nyra->xp != 9 ||
        nyra->learned_actions != UINT32_C(1) ||
        !game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_INJURED) ||
        game_roster_state(&game, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_INJURED ||
        !game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY))
        return fail_test(error, error_size,
                         "roster personal state did not survive lifecycle");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "reserve lifecycle save round-trip failed");
    nyra = game_roster_member_mut(&restored, FANTASY_ROSTER_NYRA);
    if (!nyra || nyra->hp != saved_hp || nyra->xp != 9 ||
        nyra->learned_actions != UINT32_C(1) ||
        !game_roster_set_condition(
            &restored, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_DEPARTED) ||
        game_roster_set_condition(
            &restored, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_DEPARTED) ||
        game_roster_set_condition(
            &restored, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY) ||
        game_roster_set_condition(
            &restored, FANTASY_ROSTER_NYRA,
            FANTASY_ROSTER_UNRECRUITED) ||
        game_roster_state(&restored, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_DEPARTED)
        return fail_test(error, error_size,
                         "permanent departure was not exactly once");
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index)
        if (!game_roster_member(&restored, index))
            return fail_test(error, error_size,
                             "stable roster identity was lost");
    return true;
}

static bool test_phase3_multi_party(char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    fantasy_party_member *nyra;
    uint8_t payload[GAME_SAVE_BYTES];
    int roster_id;
    int slot;

    game_init(&game);
    for (roster_id = FANTASY_ROSTER_NYRA;
         roster_id <= FANTASY_ROSTER_EDDA; ++roster_id)
        if (!game_roster_set_condition(
                &game, roster_id, FANTASY_ROSTER_READY))
            return fail_test(error, error_size,
                             "multi-party recruitment failed");
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot) {
        if (!game_party_assign_owner(
                &game, FANTASY_ROSTER_NYRA + slot, 1, slot) ||
            !game_party_assign_owner(
                &game, FANTASY_ROSTER_KIVA + slot, 2, slot))
            return fail_test(error, error_size,
                             "multi-party ownership assignment failed");
    }
    game.party_required[1] =
        UINT32_C(1) << FANTASY_ROSTER_NYRA;
    game.party_required[2] =
        UINT32_C(1) << FANTASY_ROSTER_KIVA;
    nyra = game_roster_member_mut(&game, FANTASY_ROSTER_NYRA);
    if (!nyra) return fail_test(error, error_size, "Nyra is absent");
    nyra->hp -= 11;
    nyra->xp = 13;
    nyra->learned_actions = UINT32_C(3);
    if (!game_switch_party_group(&game, 1))
        return fail_test(error, error_size,
                         "first scenario party did not activate");
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot)
        if (game.party[slot].roster_id != FANTASY_ROSTER_NYRA + slot)
            return fail_test(error, error_size,
                             "scenario party order is unstable");
    if (game_roster_state(&game, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_ACTIVE ||
        game_roster_state(&game, FANTASY_ROSTER_ARDEN) !=
            FANTASY_ROSTER_STATE_SEPARATED ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "separated scenario party did not persist");
    if (!game_switch_party_group(&restored, 2))
        return fail_test(error, error_size,
                         "second scenario party did not activate");
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot)
        if (restored.party[slot].roster_id !=
            FANTASY_ROSTER_KIVA + slot)
            return fail_test(error, error_size,
                             "second scenario party order is unstable");
    if (!game_switch_party_group(&restored, 0))
        return fail_test(error, error_size,
                         "original scenario party did not reunite");
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot)
        if (restored.party[slot].roster_id != slot)
            return fail_test(error, error_size,
                             "reunited party order is unstable");
    nyra = game_roster_member_mut(&restored, FANTASY_ROSTER_NYRA);
    if (!nyra || nyra->hp != member_max_hp(
            FANTASY_ROSTER_NYRA, 1) - 11 ||
        nyra->xp != 13 || nyra->learned_actions != UINT32_C(3) ||
        game_roster_state(&restored, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_SEPARATED ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(error, error_size,
                         "scenario reunion lost personal state");
    return true;
}

static bool test_phase3_progression(char *error, size_t error_size)
{
    game_state game;
    fantasy_party_member *nyra;
    fantasy_party_member *cairn;
    int index;

    game_init(&game);
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY) ||
        !game_roster_set_condition(
            &game, FANTASY_ROSTER_CAIRN, FANTASY_ROSTER_GUEST) ||
        game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "progression reward fixture setup failed");
    for (index = 0; index < game.enemy_count; ++index)
        game.enemies[index].hp = 0;
    complete_battle(&game);
    nyra = game_roster_member_mut(&game, FANTASY_ROSTER_NYRA);
    cairn = game_roster_member_mut(&game, FANTASY_ROSTER_CAIRN);
    if (!nyra || !cairn ||
        game.party[0].xp != 21 ||
        nyra->xp != 10 ||
        cairn->xp != 0)
        return fail_test(error, error_size,
                         "active, reserve, and guest XP policy drifted");

    game_init(&game);
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY))
        return fail_test(error, error_size,
                         "catch-up fixture recruitment failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        game.party[index].xp = 360;
        if (!level_member(&game.party[index]) ||
            game.party[index].level != 6)
            return fail_test(error, error_size,
                             "authored active growth curve failed");
    }
    if (game.party[FANTASY_JOB_BLACK_MAGE].learned_spells !=
        innate_spells_for_level(
            FANTASY_ROSTER_MIRA,
            game.party[FANTASY_JOB_BLACK_MAGE].level) ||
        game.party[0].max_hp !=
            expected_member_max_hp(&game.party[0]) ||
        game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "authored stat or magic growth failed");
    for (index = 0; index < game.enemy_count; ++index)
        game.enemies[index].hp = 0;
    complete_battle(&game);
    nyra = game_roster_member_mut(&game, FANTASY_ROSTER_NYRA);
    if (!nyra || nyra->level != 4 ||
        nyra->max_hp != expected_member_max_hp(nyra) ||
        nyra->max_mp != expected_member_max_mp(nyra))
        return fail_test(error, error_size,
                         "configurable reserve catch-up failed");
    return true;
}

static bool test_phase3_command_modules(char *error, size_t error_size)
{
    game_state game;
    fantasy_party_member *member;
    uint32_t behaviors = 0u;
    uint32_t permanent_commands = 0u;
    int actor;
    int command;
    int enemy_hp;
    int ally_hp;
    int other_hp;

    for (command = 0; command < FANTASY_SIGNATURE_COMMAND_COUNT; ++command)
        behaviors |= UINT32_C(1) <<
            (unsigned int)FANTASY_SIGNATURE_COMMANDS[command].behavior;
    if (behaviors !=
        (UINT32_C(1) << FANTASY_BEHAVIOR_COUNT) - UINT32_C(1))
        return fail_test(error, error_size,
                         "command behavior catalog is incomplete");
    for (actor = 0; actor < FANTASY_PERMANENT_ROSTER_COUNT; ++actor) {
        const fantasy_roster_data *data = &FANTASY_ROSTER_DATA[actor];
        int signature = data->command_count > 0 ? data->commands[0] : -1;
        if (data->role != FANTASY_ROSTER_ROLE_PERMANENT ||
            data->control != FANTASY_CONTROL_PLAYER ||
            !data->persistent_growth || signature < 0 ||
            (permanent_commands &
             (UINT32_C(1) << (unsigned int)signature)) != 0u)
            return fail_test(error, error_size,
                             "permanent role identity is cosmetic");
        permanent_commands |=
            UINT32_C(1) << (unsigned int)signature;
    }
    if (gear_compatible(
            &(fantasy_party_member){.roster_id = FANTASY_ROSTER_MIRA}, 0) ||
        !gear_compatible(
            &(fantasy_party_member){.roster_id = FANTASY_ROSTER_ARDEN}, 0) ||
        allowed_spells(FANTASY_ROSTER_MIRA) ==
            allowed_spells(FANTASY_ROSTER_SOL))
        return fail_test(error, error_size,
                         "authored role eligibility is not distinct");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_ARDEN, -1);
    if (actor < 0 ||
        !test_run_unique_input(&game, actor, 0, 0) ||
        (game.party[actor].traits &
         (FANTASY_TRAIT_COVER |
          FANTASY_TRAIT_INTERCEPT |
          FANTASY_TRAIT_COUNTER)) !=
         (FANTASY_TRAIT_COVER |
          FANTASY_TRAIT_INTERCEPT |
          FANTASY_TRAIT_COUNTER))
        return fail_test(error, error_size,
                         "direct command behavior failed");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_MIRA, -1);
    if (actor < 0) return fail_test(error, error_size,
                                    "input command setup failed");
    enemy_hp = game.enemies[0].hp;
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.enemies[0].hp != enemy_hp ||
        !test_run_unique_input(&game, actor, 0, 1) ||
        game.enemies[0].hp != enemy_hp ||
        !test_run_unique_input(&game, actor, 0, 2) ||
        game.enemies[0].hp >= enemy_hp)
        return fail_test(error, error_size,
                         "input-sequence command behavior failed");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_TAMSIN, -1);
    if (actor < 0) return fail_test(error, error_size,
                                    "tool command setup failed");
    enemy_hp = game.enemies[0].hp;
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.enemies[0].hp >= enemy_hp ||
        game.last_command_index != member_command_index(
            &game.party[actor], 0))
        return fail_test(error, error_size,
                         "tool command behavior failed");
    actor = roster_position(&game, FANTASY_ROSTER_SOL);
    game.selected_party = actor;
    game.party[actor].hp -= 20;
    ally_hp = game.party[actor].hp;
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.party[actor].hp <= ally_hp)
        return fail_test(error, error_size,
                         "repeat command behavior failed");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_NYRA, -1);
    if (actor < 0) return fail_test(error, error_size,
                                    "steal command setup failed");
    command = game.inventory[FANTASY_ITEM_POTION];
    enemy_hp = game.enemies[0].hp;
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.inventory[FANTASY_ITEM_POTION] != command + 1 ||
        game.party[actor].command_meter != game.enemies[0].kind + 1 ||
        game.enemies[0].hp >= enemy_hp ||
        !test_run_unique_input(&game, actor, 0, 0) ||
        game.party[actor].command_meter != 0)
        return fail_test(error, error_size,
                         "steal/borrow command behavior failed");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_ILEX, -1);
    if (actor >= 0) {
        game.party[actor].accessory = -1;
        refresh_member_loadout(&game.party[actor]);
    }
    ally_hp = actor >= 0 ? game.party[actor].hp : 0;
    if (actor < 0 ||
        !test_run_unique_input(&game, actor, 0, 0) ||
        game.party[actor].hp != ally_hp ||
        game.party[actor].row != 1 ||
        game.battle_terrain != FANTASY_ELEMENT_ICE ||
        (game.party[actor].traits & FANTASY_TRAIT_COUNTER) == 0u)
        return fail_test(error, error_size,
                         "stance/terrain command behavior failed");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_ORU, -1);
    if (actor < 0) return fail_test(error, error_size,
                                    "learned-art command setup failed");
    member = &game.party[actor];
    resolve_enemy_action(&game, 0);
    if ((member->learned_actions &
         (UINT32_C(1) <<
          (unsigned int)game.enemies[0].kind)) == 0u)
        return fail_test(error, error_size,
                         "hostile action was not observed");
    enemy_hp = game.enemies[0].hp;
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.enemies[0].hp >= enemy_hp)
        return fail_test(error, error_size,
                         "learned-art command behavior failed");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_FEN, -1);
    if (actor < 0) return fail_test(error, error_size,
                                    "creature-control setup failed");
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.party[actor].controlled_actor_id !=
            game.enemies[0].actor_id)
        return fail_test(error, error_size,
                         "creature-control command behavior failed");
    other_hp = game.enemies[1].hp;
    resolve_enemy_action(&game, 0);
    if (game.party[actor].controlled_actor_id != 0u ||
        game.enemies[1].hp >= other_hp)
        return fail_test(error, error_size,
                         "controlled creature did not redirect exactly once");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_KIVA, -1);
    if (actor < 0) return fail_test(error, error_size,
                                    "jump command setup failed");
    enemy_hp = game.enemies[0].hp;
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.party[actor].delayed_ticks != 2 ||
        game.party_atb[actor].phase != FANTASY_ATB_REMOVED)
        return fail_test(error, error_size,
                         "jump/delay command did not leave the field");
    game_update(&game);
    game_update(&game);
    if (game.party[actor].delayed_ticks != 0 ||
        game.party_atb[actor].phase != FANTASY_ATB_FILLING ||
        game.enemies[0].hp >= enemy_hp)
        return fail_test(error, error_size,
                         "jump/delay command did not return");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_RUE, -1);
    if (actor < 0) return fail_test(error, error_size,
                                    "charge command setup failed");
    enemy_hp = game.enemies[0].hp;
    if (!test_run_unique_input(&game, actor, 0, 0) ||
        game.party[actor].command_meter != 2 ||
        game.enemies[0].hp != enemy_hp ||
        !test_run_unique_input(&game, actor, 0, 0) ||
        game.party[actor].command_meter != 0 ||
        game.enemies[0].hp >= enemy_hp ||
        !game_enemy_scanned(&game, game.enemies[0].kind))
        return fail_test(error, error_size,
                         "charge/release command behavior failed");
    return true;
}

static bool test_phase3_guest_and_form(char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    fantasy_party_member *member;
    uint8_t payload[GAME_SAVE_BYTES];
    uint32_t increment;
    int actor;
    int base_hp;
    int enemy_hp;

    game_init(&game);
    member = game_roster_member_mut(&game, FANTASY_ROSTER_MIRA);
    base_hp = member ? member->max_hp : 0;
    if (!member || !game_apply_form(&game, FANTASY_ROSTER_MIRA, 0) ||
        member->max_hp != base_hp + FANTASY_FORMS[0].hp_bonus ||
        strcmp(game_active_party_name(&game, 1),
               FANTASY_FORMS[0].name) != 0 ||
        strcmp(game_unique_command_name(&game, 1), "Tempest") != 0 ||
        member_control(member) != FANTASY_FORMS[0].control ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "transformed roster override did not persist");
    member = game_roster_member_mut(&restored, FANTASY_ROSTER_MIRA);
    if (!member || member->form != 0) return fail_test(
        error, error_size, "restored form identity is absent");
    member->form_ticks = 1u;
    game_update(&restored);
    if (member->form != -1 || member->form_ticks != 0u ||
        member->max_hp != base_hp ||
        game_clear_form(&restored, FANTASY_ROSTER_MIRA))
        return fail_test(error, error_size,
                         "forced form exit was not exactly once");
    game_init(&game);
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY) ||
        !game_apply_form(&game, FANTASY_ROSTER_MIRA, 0) ||
        !game_roster_set_condition(
            &game, FANTASY_ROSTER_MIRA, FANTASY_ROSTER_UNAVAILABLE) ||
        game_roster_member(&game, FANTASY_ROSTER_MIRA)->form != -1)
        return fail_test(error, error_size,
                         "unavailable form override was not cleared");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_MIRA, 0);
    if (actor < 0) return fail_test(error, error_size,
                                    "transformed command setup failed");
    enemy_hp = game.enemies[0].hp;
    if (!test_run_unique_input(&game, actor, 0, 1) ||
        game.party[actor].command_state != UINT32_C(1) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "transformed input checkpoint failed");
    actor = roster_position(&restored, FANTASY_ROSTER_MIRA);
    if (actor < 0 ||
        !test_run_unique_input(&restored, actor, 0, 2) ||
        !test_run_unique_input(&restored, actor, 0, 0) ||
        restored.party[actor].command_state != 0u ||
        restored.enemies[0].hp >= enemy_hp)
        return fail_test(error, error_size,
                         "transformed command override failed");
    complete_battle(&restored);
    if (game_menu_action(&restored, 0) != GAME_EVENT_MENU)
        return fail_test(error, error_size,
                         "form equipment-lock menu setup failed");
    restored.menu_index = roster_position(
        &restored, FANTASY_ROSTER_MIRA);
    if (game_menu_action(&restored, 0) != GAME_EVENT_ERROR)
        return fail_test(error, error_size,
                         "transformed equipment lock failed");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_CAIRN, -1);
    if (actor < 0 ||
        member_control(&game.party[actor]) != FANTASY_CONTROL_AI)
        return fail_test(error, error_size,
                         "AI guest setup failed");
    increment = atb_increment(
        game.party[actor].speed,
        time_status_for(game.party[actor].statuses),
        game.battle_speed);
    if (increment == 0u) return fail_test(
        error, error_size, "AI guest readiness increment is zero");
    game.party_atb[actor].gauge =
        FANTASY_ATB_GAUGE_MAX -
        (increment < FANTASY_ATB_GAUGE_MAX ?
         increment : FANTASY_ATB_GAUGE_MAX);
    game_update(&game);
    if (!game.battle_action.active ||
        game.battle_action.actor != actor ||
        game.battle_action.command != FANTASY_COMMAND_UNIQUE ||
        game.battle_action.unique_command !=
            member_command_index(&game.party[actor], 0) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "AI guest command did not queue or persist");
    actor = roster_position(&restored, FANTASY_ROSTER_CAIRN);
    if (actor < 0 || !test_finish_battle_action(&restored, 64))
        return fail_test(error, error_size,
                         "restored AI guest action did not finish");
    while (restored.party[actor].delayed_ticks > 0)
        game_update(&restored);
    complete_battle(&restored);
    if (game_roster_member(&restored, FANTASY_ROSTER_CAIRN)->xp != 0 ||
        game_menu_action(&restored, 0) != GAME_EVENT_MENU)
        return fail_test(error, error_size,
                         "guest progression or menu setup failed");
    restored.menu_index = actor;
    if (game_menu_action(&restored, 0) != GAME_EVENT_ERROR ||
        game_back(&restored) != GAME_EVENT_CONFIRM ||
        !game_roster_set_condition(
            &restored, FANTASY_ROSTER_CAIRN, FANTASY_ROSTER_DEPARTED) ||
        game_roster_set_condition(
            &restored, FANTASY_ROSTER_CAIRN, FANTASY_ROSTER_DEPARTED) ||
        game_roster_state(&restored, FANTASY_ROSTER_CAIRN) !=
            FANTASY_ROSTER_STATE_DEPARTED ||
        restored.party[3].roster_id == FANTASY_ROSTER_CAIRN)
        return fail_test(error, error_size,
                         "guest equipment or exact-once exit failed");
    return true;
}

static void test_unlock_all_gear(game_state *game)
{
    int gear;
    if (!game) return;
    game->gear_owned = FANTASY_GEAR_MASK_ALL;
    for (gear = 0; gear < FANTASY_GEAR_COUNT; ++gear)
        game->gear_inventory[gear] = 99u;
}

static bool test_equip_build(
    game_state *game, int roster_id,
    const int slots[FANTASY_LOADOUT_SLOT_COUNT])
{
    static const int order[FANTASY_LOADOUT_SLOT_COUNT] = {
        4, 5, 0, 1, 2, 3
    };
    int index;
    if (!game_remove_all_gear(game, roster_id)) return false;
    for (index = 0; index < FANTASY_LOADOUT_SLOT_COUNT; ++index) {
        int slot = order[index];
        if (slots[slot] >= 0 &&
            !game_equip_gear(game, roster_id, slot, slots[slot]))
            return false;
    }
    return true;
}

static int test_prepare_phase4_build(
    game_state *game, int roster_id,
    const int slots[FANTASY_LOADOUT_SLOT_COUNT], int spell)
{
    game_state restored;
    fantasy_party_member *member;
    uint8_t payload[GAME_SAVE_BYTES];
    int actor;
    int enemy;
    game_init(game);
    test_unlock_all_gear(game);
    member = game_roster_member_mut(game, roster_id);
    if (!member) return -1;
    if (member->condition == FANTASY_ROSTER_UNRECRUITED &&
        !game_roster_set_condition(
            game, roster_id, FANTASY_ROSTER_READY))
        return -1;
    actor = roster_position(game, roster_id);
    if (actor >= FANTASY_PARTY_COUNT) {
        if (!game_formation_assign(
                game, FANTASY_PARTY_COUNT - 1, roster_id))
            return -1;
        actor = roster_position(game, roster_id);
    }
    if (actor < 0 || actor >= FANTASY_PARTY_COUNT ||
        !test_equip_build(game, roster_id, slots))
        return -1;
    member = &game->party[actor];
    member->level = FANTASY_LEVEL_CAP;
    member->xp = 0;
    member->learned_spells |=
        innate_spells_for_level(roster_id, member->level);
    refresh_member_loadout(member);
    member->hp = member->max_hp;
    member->mp = member->max_mp;
    if (game_save_encode(game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return -1;
    *game = restored;
    actor = roster_position(game, roster_id);
    if (actor < 0 || actor >= FANTASY_PARTY_COUNT)
        return -1;
    if (game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return -1;
    for (enemy = 0; enemy < game->enemy_count; ++enemy) {
        game->enemies[enemy].max_hp = 2000;
        game->enemies[enemy].hp = 2000;
        set_status(
            &game->enemies[enemy].statuses,
            game->enemies[enemy].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    }
    game->selected_enemy = 0;
    game->selected_party = actor;
    game->selected_spell = spell;
    return test_ready_party_actor(game, actor) ? actor : -1;
}

static bool test_phase4_equipment_magic_summons(
    char *error, size_t error_size)
{
    static const int physical[FANTASY_LOADOUT_SLOT_COUNT] = {
        3, 3, 11, 13, 15, 18
    };
    static const int magical[FANTASY_LOADOUT_SLOT_COUNT] = {
        4, -1, 12, 14, 17, 22
    };
    static const int support[FANTASY_LOADOUT_SLOT_COUNT] = {
        5, -1, 11, 7, 20, 22
    };
    static const int speed[FANTASY_LOADOUT_SLOT_COUNT] = {
        3, 9, 11, 14, 15, 21
    };
    static const int condition[FANTASY_LOADOUT_SLOT_COUNT] = {
        4, 10, 12, 14, 20, 22
    };
    static const int hybrid[FANTASY_LOADOUT_SLOT_COUNT] = {
        5, -1, 11, 13, 16, 18
    };
    const uint32_t required_spell_effects =
        (UINT32_C(1) << FANTASY_EFFECT_DAMAGE) |
        (UINT32_C(1) << FANTASY_EFFECT_HEAL) |
        (UINT32_C(1) << FANTASY_EFFECT_REVIVE) |
        (UINT32_C(1) << FANTASY_EFFECT_ADD_STATUS) |
        (UINT32_C(1) << FANTASY_EFFECT_REMOVE_STATUS) |
        (UINT32_C(1) << FANTASY_EFFECT_MODIFY_RESOURCE) |
        (UINT32_C(1) << FANTASY_EFFECT_ESCAPE) |
        (UINT32_C(1) << FANTASY_EFFECT_SCAN);
    const uint32_t required_spell_targets =
        (UINT32_C(1) << FANTASY_TARGET_SELF) |
        (UINT32_C(1) << FANTASY_TARGET_SINGLE_ALLY) |
        (UINT32_C(1) << FANTASY_TARGET_ALL_ALLIES) |
        (UINT32_C(1) << FANTASY_TARGET_SINGLE_ENEMY) |
        (UINT32_C(1) << FANTASY_TARGET_ALL_ENEMIES) |
        (UINT32_C(1) << FANTASY_TARGET_DEAD_ALLY);
    const uint32_t required_summon_effects =
        required_spell_effects &
        ~(UINT32_C(1) << FANTASY_EFFECT_SCAN);
    game_state game;
    game_state restored;
    fantasy_party_member *member;
    uint8_t payload[GAME_SAVE_BYTES];
    uint32_t gear_slots = 0u;
    uint32_t hooks = 0u;
    uint32_t spell_effects = 0u;
    uint32_t spell_targets = 0u;
    uint32_t summon_effects = 0u;
    uint32_t summon_bonuses = 0u;
    int actor;
    int before;
    int index;

    for (index = 0; index < FANTASY_GEAR_COUNT; ++index) {
        gear_slots |=
            UINT32_C(1) << (unsigned int)FANTASY_GEAR[index].slot;
        hooks |= FANTASY_GEAR[index].hooks;
    }
    for (index = 0; index < FANTASY_SPELL_COUNT; ++index) {
        spell_effects |=
            UINT32_C(1) << (unsigned int)FANTASY_SPELLS[index].effect;
        spell_targets |=
            UINT32_C(1) << (unsigned int)FANTASY_SPELLS[index].target_mode;
    }
    for (index = 0; index < FANTASY_SUMMON_COUNT; ++index) {
        const fantasy_summon_data *summon = &FANTASY_SUMMONS[index];
        int lesson;
        summon_effects |=
            UINT32_C(1) << (unsigned int)summon->effect;
        summon_bonuses |=
            UINT32_C(1) <<
            (unsigned int)summon->level_bonus_stat;
        if (summon->level_bonus_amount <= 0)
            return fail_test(
                error, error_size,
                "summon level bonus must remain an explicit positive choice");
        for (lesson = 0; lesson < summon->spell_count; ++lesson)
            if (summon->learning_rates[lesson] == 0u)
                return fail_test(
                    error, error_size,
                    "summon learning rate is not actionable");
    }
    if (gear_slots !=
            (UINT32_C(1) << FANTASY_GEAR_SLOT_COUNT) - UINT32_C(1) ||
        hooks != FANTASY_GEAR_HOOK_MASK_ALL ||
        (spell_effects & required_spell_effects) !=
            required_spell_effects ||
        (spell_targets & required_spell_targets) !=
            required_spell_targets ||
        (summon_effects & required_summon_effects) !=
            required_summon_effects ||
        summon_bonuses !=
            (UINT32_C(1) << FANTASY_SUMMON_BONUS_STAT_COUNT) -
            UINT32_C(1))
        return fail_test(
            error, error_size,
            "Phase-4 catalog breadth or hook coverage is incomplete");

    game_init(&game);
    for (index = 0; index < FANTASY_SHOP_COUNT; ++index)
        if (FANTASY_SHOP[index].gear >= 0) break;
    if (index >= FANTASY_SHOP_COUNT)
        return fail_test(
            error, error_size, "equipment shop coverage is absent");
    game.mode = GAME_MODE_SHOP;
    game.shop_id = 0;
    game.gil = 100000;
    game.gear_owned |=
        UINT32_C(1) << (unsigned int)FANTASY_SHOP[index].gear;
    game.gear_inventory[FANTASY_SHOP[index].gear] = 99u;
    if (game_shop_buy(&game, index) != GAME_EVENT_ERROR ||
        game.gear_inventory[FANTASY_SHOP[index].gear] != 99u ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "equipment shop stack cap disagrees with save validation");

    game_init(&game);
    test_unlock_all_gear(&game);
    if (!test_equip_build(
            &game, FANTASY_ROSTER_ARDEN, physical))
        return fail_test(
            error, error_size, "six-slot physical loadout failed");
    member = game_roster_member_mut(&game, FANTASY_ROSTER_ARDEN);
    if (!member || member->offhand != 3 ||
        game_member_attack(member) != 33 ||
        game_member_defense(member) != 16 ||
        game_member_magic(member) != 6 ||
        game_member_hit(member) != 104 ||
        game_member_evasion(member) != 3 ||
        (game_member_gear_hooks(member) &
         FANTASY_GEAR_HOOK_DUAL_WIELD) == 0u ||
        !game_equip_gear(&game, FANTASY_ROSTER_ARDEN, 4, -1) ||
        member->offhand != -1)
        return fail_test(
            error, error_size,
            "common gear stacking or dual-wield conflict policy failed");

    if (!game_remove_all_gear(&game, FANTASY_ROSTER_SOL) ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_SOL, 1, 9) ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_SOL, 0, 5) ||
        game_roster_member(
            &game, FANTASY_ROSTER_SOL)->offhand != -1)
        return fail_test(
            error, error_size,
            "two-handed weapon did not clear its offhand");
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_EDDA, FANTASY_ROSTER_READY) ||
        !game_remove_all_gear(&game, FANTASY_ROSTER_EDDA) ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_EDDA, 0, 5))
        return fail_test(
            error, error_size, "two-handed boost fixture failed");
    member = game_roster_member_mut(&game, FANTASY_ROSTER_EDDA);
    before = game_member_attack(member);
    if (!game_equip_gear(
            &game, FANTASY_ROSTER_EDDA, 4, 16) ||
        game_member_attack(member) != before + 12)
        return fail_test(
            error, error_size, "two-handed boost stacking failed");

    if (!game_remove_all_gear(&game, FANTASY_ROSTER_ARDEN) ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_ARDEN, 4, 16) ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_ARDEN, 5, 22))
        return fail_test(
            error, error_size, "relic command fixture failed");
    member = game_roster_member_mut(&game, FANTASY_ROSTER_ARDEN);
    if (member_command_count(member) != 2 ||
        strcmp(
            FANTASY_SIGNATURE_COMMANDS[
                member_command_index(member, 0)].name,
            "Sounding") != 0 ||
        strcmp(
            FANTASY_SIGNATURE_COMMANDS[
                member_command_index(member, 1)].name,
            "Convene") != 0 ||
        (game_spell_sources(member, FANTASY_SPELL_TIDE) &
         FANTASY_SPELL_SOURCE_COMMAND) == 0u ||
        game_spell_sources(member, FANTASY_SPELL_MEND) !=
            FANTASY_SPELL_SOURCE_EQUIPMENT ||
        game_spell_sources(member, FANTASY_SPELL_RADIANCE) !=
            FANTASY_SPELL_SOURCE_COMMAND ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_ARDEN, 5, -1) ||
        game_spell_sources(member, FANTASY_SPELL_MEND) != 0u ||
        game_spell_sources(member, FANTASY_SPELL_RADIANCE) != 0u ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_ARDEN, 4, -1) ||
        game_spell_sources(member, FANTASY_SPELL_TIDE) !=
            FANTASY_SPELL_SOURCE_LEARNING)
        return fail_test(
            error, error_size,
            "relic replacement/add order or source removal failed");

    if (!test_equip_build(
            &game, FANTASY_ROSTER_MIRA, magical))
        return fail_test(
            error, error_size, "half-MP fixture failed");
    member = game_roster_member_mut(&game, FANTASY_ROSTER_MIRA);
    if (game_spell_cost(member, FANTASY_SPELL_FIRE) != 3 ||
        (game_spell_sources(member, FANTASY_SPELL_FIRE) &
         (FANTASY_SPELL_SOURCE_INNATE |
          FANTASY_SPELL_SOURCE_EQUIPMENT)) !=
         (FANTASY_SPELL_SOURCE_INNATE |
          FANTASY_SPELL_SOURCE_EQUIPMENT))
        return fail_test(
            error, error_size, "half-MP or multi-source magic failed");

    game_init(&game);
    test_unlock_all_gear(&game);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (!game_remove_all_gear(
                &game, game.party[index].roster_id))
            return fail_test(
                error, error_size,
                "encounter-hook fixture could not clear gear");
    if (!game_equip_gear(
            &game, FANTASY_ROSTER_ARDEN, 4, 21) ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_ARDEN, 5, 23))
        return fail_test(
            error, error_size, "encounter-hook fixture failed");
    game.encounter_meter =
        (uint16_t)((uint32_t)game.encounter_target * UINT32_C(2) -
                   UINT32_C(1));
    if (game_move(&game, 1, 0) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_WORLD ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_ARDEN, 5, -1))
        return fail_test(
            error, error_size,
            "encounter-none did not precede encounter-half");
    game.player_x = FANTASY_START_X;
    game.player_y = FANTASY_START_Y;
    game.encounter_meter =
        (uint16_t)((uint32_t)game.encounter_target * UINT32_C(2) -
                   UINT32_C(1));
    if (game_move(&game, 1, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "encounter-half did not preserve deterministic cadence");

    game_init(&game);
    member = game_roster_member_mut(&game, FANTASY_ROSTER_ARDEN);
    if (!member ||
        game_spell_sources(member, FANTASY_SPELL_TIDE) !=
            FANTASY_SPELL_SOURCE_LEARNING)
        return fail_test(
            error, error_size, "summon learning source is absent");
    for (index = 0; index < 10; ++index)
        (void)advance_summon_learning(member, 5);
    if (member->spell_progress[FANTASY_SPELL_TIDE] !=
            FANTASY_SPELL_PROGRESS_MAX ||
        member->spell_progress[FANTASY_SPELL_CURE] != 50u ||
        game_spell_sources(member, FANTASY_SPELL_TIDE) !=
            FANTASY_SPELL_SOURCE_SUMMON ||
        !game_equip_summon(
            &game, FANTASY_ROSTER_ARDEN, -1) ||
        game_spell_sources(member, FANTASY_SPELL_TIDE) !=
            FANTASY_SPELL_SOURCE_SUMMON ||
        game_equip_summon(
            &game, FANTASY_ROSTER_ARDEN, 1))
        return fail_test(
            error, error_size,
            "summon learning, permanence, or eligibility failed");
    if (!game_equip_summon(
            &game, FANTASY_ROSTER_ARDEN, 0))
        return fail_test(
            error, error_size, "summon level-bonus fixture failed");
    before = member->speed;
    member->xp = FANTASY_XP_FACTOR;
    if (!level_member(member) ||
        member->bonus_speed != 1 ||
        member->speed != before + 1)
        return fail_test(
            error, error_size,
            "equipped summon level bonus was not persistent growth");
    member->bonus_hp = 2;
    member->bonus_mp = 3;
    member->bonus_attack = 4;
    member->bonus_magic = 5;
    member->spell_progress[FANTASY_SPELL_CURE] = 73u;
    refresh_member_loadout(member);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return fail_test(
            error, error_size, "Phase-4 progression save failed");
    member = game_roster_member_mut(
        &restored, FANTASY_ROSTER_ARDEN);
    if (!member || member->bonus_hp != 2 ||
        member->bonus_mp != 3 || member->bonus_attack != 4 ||
        member->bonus_magic != 5 || member->bonus_speed != 1 ||
        member->spell_progress[FANTASY_SPELL_CURE] != 73u ||
        member->summon_learned_spells == 0u)
        return fail_test(
            error, error_size,
            "Phase-4 progression did not survive save transition");

    game_init(&game);
    member = game_roster_member_mut(&game, FANTASY_ROSTER_ARDEN);
    member->level = 10;
    refresh_member_loadout(member);
    member->hp = member->max_hp;
    member->mp = member->max_mp;
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "summon invocation setup failed");
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 2000;
        game.enemies[index].hp = 2000;
        set_status(
            &game.enemies[index].statuses,
            game.enemies[index].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    }
    before = game.party[0].mp;
    if (!test_ready_party_actor(&game, 0) ||
        game_battle_command(
            &game, FANTASY_COMMAND_SUMMON) != GAME_EVENT_MAGIC ||
        game.battle_action.summon != 0 ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.battle_action.summon != 0 ||
        !test_finish_battle_action(&restored, 64) ||
        restored.party[0].mp !=
            before - FANTASY_SUMMONS[0].cost ||
        (restored.summon_used_mask & UINT32_C(1)) == 0u ||
        restored.enemies[0].hp >= 2000 ||
        !test_ready_party_actor(&restored, 0) ||
        game_battle_command(
            &restored, FANTASY_COMMAND_SUMMON) != GAME_EVENT_ERROR)
        return fail_test(
            error, error_size,
            "once-per-battle summon invocation or save state failed");

    actor = test_prepare_phase4_build(
        &game, FANTASY_ROSTER_ARDEN, physical,
        FANTASY_SPELL_CRESCENT);
    before = actor >= 0 ? game.enemies[0].hp : 0;
    if (actor < 0 || game_member_attack(&game.party[actor]) < 30 ||
        game_battle_command(
            &game, FANTASY_COMMAND_ATTACK) != GAME_EVENT_ATTACK ||
        !test_finish_battle_action(&game, 64) ||
        game.enemies[0].hp >= before)
        return fail_test(
            error, error_size, "physical build simulation failed");

    actor = test_prepare_phase4_build(
        &game, FANTASY_ROSTER_MIRA, magical, FANTASY_SPELL_FIRE);
    before = actor >= 0 ? game.enemies[0].hp : 0;
    if (actor < 0 || game_member_magic(&game.party[actor]) < 35 ||
        game_spell_cost(&game.party[actor], FANTASY_SPELL_FIRE) != 3 ||
        game_battle_command(
            &game, FANTASY_COMMAND_SKILL) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64) ||
        game.enemies[0].hp >= before)
        return fail_test(
            error, error_size, "magical build simulation failed");

    actor = test_prepare_phase4_build(
        &game, FANTASY_ROSTER_SOL, support, FANTASY_SPELL_MEND);
    before = 0;
    if (actor >= 0)
        for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
            game.party[index].hp =
                maximum_int(1, game.party[index].hp - 30);
            before += game.party[index].hp;
        }
    if (actor < 0 ||
        game_battle_command(
            &game, FANTASY_COMMAND_SKILL) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64))
        return fail_test(
            error, error_size, "support build command failed");
    {
        int after = 0;
        for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
            after += game.party[index].hp;
        if (after <= before)
            return fail_test(
                error, error_size, "support build simulation failed");
    }

    actor = test_prepare_phase4_build(
        &game, FANTASY_ROSTER_NYRA, speed, FANTASY_SPELL_HASTE);
    if (actor < 0 || game.party[actor].speed < 70 ||
        game_battle_command(
            &game, FANTASY_COMMAND_SKILL) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64) ||
        !has_status(
            game.party[actor].statuses, FANTASY_STATUS_HASTE))
        return fail_test(
            error, error_size, "speed build simulation failed");

    actor = test_prepare_phase4_build(
        &game, FANTASY_ROSTER_ORU, condition,
        FANTASY_SPELL_SILENCE);
    game.rng = UINT32_C(1);
    if (actor < 0 ||
        !member_spell_available(
            &game.party[actor], FANTASY_SPELL_SLEEP) ||
        game_battle_command(
            &game, FANTASY_COMMAND_SKILL) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64) ||
        !has_status(
            game.enemies[0].statuses, FANTASY_STATUS_SILENCE))
        return fail_test(
            error, error_size, "condition build simulation failed");

    actor = test_prepare_phase4_build(
        &game, FANTASY_ROSTER_EDDA, hybrid,
        FANTASY_SPELL_STONEWAKE);
    before = actor >= 0 ? game.enemies[0].hp : 0;
    if (actor < 0 || game_member_attack(&game.party[actor]) < 30 ||
        game_member_magic(&game.party[actor]) < 13 ||
        game_battle_command(
            &game, FANTASY_COMMAND_SKILL) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64) ||
        game.enemies[0].hp >= before)
        return fail_test(
            error, error_size, "hybrid build simulation failed");
    return true;
}

static int test_prepare_magic_battle(
    game_state *game, int roster_id, int spell)
{
    fantasy_party_member *member;
    int actor;
    int enemy;
    if (!game) return -1;
    game_init(game);
    actor = roster_position(game, roster_id);
    if (actor < 0 || actor >= FANTASY_PARTY_COUNT)
        return -1;
    member = &game->party[actor];
    member->level = FANTASY_LEVEL_CAP;
    member->learned_spells |=
        innate_spells_for_level(roster_id, member->level);
    refresh_member_loadout(member);
    member->hp = member->max_hp;
    member->mp = member->max_mp;
    if (!member_spell_available(member, spell) ||
        game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return -1;
    for (enemy = 0; enemy < game->enemy_count; ++enemy) {
        game->enemies[enemy].max_hp = 2000;
        game->enemies[enemy].hp = 2000;
        set_status(
            &game->enemies[enemy].statuses,
            game->enemies[enemy].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    }
    game->selected_enemy = 0;
    game->selected_party = actor;
    game->selected_spell = spell;
    return actor;
}

static int test_prepare_field_spell(
    game_state *game, int roster_id, int spell)
{
    fantasy_party_member *member;
    int actor;
    if (!game) return -1;
    game_init(game);
    actor = roster_position(game, roster_id);
    if (actor < 0 || actor >= FANTASY_PARTY_COUNT)
        return -1;
    member = &game->party[actor];
    member->level = FANTASY_LEVEL_CAP;
    member->learned_spells |=
        innate_spells_for_level(roster_id, member->level);
    refresh_member_loadout(member);
    member->hp = member->max_hp;
    member->mp = member->max_mp;
    if (!member_spell_available(member, spell))
        return -1;
    game->mode = GAME_MODE_MENU;
    game->menu_index = actor;
    game->menu_spell = spell;
    return actor;
}

static fantasy_battle_action test_spell_action(
    const game_state *game, int actor, int spell,
    int enemy, int party)
{
    return (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_PARTY,
        .actor = actor,
        .command = FANTASY_COMMAND_SKILL,
        .target_enemy = enemy,
        .target_party = party,
        .target_enemy_id =
            enemy >= 0 && enemy < game->enemy_count ?
            game->enemies[enemy].actor_id : 0u,
        .target_party_id =
            party >= 0 && party < FANTASY_PARTY_COUNT ?
            game->party[party].actor_id : 0u,
        .spell = spell,
        .summon = -1,
        .unique_command = -1,
        .phase = FANTASY_ACTION_EXECUTING
    };
}

static void test_magic_report_field(
    uint8_t report[64], size_t *offset, uint32_t value)
{
    if (!report || !offset || *offset + 4u > 64u) return;
    put_u32(report + *offset, value);
    *offset += 4u;
}

bool game_magic_contract_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    game_state trial;
    fantasy_battle_action action;
    fantasy_actor_ref source;
    fantasy_effect effect;
    fantasy_resolution resolution;
    uint8_t report[64] = {0};
    size_t offset = 0u;
    uint32_t spell_flags = 0u;
    uint32_t animation_mask = 0u;
    uint32_t audio_mask = 0u;
    uint32_t ai_total = 0u;
    uint32_t field_results = 0u;
    int field_count = 0;
    int actor;
    int before;
    int damage;
    int affected;
    int hit_count = 0;
    int miss_count = 0;
    int index;

    for (index = 0; index < FANTASY_SPELL_COUNT; ++index) {
        const fantasy_spell_data *spell = &FANTASY_SPELLS[index];
        if (!spell->id || !spell->name || !spell->description ||
            !spell->category ||
            spell->animation < 0 || spell->animation >= 32 ||
            (animation_mask &
             (UINT32_C(1) <<
              (unsigned int)spell->animation)) != 0u ||
            spell->audio < 0 ||
            spell->audio >= (int)GAME_AUDIO_CUE_COUNT ||
            spell->ai_value < 0)
            return fail_test(
                error, error_size,
                "authored spell scalar contract is invalid");
        animation_mask |=
            UINT32_C(1) << (unsigned int)spell->animation;
        audio_mask |=
            UINT32_C(1) << (unsigned int)spell->audio;
        spell_flags |= spell->flags;
        ai_total += (uint32_t)spell->ai_value;
        if ((spell->flags & FANTASY_SPELL_FLAG_FIELD) != 0u)
            field_count++;
    }
    if (spell_flags != FANTASY_SPELL_FLAG_MASK_ALL ||
        animation_mask != UINT32_C(0x00ffffff) ||
        audio_mask != (UINT32_C(1) << GAME_AUDIO_ATTACK |
                       UINT32_C(1) << GAME_AUDIO_MAGIC) ||
        field_count != 6)
        return fail_test(
            error, error_size,
            "spell flags, animations, audio, or field breadth drifted");
    test_magic_report_field(
        report, &offset, (uint32_t)FANTASY_SPELL_COUNT);
    test_magic_report_field(report, &offset, spell_flags);
    test_magic_report_field(report, &offset, animation_mask);
    test_magic_report_field(report, &offset, audio_mask);
    test_magic_report_field(report, &offset, ai_total);

    actor = test_prepare_magic_battle(
        &game, FANTASY_ROSTER_MIRA, FANTASY_SPELL_FIRE);
    if (actor < 0)
        return fail_test(
            error, error_size, "spell cost fixture setup failed");
    action = test_spell_action(
        &game, actor, FANTASY_SPELL_FIRE, 0, actor);
    effect = spell_effect(
        &FANTASY_SPELLS[FANTASY_SPELL_FIRE],
        action.target_enemy_id, action.target_party_id);
    before = game.party[actor].mp;
    damage = game.enemies[0].hp;
    resolution = (fantasy_resolution){0};
    if (effect.power != FANTASY_SPELLS[FANTASY_SPELL_FIRE].power ||
        effect.elements !=
            FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_FIRE) ||
        effect.target.mode != FANTASY_TARGET_SINGLE_ENEMY ||
        effect.chance != UINT16_MAX ||
        cast_selected_spell(
            &game, actor, &action, &resolution) !=
            GAME_EVENT_CONFIRM ||
        game.party[actor].mp !=
            before - game_spell_cost(
                &game.party[actor], FANTASY_SPELL_FIRE) ||
        game.enemies[0].hp >= damage ||
        !game_battle_log_recent(&game, 0) ||
        game_battle_log_recent(&game, 0)->element !=
            FANTASY_ELEMENT_FIRE)
        return fail_test(
            error, error_size,
            "cost, power, element, target, or accuracy plumbing failed");
    damage -= game.enemies[0].hp;
    test_magic_report_field(
        report, &offset,
        (uint32_t)game_spell_cost(
            &game.party[actor], FANTASY_SPELL_FIRE));
    test_magic_report_field(report, &offset, (uint32_t)damage);
    test_magic_report_field(
        report, &offset,
        (uint32_t)FANTASY_SPELLS[FANTASY_SPELL_FIRE].power);
    test_magic_report_field(
        report, &offset,
        (uint32_t)FANTASY_SPELLS[FANTASY_SPELL_FIRE].element << 16u |
        (uint32_t)FANTASY_SPELLS[FANTASY_SPELL_FIRE].target_mode);
    test_magic_report_field(
        report, &offset,
        (uint32_t)FANTASY_SPELLS[FANTASY_SPELL_FIRE].chance << 16u |
        (uint32_t)FANTASY_SPELLS[FANTASY_SPELL_FIRE].duration);

    actor = test_prepare_magic_battle(
        &game, FANTASY_ROSTER_ARDEN, FANTASY_SPELL_CRESCENT);
    if (actor < 0)
        return fail_test(
            error, error_size, "group target fixture setup failed");
    action = test_spell_action(
        &game, actor, FANTASY_SPELL_CRESCENT, 0, actor);
    resolution = (fantasy_resolution){0};
    if (cast_selected_spell(
            &game, actor, &action, &resolution) !=
            GAME_EVENT_CONFIRM)
        return fail_test(
            error, error_size, "group target spell did not cast");
    affected = 0;
    for (index = 0; index < game.enemy_count; ++index)
        if (game.enemies[index].hp < 2000) affected++;
    if (affected != game.enemy_count || affected < 2)
        return fail_test(
            error, error_size,
            "authored all-enemy target mode did not fan out");
    test_magic_report_field(report, &offset, (uint32_t)affected);

    actor = test_prepare_magic_battle(
        &game, FANTASY_ROSTER_MIRA, FANTASY_SPELL_SLOW);
    if (actor < 0)
        return fail_test(
            error, error_size, "accuracy fixture setup failed");
    action = test_spell_action(
        &game, actor, FANTASY_SPELL_SLOW, 0, actor);
    source = (fantasy_actor_ref){
        FANTASY_ACTOR_PARTY, game.party[actor].actor_id
    };
    effect = spell_effect(
        &FANTASY_SPELLS[FANTASY_SPELL_SLOW],
        action.target_enemy_id, action.target_party_id);
    for (index = 1; index <= 512 &&
         (hit_count == 0 || miss_count == 0); ++index) {
        trial = game;
        trial.rng = (uint32_t)index;
        resolution = (fantasy_resolution){0};
        apply_effect(&trial, source, &effect, &resolution);
        if (has_status(
                trial.enemies[0].statuses,
                FANTASY_STATUS_SLOW))
            hit_count++;
        else
            miss_count++;
    }
    if (hit_count == 0 || miss_count == 0)
        return fail_test(
            error, error_size,
            "authored spell accuracy did not produce hit and miss vectors");
    test_magic_report_field(
        report, &offset,
        (uint32_t)hit_count << 16u | (uint32_t)miss_count);

    actor = test_prepare_magic_battle(
        &game, FANTASY_ROSTER_MIRA, FANTASY_SPELL_FIRE);
    if (actor < 0)
        return fail_test(
            error, error_size, "reflection fixture setup failed");
    set_status(
        &game.enemies[0].statuses,
        game.enemies[0].status_ticks,
        FANTASY_STATUS_REFLECT, 120u);
    action = test_spell_action(
        &game, actor, FANTASY_SPELL_FIRE, 0, actor);
    before = game.party[actor].hp;
    damage = game.enemies[0].hp;
    resolution = (fantasy_resolution){0};
    if (cast_selected_spell(
            &game, actor, &action, &resolution) !=
            GAME_EVENT_CONFIRM ||
        game.party[actor].hp >= before ||
        game.enemies[0].hp != damage)
        return fail_test(
            error, error_size,
            "reflectable authored spell did not return to its source");
    test_magic_report_field(
        report, &offset,
        (uint32_t)(before - game.party[actor].hp));

    actor = test_prepare_field_spell(
        &game, FANTASY_ROSTER_SOL, FANTASY_SPELL_CURE);
    if (actor < 0)
        return fail_test(
            error, error_size, "field healing fixture setup failed");
    game.party[0].hp -= maximum_int(1, game.party[0].max_hp / 2);
    before = game.party[0].hp;
    if (game_menu_cast_spell(&game) != GAME_EVENT_MAGIC ||
        game.party[0].hp <= before ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "field healing did not resolve safely");
    field_results |= UINT32_C(1);

    actor = test_prepare_field_spell(
        &game, FANTASY_ROSTER_SOL, FANTASY_SPELL_ESUNA);
    if (actor < 0)
        return fail_test(
            error, error_size, "field status fixture setup failed");
    set_status(
        &game.party[0].statuses, game.party[0].status_ticks,
        FANTASY_STATUS_POISON, 120u);
    if (game_menu_cast_spell(&game) != GAME_EVENT_MAGIC ||
        has_status(game.party[0].statuses, FANTASY_STATUS_POISON) ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "field status removal did not resolve safely");
    field_results |= UINT32_C(2);

    actor = test_prepare_field_spell(
        &game, FANTASY_ROSTER_SOL, FANTASY_SPELL_RETURN);
    if (actor < 0)
        return fail_test(
            error, error_size, "field revival fixture setup failed");
    game.party[0].hp = 0;
    set_status(
        &game.party[0].statuses, game.party[0].status_ticks,
        FANTASY_STATUS_KO, 0u);
    game.party_atb[0] = (fantasy_atb_actor){
        0u, FANTASY_ATB_REMOVED, 0u
    };
    if (game_menu_cast_spell(&game) != GAME_EVENT_MAGIC ||
        game.party[0].hp <= 0 ||
        has_status(game.party[0].statuses, FANTASY_STATUS_KO) ||
        game.party_atb[0].phase != FANTASY_ATB_REMOVED ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "field revival did not resolve safely");
    field_results |= UINT32_C(4);

    actor = test_prepare_field_spell(
        &game, FANTASY_ROSTER_SOL, FANTASY_SPELL_AETHERWELL);
    if (actor < 0)
        return fail_test(
            error, error_size, "field resource fixture setup failed");
    game.party[0].mp = 0;
    if (game_menu_cast_spell(&game) != GAME_EVENT_MAGIC ||
        game.party[0].mp <= 0 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "field resource spell did not resolve safely");
    field_results |= UINT32_C(8);

    actor = test_prepare_field_spell(
        &game, FANTASY_ROSTER_TAMSIN, FANTASY_SPELL_WAYSTEP);
    if (actor < 0 ||
        !game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 1, 5, 4))
        return fail_test(
            error, error_size, "field travel fixture setup failed");
    game.mode = GAME_MODE_MENU;
    if (game_menu_cast_spell(&game) != GAME_EVENT_MAGIC ||
        game.mode != GAME_MODE_WORLD ||
        game.world_state != game.checkpoint_world ||
        game.zone != game.checkpoint_zone ||
        game.player_x != game.checkpoint_x ||
        game.player_y != game.checkpoint_y ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "field travel did not reach the safe route");
    field_results |= UINT32_C(16);
    test_magic_report_field(report, &offset, field_results);

    game_init(&game);
    game.battle_action = (fantasy_battle_action){
        .active = true,
        .side = FANTASY_ACTOR_PARTY,
        .actor = 0,
        .command = FANTASY_COMMAND_SKILL,
        .spell = FANTASY_SPELL_CRESCENT,
        .phase = FANTASY_ACTION_EXECUTING
    };
    if (game_spell_animation(FANTASY_SPELL_CRESCENT) != 0 ||
        game_spell_animation(FANTASY_SPELL_FIRE) != 1 ||
        game_audio_cue_for_event(
            &game, GAME_EVENT_MAGIC) != GAME_AUDIO_ATTACK) {
        return fail_test(
            error, error_size,
            "authored animation or physical-spell cue mapping failed");
    }
    game.battle_action.spell = FANTASY_SPELL_FIRE;
    if (game_audio_cue_for_event(
            &game, GAME_EVENT_MAGIC) != GAME_AUDIO_MAGIC)
        return fail_test(
            error, error_size,
            "authored magical-spell cue mapping failed");
    test_magic_report_field(
        report, &offset,
        (uint32_t)game_spell_animation(FANTASY_SPELL_FIRE) << 16u |
        (uint32_t)game_spell_audio(FANTASY_SPELL_FIRE));

    game_init(&game);
    actor = roster_position(&game, FANTASY_ROSTER_ARDEN);
    if (actor < 0)
        return fail_test(
            error, error_size, "AI value fixture setup failed");
    game.party[actor].weapon = -1;
    game.party[actor].offhand = -1;
    game.party[actor].head = -1;
    game.party[actor].armor = -1;
    game.party[actor].accessory = -1;
    game.party[actor].relic2 = -1;
    game.party[actor].equipped_summon = -1;
    game.party[actor].learned_spells =
        UINT32_C(1) << FANTASY_SPELL_HASTE |
        UINT32_C(1) << FANTASY_SPELL_REGEN;
    game.party[actor].summon_learned_spells = 0u;
    refresh_member_loadout(&game.party[actor]);
    game.party[actor].max_mp = 100;
    game.party[actor].mp = 100;
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "AI value encounter did not start");
    if (!test_ready_party_actor(&game, actor))
        return fail_test(
            error, error_size, "AI value actor did not become ready");
    if (!select_autopilot_spell(&game))
        return fail_test(
            error, error_size, "AI value found no useful spell");
    if (game.selected_spell != FANTASY_SPELL_HASTE) {
        if (error && error_size > 0u)
            (void)snprintf(
                error, error_size,
                "higher authored AI value selected spell %d",
                game.selected_spell);
        return false;
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        set_status(
            &game.party[index].statuses,
            game.party[index].status_ticks,
            FANTASY_STATUS_HASTE, 120u);
    if (!select_autopilot_spell(&game) ||
        game.selected_spell != FANTASY_SPELL_REGEN)
        return fail_test(
            error, error_size,
            "AI usefulness did not exclude an already active status");
    action = test_spell_action(
        &game, actor, FANTASY_SPELL_SLEEP, 0, actor);
    if (battle_action_execute_ticks(&action) != UINT32_C(1)) {
        return fail_test(
            error, error_size,
            "instant spell did not shorten authored execution");
    }
    action.spell = FANTASY_SPELL_FIRE;
    if (battle_action_execute_ticks(&action) !=
        FANTASY_ACTION_EXECUTE_TICKS)
        return fail_test(
            error, error_size,
            "ordinary spell execution duration drifted");
    test_magic_report_field(
        report, &offset,
        (uint32_t)FANTASY_SPELL_HASTE << 24u |
        (uint32_t)FANTASY_SPELL_REGEN << 16u |
        battle_action_execute_ticks(
            &(fantasy_battle_action){
                .side = FANTASY_ACTOR_PARTY,
                .command = FANTASY_COMMAND_SKILL,
                .spell = FANTASY_SPELL_SLEEP
            }));

    if (offset != sizeof report)
        return fail_test(
            error, error_size, "magic report field count is incomplete");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    return true;
}

static bool drive_authored_event(game_state *game, int limit)
{
    int guard = 0;
    while (game && game->event_script >= 0 && guard++ < limit) {
        if (!game_validate(game, NULL, 0u)) return false;
        if (game->mode == GAME_MODE_EVENT) {
            if (game->event_wait > 0)
                game_update(game);
            else
                (void)game_action(game);
        } else if (game->mode == GAME_MODE_DIALOGUE ||
                   game->mode == GAME_MODE_CHOICE ||
                   game->mode == GAME_MODE_CINEMATIC) {
            (void)game_action(game);
        } else if (game->mode == GAME_MODE_FORMATION ||
                   game->mode == GAME_MODE_SHOP) {
            (void)game_back(game);
        } else if (game->mode == GAME_MODE_ENCOUNTER) {
            int enemy;
            for (enemy = 0; enemy < game->enemy_count; ++enemy)
                if (game->enemies[enemy].hp > 0)
                    (void)damage_enemy(
                        game, enemy, game->enemies[enemy].max_hp,
                        FANTASY_ELEMENT_NONE);
            game_update(game);
        } else {
            return false;
        }
    }
    return game && guard <= limit && game->event_script < 0 &&
           game->mode == GAME_MODE_WORLD &&
           game_validate(game, NULL, 0u);
}

static int test_event_index_by_id(const char *id)
{
    int index;
    if (!id) return -1;
    for (index = 0; index < FANTASY_EVENT_COUNT; ++index)
        if (strcmp(FANTASY_EVENTS[index].id, id) == 0)
            return index;
    return -1;
}

static int test_event_inspection(
    game_state *game, int variable,
    fantasy_event_state_kind kind, int operand)
{
    fantasy_event_instruction instruction = {
        FANTASY_EVENT_OP_INSPECT,
        variable,
        (int)kind,
        operand,
        ""
    };
    if (!inspect_event_state(game, &instruction))
        return INT_MIN;
    return game->event_variables[variable];
}

static void test_event_state_report_field(
    uint8_t report[64], size_t *offset, uint32_t value)
{
    if (!report || !offset || *offset + 4u > 64u) return;
    put_u32(report + *offset, value);
    *offset += 4u;
}

bool game_event_state_contract_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    fantasy_event_instruction flag_condition = {
        FANTASY_EVENT_OP_BRANCH_FLAG, 1, 0, 1, ""
    };
    fantasy_event_instruction variable_condition = {
        FANTASY_EVENT_OP_BRANCH, 3, 23, 1, ""
    };
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t report[64] = {0};
    size_t offset = 0u;
    uint32_t opcode_mask = 0u;
    uint32_t inspection_mask = 0u;
    uint32_t condition_mask = 0u;
    uint32_t expected_opcode_mask;
    uint32_t expected_inspection_mask;
    int boss_before;
    int boss_after;
    int boss_flag = -1;
    int inventory;
    int objective;
    int owner;
    int roster_state;
    int script_event;
    int variable;
    int world;
    int index;

    if (FANTASY_EVENT_OP_COUNT >= 32 ||
        FANTASY_EVENT_STATE_COUNT >= 32)
        return fail_test(
            error, error_size,
            "event contract bit inventory exceeds its report");
    for (index = 0;
         index < FANTASY_EVENT_INSTRUCTION_COUNT; ++index) {
        const fantasy_event_instruction *instruction =
            &FANTASY_EVENT_INSTRUCTIONS[index];
        if (instruction->op < 0 ||
            instruction->op >= FANTASY_EVENT_OP_COUNT)
            return fail_test(
                error, error_size,
                "authored event operation is outside the runtime contract");
        opcode_mask |=
            UINT32_C(1) << (unsigned int)instruction->op;
        if (instruction->op == FANTASY_EVENT_OP_INSPECT) {
            if (instruction->b < 0 ||
                instruction->b >= FANTASY_EVENT_STATE_COUNT)
                return fail_test(
                    error, error_size,
                    "authored event inspection kind is invalid");
            inspection_mask |=
                UINT32_C(1) << (unsigned int)instruction->b;
        }
    }
    expected_opcode_mask =
        (UINT32_C(1) <<
         (unsigned int)FANTASY_EVENT_OP_COUNT) - UINT32_C(1);
    expected_inspection_mask =
        (UINT32_C(1) <<
         (unsigned int)FANTASY_EVENT_STATE_COUNT) - UINT32_C(1);
    if (opcode_mask != expected_opcode_mask ||
        inspection_mask != expected_inspection_mask)
        return fail_test(
            error, error_size,
            "authored event operation or inspection coverage is incomplete");

    game_init(&game);
    game.inventory[2] = 7;
    game.event_variables[3] = 23;
    if (!event_branch_condition(&game, &variable_condition))
        return fail_test(
            error, error_size,
            "event variable condition did not match its local value");
    variable_condition.b = 24;
    if (event_branch_condition(&game, &variable_condition))
        return fail_test(
            error, error_size,
            "event variable condition matched the wrong local value");
    condition_mask |= UINT32_C(1) << 1u;
    inventory = test_event_inspection(
        &game, 0, FANTASY_EVENT_STATE_INVENTORY, 2);
    owner = test_event_inspection(
        &game, 1, FANTASY_EVENT_STATE_PARTY_OWNER,
        FANTASY_ROSTER_ARDEN);
    roster_state = test_event_inspection(
        &game, 2, FANTASY_EVENT_STATE_ROSTER_STATE,
        FANTASY_ROSTER_NYRA);
    boss_before = test_event_inspection(
        &game, 0, FANTASY_EVENT_STATE_BOSS_STATE, 5);
    for (index = 0; index < FANTASY_EVENT_COUNT; ++index)
        if (FANTASY_EVENTS[index].kind == FANTASY_EVENT_BOSS &&
            FANTASY_EVENTS[index].arg == 5) {
            boss_flag = FANTASY_EVENTS[index].flag;
            break;
        }
    if (boss_flag < 0)
        return fail_test(
            error, error_size,
            "boss-state condition has no stable completion flag");
    flag_condition.b = boss_flag;
    if (event_branch_condition(&game, &flag_condition) ||
        !story_flag_assign(&game, boss_flag, true))
        return fail_test(
            error, error_size,
            "boss-state completion flag did not start clear");
    if (!event_branch_condition(&game, &flag_condition))
        return fail_test(
            error, error_size,
            "event story-flag condition did not observe its stable flag");
    condition_mask |= UINT32_C(1);
    boss_after = test_event_inspection(
        &game, 0, FANTASY_EVENT_STATE_BOSS_STATE, 5);
    if (!game_set_world_state(
            &game, FANTASY_WORLD_MANYROAD, 0, 2, 2))
        return fail_test(
            error, error_size,
            "world-state condition fixture could not move safely");
    world = test_event_inspection(
        &game, 1, FANTASY_EVENT_STATE_WORLD_STATE, 0);
    game.quest_stage = 42;
    objective = test_event_inspection(
        &game, 2, FANTASY_EVENT_STATE_OBJECTIVE, 0);
    variable = game.event_variables[3];
    if (inventory != 7 ||
        owner != 0 ||
        roster_state != FANTASY_ROSTER_STATE_UNRECRUITED ||
        boss_before != 0 || boss_after != 1 ||
        world != FANTASY_WORLD_MANYROAD ||
        objective != 42 || variable != 23 ||
        !story_flag_index_is_set(&game, boss_flag))
        return fail_test(
            error, error_size,
            "event state conditions returned incorrect values");
    condition_mask |=
        ((UINT32_C(1) <<
          (unsigned int)FANTASY_EVENT_STATE_COUNT) - UINT32_C(1)) << 2u;

    script_event =
        test_event_index_by_id("event.overprint-awakening");
    if (script_event < 0)
        return fail_test(
            error, error_size,
            "event state round-trip script is absent");
    game.mode = GAME_MODE_EVENT;
    game.event_script = script_event;
    game.event_pc = 0;
    game.event_variables[0] = inventory;
    game.event_variables[1] = owner;
    game.event_variables[2] = roster_state;
    game.event_variables[3] = variable;
    if (!game_validate(&game, NULL, 0u) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_EVENT ||
        restored.event_script != script_event ||
        restored.event_variables[0] != inventory ||
        restored.event_variables[1] != owner ||
        restored.event_variables[2] != roster_state ||
        restored.event_variables[3] != variable ||
        restored.inventory[2] != 7 ||
        restored.world_state != FANTASY_WORLD_MANYROAD ||
        restored.quest_stage != 42 ||
        !story_flag_index_is_set(&restored, boss_flag) ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(
            error, error_size,
            "event condition state did not round-trip exactly");

    test_event_state_report_field(
        report, &offset, UINT32_C(0x45565331));
    test_event_state_report_field(report, &offset, opcode_mask);
    test_event_state_report_field(report, &offset, inspection_mask);
    test_event_state_report_field(report, &offset, condition_mask);
    test_event_state_report_field(report, &offset, (uint32_t)inventory);
    test_event_state_report_field(report, &offset, (uint32_t)owner);
    test_event_state_report_field(
        report, &offset, (uint32_t)roster_state);
    test_event_state_report_field(
        report, &offset,
        (uint32_t)boss_before << 16u | (uint32_t)boss_after);
    test_event_state_report_field(report, &offset, (uint32_t)world);
    test_event_state_report_field(report, &offset, (uint32_t)objective);
    test_event_state_report_field(report, &offset, (uint32_t)variable);
    test_event_state_report_field(report, &offset, (uint32_t)boss_flag);
    test_event_state_report_field(
        report, &offset, kilixstate_crc32(payload, sizeof payload));
    test_event_state_report_field(
        report, &offset,
        (uint32_t)FANTASY_EVENT_OP_COUNT << 16u |
        (uint32_t)FANTASY_EVENT_STATE_COUNT);
    test_event_state_report_field(
        report, &offset, (uint32_t)FANTASY_EVENT_INSTRUCTION_COUNT);
    test_event_state_report_field(
        report, &offset, (uint32_t)FANTASY_EVENT_COUNT);
    if (offset != sizeof report)
        return fail_test(
            error, error_size,
            "event state report field count is incomplete");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

static bool test_finish_encounter_immediately(game_state *game, int limit)
{
    int guard = 0;
    while (game && game->mode == GAME_MODE_ENCOUNTER &&
           guard++ < limit) {
        int enemy;
        for (enemy = 0;
             game->mode == GAME_MODE_ENCOUNTER &&
             enemy < game->enemy_count;
             ++enemy)
            if (game->enemies[enemy].hp > 0)
                (void)damage_enemy(
                    game, enemy, game->enemies[enemy].max_hp,
                    FANTASY_ELEMENT_NONE);
        if (game->mode == GAME_MODE_ENCOUNTER)
            game_update(game);
    }
    return game && guard <= limit &&
           game->mode != GAME_MODE_ENCOUNTER;
}

static bool test_run_plain_event_id(game_state *game, const char *id)
{
    const fantasy_event_data *event;
    int event_index = test_event_index_by_id(id);
    int guard = 0;
    game_event result;
    if (!game || event_index < 0) return false;
    event = &FANTASY_EVENTS[event_index];
    if ((event->world_mask &
         (UINT32_C(1) << (unsigned int)game->world_state)) == 0u ||
        !game_set_world_state(
            game, game->world_state, event->zone, event->x, event->y))
        return false;
    result = game_action(game);
    if (result == GAME_EVENT_NONE || result == GAME_EVENT_ERROR)
        return false;
    while (game->mode == GAME_MODE_DIALOGUE && guard++ < 8)
        (void)game_action(game);
    if (game->mode == GAME_MODE_ENCOUNTER &&
        !test_finish_encounter_immediately(game, 128))
        return false;
    if (game->mode == GAME_MODE_CINEMATIC)
        while (game->mode == GAME_MODE_CINEMATIC && guard++ < 32)
            (void)game_action(game);
    if (game->mode == GAME_MODE_SHOP ||
        game->mode == GAME_MODE_FORMATION)
        (void)game_back(game);
    return game->mode == GAME_MODE_WORLD &&
           game_validate(game, NULL, 0u);
}

static bool test_run_script_event_id(
    game_state *game, const char *id, bool skip, bool choose_second)
{
    const fantasy_event_data *event;
    int event_index = test_event_index_by_id(id);
    int guard = 0;
    game_event result;
    if (!game || event_index < 0) return false;
    event = &FANTASY_EVENTS[event_index];
    if (event->kind != FANTASY_EVENT_SCRIPT ||
        (event->world_mask &
         (UINT32_C(1) << (unsigned int)game->world_state)) == 0u ||
        !game_set_world_state(
            game, game->world_state, event->zone, event->x, event->y))
        return false;
    result = game_action(game);
    if (result == GAME_EVENT_NONE || result == GAME_EVENT_ERROR ||
        game->event_script != event_index)
        return false;
    if (skip) {
        result = game_back(game);
        return result != GAME_EVENT_NONE &&
               result != GAME_EVENT_ERROR &&
               game->event_script < 0 &&
               game->mode == GAME_MODE_WORLD &&
               game_validate(game, NULL, 0u);
    }
    while (game->event_script >= 0 && guard++ < 512) {
        if (!game_validate(game, NULL, 0u)) return false;
        if (game->mode == GAME_MODE_EVENT) {
            if (game->event_wait > 0)
                game_update(game);
            else
                (void)game_action(game);
        } else if (game->mode == GAME_MODE_DIALOGUE ||
                   game->mode == GAME_MODE_CINEMATIC) {
            (void)game_action(game);
        } else if (game->mode == GAME_MODE_CHOICE) {
            if (choose_second && game->event_choice == 0 &&
                game_move(game, 1, 0) == GAME_EVENT_ERROR)
                return false;
            (void)game_action(game);
        } else if (game->mode == GAME_MODE_FORMATION ||
                   game->mode == GAME_MODE_SHOP) {
            (void)game_back(game);
        } else if (game->mode == GAME_MODE_ENCOUNTER) {
            if (!test_finish_encounter_immediately(game, 128))
                return false;
        } else {
            return false;
        }
    }
    return game->event_script < 0 &&
           game->mode == GAME_MODE_WORLD &&
           game_validate(game, NULL, 0u);
}

static bool test_prepare_special_sequence(game_state *game, int gil)
{
    int prerequisite;
    if (!game) return false;
    game_init(game);
    prerequisite = game_story_flag_find("story.pale-orchard-reunion");
    return prerequisite >= 0 &&
           story_flag_assign(game, prerequisite, true) &&
           game_set_world_state(
               game, FANTASY_WORLD_MANYROAD, 13, 11, 9) &&
           (game->gil = gil) == gil &&
           game_validate(game, NULL, 0u);
}

static bool test_start_special_battle(
    game_state *game, const char *event_id, int expected_encounter)
{
    const fantasy_event_data *event;
    int event_index = test_event_index_by_id(event_id);
    int guard = 0;
    game_event result;
    if (!game || event_index < 0) return false;
    event = &FANTASY_EVENTS[event_index];
    if (!game_set_world_state(
            game, FANTASY_WORLD_MANYROAD,
            event->zone, event->x, event->y))
        return false;
    result = game_action(game);
    if (result == GAME_EVENT_NONE || result == GAME_EVENT_ERROR ||
        game->event_script != event_index)
        return false;
    while (game->event_script >= 0 &&
           game->mode != GAME_MODE_ENCOUNTER &&
           guard++ < 32) {
        if (game->mode == GAME_MODE_EVENT ||
            game->mode == GAME_MODE_DIALOGUE ||
            game->mode == GAME_MODE_CHOICE ||
            game->mode == GAME_MODE_CINEMATIC)
            result = game_action(game);
        else
            return false;
        if (result == GAME_EVENT_ERROR) return false;
    }
    return guard <= 32 &&
           game->mode == GAME_MODE_ENCOUNTER &&
           game->encounter_id == expected_encounter &&
           game->event_script == event_index &&
           game_validate(game, NULL, 0u);
}

static bool test_finish_special_script(game_state *game)
{
    return game && game->event_script >= 0 &&
           game->mode != GAME_MODE_ENCOUNTER &&
           drive_authored_event(game, 64);
}

static void test_special_report_field(
    uint8_t report[64], size_t *offset, uint32_t value)
{
    if (!report || !offset || *offset + 4u > 64u) return;
    put_u32(report + *offset, value);
    *offset += 4u;
}

static bool test_special_sequence_fixture(
    uint8_t report[64], char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    fantasy_resolution resolution = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    size_t report_offset = 0u;
    int wager_after_stake;
    int wager_after_prize;
    int wager_after_repeat;
    int protected_hp;
    uint32_t sequence_mask = 0u;
    uint32_t save_mask = 0u;
    uint32_t solo_participant_mask = 0u;
    uint32_t scripted_result_mask = 0u;
    int multi_party_group = -1;
    int step;

    if (!report) return fail_test(
        error, error_size, "special sequence report buffer is missing");
    (void)memset(report, 0, 64u);

    if (!test_prepare_special_sequence(&game, 79) ||
        !test_run_script_event_id(
            &game, "event.open-ledger-wager", false, false) ||
        game.gil != 79 ||
        game_story_flag(&game, "challenge.open-ledger-wager"))
        return fail_test(
            error, error_size,
            "underfunded Open Ledger wager changed money or completion");

    if (!test_prepare_special_sequence(&game, 1000) ||
        !test_run_script_event_id(
            &game, "event.open-ledger-wager", true, false) ||
        game.gil != 1160 ||
        !game_story_flag(&game, "challenge.open-ledger-wager"))
        return fail_test(
            error, error_size,
            "Open Ledger accessibility skip did not settle the net prize");

    if (!test_prepare_special_sequence(&game, 1000) ||
        !test_start_special_battle(
            &game, "event.open-ledger-wager", 40) ||
        game.gil != 920 ||
        game.escape_allowed != 0 ||
        FANTASY_ENCOUNTERS[40].rewards_allowed != 0 ||
        FANTASY_ENCOUNTERS[40].party_limit != 1)
        return fail_test(
            error, error_size,
            "Open Ledger did not apply its atomic stake contract");
    for (step = 0; step < FANTASY_PARTY_COUNT; ++step) {
        if (game_party_member_participates(&game, step))
            solo_participant_mask |=
                UINT32_C(1) << (unsigned int)step;
        if (step > 0 &&
            (game.party_atb[step].phase != FANTASY_ATB_REMOVED ||
             game.party_atb[step].gauge != 0u))
            return fail_test(
                error, error_size,
                "Open Ledger spectator entered the solo timeline");
    }
    if (solo_participant_mask != UINT32_C(1))
        return fail_test(
            error, error_size,
            "Open Ledger solo participant contract diverged");
    wager_after_stake = game.gil;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_id != 40 ||
        restored.event_script != game.event_script ||
        restored.gil != wager_after_stake ||
        !test_finish_encounter_immediately(&restored, 128) ||
        restored.gil != 1160 ||
        !test_finish_special_script(&restored) ||
        !game_story_flag(
            &restored, "challenge.open-ledger-wager"))
        return fail_test(
            error, error_size,
            "Open Ledger victory did not resume and settle exactly once");
    sequence_mask |= UINT32_C(1) << 0;
    save_mask |= UINT32_C(1) << 0;
    wager_after_prize = restored.gil;
    game = restored;
    {
        int xp_before = game.party[0].xp;
        if (!test_start_special_battle(
                &game, "event.open-ledger-wager", 40) ||
            game.gil != wager_after_prize ||
            !test_finish_encounter_immediately(&game, 128) ||
            !test_finish_special_script(&game) ||
            game.gil != wager_after_prize ||
            game.party[0].xp != xp_before)
            return fail_test(
                error, error_size,
                "Open Ledger exhibition granted a repeatable prize");
    }
    wager_after_repeat = game.gil;

    if (!test_prepare_special_sequence(&game, 1000) ||
        !test_start_special_battle(
            &game, "event.seedvault-guard", 41) ||
        game.objective != FANTASY_OBJECTIVE_PROTECT ||
        game.objective_target != 1 ||
        game.enemies[1].kind != 27 ||
        game.escape_allowed != 0 ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return fail_test(
            error, error_size,
            "Seedvault Guard did not enter a resumable protect objective");
    protected_hp = restored.enemies[1].hp;
    if (damage_enemy(
            &restored, 0, restored.enemies[0].max_hp * 4,
            FANTASY_ELEMENT_NONE) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.enemies[1].hp != protected_hp ||
        !damage_enemy(
            &restored, 2, restored.enemies[2].max_hp * 4,
            FANTASY_ELEMENT_NONE) ||
        restored.enemies[1].hp != protected_hp ||
        !test_finish_special_script(&restored) ||
        !game_story_flag(
            &restored, "challenge.seedvault-guard"))
        return fail_test(
            error, error_size,
            "Seedvault Guard success did not preserve its protected target");
    sequence_mask |= UINT32_C(1) << 1;
    save_mask |= UINT32_C(1) << 1;

    if (!test_prepare_special_sequence(&game, 1000) ||
        !test_start_special_battle(
            &game, "event.seedvault-guard", 41) ||
        !damage_enemy(
            &game, 1, game.enemies[1].max_hp * 4,
            FANTASY_ELEMENT_NONE) ||
        game.mode != GAME_MODE_WORLD ||
        game.pending_event != GAME_EVENT_DEFEAT ||
        game.event_script >= 0 ||
        game_story_flag(&game, "challenge.seedvault-guard"))
        return fail_test(
            error, error_size,
            "Seedvault Guard failure did not recall without completion");

    if (!test_prepare_special_sequence(&game, 1000) ||
        !test_start_special_battle(
            &game, "event.gale-vigil", 42) ||
        game.objective != FANTASY_OBJECTIVE_SURVIVE ||
        game.objective_value != 6 ||
        game.objective_progress != 0 ||
        game.escape_allowed != 0)
        return fail_test(
            error, error_size,
            "Gale Vigil did not enter its six-pulse endurance rule");
    for (step = 0; step < 3; ++step) {
        finish_resolution(&game, &resolution);
        if (game.mode != GAME_MODE_ENCOUNTER ||
            game.objective_progress != step + 1)
            return fail_test(
                error, error_size,
                "Gale Vigil completed before the sixth pulse");
    }
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.objective_progress != 3)
        return fail_test(
            error, error_size,
            "Gale Vigil midpoint did not survive save and load");
    for (step = 3; step < 6; ++step) {
        fantasy_resolution pulse = {0};
        finish_resolution(&restored, &pulse);
        if (step < 5 &&
            (restored.mode != GAME_MODE_ENCOUNTER ||
             restored.objective_progress != step + 1))
            return fail_test(
                error, error_size,
                "Gale Vigil pulse boundary was not exact");
    }
    if (restored.mode == GAME_MODE_ENCOUNTER ||
        !test_finish_special_script(&restored) ||
        !game_story_flag(&restored, "challenge.gale-vigil"))
        return fail_test(
            error, error_size,
            "Gale Vigil did not complete on its sixth pulse");
    sequence_mask |= UINT32_C(1) << 2;
    save_mask |= UINT32_C(1) << 2;

    game_init(&game);
    for (step = FANTASY_ROSTER_NYRA;
         step <= FANTASY_ROSTER_EDDA; ++step)
        if (!game_roster_set_condition(
                &game, step, FANTASY_ROSTER_READY))
            return fail_test(
                error, error_size,
                "multi-party fixture could not recruit its roster");
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_CAIRN,
            FANTASY_ROSTER_GUEST) ||
        !story_flag_assign(
            &game,
            game_story_flag_find("world.overprint-active"),
            true) ||
        !story_flag_assign(
            &game,
            game_story_flag_find("story.open-margin-complete"),
            true) ||
        !game_set_world_state(
            &game, FANTASY_WORLD_OVERPRINT, 9, 9, 8) ||
        !test_run_script_event_id(
            &game, "event.manyroad-overview", false, false) ||
        !test_start_special_battle(
            &game, "event.tideward-witness", 26) ||
        game.active_party_group != 1 ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.active_party_group != 1 ||
        !test_finish_encounter_immediately(&restored, 128) ||
        !test_finish_special_script(&restored) ||
        !game_story_flag(
            &restored, "scenario.tideward-complete"))
        return fail_test(
            error, error_size,
            "multi-party battle switch did not save and resume");
    multi_party_group = restored.active_party_group;
    sequence_mask |= UINT32_C(1) << 3;
    save_mask |= UINT32_C(1) << 3;

    game_init(&game);
    if (game_begin_encounter_id(&game, 6) !=
            GAME_EVENT_ENCOUNTER ||
        game.objective != FANTASY_OBJECTIVE_SCRIPTED ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !test_ready_party_actor(
            &restored, FANTASY_JOB_KNIGHT) ||
        game_scan_target(&restored) != GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&restored, 64) ||
        restored.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&restored) != GAME_EVENT_VICTORY)
        return fail_test(
            error, error_size,
            "scripted objective victory did not save and resume");
    scripted_result_mask |= UINT32_C(1);
    game_init(&game);
    if (game_begin_encounter_id(&game, 6) !=
            GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "scripted objective defeat setup failed");
    for (step = 0; step < FANTASY_PARTY_COUNT; ++step)
        apply_hp_change(
            &game, test_party_actor(&game, step),
            -game.party[step].hp);
    {
        fantasy_resolution defeat = {0};
        finish_resolution(&game, &defeat);
    }
    if (game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_DEFEAT ||
        game.gil != 68 ||
        game.zone != game.checkpoint_zone ||
        game.player_x != game.checkpoint_x ||
        game.player_y != game.checkpoint_y)
        return fail_test(
            error, error_size,
            "scripted objective defeat did not use checkpoint recovery");
    scripted_result_mask |= UINT32_C(2);
    sequence_mask |= UINT32_C(1) << 4;
    save_mask |= UINT32_C(1) << 4;

    if (sequence_mask != UINT32_C(0x1f) ||
        save_mask != UINT32_C(0x1f) ||
        scripted_result_mask != UINT32_C(3))
        return fail_test(
            error, error_size,
            "special sequence type coverage is incomplete");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x53505131));
    test_special_report_field(report, &report_offset, sequence_mask);
    test_special_report_field(report, &report_offset, save_mask);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)FANTASY_ENCOUNTERS[40].party_limit);
    test_special_report_field(
        report, &report_offset, solo_participant_mask);
    test_special_report_field(
        report, &report_offset, (uint32_t)wager_after_stake);
    test_special_report_field(
        report, &report_offset, (uint32_t)wager_after_prize);
    test_special_report_field(
        report, &report_offset, (uint32_t)wager_after_repeat);
    test_special_report_field(
        report, &report_offset, (uint32_t)protected_hp);
    test_special_report_field(report, &report_offset, 6u);
    test_special_report_field(report, &report_offset, 3u);
    test_special_report_field(
        report, &report_offset, (uint32_t)multi_party_group);
    test_special_report_field(
        report, &report_offset, scripted_result_mask);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_EVENT_COUNT);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_ENCOUNTER_COUNT);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_EVENT_OP_COUNT);
    if (report_offset != 64u)
        return fail_test(
            error, error_size, "special sequence report length drifted");
    return true;
}

bool game_special_sequence_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    uint8_t first[64];
    uint8_t second[64];
    if (!test_special_sequence_fixture(first, error, error_size) ||
        !test_special_sequence_fixture(second, error, error_size))
        return false;
    if (memcmp(first, second, sizeof first) != 0)
        return fail_test(
            error, error_size,
            "special sequence deterministic replays diverged");
    if (hash)
        *hash = kilixstate_crc32(first, sizeof first);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

bool game_battle_reward_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    fantasy_resolution resolution;
    const fantasy_party_member *member;
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t domain_mask = 0u;
    uint32_t eligibility_mask = 0u;
    int active_before;
    int active_award;
    int reserve_before;
    int reserve_award;
    int knocked_out_before;
    int knocked_out_award;
    int guest_before;
    int guest_award;
    int form_before;
    int form_award;
    int gil_before;
    int gil_award;
    int item_before;
    int item_award;
    int defeated_only_award;
    int recovery_hp;
    int index;

    game_init(&game);
    if (!game_roster_set_condition(
            &game, FANTASY_ROSTER_NYRA,
            FANTASY_ROSTER_READY) ||
        !game_roster_set_condition(
            &game, FANTASY_ROSTER_CAIRN,
            FANTASY_ROSTER_GUEST) ||
        !game_apply_form(&game, FANTASY_ROSTER_MIRA, 0))
        return fail_test(
            error, error_size,
            "battle reward eligibility setup failed");
    active_before =
        game_roster_member(&game, FANTASY_ROSTER_ARDEN)->xp;
    reserve_before =
        game_roster_member(&game, FANTASY_ROSTER_NYRA)->xp;
    knocked_out_before =
        game_roster_member(&game, FANTASY_ROSTER_SOL)->xp;
    guest_before =
        game_roster_member(&game, FANTASY_ROSTER_CAIRN)->xp;
    form_before =
        game_roster_member(&game, FANTASY_ROSTER_MIRA)->xp;
    gil_before = game.gil;
    item_before = game.inventory[FANTASY_ITEM_POTION];
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "battle reward encounter setup failed");
    apply_hp_change(
        &game, (fantasy_actor_ref){
            FANTASY_ACTOR_PARTY,
            game_roster_member(
                &game, FANTASY_ROSTER_SOL)->actor_id
        },
        -game_roster_member(
            &game, FANTASY_ROSTER_SOL)->hp);
    for (index = 0; index < game.enemy_count; ++index)
        apply_hp_change(
            &game, test_enemy_actor(&game, index),
            -game.enemies[index].hp);
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    member = game_roster_member(&game, FANTASY_ROSTER_ARDEN);
    active_award = member ? member->xp - active_before : -1;
    member = game_roster_member(&game, FANTASY_ROSTER_NYRA);
    reserve_award = member ? member->xp - reserve_before : -1;
    member = game_roster_member(&game, FANTASY_ROSTER_SOL);
    knocked_out_award =
        member ? member->xp - knocked_out_before : -1;
    if (!member || member->hp != 1 ||
        has_status(member->statuses, FANTASY_STATUS_KO))
        return fail_test(
            error, error_size,
            "knocked-out reward recovery policy diverged");
    member = game_roster_member(&game, FANTASY_ROSTER_CAIRN);
    guest_award = member ? member->xp - guest_before : -1;
    member = game_roster_member(&game, FANTASY_ROSTER_MIRA);
    form_award = member ? member->xp - form_before : -1;
    gil_award = game.gil - gil_before;
    item_award =
        game.inventory[FANTASY_ITEM_POTION] - item_before;
    if (active_award != 21 ||
        reserve_award != 10 ||
        knocked_out_award != 0 ||
        guest_award != 0 ||
        form_award != 21 ||
        !member || member->form != 0 ||
        gil_award != 22 ||
        item_award != 1 ||
        game.telemetry.xp_awarded != UINT64_C(73) ||
        game.telemetry.learning_points_awarded != UINT64_C(14) ||
        game.telemetry.items_acquired != 1u ||
        strstr(game.message, game_item_name(FANTASY_ITEM_POTION)) ==
            NULL ||
        game_take_pending_event(&game) != GAME_EVENT_VICTORY)
        return fail_test(
            error, error_size,
            "battle reward eligibility matrix diverged");
    domain_mask |= UINT32_C(1) | UINT32_C(2) |
                   UINT32_C(4) | UINT32_C(8);
    eligibility_mask = UINT32_C(0x1f);

    game_init(&game);
    active_before = game.party[0].xp;
    gil_before = game.gil;
    item_before = game.inventory[FANTASY_ITEM_POTION];
    if (game_begin_encounter_id(&game, 1) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "defeated-only reward setup failed");
    apply_hp_change(
        &game, test_enemy_actor(&game, 0),
        -game.enemies[0].hp);
    for (index = 0; index < 3; ++index) {
        resolution = (fantasy_resolution){0};
        finish_resolution(&game, &resolution);
    }
    defeated_only_award = game.party[0].xp - active_before;
    if (game.mode != GAME_MODE_WORLD ||
        defeated_only_award !=
            FANTASY_ENEMY_CATALOG[2].xp ||
        game.gil - gil_before !=
            FANTASY_ENEMY_CATALOG[2].gil ||
        game.inventory[FANTASY_ITEM_POTION] != item_before ||
        game_take_pending_event(&game) != GAME_EVENT_VICTORY)
        return fail_test(
            error, error_size,
            "living survival enemies incorrectly granted rewards");

    if (!test_prepare_special_sequence(&game, 1000) ||
        !test_start_special_battle(
            &game, "event.open-ledger-wager", 40))
        return fail_test(
            error, error_size,
            "event-result reward setup failed");
    active_before = game.party[0].xp;
    item_before = game.inventory[FANTASY_ITEM_POTION];
    if (!test_finish_encounter_immediately(&game, 128) ||
        !test_finish_special_script(&game) ||
        game.party[0].xp != active_before ||
        game.inventory[FANTASY_ITEM_POTION] != item_before ||
        game.gil != 1160 ||
        !game_story_flag(
            &game, "challenge.open-ledger-wager"))
        return fail_test(
            error, error_size,
            "suppressed battle rewards or authored event result diverged");
    domain_mask |= UINT32_C(16);

    game_init(&game);
    game.gil = 100;
    game.checkpoint_zone = 0;
    game.checkpoint_x = 3;
    game.checkpoint_y = 4;
    active_before = game.party[0].xp;
    item_before = game.inventory[FANTASY_ITEM_POTION];
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "checkpoint defeat reward setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        apply_hp_change(
            &game, test_party_actor(&game, index),
            -game.party[index].hp);
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    recovery_hp = game.party[0].hp;
    if (game.mode != GAME_MODE_WORLD ||
        game.gil != 88 ||
        game.telemetry.defeat_gil_lost != UINT64_C(12) ||
        game.telemetry.defeats != 1u ||
        game.party[0].xp != active_before ||
        game.inventory[FANTASY_ITEM_POTION] != item_before ||
        game.zone != game.checkpoint_zone ||
        game.player_x != game.checkpoint_x ||
        game.player_y != game.checkpoint_y ||
        recovery_hp !=
            maximum_int(1, game.party[0].max_hp / 2) ||
        game_take_pending_event(&game) != GAME_EVENT_DEFEAT)
        return fail_test(
            error, error_size,
            "checkpoint defeat changed rewards or recovery policy");

    game_init(&game);
    game.inventory[FANTASY_ITEM_POTION] = 99;
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "reward capacity setup failed");
    for (index = 0; index < game.enemy_count; ++index)
        apply_hp_change(
            &game, test_enemy_actor(&game, index),
            -game.enemies[index].hp);
    resolution = (fantasy_resolution){0};
    finish_resolution(&game, &resolution);
    if (game.inventory[FANTASY_ITEM_POTION] != 99 ||
        game.telemetry.items_acquired != 0u)
        return fail_test(
            error, error_size,
            "configured item reward exceeded inventory capacity");

    if (domain_mask != UINT32_C(0x1f) ||
        eligibility_mask != UINT32_C(0x1f))
        return fail_test(
            error, error_size,
            "battle reward domain coverage is incomplete");
    test_special_report_field(
        report, &report_offset, UINT32_C(0x52574431));
    test_special_report_field(report, &report_offset, domain_mask);
    test_special_report_field(
        report, &report_offset, eligibility_mask);
    test_special_report_field(
        report, &report_offset, (uint32_t)active_award);
    test_special_report_field(
        report, &report_offset, (uint32_t)reserve_award);
    test_special_report_field(
        report, &report_offset, (uint32_t)knocked_out_award);
    test_special_report_field(
        report, &report_offset, (uint32_t)guest_award);
    test_special_report_field(
        report, &report_offset, (uint32_t)form_award);
    test_special_report_field(
        report, &report_offset, (uint32_t)gil_award);
    test_special_report_field(
        report, &report_offset, (uint32_t)item_award);
    test_special_report_field(report, &report_offset, 14u);
    test_special_report_field(
        report, &report_offset, (uint32_t)defeated_only_award);
    test_special_report_field(report, &report_offset, 1160u);
    test_special_report_field(report, &report_offset, 12u);
    test_special_report_field(
        report, &report_offset, (uint32_t)recovery_hp);
    test_special_report_field(report, &report_offset, 99u);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "battle reward report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

bool game_protected_goods_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t protected_flags[FANTASY_STORY_FLAG_WORD_COUNT];
    int index;
    int kind_index;

    game_init(&game);
    game.gil = 777;
    for (index = 0; index < FANTASY_INVENTORY_COUNT; ++index)
        game.inventory[index] = 99;
    if (game_protected_record_count(FANTASY_PROTECTED_KEY_GOOD) !=
            FANTASY_KEY_GOOD_COUNT ||
        game_protected_record_count(FANTASY_PROTECTED_COVENANT) !=
            FANTASY_COVENANT_RECORD_COUNT ||
        game_protected_record_owned_count(
            &game, FANTASY_PROTECTED_KEY_GOOD) != 0 ||
        game_protected_record_owned_count(
            &game, FANTASY_PROTECTED_COVENANT) != 0)
        return fail_test(
            error, error_size,
            "protected catalogs did not begin independently empty");

    for (kind_index = FANTASY_PROTECTED_KEY_GOOD;
         kind_index < FANTASY_PROTECTED_RECORD_KIND_COUNT;
         ++kind_index) {
        fantasy_protected_record_kind kind =
            (fantasy_protected_record_kind)kind_index;
        int count = game_protected_record_count(kind);
        for (index = 0; index < count; ++index)
            if (!game_protected_record_grant(&game, kind, index) ||
                !game_protected_record_grant(&game, kind, index) ||
                !game_protected_record_owned(&game, kind, index))
                return fail_test(
                    error, error_size,
                    "protected grant was not idempotent");
    }
    if (game_protected_record_grant(
            &game, FANTASY_PROTECTED_KEY_GOOD,
            FANTASY_KEY_GOOD_COUNT) ||
        game_protected_record_owned_count(
            &game, FANTASY_PROTECTED_KEY_GOOD) !=
            FANTASY_KEY_GOOD_COUNT ||
        game_protected_record_owned_count(
            &game, FANTASY_PROTECTED_COVENANT) !=
            FANTASY_COVENANT_RECORD_COUNT)
        return fail_test(
            error, error_size,
            "protected ownership counts are invalid");
    for (index = 0; index < FANTASY_INVENTORY_COUNT; ++index)
        if (game.inventory[index] != 99)
            return fail_test(
                error, error_size,
                "protected grant consumed ordinary inventory capacity");

    protected_flags[0] = game.world_flags;
    protected_flags[1] = game.extended_flags[0];
    protected_flags[2] = game.extended_flags[1];
    for (kind_index = FANTASY_PROTECTED_KEY_GOOD;
         kind_index < FANTASY_PROTECTED_RECORD_KIND_COUNT;
         ++kind_index) {
        fantasy_protected_record_kind kind =
            (fantasy_protected_record_kind)kind_index;
        int count = game_protected_record_count(kind);
        for (index = 0; index < count; ++index)
            if (game_protected_record_dispose(
                    &game, kind, index, FANTASY_PROTECTED_DROP) !=
                    GAME_EVENT_ERROR ||
                game_protected_record_dispose(
                    &game, kind, index, FANTASY_PROTECTED_SELL) !=
                    GAME_EVENT_ERROR ||
                !game_protected_record_owned(&game, kind, index))
                return fail_test(
                    error, error_size,
                    "protected record disposition changed ownership");
    }
    if (game.gil != 777 ||
        game.world_flags != protected_flags[0] ||
        game.extended_flags[0] != protected_flags[1] ||
        game.extended_flags[1] != protected_flags[2])
        return fail_test(
            error, error_size,
            "protected disposition changed currency or durable flags");

    if (game_open_protected_ledger(&game) != GAME_EVENT_MENU ||
        game_move(&game, 1, 0) != GAME_EVENT_CONFIRM ||
        game_move(&game, 0, 1) != GAME_EVENT_CONFIRM ||
        game_move(&game, 0, 1) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_PROTECTED_LEDGER ||
        game.menu_index != FANTASY_PROTECTED_COVENANT ||
        game.menu_slot != 2 ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_PROTECTED_LEDGER ||
        restored.menu_index != FANTASY_PROTECTED_COVENANT ||
        restored.menu_slot != 2 ||
        game_protected_record_owned_count(
            &restored, FANTASY_PROTECTED_KEY_GOOD) !=
            FANTASY_KEY_GOOD_COUNT ||
        game_protected_record_owned_count(
            &restored, FANTASY_PROTECTED_COVENANT) !=
            FANTASY_COVENANT_RECORD_COUNT ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(
            error, error_size,
            "protected ledger did not survive save and load");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x50474f44));
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_KEY_GOOD_COUNT);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)FANTASY_COVENANT_RECORD_COUNT);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)game_protected_record_owned_count(
            &restored, FANTASY_PROTECTED_KEY_GOOD));
    test_special_report_field(
        report, &report_offset,
        (uint32_t)game_protected_record_owned_count(
            &restored, FANTASY_PROTECTED_COVENANT));
    for (index = 0; index < FANTASY_INVENTORY_COUNT; ++index)
        test_special_report_field(
            report, &report_offset,
            (uint32_t)restored.inventory[index]);
    test_special_report_field(
        report, &report_offset, (uint32_t)restored.gil);
    test_special_report_field(
        report, &report_offset, restored.world_flags);
    test_special_report_field(
        report, &report_offset, restored.extended_flags[0]);
    test_special_report_field(
        report, &report_offset, restored.extended_flags[1]);
    test_special_report_field(
        report, &report_offset, (uint32_t)restored.mode);
    test_special_report_field(
        report, &report_offset, (uint32_t)restored.menu_index);
    test_special_report_field(
        report, &report_offset, (uint32_t)restored.menu_slot);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size, "protected goods report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

bool game_row_rules_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    const uint32_t physical =
        FANTASY_EFFECT_FLAG_PHYSICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION;
    const uint32_t magical =
        FANTASY_EFFECT_FLAG_MAGICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION;
    game_state game;
    game_state variant;
    fantasy_actor_ref source;
    fantasy_actor_ref target;
    fantasy_actor_ref covered;
    fantasy_element_outcome outcome;
    fantasy_target_request request;
    fantasy_target_set targets;
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    int melee_front;
    int melee_back;
    int ranged_front;
    int ranged_back;
    int ranged_standard_front;
    int ranged_standard_back;
    int magic_front;
    int magic_back;
    int incoming_front;
    int incoming_back;
    int incoming_magic_front;
    int incoming_magic_back;
    int back_attack;
    int front_targets;
    int back_targets;
    uint32_t transitions = 0u;
    int row_before;

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "row matrix melee setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    target = test_enemy_actor(&game, 0);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 0;
    variant.rng = UINT32_C(0x31415926);
    melee_front = calculate_damage(
        &variant, source, target, 40, 0u, physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 1;
    variant.rng = UINT32_C(0x31415926);
    melee_back = calculate_damage(
        &variant, source, target, 40, 0u, physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 0;
    variant.rng = UINT32_C(0x31415926);
    magic_front = calculate_damage(
        &variant, source, target, 40, 0u, magical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 1;
    variant.rng = UINT32_C(0x31415926);
    magic_back = calculate_damage(
        &variant, source, target, 40, 0u, magical, &outcome);
    variant = game;
    variant.rng = UINT32_C(0x31415926);
    variant.formation = FANTASY_FORMATION_BACK;
    back_attack = calculate_damage(
        &variant, source, target, 40, 0u, physical, &outcome);
    if (!(melee_front > melee_back &&
          magic_front == magic_back &&
          back_attack < melee_front))
        return fail_test(
            error, error_size,
            "melee, magic, or back-attack row formula diverged");

    game_init(&game);
    test_unlock_all_gear(&game);
    if (!game_remove_all_gear(&game, FANTASY_ROSTER_SOL) ||
        !game_equip_gear(&game, FANTASY_ROSTER_SOL, 0, 2) ||
        (game_member_gear_hooks(
             game_roster_member(&game, FANTASY_ROSTER_SOL)) &
         FANTASY_GEAR_HOOK_RANGED) == 0u ||
        game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "ranged row setup failed");
    source = test_party_actor(&game, FANTASY_JOB_WHITE_MAGE);
    target = test_enemy_actor(&game, 0);
    variant = game;
    variant.party[FANTASY_JOB_WHITE_MAGE].row = 0;
    variant.rng = UINT32_C(0x27182818);
    ranged_front = calculate_damage(
        &variant, source, target, 40, 0u, physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_WHITE_MAGE].row = 1;
    variant.rng = UINT32_C(0x27182818);
    ranged_back = calculate_damage(
        &variant, source, target, 40, 0u, physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_WHITE_MAGE].row = 0;
    variant.rng = UINT32_C(0xabcdef01);
    ranged_standard_front =
        game_standard_attack_damage(&variant, FANTASY_JOB_WHITE_MAGE);
    variant = game;
    variant.party[FANTASY_JOB_WHITE_MAGE].row = 1;
    variant.rng = UINT32_C(0xabcdef01);
    ranged_standard_back =
        game_standard_attack_damage(&variant, FANTASY_JOB_WHITE_MAGE);
    if (ranged_front != ranged_back ||
        ranged_standard_front != ranged_standard_back)
        return fail_test(
            error, error_size,
            "ranged weapon lost full back-row attack power");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "incoming row setup failed");
    source = test_enemy_actor(&game, 0);
    target = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 0;
    variant.rng = UINT32_C(0x44556677);
    incoming_front = calculate_damage(
        &variant, source, target, 50, 0u, physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 1;
    variant.rng = UINT32_C(0x44556677);
    incoming_back = calculate_damage(
        &variant, source, target, 50, 0u, physical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 0;
    variant.rng = UINT32_C(0x44556677);
    incoming_magic_front = calculate_damage(
        &variant, source, target, 50, 0u, magical, &outcome);
    variant = game;
    variant.party[FANTASY_JOB_KNIGHT].row = 1;
    variant.rng = UINT32_C(0x44556677);
    incoming_magic_back = calculate_damage(
        &variant, source, target, 50, 0u, magical, &outcome);
    if (incoming_front <= incoming_back ||
        incoming_magic_front != incoming_magic_back)
        return fail_test(
            error, error_size,
            "target row physical or magic defense diverged");

    game_init(&game);
    if (game_begin_encounter_id(&game, 2) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "row targeting setup failed");
    source = test_party_actor(&game, FANTASY_JOB_KNIGHT);
    request = test_target_request(FANTASY_TARGET_ROW);
    request.side = FANTASY_TARGET_SIDE_OPPOSING;
    request.row = FANTASY_TARGET_ROW_FRONT;
    if (!game_resolve_targets(
            &game, source, &request, &targets))
        return fail_test(
            error, error_size, "front-row targeting failed");
    front_targets = targets.count;
    request.row = FANTASY_TARGET_ROW_BACK;
    if (!game_resolve_targets(
            &game, source, &request, &targets))
        return fail_test(
            error, error_size, "back-row targeting failed");
    back_targets = targets.count;
    if (front_targets != 2 || back_targets != 1)
        return fail_test(
            error, error_size, "row target eligibility drifted");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "cover row setup failed");
    game.party[FANTASY_JOB_BLACK_MAGE].hp = 1;
    target = test_party_actor(&game, FANTASY_JOB_BLACK_MAGE);
    covered = cover_target(&game, target);
    if (covered.actor_id ==
        game.party[FANTASY_JOB_KNIGHT].actor_id)
        transitions |= UINT32_C(1);
    game.party[FANTASY_JOB_KNIGHT].row = 1;
    covered = cover_target(&game, target);
    if (covered.actor_id == target.actor_id)
        transitions |= UINT32_C(2);

    game_init(&game);
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT))
        return fail_test(
            error, error_size, "battle row command setup failed");
    row_before = game.party[FANTASY_JOB_KNIGHT].row;
    if (game_battle_command(&game, FANTASY_COMMAND_ROW) !=
            GAME_EVENT_ROW ||
        !test_finish_battle_action(&game, 64) ||
        game.party[FANTASY_JOB_KNIGHT].row == row_before)
        return fail_test(
            error, error_size, "battle row command failed");
    transitions |= UINT32_C(4);

    game_init(&game);
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    row_before = game.party[0].row;
    if (game_open_formation(&game) != GAME_EVENT_MENU ||
        game_formation_toggle_row(&game) != GAME_EVENT_ROW ||
        game.party[0].row == row_before ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "formation row change failed");
    transitions |= UINT32_C(8);
    if (transitions != UINT32_C(15))
        return fail_test(
            error, error_size, "row eligibility transition matrix failed");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x524f5753));
    test_special_report_field(
        report, &report_offset, (uint32_t)melee_front);
    test_special_report_field(
        report, &report_offset, (uint32_t)melee_back);
    test_special_report_field(
        report, &report_offset, (uint32_t)ranged_front);
    test_special_report_field(
        report, &report_offset, (uint32_t)ranged_back);
    test_special_report_field(
        report, &report_offset, (uint32_t)ranged_standard_front);
    test_special_report_field(
        report, &report_offset, (uint32_t)ranged_standard_back);
    test_special_report_field(
        report, &report_offset, (uint32_t)magic_front);
    test_special_report_field(
        report, &report_offset, (uint32_t)magic_back);
    test_special_report_field(
        report, &report_offset, (uint32_t)incoming_front);
    test_special_report_field(
        report, &report_offset, (uint32_t)incoming_back);
    test_special_report_field(
        report, &report_offset, (uint32_t)incoming_magic_front);
    test_special_report_field(
        report, &report_offset, (uint32_t)incoming_magic_back);
    test_special_report_field(
        report, &report_offset, (uint32_t)back_attack);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)front_targets << 16u | (uint32_t)back_targets);
    test_special_report_field(
        report, &report_offset, transitions);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size, "row rules report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

bool game_equipment_eligibility_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    fantasy_gear_preview two_hand_preview;
    fantasy_gear_preview remove_preview;
    fantasy_gear_preview menu_preview;
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t style_mask = 0u;
    uint32_t checks = 0u;
    int eligible_count = 0;
    int roster;
    int slot;
    int gear;
    int next_gear;

    game_init(&game);
    test_unlock_all_gear(&game);
    for (roster = 0; roster < FANTASY_ROSTER_COUNT; ++roster)
        for (slot = 0;
             slot < FANTASY_LOADOUT_SLOT_COUNT; ++slot)
            for (gear = 0; gear < FANTASY_GEAR_COUNT; ++gear)
                if (game_gear_eligible(
                        &game, roster, slot, gear))
                    eligible_count++;
    if (eligible_count <= 0 ||
        !game_gear_eligible(
            &game, FANTASY_ROSTER_ARDEN, 0, 0) ||
        game_gear_eligible(
            &game, FANTASY_ROSTER_MIRA, 0, 0) ||
        !game_gear_eligible(
            &game, FANTASY_ROSTER_SOL, 0, 2))
        return fail_test(
            error, error_size,
            "member equipment eligibility matrix failed");
    checks |= UINT32_C(1);
    if (game_gear_eligible(
            &game, FANTASY_ROSTER_ARDEN, 2, 0) ||
        game_gear_eligible(
            &game, FANTASY_ROSTER_ARDEN,
            FANTASY_LOADOUT_SLOT_COUNT, 0))
        return fail_test(
            error, error_size,
            "equipment slot eligibility matrix failed");
    checks |= UINT32_C(2);
    style_mask |= UINT32_C(1) <<
        (unsigned int)game_weapon_style(
            game_roster_member(&game, FANTASY_ROSTER_ARDEN));

    if (!game_remove_all_gear(&game, FANTASY_ROSTER_SOL) ||
        !game_equip_gear(&game, FANTASY_ROSTER_SOL, 1, 9) ||
        !game_gear_preview(
            &game, FANTASY_ROSTER_SOL, 0, 5,
            &two_hand_preview) ||
        !two_hand_preview.clears_offhand ||
        two_hand_preview.weapon_style !=
            FANTASY_WEAPON_TWO_HAND ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_SOL, 0, 5) ||
        game_roster_member(
            &game, FANTASY_ROSTER_SOL)->offhand !=
            FANTASY_GEAR_NONE)
        return fail_test(
            error, error_size,
            "two-hand eligibility or preview failed");
    style_mask |= UINT32_C(1) <<
        (unsigned int)game_weapon_style(
            game_roster_member(&game, FANTASY_ROSTER_SOL));

    if (!game_remove_all_gear(&game, FANTASY_ROSTER_ARDEN) ||
        !game_equip_gear(&game, FANTASY_ROSTER_ARDEN, 0, 3) ||
        game_gear_eligible(
            &game, FANTASY_ROSTER_ARDEN, 1, 3) ||
        !game_equip_gear(&game, FANTASY_ROSTER_ARDEN, 4, 15) ||
        !game_gear_eligible(
            &game, FANTASY_ROSTER_ARDEN, 1, 3) ||
        !game_equip_gear(&game, FANTASY_ROSTER_ARDEN, 1, 3) ||
        game_weapon_style(
            game_roster_member(&game, FANTASY_ROSTER_ARDEN)) !=
            FANTASY_WEAPON_DUAL_WIELD)
        return fail_test(
            error, error_size,
            "dual-wield eligibility matrix failed");
    style_mask |= UINT32_C(1) <<
        (unsigned int)game_weapon_style(
            game_roster_member(&game, FANTASY_ROSTER_ARDEN));

    if (!game_remove_all_gear(&game, FANTASY_ROSTER_SOL) ||
        !game_equip_gear(&game, FANTASY_ROSTER_SOL, 0, 2) ||
        game_weapon_style(
            game_roster_member(&game, FANTASY_ROSTER_SOL)) !=
            FANTASY_WEAPON_RANGED ||
        !game_gear_eligible(
            &game, FANTASY_ROSTER_SOL, 0,
            FANTASY_GEAR_NONE) ||
        !game_gear_preview(
            &game, FANTASY_ROSTER_SOL, 0,
            FANTASY_GEAR_NONE, &remove_preview) ||
        remove_preview.weapon_style != FANTASY_WEAPON_UNARMED ||
        !game_equip_gear(
            &game, FANTASY_ROSTER_SOL, 0,
            FANTASY_GEAR_NONE))
        return fail_test(
            error, error_size,
            "ranged or unarmed eligibility matrix failed");
    style_mask |=
        (UINT32_C(1) << FANTASY_WEAPON_RANGED) |
        (UINT32_C(1) << FANTASY_WEAPON_UNARMED);
    checks |= UINT32_C(16);

    game_init(&game);
    test_unlock_all_gear(&game);
    if (!game_apply_form(&game, FANTASY_ROSTER_MIRA, 0) ||
        game_gear_eligible(
            &game, FANTASY_ROSTER_MIRA, 0, 4) ||
        game_gear_preview(
            &game, FANTASY_ROSTER_MIRA, 0, 4,
            &menu_preview) ||
        game_equip_gear(
            &game, FANTASY_ROSTER_MIRA, 0, 4))
        return fail_test(
            error, error_size,
            "form equipment lock was not explicit");
    checks |= UINT32_C(4);

    game_init(&game);
    test_unlock_all_gear(&game);
    if (game_menu_action(&game, 0) != GAME_EVENT_MENU ||
        !game_next_eligible_gear(
            &game, FANTASY_ROSTER_ARDEN, 0,
            &next_gear) ||
        !game_gear_preview(
            &game, FANTASY_ROSTER_ARDEN, 0,
            next_gear, &menu_preview) ||
        game_menu_action(&game, 0) != GAME_EVENT_EQUIP ||
        member_gear_index(
            game_roster_member(
                &game, FANTASY_ROSTER_ARDEN), 0) !=
            menu_preview.gear)
        return fail_test(
            error, error_size,
            "loadout preview and committed choice diverged");
    checks |= UINT32_C(8);
    if (game_next_eligible_gear(
            &game, FANTASY_ROSTER_ARDEN, -1,
            &next_gear) ||
        game_gear_preview(
            &game, FANTASY_ROSTER_ARDEN, 0,
            FANTASY_GEAR_COUNT, &menu_preview))
        return fail_test(
            error, error_size,
            "invalid equipment preview input was accepted");
    checks |= UINT32_C(32);
    if (style_mask !=
            (UINT32_C(1) << FANTASY_WEAPON_STYLE_COUNT) -
            UINT32_C(1) ||
        checks != UINT32_C(63))
        return fail_test(
            error, error_size,
            "weapon style or eligibility coverage is incomplete");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x45514950));
    test_special_report_field(
        report, &report_offset, (uint32_t)eligible_count);
    test_special_report_field(
        report, &report_offset, style_mask);
    test_special_report_field(
        report, &report_offset, (uint32_t)two_hand_preview.gear);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)two_hand_preview.attack_delta);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)two_hand_preview.magic_delta);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)two_hand_preview.weapon_style);
    test_special_report_field(
        report, &report_offset,
        two_hand_preview.clears_offhand ? UINT32_C(1) : UINT32_C(0));
    test_special_report_field(
        report, &report_offset,
        (uint32_t)FANTASY_WEAPON_DUAL_WIELD);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)FANTASY_WEAPON_RANGED);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)remove_preview.weapon_style);
    test_special_report_field(
        report, &report_offset, (uint32_t)menu_preview.gear);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)menu_preview.attack_delta);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)menu_preview.hit_delta);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)member_gear_index(
            game_roster_member(
                &game, FANTASY_ROSTER_ARDEN), 0));
    test_special_report_field(
        report, &report_offset, checks);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "equipment eligibility report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

bool game_action_lifecycle_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    fantasy_actor_ref source;
    fantasy_effect revive;
    fantasy_resolution resolution;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t phase_mask = 0u;
    uint32_t old_target_id;
    uint32_t new_target_id;
    int actor;
    int before;
    int cost;
    int enemy;
    int phase_tick;
    int retarget_damage;
    int reflect_damage;
    int jump_damage;

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "action phase setup failed");
    for (enemy = 0; enemy < game.enemy_count; ++enemy)
        set_status(
            &game.enemies[enemy].statuses,
            game.enemies[enemy].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_battle_command(&game, FANTASY_COMMAND_DEFEND) !=
            GAME_EVENT_DEFEND ||
        game.battle_action.phase != FANTASY_ACTION_SELECTED ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "selected action boundary failed");
    phase_mask |= UINT32_C(1) << FANTASY_ACTION_SELECTED;
    game_update(&game);
    if (game.battle_action.phase != FANTASY_ACTION_PREPARING ||
        game.battle_action.phase_ticks != 0u ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "preparation boundary failed");
    phase_mask |= UINT32_C(1) << FANTASY_ACTION_PREPARING;
    for (phase_tick = 1;
         phase_tick < (int)FANTASY_ACTION_PREPARE_TICKS;
         ++phase_tick) {
        game_update(&game);
        if (game.battle_action.phase != FANTASY_ACTION_PREPARING ||
            game.battle_action.phase_ticks !=
                (uint32_t)phase_tick ||
            !game_validate(&game, NULL, 0u))
            return fail_test(
                error, error_size,
                "preparation duration drifted");
    }
    game_update(&game);
    if (game.battle_action.phase != FANTASY_ACTION_EXECUTING ||
        game.battle_action.phase_ticks != 0u ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "execution boundary failed");
    phase_mask |= UINT32_C(1) << FANTASY_ACTION_EXECUTING;
    for (phase_tick = 1;
         phase_tick < (int)FANTASY_ACTION_EXECUTE_TICKS;
         ++phase_tick) {
        game_update(&game);
        if (game.battle_action.phase != FANTASY_ACTION_EXECUTING ||
            game.battle_action.phase_ticks !=
                (uint32_t)phase_tick ||
            !game_validate(&game, NULL, 0u))
            return fail_test(
                error, error_size,
                "execution duration drifted");
    }
    game_update(&game);
    if (game.battle_action.phase != FANTASY_ACTION_RESOLVING ||
        game.battle_action.phase_ticks != 0u ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "resolution boundary failed");
    phase_mask |= UINT32_C(1) << FANTASY_ACTION_RESOLVING;
    game_update(&game);
    if (game.battle_action.phase != FANTASY_ACTION_RECOVERING ||
        game.battle_action.phase_ticks != 0u ||
        (game.defend_mask & UINT32_C(1)) == 0u ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "recovery boundary failed");
    phase_mask |= UINT32_C(1) << FANTASY_ACTION_RECOVERING;
    for (phase_tick = 1;
         phase_tick < (int)FANTASY_ACTION_RECOVERY_TICKS;
         ++phase_tick) {
        game_update(&game);
        if (game.battle_action.phase != FANTASY_ACTION_RECOVERING ||
            game.battle_action.phase_ticks !=
                (uint32_t)phase_tick ||
            !game_validate(&game, NULL, 0u))
            return fail_test(
                error, error_size,
                "recovery duration drifted");
    }
    game_update(&game);
    if (game.battle_action.active ||
        game.battle_action.phase != FANTASY_ACTION_COMPLETE ||
        game.battle_round != 1 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size, "completed action boundary failed");
    phase_mask |= UINT32_C(1) << FANTASY_ACTION_COMPLETE;

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "interruption setup failed");
    for (enemy = 0; enemy < game.enemy_count; ++enemy)
        set_status(
            &game.enemies[enemy].statuses,
            game.enemies[enemy].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_battle_command(&game, FANTASY_COMMAND_DEFEND) !=
            GAME_EVENT_DEFEND)
        return fail_test(
            error, error_size, "interrupted action did not queue");
    game_update(&game);
    apply_hp_change(
        &game, test_party_actor(&game, FANTASY_JOB_KNIGHT),
        -game.party[FANTASY_JOB_KNIGHT].hp);
    game_update(&game);
    if (game.battle_action.active ||
        game.battle_action.phase != FANTASY_ACTION_CANCELLED ||
        game.party_atb[FANTASY_JOB_KNIGHT].phase !=
            FANTASY_ATB_REMOVED ||
        (game.defend_mask & UINT32_C(1)) != 0u ||
        game.battle_round != 1 ||
        !game_validate(&game, NULL, 0u) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.battle_action.phase != FANTASY_ACTION_CANCELLED ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(
            error, error_size,
            "pre-resolution interruption was not cancelled and saved");
    phase_mask |= UINT32_C(1) << FANTASY_ACTION_CANCELLED;

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "enemy interruption setup failed");
    game.enemy_atb[0].gauge = FANTASY_ATB_GAUGE_MAX;
    game.enemy_atb[0].phase = FANTASY_ATB_READY;
    begin_enemy_action(&game, 0);
    game_update(&game);
    apply_hp_change(
        &game, test_enemy_actor(&game, 0), -game.enemies[0].hp);
    game_update(&game);
    if (game.battle_action.active ||
        game.battle_action.phase != FANTASY_ACTION_CANCELLED ||
        game.enemy_atb[0].phase != FANTASY_ATB_REMOVED ||
        game.battle_round != 1 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "enemy pre-resolution interruption did not cancel");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size, "retarget setup failed");
    for (enemy = 0; enemy < game.enemy_count; ++enemy) {
        game.enemies[enemy].max_hp = 2000;
        game.enemies[enemy].hp = 2000;
        set_status(
            &game.enemies[enemy].statuses,
            game.enemies[enemy].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    }
    game.selected_enemy = 0;
    old_target_id = game.enemies[0].actor_id;
    new_target_id = game.enemies[1].actor_id;
    before = game.enemies[1].hp;
    if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK)
        return fail_test(
            error, error_size, "retarget action did not queue");
    game_update(&game);
    apply_hp_change(
        &game, test_enemy_actor(&game, 0), -game.enemies[0].hp);
    if (!test_finish_battle_action(&game, 64) ||
        game.enemies[1].hp >= before ||
        game.battle_action.phase != FANTASY_ACTION_COMPLETE ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "committed target did not retarget by stable actor ID");
    retarget_damage = before - game.enemies[1].hp;

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_SOL, -1);
    if (actor < 0)
        return fail_test(
            error, error_size, "empty-side setup failed");
    game.party[actor].learned_spells |=
        UINT32_C(1) << FANTASY_SPELL_RETURN;
    game.selected_spell = FANTASY_SPELL_RETURN;
    game.selected_party = 0;
    before = game.party[actor].mp;
    if (!test_ready_party_actor(&game, actor) ||
        game_battle_command(&game, FANTASY_COMMAND_SKILL) !=
            GAME_EVENT_ERROR ||
        game.party[actor].mp != before ||
        game.battle_action.active ||
        game.atb_context != FANTASY_ATB_CONTEXT_TARGET_SELECT)
        return fail_test(
            error, error_size,
            "empty target side was not rejected before preparation");
    apply_hp_change(
        &game, test_party_actor(&game, 0), -game.party[0].hp);
    if (game_battle_command(&game, FANTASY_COMMAND_SKILL) !=
            GAME_EVENT_MAGIC)
        return fail_test(
            error, error_size,
            "valid dead-ally action did not queue");
    cost = game_spell_cost(&game.party[actor], FANTASY_SPELL_RETURN);
    game_update(&game);
    source = test_party_actor(&game, actor);
    revive = (fantasy_effect){
        .kind = FANTASY_EFFECT_REVIVE,
        .target = {
            .mode = FANTASY_TARGET_DEAD_ALLY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_ALLIED,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .include_ko = true,
            .selected_actor_id = game.party[0].actor_id
        },
        .power = 100,
        .chance = UINT16_MAX
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &revive, &resolution);
    if (game.party[0].hp <= 0 ||
        !test_finish_battle_action(&game, 64) ||
        game.party[actor].mp != before - cost ||
        game.last_effect_count != 0 ||
        game.battle_action.phase != FANTASY_ACTION_COMPLETE ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "post-commit empty target did not consume cost and fizzle");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_MIRA, -1);
    if (actor < 0)
        return fail_test(
            error, error_size, "reflection action setup failed");
    game.party[actor].learned_spells |=
        UINT32_C(1) << FANTASY_SPELL_FIRE;
    game.selected_spell = FANTASY_SPELL_FIRE;
    set_status(
        &game.enemies[0].statuses,
        game.enemies[0].status_ticks,
        FANTASY_STATUS_REFLECT, 0u);
    before = 0;
    for (enemy = 0; enemy < FANTASY_PARTY_COUNT; ++enemy)
        before += game.party[enemy].hp;
    {
        int target_hp = game.enemies[0].hp;
        if (!test_ready_party_actor(&game, actor) ||
            game_battle_command(&game, FANTASY_COMMAND_SKILL) !=
                GAME_EVENT_MAGIC ||
            !test_finish_battle_action(&game, 64) ||
            game.enemies[0].hp != target_hp ||
            !test_log_has_reaction(
                &game,
                FANTASY_STATUS_BIT(FANTASY_STATUS_REFLECT)))
            return fail_test(
                error, error_size,
                "reflected committed spell did not preserve priority");
    }
    reflect_damage = before;
    for (enemy = 0; enemy < FANTASY_PARTY_COUNT; ++enemy)
        reflect_damage -= game.party[enemy].hp;
    if (reflect_damage <= 0)
        return fail_test(
            error, error_size,
            "reflected committed spell caused no source-side damage");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_MIRA, -1);
    before = actor >= 0 ? game.enemies[0].hp : 0;
    if (actor < 0 ||
        !test_ready_party_actor(&game, actor) ||
        game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK ||
        !test_finish_battle_action(&game, 64) ||
        game.enemies[0].hp >= before ||
        !test_log_has_reaction(
            &game, FANTASY_TRAIT_REPLACE_ATTACK) ||
        !game_battle_log_recent(&game, 0) ||
        game_battle_log_recent(&game, 0)->element !=
            FANTASY_ELEMENT_LIGHTNING)
        return fail_test(
            error, error_size,
            "committed attack replacement did not preserve priority");

    actor = test_prepare_roster_encounter(
        &game, FANTASY_ROSTER_KIVA, -1);
    before = actor >= 0 ? game.enemies[0].hp : 0;
    if (actor < 0 ||
        !test_ready_party_actor(&game, actor))
        return fail_test(
            error, error_size, "delayed action setup failed");
    game.selected_unique = 0;
    if (game_battle_command(&game, FANTASY_COMMAND_UNIQUE) !=
            GAME_EVENT_MAGIC ||
        !test_finish_battle_action(&game, 64) ||
        game.party[actor].delayed_ticks != 2 ||
        game.party_atb[actor].phase != FANTASY_ATB_REMOVED)
        return fail_test(
            error, error_size,
            "delayed action did not leave the timeline");
    game_update(&game);
    game_update(&game);
    jump_damage = before - game.enemies[0].hp;
    if (game.party[actor].delayed_ticks != 0 ||
        game.party_atb[actor].phase != FANTASY_ATB_FILLING ||
        jump_damage <= 0 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "delayed action did not return through target policy");

    if (phase_mask !=
        (UINT32_C(1) << (FANTASY_ACTION_CANCELLED + 1)) - UINT32_C(1))
        return fail_test(
            error, error_size,
            "action phase coverage is incomplete");
    test_special_report_field(
        report, &report_offset, UINT32_C(0x4143544e));
    test_special_report_field(report, &report_offset, phase_mask);
    test_special_report_field(
        report, &report_offset, FANTASY_ACTION_PREPARE_TICKS);
    test_special_report_field(
        report, &report_offset, FANTASY_ACTION_EXECUTE_TICKS);
    test_special_report_field(
        report, &report_offset, FANTASY_ACTION_RECOVERY_TICKS);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_ACTION_COMPLETE);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_ACTION_CANCELLED);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)restored.battle_action.phase);
    test_special_report_field(report, &report_offset, old_target_id);
    test_special_report_field(report, &report_offset, new_target_id);
    test_special_report_field(
        report, &report_offset, (uint32_t)retarget_damage);
    test_special_report_field(
        report, &report_offset, (uint32_t)cost);
    test_special_report_field(
        report, &report_offset, (uint32_t)reflect_damage);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_ELEMENT_LIGHTNING);
    test_special_report_field(
        report, &report_offset, (uint32_t)jump_damage);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_ACTION_CANCELLED + 1u);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "action lifecycle report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

static void test_reset_enemy_ai_party(game_state *game)
{
    int index;
    if (!game) return;
    game->ready_count = 0;
    game->defend_mask = 0u;
    game->atb_context = FANTASY_ATB_CONTEXT_NONE;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        member->hp = member->max_hp;
        clear_statuses(&member->statuses, member->status_ticks);
        set_status(
            &member->statuses, member->status_ticks,
            FANTASY_STATUS_STOP, 0u);
        game->party_atb[index] = (fantasy_atb_actor){
            0u, FANTASY_ATB_FILLING, 0u
        };
        game->ready_queue[index] = -1;
    }
    game->active_member = first_living_party(game);
}

static bool test_prepare_enemy_ai_kind(game_state *game, int kind)
{
    fantasy_enemy *enemy;
    const fantasy_enemy_data *data;
    uint32_t actor_id;
    int index;
    if (!game || kind < 0 || kind >= FANTASY_ENEMY_CATALOG_COUNT)
        return false;
    game_init(game);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        fantasy_party_member *member = &game->party[index];
        member->xp = INT_MAX;
        (void)level_member(member);
        member->hp = member->max_hp;
        member->mp = member->max_mp;
        member->traits = 0u;
    }
    if (game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return false;
    actor_id = game->enemies[0].actor_id;
    game->enemy_count = 1;
    for (index = 1; index < FANTASY_ENEMY_COUNT; ++index) {
        game->enemies[index] = (fantasy_enemy){0};
        game->enemy_atb[index] = (fantasy_atb_actor){
            0u, FANTASY_ATB_REMOVED, 0u
        };
    }
    data = &FANTASY_ENEMY_CATALOG[kind];
    enemy = &game->enemies[0];
    *enemy = (fantasy_enemy){
        .actor_id = actor_id,
        .kind = kind,
        .hp = maximum_int(data->hp, 10000),
        .max_hp = maximum_int(data->hp, 10000),
        .phase = 0,
        .part = 0,
        .row = 0,
        .speed = 36 + data->ai_pattern * 3 + kind % 5
    };
    game->enemy_atb[0] = (fantasy_atb_actor){
        0u, FANTASY_ATB_FILLING, 0u
    };
    game->bestiary_seen[(unsigned int)kind / 32u] |=
        UINT32_C(1) << ((unsigned int)kind % 32u);
    game->selected_enemy = 0;
    game->selected_party = 0;
    test_reset_enemy_ai_party(game);
    return game_validate(game, NULL, 0u);
}

static bool test_prepare_enemy_ai_trigger(
    game_state *game, fantasy_enemy_ai_trigger trigger)
{
    int kind = trigger == FANTASY_ENEMY_AI_TIME ? 1 : 0;
    fantasy_actor_ref source;
    fantasy_actor_ref target;
    if (!test_prepare_enemy_ai_kind(game, kind)) return false;
    source = test_party_actor(game, 0);
    target = test_enemy_actor(game, 0);
    if (trigger == FANTASY_ENEMY_AI_HP) {
        game->enemies[0].hp =
            maximum_int(1, game->enemies[0].max_hp / 4);
    } else if (trigger == FANTASY_ENEMY_AI_EVENT) {
        game->battle_flags = UINT32_C(1) << 31;
    } else if (trigger == FANTASY_ENEMY_AI_ELEMENT) {
        append_battle_log(
            game, FANTASY_LOG_DAMAGE, source, target, 12,
            FANTASY_ELEMENT_ICE, FANTASY_EFFECT_FLAG_MAGICAL);
    } else if (trigger == FANTASY_ENEMY_AI_STATUS) {
        set_status(
            &game->enemies[0].statuses,
            game->enemies[0].status_ticks,
            FANTASY_STATUS_POISON, 0u);
    } else if (trigger == FANTASY_ENEMY_AI_PRIOR_ACTION) {
        append_battle_log(
            game, FANTASY_LOG_SCAN, source, target, 0,
            FANTASY_ELEMENT_NONE, 0u);
    }
    return game_validate(game, NULL, 0u);
}

bool game_enemy_ai_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    enum { ACTIONS_PER_KIND = 4 };
    game_state game;
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t trigger_mask = 0u;
    uint32_t pattern_mask = 0u;
    uint32_t weighted_mask = 0u;
    uint32_t feature_mask = 0u;
    uint32_t formation_mask = 0u;
    uint32_t weight_digest = UINT32_C(2166136261);
    uint32_t clock_digest = UINT32_C(2166136261);
    uint32_t action_count = 0u;
    uint32_t validation_ticks = 0u;
    uint32_t max_wait = 0u;
    fantasy_enemy_ai_trigger trigger;
    int battle_speed;
    int kind;
    int status;

    for (kind = 0; kind < FANTASY_ENEMY_AI_PATTERN_COUNT; ++kind) {
        uint32_t local_mask = 0u;
        uint32_t total = 0u;
        uint32_t roll;
        int action;
        int fixture_kind = -1;
        for (action = 0;
             action < FANTASY_ENEMY_CATALOG_COUNT; ++action)
            if (FANTASY_ENEMY_CATALOG[action].ai_pattern == kind) {
                fixture_kind = action;
                break;
            }
        if (fixture_kind < 0 ||
            !test_prepare_enemy_ai_kind(&game, fixture_kind))
            return fail_test(
                error, error_size,
                "enemy AI weighted-pattern setup failed");
        game.battle_round = 1;
        for (action = 0;
             action < FANTASY_ENEMY_AI_WEIGHTED_ACTION_COUNT;
             ++action) {
            uint32_t weight = ENEMY_AI_PATTERN_WEIGHTS[kind][action];
            if (weight == 0u)
                return fail_test(
                    error, error_size,
                    "enemy AI weighted branch is unreachable");
            total += weight;
            weight_digest =
                (weight_digest ^ weight) * UINT32_C(16777619);
        }
        if (total != UINT32_C(100))
            return fail_test(
                error, error_size,
                "enemy AI pattern weights do not total 100");
        for (roll = 0u; roll < total; ++roll) {
            fantasy_enemy_ai_decision decision =
                select_enemy_ai_decision(&game, 0, roll);
            local_mask |=
                UINT32_C(1) <<
                (unsigned int)decision.weighted_action;
        }
        if (local_mask !=
            (UINT32_C(1) <<
             FANTASY_ENEMY_AI_WEIGHTED_ACTION_COUNT) -
                UINT32_C(1))
            return fail_test(
                error, error_size,
                "enemy AI weighted branch coverage is incomplete");
        weighted_mask |= local_mask;
    }
    feature_mask |= UINT32_C(1) << 0;

    for (battle_speed = 0;
         battle_speed < FANTASY_BATTLE_SPEED_COUNT;
         ++battle_speed) {
        uint32_t rates[4];
        for (status = FANTASY_TIME_NORMAL;
             status <= FANTASY_TIME_STOP; ++status) {
            fantasy_atb_actor party_clock = {
                137u, FANTASY_ATB_FILLING, 0u
            };
            fantasy_atb_actor enemy_clock = party_clock;
            uint32_t party_increment = atb_increment(
                57, (fantasy_time_status)status, battle_speed);
            uint32_t enemy_increment = atb_increment(
                57, (fantasy_time_status)status, battle_speed);
            if (party_increment != enemy_increment)
                return fail_test(
                    error, error_size,
                    "party and enemy readiness clocks diverged");
            fill_atb_gauge(&party_clock, party_increment);
            fill_atb_gauge(&enemy_clock, enemy_increment);
            if (party_clock.gauge != enemy_clock.gauge)
                return fail_test(
                    error, error_size,
                    "party and enemy gauge rounding diverged");
            rates[status] = party_increment;
            clock_digest =
                (clock_digest ^ party_increment) * UINT32_C(16777619);
        }
        if (rates[FANTASY_TIME_NORMAL] == 0u ||
            rates[FANTASY_TIME_HASTE] <=
                rates[FANTASY_TIME_NORMAL] ||
            rates[FANTASY_TIME_SLOW] >=
                rates[FANTASY_TIME_NORMAL] ||
            rates[FANTASY_TIME_STOP] != 0u)
            return fail_test(
                error, error_size,
                "enemy readiness status rates are invalid");
    }

    for (trigger = FANTASY_ENEMY_AI_DEFAULT;
         trigger < FANTASY_ENEMY_AI_TRIGGER_COUNT;
         trigger = (fantasy_enemy_ai_trigger)(trigger + 1)) {
        fantasy_enemy_ai_decision decision;
        if (!test_prepare_enemy_ai_trigger(&game, trigger))
            return fail_test(
                error, error_size,
                "enemy AI trigger setup failed");
        decision = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x13579bdf));
        if (decision.trigger != trigger)
            return fail_test(
                error, error_size,
                "enemy AI trigger priority diverged");
        if ((trigger == FANTASY_ENEMY_AI_EVENT ||
             trigger == FANTASY_ENEMY_AI_STATUS) &&
            decision.target_mode != FANTASY_TARGET_ALL_ENEMIES)
            return fail_test(
                error, error_size,
                "enemy AI group response is invalid");
        if (trigger == FANTASY_ENEMY_AI_HP &&
            decision.selection != FANTASY_SELECTION_LOWEST_HP)
            return fail_test(
                error, error_size,
                "enemy AI HP target policy is invalid");
        if (trigger == FANTASY_ENEMY_AI_ELEMENT &&
            decision.status != FANTASY_STATUS_SLOW)
            return fail_test(
                error, error_size,
                "enemy AI element response is invalid");
        if (trigger == FANTASY_ENEMY_AI_PRIOR_ACTION &&
            decision.status != FANTASY_STATUS_SILENCE)
            return fail_test(
                error, error_size,
                "enemy AI prior-action response is invalid");
        trigger_mask |=
            UINT32_C(1) << (unsigned int)trigger;
        if (trigger >= FANTASY_ENEMY_AI_HP) {
            resolve_enemy_action(&game, 0);
            if (game.mode != GAME_MODE_ENCOUNTER ||
                strstr(
                    game.message,
                    enemy_ai_trigger_name(trigger)) == NULL ||
                !game_validate(&game, NULL, 0u))
                return fail_test(
                    error, error_size,
                    "enemy AI reactive action was illegal");
        }
    }
    feature_mask |=
        (UINT32_C(1) << 1) |
        (UINT32_C(1) << 5);
    {
        fantasy_actor_ref source;
        fantasy_actor_ref target;
        fantasy_enemy_ai_decision decision;
        if (!test_prepare_enemy_ai_kind(&game, 1))
            return fail_test(
                error, error_size,
                "enemy AI priority setup failed");
        source = test_party_actor(&game, 0);
        target = test_enemy_actor(&game, 0);
        decision = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x13579bdf));
        if (decision.trigger != FANTASY_ENEMY_AI_TIME)
            return fail_test(
                error, error_size,
                "enemy AI time priority diverged");
        append_battle_log(
            &game, FANTASY_LOG_SCAN, source, target, 0,
            FANTASY_ELEMENT_NONE, 0u);
        decision = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x13579bdf));
        if (decision.trigger != FANTASY_ENEMY_AI_PRIOR_ACTION)
            return fail_test(
                error, error_size,
                "enemy AI prior-action priority diverged");
        set_status(
            &game.enemies[0].statuses,
            game.enemies[0].status_ticks,
            FANTASY_STATUS_POISON, 0u);
        decision = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x13579bdf));
        if (decision.trigger != FANTASY_ENEMY_AI_STATUS)
            return fail_test(
                error, error_size,
                "enemy AI status priority diverged");
        append_battle_log(
            &game, FANTASY_LOG_DAMAGE, source, target, 12,
            FANTASY_ELEMENT_FIRE, FANTASY_EFFECT_FLAG_MAGICAL);
        decision = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x13579bdf));
        if (decision.trigger != FANTASY_ENEMY_AI_ELEMENT)
            return fail_test(
                error, error_size,
                "enemy AI element priority diverged");
        game.enemies[0].hp =
            maximum_int(1, game.enemies[0].max_hp / 4);
        decision = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x13579bdf));
        if (decision.trigger != FANTASY_ENEMY_AI_HP)
            return fail_test(
                error, error_size,
                "enemy AI HP priority diverged");
        game.battle_flags = UINT32_C(1) << 31;
        decision = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x13579bdf));
        if (decision.trigger != FANTASY_ENEMY_AI_EVENT ||
            !game_validate(&game, NULL, 0u))
            return fail_test(
                error, error_size,
                "enemy AI event priority diverged");
    }
    {
        fantasy_enemy_ai_decision guard;
        fantasy_enemy_ai_decision release;
        if (!test_prepare_enemy_ai_kind(&game, 4))
            return fail_test(
                error, error_size,
                "enemy AI phase setup failed");
        game.battle_round = 1;
        guard = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x2468ace0));
        game.enemies[0].phase = 1;
        game.battle_round = 3;
        release = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x2468ace0));
        if (!guard.guard || guard.release_charge ||
            release.guard || !release.release_charge ||
            release.power <= guard.power)
            return fail_test(
                error, error_size,
                "enemy AI charge phase did not guard then release");
        feature_mask |= UINT32_C(1) << 2;
    }
    {
        fantasy_actor_ref source;
        fantasy_actor_ref target;
        fantasy_effect effect;
        fantasy_resolution resolution = {0};
        int before;
        if (!test_prepare_enemy_ai_kind(&game, 2))
            return fail_test(
                error, error_size,
                "enemy AI counter setup failed");
        source = test_party_actor(&game, 0);
        target = test_enemy_actor(&game, 0);
        before = game.party[0].hp;
        effect = (fantasy_effect){
            .kind = FANTASY_EFFECT_DAMAGE,
            .target = {
                .mode = FANTASY_TARGET_SINGLE_ENEMY,
                .selection = FANTASY_SELECTION_MANUAL,
                .side = FANTASY_TARGET_SIDE_OPPOSING,
                .row = FANTASY_TARGET_ROW_EITHER,
                .count = 1,
                .selected_actor_id = target.actor_id
            },
            .power = 1,
            .chance = UINT16_MAX,
            .flags = FANTASY_EFFECT_FLAG_PHYSICAL
        };
        apply_effect(&game, source, &effect, &resolution);
        if (game.party[0].hp >= before ||
            !test_log_has_reaction(
                &game, FANTASY_TRAIT_COUNTER))
            return fail_test(
                error, error_size,
                "enemy AI counter branch did not execute");
        feature_mask |= UINT32_C(1) << 3;
    }
    {
        fantasy_enemy_ai_decision pincer;
        fantasy_enemy_ai_decision side;
        game_init(&game);
        if (game_begin_encounter_id(&game, 2) !=
                GAME_EVENT_ENCOUNTER)
            return fail_test(
                error, error_size,
                "enemy AI pincer coordination setup failed");
        game.battle_round = 1;
        pincer = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x10203040));
        if (!pincer.coordinated ||
            pincer.selection != FANTASY_SELECTION_LOWEST_HP)
            return fail_test(
                error, error_size,
                "enemy AI pincer coordination did not select its lane");
        formation_mask |= UINT32_C(1);
        game_init(&game);
        if (game_begin_encounter_id(&game, 4) !=
                GAME_EVENT_ENCOUNTER)
            return fail_test(
                error, error_size,
                "enemy AI side coordination setup failed");
        game.battle_round = 1;
        side = select_enemy_ai_decision(
            &game, 0, UINT32_C(0x10203040));
        if (!side.coordinated ||
            side.selection !=
                FANTASY_SELECTION_LOWEST_HP)
            return fail_test(
                error, error_size,
                "enemy AI side coordination did not select its lane");
        formation_mask |= UINT32_C(2);
        feature_mask |= UINT32_C(1) << 4;
    }
    {
        fantasy_actor_ref source;
        fantasy_actor_ref core;
        fantasy_effect effect;
        fantasy_resolution resolution = {0};
        fantasy_enemy_ai_decision multipart;
        uint32_t removed_actor;
        uint32_t core_actor;
        game_init(&game);
        if (game_begin_encounter_id(&game, 7) !=
                GAME_EVENT_ENCOUNTER)
            return fail_test(
                error, error_size,
                "enemy AI multipart setup failed");
        game.battle_round = 1;
        multipart = select_enemy_ai_decision(
            &game, 1, UINT32_C(0x55667788));
        if (!multipart.coordinated ||
            multipart.selection !=
                FANTASY_SELECTION_HIGHEST_THREAT)
            return fail_test(
                error, error_size,
                "enemy AI multipart coordination did not execute");
        removed_actor = game.enemies[0].actor_id;
        core_actor = game.enemies[1].actor_id;
        apply_hp_change(
            &game, test_enemy_actor(&game, 0),
            -game.enemies[0].hp);
        game.enemies[1].hp =
            game.enemies[1].max_hp / 2 + 1;
        source = test_party_actor(&game, 0);
        core = test_enemy_actor(&game, 1);
        effect = (fantasy_effect){
            .kind = FANTASY_EFFECT_DAMAGE,
            .target = {
                .mode = FANTASY_TARGET_SINGLE_ENEMY,
                .selection = FANTASY_SELECTION_MANUAL,
                .side = FANTASY_TARGET_SIDE_OPPOSING,
                .row = FANTASY_TARGET_ROW_EITHER,
                .count = 1,
                .selected_actor_id = core.actor_id
            },
            .power = 20,
            .chance = UINT16_MAX,
            .flags = FANTASY_EFFECT_FLAG_PHYSICAL |
                     FANTASY_EFFECT_FLAG_NO_REACTION
        };
        apply_effect(&game, source, &effect, &resolution);
        if (game.enemies[1].actor_id != core_actor ||
            game.enemies[1].phase != 2 ||
            game.enemies[0].hp <= 0 ||
            game.enemies[0].actor_id == removed_actor ||
            game.enemies[0].kind != 6)
            return fail_test(
                error, error_size,
                "enemy AI transform/add branch did not execute");
        feature_mask |=
            (UINT32_C(1) << 6) |
            (UINT32_C(1) << 7) |
            (UINT32_C(1) << 8);
    }

    for (kind = 0; kind < FANTASY_ENEMY_CATALOG_COUNT; ++kind) {
        int action;
        if (!test_prepare_enemy_ai_kind(&game, kind))
            return fail_test(
                error, error_size, "enemy AI soak setup failed");
        pattern_mask |=
            UINT32_C(1) << (unsigned int)
                FANTASY_ENEMY_CATALOG[kind].ai_pattern;
        for (action = 0; action < ACTIONS_PER_KIND; ++action) {
            uint32_t increment = atb_increment(
                game.enemies[0].speed, FANTASY_TIME_NORMAL,
                game.battle_speed);
            uint32_t ready_ticks;
            uint32_t limit;
            uint32_t ticks = 0u;
            int previous_round = game.battle_round;
            if (increment == 0u)
                return fail_test(
                    error, error_size,
                    "living enemy received a zero readiness rate");
            ready_ticks =
                (FANTASY_ATB_GAUGE_MAX + increment - UINT32_C(1)) /
                increment;
            limit = ready_ticks +
                    FANTASY_ACTION_PREPARE_TICKS +
                    FANTASY_ACTION_EXECUTE_TICKS +
                    FANTASY_ACTION_RECOVERY_TICKS + UINT32_C(12);
            while (game.mode == GAME_MODE_ENCOUNTER &&
                   game.battle_round == previous_round &&
                   ticks < limit) {
                game_update(&game);
                ticks++;
                validation_ticks++;
                if (!game_validate(&game, NULL, 0u))
                    return fail_test(
                        error, error_size,
                        "enemy AI soak produced an invalid state");
            }
            if (game.mode != GAME_MODE_ENCOUNTER ||
                game.battle_round != previous_round + 1 ||
                ticks >= limit ||
                game.battle_action.active ||
                game.enemy_atb[0].phase != FANTASY_ATB_FILLING ||
                game.enemy_atb[0].gauge != 0u)
                return fail_test(
                    error, error_size,
                    "enemy AI gauge became permanently stuck");
            if (ticks > max_wait) max_wait = ticks;
            action_count++;
            game.battle_flags = 0u;
            game.enemies[0].hp = game.enemies[0].max_hp;
            clear_statuses(
                &game.enemies[0].statuses,
                game.enemies[0].status_ticks);
            test_reset_enemy_ai_party(&game);
            if (!game_validate(&game, NULL, 0u))
                return fail_test(
                    error, error_size,
                    "enemy AI soak reset was invalid");
        }
    }
    if (pattern_mask !=
        (UINT32_C(1) <<
         (unsigned int)FANTASY_ENEMY_AI_PATTERN_COUNT) -
            UINT32_C(1))
        return fail_test(
            error, error_size,
            "enemy AI catalog does not cover every script pattern");
    if (trigger_mask !=
        (UINT32_C(1) <<
         (unsigned int)FANTASY_ENEMY_AI_TRIGGER_COUNT) -
            UINT32_C(1))
        return fail_test(
            error, error_size,
            "enemy AI trigger coverage is incomplete");
    if (weighted_mask !=
            (UINT32_C(1) <<
             FANTASY_ENEMY_AI_WEIGHTED_ACTION_COUNT) -
                UINT32_C(1) ||
        formation_mask != UINT32_C(3) ||
        feature_mask != UINT32_C(0x1ff))
        return fail_test(
            error, error_size,
            "enemy AI feature coverage is incomplete");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x4149534f));
    test_special_report_field(report, &report_offset, trigger_mask);
    test_special_report_field(report, &report_offset, pattern_mask);
    test_special_report_field(report, &report_offset, weighted_mask);
    test_special_report_field(report, &report_offset, feature_mask);
    test_special_report_field(report, &report_offset, formation_mask);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)FANTASY_ENEMY_CATALOG_COUNT);
    test_special_report_field(report, &report_offset, action_count);
    test_special_report_field(report, &report_offset, validation_ticks);
    test_special_report_field(report, &report_offset, max_wait);
    test_special_report_field(report, &report_offset, clock_digest);
    test_special_report_field(report, &report_offset, weight_digest);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)FANTASY_BATTLE_SPEED_COUNT);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)(FANTASY_TIME_STOP + 1));
    test_special_report_field(
        report, &report_offset,
        (uint32_t)(FANTASY_ENEMY_CATALOG_COUNT * ACTIONS_PER_KIND));
    test_special_report_field(
        report, &report_offset,
        (uint32_t)FANTASY_ENEMY_AI_TRIGGER_COUNT);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size, "enemy AI report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

static const fantasy_battle_log_entry *
test_battle_log_chronological(const game_state *game, int index)
{
    if (!game || index < 0 || index >= game->battle_log_count)
        return NULL;
    return game_battle_log_recent(
        game, game->battle_log_count - index - 1);
}

bool game_resolution_priority_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    enum { TEST_RESOLUTION_VECTOR_COUNT = 6 };
    game_state game;
    fantasy_actor_ref source;
    fantasy_actor_ref target;
    fantasy_effect effect;
    fantasy_effect revive;
    fantasy_resolution resolution;
    const fantasy_battle_log_entry *entry;
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t vector_mask = 0u;
    uint32_t relation_mask = 0u;
    int atomic_revive_hp;
    int redirection_damage;
    int replacement_damage;
    int counter_damage;
    int periodic_damage;
    int final_effect_count;
    int final_gil_loss;
    int periodic_gil_loss;
    int index;

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "resolution atomic-revival setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        clear_statuses(
            &game.party[index].statuses,
            game.party[index].status_ticks);
    for (index = 0; index < FANTASY_PARTY_COUNT - 1; ++index)
        apply_hp_change(
            &game, test_party_actor(&game, index),
            -game.party[index].hp);
    source = test_party_actor(
        &game, FANTASY_PARTY_COUNT - 1);
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_REMOVE,
        .target = {
            .mode = FANTASY_TARGET_SELF,
            .selection = FANTASY_SELECTION_AUTOMATIC,
            .side = FANTASY_TARGET_SIDE_SOURCE,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1
        },
        .chance = UINT16_MAX
    };
    revive = (fantasy_effect){
        .kind = FANTASY_EFFECT_REVIVE,
        .target = {
            .mode = FANTASY_TARGET_DEAD_ALLY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_ALLIED,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .include_ko = true,
            .selected_actor_id = game.party[0].actor_id
        },
        .power = 25,
        .chance = UINT16_MAX
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (party_alive(&game))
        return fail_test(
            error, error_size,
            "forced removal did not create a pending defeat");
    apply_effect(&game, source, &revive, &resolution);
    atomic_revive_hp = game.party[0].hp;
    finish_resolution(&game, &resolution);
    if (atomic_revive_hp <= 0 ||
        game.party[FANTASY_PARTY_COUNT - 1].hp != 0 ||
        game.party_atb[0].phase != FANTASY_ATB_FILLING ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.pending_event != GAME_EVENT_NONE ||
        game.last_effect_count != 2 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "revival did not precede the terminal battle gate");
    vector_mask |= UINT32_C(1);
    relation_mask |= UINT32_C(1);

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "resolution redirection-chain setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        game.party[index].traits = 0u;
        clear_statuses(
            &game.party[index].statuses,
            game.party[index].status_ticks);
    }
    game.party[0].traits = FANTASY_TRAIT_INTERCEPT;
    game.party[0].row = 0;
    game.party[0].hp =
        maximum_int(1, game.party[0].max_hp / 4);
    game.party[1].traits = FANTASY_TRAIT_COVER;
    game.party[1].row = 0;
    set_status(
        &game.party[1].statuses,
        game.party[1].status_ticks,
        FANTASY_STATUS_REFLECT, 0u);
    game.party[3].row = 1;
    source = test_enemy_actor(&game, 0);
    target = test_party_actor(&game, 3);
    redirection_damage = game.enemies[0].hp;
    effect = (fantasy_effect){
        .kind = FANTASY_EFFECT_DAMAGE,
        .target = {
            .mode = FANTASY_TARGET_SINGLE_ENEMY,
            .selection = FANTASY_SELECTION_MANUAL,
            .side = FANTASY_TARGET_SIDE_OPPOSING,
            .row = FANTASY_TARGET_ROW_EITHER,
            .count = 1,
            .selected_actor_id = target.actor_id
        },
        .power = 20,
        .chance = UINT16_MAX,
        .flags = FANTASY_EFFECT_FLAG_MAGICAL
    };
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    redirection_damage -= game.enemies[0].hp;
    if (game.battle_log_count != 4 ||
        redirection_damage <= 0 ||
        game.party[0].hp !=
            maximum_int(1, game.party[0].max_hp / 4) ||
        game.party[1].hp != game.party[1].max_hp ||
        game.party[3].hp != game.party[3].max_hp)
        return fail_test(
            error, error_size,
            "intercept-cover-reflect chain changed its target");
    entry = test_battle_log_chronological(&game, 0);
    if (!entry || entry->kind != FANTASY_LOG_REACTION ||
        (entry->flags & FANTASY_TRAIT_INTERCEPT) == 0u)
        return fail_test(
            error, error_size,
            "intercept did not resolve first");
    entry = test_battle_log_chronological(&game, 1);
    if (!entry || entry->kind != FANTASY_LOG_REACTION ||
        (entry->flags & FANTASY_TRAIT_COVER) == 0u)
        return fail_test(
            error, error_size,
            "cover did not resolve after intercept");
    entry = test_battle_log_chronological(&game, 2);
    if (!entry || entry->kind != FANTASY_LOG_REACTION ||
        (entry->flags &
         FANTASY_STATUS_BIT(FANTASY_STATUS_REFLECT)) == 0u)
        return fail_test(
            error, error_size,
            "reflection did not resolve after cover");
    entry = test_battle_log_chronological(&game, 3);
    if (!entry || entry->kind != FANTASY_LOG_DAMAGE ||
        entry->target_actor_id != source.actor_id)
        return fail_test(
            error, error_size,
            "redirection chain did not finish with its primary effect");
    vector_mask |= UINT32_C(2);
    relation_mask |= UINT32_C(2) | UINT32_C(4) | UINT32_C(8);

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "resolution replacement-chain setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        game.party[index].traits = 0u;
    game.party[0].traits = FANTASY_TRAIT_REPLACE_ATTACK;
    set_status(
        &game.enemies[0].statuses,
        game.enemies[0].status_ticks,
        FANTASY_STATUS_REFLECT, 0u);
    source = test_party_actor(&game, 0);
    target = test_enemy_actor(&game, 0);
    replacement_damage = game.party[0].hp;
    effect.target.selected_actor_id = target.actor_id;
    effect.power = 20;
    effect.elements = FANTASY_ELEMENT_BIT(FANTASY_ELEMENT_FIRE);
    effect.flags =
        FANTASY_EFFECT_FLAG_MAGICAL |
        FANTASY_EFFECT_FLAG_ATTACK;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    replacement_damage -= game.party[0].hp;
    if (game.battle_log_count != 3 ||
        replacement_damage <= 0 ||
        game.enemies[0].hp != game.enemies[0].max_hp)
        return fail_test(
            error, error_size,
            "reflection-replacement chain changed its target");
    entry = test_battle_log_chronological(&game, 0);
    if (!entry || entry->kind != FANTASY_LOG_REACTION ||
        (entry->flags &
         FANTASY_STATUS_BIT(FANTASY_STATUS_REFLECT)) == 0u)
        return fail_test(
            error, error_size,
            "reflection did not precede replacement");
    entry = test_battle_log_chronological(&game, 1);
    if (!entry || entry->kind != FANTASY_LOG_REACTION ||
        (entry->flags & FANTASY_TRAIT_REPLACE_ATTACK) == 0u)
        return fail_test(
            error, error_size,
            "replacement did not follow reflection");
    entry = test_battle_log_chronological(&game, 2);
    if (!entry || entry->kind != FANTASY_LOG_DAMAGE ||
        entry->element != FANTASY_ELEMENT_LIGHTNING ||
        entry->target_actor_id != source.actor_id)
        return fail_test(
            error, error_size,
            "replacement did not precede the primary effect");
    vector_mask |= UINT32_C(4);
    relation_mask |= UINT32_C(16) | UINT32_C(32);

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "resolution counter-periodic setup failed");
    game.enemies[0].kind = 2;
    game.enemies[0].max_hp = 1000;
    game.enemies[0].hp = 1000;
    clear_statuses(
        &game.party[0].statuses,
        game.party[0].status_ticks);
    set_status(
        &game.party[0].statuses,
        game.party[0].status_ticks,
        FANTASY_STATUS_POISON, 0u);
    source = test_party_actor(&game, 0);
    target = test_enemy_actor(&game, 0);
    effect.target.selected_actor_id = target.actor_id;
    effect.power = 1;
    effect.elements = 0u;
    effect.flags = FANTASY_EFFECT_FLAG_PHYSICAL;
    resolution = (fantasy_resolution){0};
    counter_damage = game.party[0].hp;
    apply_effect(&game, source, &effect, &resolution);
    counter_damage -= game.party[0].hp;
    periodic_damage = game.party[0].hp;
    finish_resolution(&game, &resolution);
    periodic_damage -= game.party[0].hp;
    if (game.mode != GAME_MODE_ENCOUNTER ||
        game.battle_log_count != 4 ||
        counter_damage <= 0 ||
        periodic_damage <= 0 ||
        game.last_reaction_depth != 1 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "counter-periodic resolution did not remain atomic");
    entry = test_battle_log_chronological(&game, 0);
    if (!entry || entry->kind != FANTASY_LOG_DAMAGE ||
        entry->target_actor_id != target.actor_id)
        return fail_test(
            error, error_size,
            "primary effect did not precede its counter");
    entry = test_battle_log_chronological(&game, 1);
    if (!entry || entry->kind != FANTASY_LOG_REACTION ||
        (entry->flags & FANTASY_TRAIT_COUNTER) == 0u)
        return fail_test(
            error, error_size,
            "counter reaction order drifted");
    entry = test_battle_log_chronological(&game, 3);
    if (!entry || entry->kind != FANTASY_LOG_DAMAGE ||
        (entry->flags & FANTASY_EFFECT_FLAG_PERIODIC) == 0u)
        return fail_test(
            error, error_size,
            "periodic effect did not follow reactions");
    vector_mask |= UINT32_C(8);
    relation_mask |= UINT32_C(64) | UINT32_C(128);

    if (!test_prepare_enemy_ai_kind(&game, 28))
        return fail_test(
            error, error_size,
            "resolution final-action setup failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        game.party[index].traits = 0u;
        game.party[index].hp = 1;
    }
    game.enemies[0].hp = 1;
    source = test_party_actor(&game, 0);
    target = test_enemy_actor(&game, 0);
    effect.target.selected_actor_id = target.actor_id;
    effect.power = INT_MAX;
    effect.elements = 0u;
    effect.flags = FANTASY_EFFECT_FLAG_PHYSICAL;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    final_effect_count = resolution.effect_count;
    if (game.enemies[0].hp != 0 ||
        party_alive(&game) ||
        test_log_has_reaction(&game, FANTASY_TRAIT_COUNTER) ||
        !test_log_has_reaction(
            &game, FANTASY_TRAIT_FINAL_ACTION) ||
        resolution.maximum_depth != 1)
        return fail_test(
            error, error_size,
            "death did not suppress counter and permit final action");
    index = game.gil;
    finish_resolution(&game, &resolution);
    final_gil_loss = index - game.gil;
    if (game.mode != GAME_MODE_WORLD ||
        game.pending_event != GAME_EVENT_DEFEAT ||
        game.telemetry.defeats != 1u ||
        game.telemetry.victories != 0u ||
        final_gil_loss != minimum_int(index, 12) ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "party defeat did not outrank simultaneous victory");
    vector_mask |= UINT32_C(16);
    relation_mask |= UINT32_C(256) | UINT32_C(512);

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "resolution periodic-terminal setup failed");
    game.enemy_count = 1;
    game.enemies[0].hp = 1;
    for (index = 1; index < FANTASY_PARTY_COUNT; ++index)
        apply_hp_change(
            &game, test_party_actor(&game, index),
            -game.party[index].hp);
    game.party[0].hp = 1;
    clear_statuses(
        &game.party[0].statuses,
        game.party[0].status_ticks);
    set_status(
        &game.party[0].statuses,
        game.party[0].status_ticks,
        FANTASY_STATUS_POISON, 0u);
    source = test_party_actor(&game, 0);
    target = test_enemy_actor(&game, 0);
    effect.target.selected_actor_id = target.actor_id;
    effect.power = INT_MAX;
    effect.elements = 0u;
    effect.flags =
        FANTASY_EFFECT_FLAG_PHYSICAL |
        FANTASY_EFFECT_FLAG_NO_REACTION;
    resolution = (fantasy_resolution){0};
    apply_effect(&game, source, &effect, &resolution);
    if (game.enemies[0].hp != 0 ||
        game.party[0].hp != 1)
        return fail_test(
            error, error_size,
            "periodic-terminal primary effect setup failed");
    index = game.gil;
    finish_resolution(&game, &resolution);
    periodic_gil_loss = index - game.gil;
    if (game.mode != GAME_MODE_WORLD ||
        game.pending_event != GAME_EVENT_DEFEAT ||
        game.telemetry.defeats != 1u ||
        game.telemetry.victories != 0u ||
        periodic_gil_loss != minimum_int(index, 12) ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "periodic defeat did not precede terminal victory");
    vector_mask |= UINT32_C(32);
    relation_mask |= UINT32_C(1024);

    if (vector_mask !=
            (UINT32_C(1) << TEST_RESOLUTION_VECTOR_COUNT) -
            UINT32_C(1) ||
        relation_mask != UINT32_C(2047))
        return fail_test(
            error, error_size,
            "resolution priority coverage is incomplete");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x5052494f));
    test_special_report_field(report, &report_offset, vector_mask);
    test_special_report_field(report, &report_offset, relation_mask);
    test_special_report_field(
        report, &report_offset, (uint32_t)atomic_revive_hp);
    test_special_report_field(
        report, &report_offset, (uint32_t)redirection_damage);
    test_special_report_field(
        report, &report_offset, (uint32_t)replacement_damage);
    test_special_report_field(
        report, &report_offset, (uint32_t)counter_damage);
    test_special_report_field(
        report, &report_offset, (uint32_t)periodic_damage);
    test_special_report_field(
        report, &report_offset, (uint32_t)final_effect_count);
    test_special_report_field(
        report, &report_offset, (uint32_t)final_gil_loss);
    test_special_report_field(
        report, &report_offset, (uint32_t)periodic_gil_loss);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_REACTION_DEPTH_LIMIT);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_EFFECT_BUDGET);
    test_special_report_field(
        report, &report_offset, (uint32_t)FANTASY_LOG_REACTION);
    test_special_report_field(
        report, &report_offset, (uint32_t)GAME_EVENT_DEFEAT);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)TEST_RESOLUTION_VECTOR_COUNT);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "resolution priority report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

enum {
    TEST_CADENCE_ACTION_COUNT = 8,
    TEST_CADENCE_THROUGH_TICK = 960,
    TEST_CADENCE_PAUSE_TICKS = 16,
    TEST_CADENCE_RENDER_RATE_COUNT = 4,
    TEST_CADENCE_PAUSE_PATTERN_COUNT = 5,
    TEST_CADENCE_MESSAGE_SPEED_COUNT = 5,
    TEST_CADENCE_PRESENTATION_COUNT = 3
};

typedef enum test_cadence_pause_kind {
    TEST_CADENCE_PAUSE_MANUAL = 0,
    TEST_CADENCE_PAUSE_FOCUS = 1,
    TEST_CADENCE_PAUSE_SETTINGS = 2,
    TEST_CADENCE_PAUSE_KIND_COUNT = 3
} test_cadence_pause_kind;

typedef enum test_cadence_pause_pattern {
    TEST_CADENCE_PATTERN_NONE = 0,
    TEST_CADENCE_PATTERN_MANUAL = 1,
    TEST_CADENCE_PATTERN_FOCUS = 2,
    TEST_CADENCE_PATTERN_SETTINGS = 3,
    TEST_CADENCE_PATTERN_COMBINED = 4
} test_cadence_pause_pattern;

typedef struct test_cadence_pause_state {
    uint32_t started_mask;
    int active_kind;
    int remaining;
    fantasy_atb_context saved_context;
} test_cadence_pause_state;

static bool test_prepare_cadence_battle(
    game_state *game, int message_speed, int presentation)
{
    int index;
    if (!game ||
        message_speed < 0 ||
        message_speed >= TEST_CADENCE_MESSAGE_SPEED_COUNT ||
        presentation < 0 ||
        presentation >= TEST_CADENCE_PRESENTATION_COUNT)
        return false;
    game_init(game);
    while (game->message_speed != message_speed)
        (void)game_adjust_message_speed(
            game, game->message_speed < message_speed ? 1 : -1);
    while (game->accessibility_mode != presentation)
        (void)game_toggle_accessibility(game);
    if (game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return false;
    for (index = 0; index < game->enemy_count; ++index) {
        game->enemies[index].hp =
            maximum_int(game->enemies[index].hp, 10000);
        game->enemies[index].max_hp = game->enemies[index].hp;
        set_status(
            &game->enemies[index].statuses,
            game->enemies[index].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    }
    game->selected_enemy = 0;
    return game_validate(game, NULL, 0u);
}

static bool test_cadence_inputs_equal(
    const fantasy_battle_input *first,
    const fantasy_battle_input *second)
{
    return first && second &&
           first->tick == second->tick &&
           first->actor == second->actor &&
           first->command == second->command &&
           first->target_enemy == second->target_enemy &&
           first->target_party == second->target_party &&
           first->target_enemy_id == second->target_enemy_id &&
           first->target_party_id == second->target_party_id &&
           first->spell == second->spell &&
           first->summon == second->summon &&
           first->unique_command == second->unique_command &&
           first->command_input == second->command_input;
}

static bool test_record_cadence_inputs(
    game_state *reference,
    fantasy_battle_input
        inputs[TEST_CADENCE_ACTION_COUNT])
{
    int input_count = 0;
    if (!test_prepare_cadence_battle(reference, 2, 0))
        return false;
    while (reference->mode == GAME_MODE_ENCOUNTER &&
           reference->atb_tick < TEST_CADENCE_THROUGH_TICK) {
        if (input_count < TEST_CADENCE_ACTION_COUNT &&
            !reference->battle_action.active &&
            reference->active_member >= 0 &&
            reference->active_member < FANTASY_PARTY_COUNT &&
            reference->party_atb[reference->active_member].phase ==
                FANTASY_ATB_SELECTING) {
            if (game_battle_command_record(
                    reference, FANTASY_COMMAND_ATTACK,
                    &inputs[input_count]) != GAME_EVENT_ATTACK)
                return false;
            input_count++;
        }
        game_update(reference);
    }
    return input_count == TEST_CADENCE_ACTION_COUNT &&
           reference->mode == GAME_MODE_ENCOUNTER &&
           reference->atb_tick == TEST_CADENCE_THROUGH_TICK &&
           game_validate(reference, NULL, 0u);
}

static bool test_apply_cadence_input(
    game_state *game, const fantasy_battle_input *input)
{
    fantasy_battle_input observed;
    if (!game || !input || input->command != FANTASY_COMMAND_ATTACK ||
        !replay_select_actor(game, input->actor))
        return false;
    game->selected_enemy =
        input->target_enemy_id != 0u ?
        enemy_index_for_actor_id(game, input->target_enemy_id) :
        input->target_enemy;
    game->selected_party =
        input->target_party_id != 0u ?
        party_index_for_actor_id(game, input->target_party_id) :
        input->target_party;
    game->selected_spell = input->spell;
    game->selected_summon = input->summon;
    game->command_input = input->command_input;
    return game_battle_command_record(
               game, input->command, &observed) ==
               GAME_EVENT_ATTACK &&
           test_cadence_inputs_equal(input, &observed);
}

static uint32_t test_cadence_pattern_mask(
    test_cadence_pause_pattern pattern)
{
    if (pattern == TEST_CADENCE_PATTERN_MANUAL)
        return UINT32_C(1) << TEST_CADENCE_PAUSE_MANUAL;
    if (pattern == TEST_CADENCE_PATTERN_FOCUS)
        return UINT32_C(1) << TEST_CADENCE_PAUSE_FOCUS;
    if (pattern == TEST_CADENCE_PATTERN_SETTINGS)
        return UINT32_C(1) << TEST_CADENCE_PAUSE_SETTINGS;
    if (pattern == TEST_CADENCE_PATTERN_COMBINED)
        return (UINT32_C(1) << TEST_CADENCE_PAUSE_KIND_COUNT) -
               UINT32_C(1);
    return 0u;
}

static int test_cadence_pause_event_count(
    test_cadence_pause_pattern pattern)
{
    return pattern == TEST_CADENCE_PATTERN_COMBINED ? 3 :
           (pattern == TEST_CADENCE_PATTERN_NONE ? 0 : 1);
}

static uint32_t test_cadence_pause_trigger(
    const fantasy_battle_input
        inputs[TEST_CADENCE_ACTION_COUNT],
    test_cadence_pause_kind kind)
{
    int input_index =
        kind == TEST_CADENCE_PAUSE_MANUAL ? 0 :
        (kind == TEST_CADENCE_PAUSE_FOCUS ? 2 : 4);
    return inputs[input_index].tick + UINT32_C(2);
}

static bool test_cadence_pause_step(
    game_state *game,
    const fantasy_battle_input
        inputs[TEST_CADENCE_ACTION_COUNT],
    test_cadence_pause_pattern pattern,
    test_cadence_pause_state *pause,
    uint32_t *paused_updates)
{
    uint32_t desired_mask = test_cadence_pattern_mask(pattern);
    int kind;
    if (!game || !inputs || !pause || !paused_updates)
        return false;
    if (pause->active_kind < 0) {
        for (kind = 0;
             kind < TEST_CADENCE_PAUSE_KIND_COUNT; ++kind) {
            uint32_t bit = UINT32_C(1) << (unsigned int)kind;
            if ((desired_mask & bit) == 0u ||
                (pause->started_mask & bit) != 0u ||
                game->atb_tick != test_cadence_pause_trigger(
                    inputs, (test_cadence_pause_kind)kind))
                continue;
            pause->started_mask |= bit;
            pause->active_kind = kind;
            pause->remaining = TEST_CADENCE_PAUSE_TICKS;
            pause->saved_context = game->atb_context;
            if (kind == TEST_CADENCE_PAUSE_MANUAL) {
                if (game_toggle_battle_pause(game) !=
                    GAME_EVENT_CONFIRM)
                    return false;
            } else if (kind == TEST_CADENCE_PAUSE_FOCUS) {
                game_set_focus(game, false);
            } else {
                game->atb_context = FANTASY_ATB_CONTEXT_SETTINGS;
            }
            break;
        }
    }
    game_update(game);
    if (pause->active_kind < 0) return true;
    (*paused_updates)++;
    pause->remaining--;
    if (pause->remaining > 0) return true;
    kind = pause->active_kind;
    if (kind == TEST_CADENCE_PAUSE_MANUAL) {
        if (game_toggle_battle_pause(game) != GAME_EVENT_CONFIRM)
            return false;
    } else if (kind == TEST_CADENCE_PAUSE_FOCUS) {
        game_set_focus(game, true);
    } else {
        game->atb_context = pause->saved_context;
    }
    if (game->manual_pause != 0 ||
        game->focused == 0 ||
        game->atb_context != pause->saved_context)
        return false;
    pause->active_kind = -1;
    return true;
}

static void test_cadence_mix(
    uint32_t *digest, uint32_t value)
{
    if (!digest) return;
    *digest = (*digest ^ value) * UINT32_C(16777619);
}

static void test_sample_cadence_animation(
    const game_state *game, uint32_t *digest)
{
    if (!game || !digest) return;
    test_cadence_mix(
        digest, (uint32_t)game->standard_attack_ticks);
    test_cadence_mix(
        digest, (uint32_t)game->standard_attack_actor);
    test_cadence_mix(
        digest, (uint32_t)game->standard_attack_target);
    test_cadence_mix(
        digest, (uint32_t)game->enemy_attack_ticks);
    test_cadence_mix(
        digest, (uint32_t)game->flash_ticks);
    test_cadence_mix(
        digest, (uint32_t)game->accessibility_mode);
}

static bool test_run_cadence_variant(
    int render_rate,
    test_cadence_pause_pattern pattern,
    int message_speed,
    int presentation,
    const fantasy_battle_input
        inputs[TEST_CADENCE_ACTION_COUNT],
    const game_state *reference,
    const uint8_t reference_payload[GAME_SAVE_BYTES],
    uint32_t *animation_digest,
    uint32_t *frame_count,
    uint32_t *host_steps)
{
    kilix_game_clock_options options;
    kilix_game_clock clock;
    game_state game;
    game_state normalized;
    uint8_t payload[GAME_SAVE_BYTES];
    test_cadence_pause_state pause = {
        .started_mask = 0u,
        .active_kind = -1,
        .remaining = 0,
        .saved_context = FANTASY_ATB_CONTEXT_NONE
    };
    uint32_t cursor = 0u;
    uint32_t frames = 0u;
    uint32_t paused_updates = 0u;
    uint32_t expected_pauses =
        (uint32_t)test_cadence_pause_event_count(pattern);
    uint32_t expected_steps =
        TEST_CADENCE_THROUGH_TICK +
        expected_pauses * TEST_CADENCE_PAUSE_TICKS;
    int64_t frame_ns;
    int64_t now_ns = 0;

    if (!test_prepare_cadence_battle(
            &game, message_speed, presentation))
        return false;
    kilix_game_clock_options_init(&options);
    if (!kilix_game_clock_init(&clock, &options))
        return false;
    kilix_game_clock_reset(&clock, now_ns);
    frame_ns =
        clock.step_ns * INT64_C(60) / (int64_t)render_rate;
    if (frame_ns <= 0) return false;

    while (game.mode == GAME_MODE_ENCOUNTER &&
           game.atb_tick < TEST_CADENCE_THROUGH_TICK &&
           frames < UINT32_C(10000)) {
        kilix_game_frame frame;
        uint32_t step;
        now_ns += frame_ns;
        frame = kilix_game_clock_advance(&clock, now_ns);
        if (frame.dropped_ns != 0) return false;
        frames++;
        for (step = 0u; step < frame.steps; ++step) {
            if (game.atb_tick >= TEST_CADENCE_THROUGH_TICK)
                return false;
            if (cursor < TEST_CADENCE_ACTION_COUNT &&
                inputs[cursor].tick == game.atb_tick) {
                if (!test_apply_cadence_input(
                        &game, &inputs[cursor]))
                    return false;
                cursor++;
            }
            if (cursor < TEST_CADENCE_ACTION_COUNT &&
                inputs[cursor].tick < game.atb_tick)
                return false;
            if (!test_cadence_pause_step(
                    &game, inputs, pattern, &pause,
                    &paused_updates))
                return false;
        }
        test_sample_cadence_animation(
            &game, animation_digest);
    }
    if (cursor != TEST_CADENCE_ACTION_COUNT ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.atb_tick != TEST_CADENCE_THROUGH_TICK ||
        pause.active_kind >= 0 ||
        pause.started_mask != test_cadence_pattern_mask(pattern) ||
        paused_updates !=
            expected_pauses * TEST_CADENCE_PAUSE_TICKS ||
        kilix_game_clock_dropped_ns(&clock) != 0 ||
        kilix_game_clock_total_steps(&clock) !=
            (uint64_t)expected_steps ||
        !game_validate(&game, NULL, 0u))
        return false;

    normalized = game;
    normalized.message_speed = reference->message_speed;
    normalized.accessibility_mode =
        reference->accessibility_mode;
    normalized.flash_ticks = reference->flash_ticks;
    if (game_save_encode(&normalized, payload) != GAME_SAVE_BYTES ||
        memcmp(payload, reference_payload, GAME_SAVE_BYTES) != 0)
        return false;
    if (frame_count) *frame_count = frames;
    if (host_steps) *host_steps = expected_steps;
    return true;
}

static bool test_cadence_hard_pause_freeze(
    uint32_t *freeze_mask)
{
    game_state game;
    uint8_t before[GAME_SAVE_BYTES];
    uint8_t after[GAME_SAVE_BYTES];
    fantasy_atb_context saved_context;
    int index;
    int pause_kind;
    if (!test_prepare_cadence_battle(&game, 2, 0) ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_cycle_spell(&game, 1) != GAME_EVENT_CONFIRM ||
        game.atb_context != FANTASY_ATB_CONTEXT_ABILITY_LIST ||
        !game_apply_form(&game, FANTASY_ROSTER_MIRA, 0))
        return false;
    game.flash_ticks = 5;
    game.standard_attack_ticks = FANTASY_STANDARD_ATTACK_TICKS;
    game.standard_attack_actor = FANTASY_JOB_KNIGHT;
    game.standard_attack_target = 0;
    start_enemy_attack(&game, 0, FANTASY_JOB_KNIGHT, 7);
    saved_context = game.atb_context;

    for (pause_kind = 0;
         pause_kind < TEST_CADENCE_PAUSE_KIND_COUNT;
         ++pause_kind) {
        if (pause_kind == TEST_CADENCE_PAUSE_MANUAL) {
            if (game_toggle_battle_pause(&game) !=
                GAME_EVENT_CONFIRM)
                return false;
        } else if (pause_kind == TEST_CADENCE_PAUSE_FOCUS) {
            game_set_focus(&game, false);
        } else {
            game.atb_context = FANTASY_ATB_CONTEXT_SETTINGS;
        }
        if (game_save_encode(&game, before) != GAME_SAVE_BYTES)
            return false;
        for (index = 0; index < TEST_CADENCE_PAUSE_TICKS; ++index)
            game_update(&game);
        if (game_save_encode(&game, after) != GAME_SAVE_BYTES ||
            memcmp(before, after, GAME_SAVE_BYTES) != 0)
            return false;
        if (pause_kind == TEST_CADENCE_PAUSE_MANUAL) {
            if (game_toggle_battle_pause(&game) !=
                GAME_EVENT_CONFIRM)
                return false;
        } else if (pause_kind == TEST_CADENCE_PAUSE_FOCUS) {
            game_set_focus(&game, true);
        } else {
            game.atb_context = saved_context;
        }
        if (game.manual_pause != 0 ||
            game.focused == 0 ||
            game.atb_context != saved_context)
            return false;
        if (freeze_mask)
            *freeze_mask |=
                UINT32_C(1) << (unsigned int)pause_kind;
    }
    return game_validate(&game, NULL, 0u);
}

bool game_cadence_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    static const int render_rates[
        TEST_CADENCE_RENDER_RATE_COUNT] = {
        15, 30, 60, 120
    };
    game_state reference;
    fantasy_battle_input inputs[TEST_CADENCE_ACTION_COUNT];
    uint8_t reference_payload[GAME_SAVE_BYTES];
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t freeze_mask = 0u;
    uint32_t rate_mask = 0u;
    uint32_t pause_mask = 0u;
    uint32_t message_mask = 0u;
    uint32_t presentation_mask = 0u;
    uint32_t animation_digest = UINT32_C(2166136261);
    uint32_t input_digest = UINT32_C(2166136261);
    uint32_t reference_crc;
    uint32_t variant_count = 0u;
    uint32_t max_frames = 0u;
    uint32_t max_host_steps = 0u;
    int input_index;
    int message_speed;
    int pattern;
    int presentation;
    int rate_index;

    if (!test_record_cadence_inputs(&reference, inputs))
        return fail_test(
            error, error_size,
            "cadence reference action stream stalled");
    if (game_save_encode(&reference, reference_payload) !=
        GAME_SAVE_BYTES)
        return fail_test(
            error, error_size,
            "cadence reference state did not encode");
    reference_crc =
        kilixstate_crc32(reference_payload, GAME_SAVE_BYTES);
    for (input_index = 0;
         input_index < TEST_CADENCE_ACTION_COUNT;
         ++input_index) {
        const fantasy_battle_input *input = &inputs[input_index];
        test_cadence_mix(&input_digest, input->tick);
        test_cadence_mix(
            &input_digest, (uint32_t)input->actor);
        test_cadence_mix(
            &input_digest, (uint32_t)input->command);
        test_cadence_mix(
            &input_digest, (uint32_t)input->target_enemy);
        test_cadence_mix(
            &input_digest, (uint32_t)input->target_party);
        test_cadence_mix(&input_digest, input->target_enemy_id);
        test_cadence_mix(&input_digest, input->target_party_id);
        test_cadence_mix(
            &input_digest, (uint32_t)input->spell);
        test_cadence_mix(
            &input_digest, (uint32_t)input->summon);
        test_cadence_mix(
            &input_digest, (uint32_t)input->unique_command);
        test_cadence_mix(
            &input_digest, (uint32_t)input->command_input);
    }
    if (!test_cadence_hard_pause_freeze(&freeze_mask))
        return fail_test(
            error, error_size,
            "hard pause changed serialized simulation state");

    for (rate_index = 0;
         rate_index < TEST_CADENCE_RENDER_RATE_COUNT;
         ++rate_index) {
        rate_mask |= UINT32_C(1) << (unsigned int)rate_index;
        for (pattern = TEST_CADENCE_PATTERN_NONE;
             pattern < TEST_CADENCE_PAUSE_PATTERN_COUNT;
             ++pattern) {
            pause_mask |= UINT32_C(1) << (unsigned int)pattern;
            for (message_speed = 0;
                 message_speed <
                     TEST_CADENCE_MESSAGE_SPEED_COUNT;
                 ++message_speed) {
                message_mask |=
                    UINT32_C(1) << (unsigned int)message_speed;
                for (presentation = 0;
                     presentation <
                         TEST_CADENCE_PRESENTATION_COUNT;
                     ++presentation) {
                    uint32_t frames = 0u;
                    uint32_t host_steps = 0u;
                    presentation_mask |=
                        UINT32_C(1) <<
                        (unsigned int)presentation;
                    if (!test_run_cadence_variant(
                            render_rates[rate_index],
                            (test_cadence_pause_pattern)pattern,
                            message_speed, presentation,
                            inputs, &reference, reference_payload,
                            &animation_digest, &frames,
                            &host_steps))
                        return fail_test(
                            error, error_size,
                            "cadence replay variant diverged");
                    if (frames > max_frames)
                        max_frames = frames;
                    if (host_steps > max_host_steps)
                        max_host_steps = host_steps;
                    variant_count++;
                }
            }
        }
    }

    test_special_report_field(
        report, &report_offset, UINT32_C(0x43414445));
    test_special_report_field(report, &report_offset, rate_mask);
    test_special_report_field(report, &report_offset, pause_mask);
    test_special_report_field(report, &report_offset, message_mask);
    test_special_report_field(
        report, &report_offset, presentation_mask);
    test_special_report_field(
        report, &report_offset, TEST_CADENCE_ACTION_COUNT);
    test_special_report_field(
        report, &report_offset, TEST_CADENCE_THROUGH_TICK);
    test_special_report_field(report, &report_offset, variant_count);
    test_special_report_field(report, &report_offset, input_digest);
    test_special_report_field(report, &report_offset, reference_crc);
    test_special_report_field(
        report, &report_offset, animation_digest);
    test_special_report_field(report, &report_offset, max_frames);
    test_special_report_field(report, &report_offset, max_host_steps);
    test_special_report_field(report, &report_offset, freeze_mask);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)(KILIX_GAME_NANOSECONDS_PER_SECOND /
                   INT64_C(60)));
    test_special_report_field(
        report, &report_offset, TEST_CADENCE_PAUSE_TICKS);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "cadence report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

enum {
    TEST_BATTLE_SPEED_PAUSE_TICKS = 24,
    TEST_BATTLE_SPEED_ACTION_FIELDS = 6,
    TEST_BATTLE_SPEED_REWARD_FIELDS = 9
};

static uint32_t test_battle_speed_learning_total(
    const fantasy_party_member *member)
{
    uint32_t total = 0u;
    int spell;
    if (!member) return 0u;
    for (spell = 0; spell < FANTASY_SPELL_COUNT; ++spell)
        total += member->spell_progress[spell];
    return total;
}

bool game_battle_speed_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    uint8_t report[64] = {0};
    uint32_t increments[FANTASY_BATTLE_SPEED_COUNT] = {0};
    uint32_t ready_ticks[FANTASY_BATTLE_SPEED_COUNT] = {0};
    uint32_t baseline_action[TEST_BATTLE_SPEED_ACTION_FIELDS] = {0};
    uint32_t baseline_reward[TEST_BATTLE_SPEED_REWARD_FIELDS] = {0};
    uint32_t rate_digest = UINT32_C(2166136261);
    uint32_t readiness_digest = UINT32_C(2166136261);
    uint32_t action_digest = UINT32_C(2166136261);
    uint32_t reward_digest = UINT32_C(2166136261);
    uint32_t profile_mask = 0u;
    uint32_t action_mask = 0u;
    uint32_t reward_mask = 0u;
    uint32_t pause_mask = 0u;
    uint32_t full_mask =
        (UINT32_C(1) << (unsigned int)FANTASY_BATTLE_SPEED_COUNT) -
        UINT32_C(1);
    size_t report_offset = 0u;
    int profile;

    for (profile = 0;
         profile < FANTASY_BATTLE_SPEED_COUNT;
         ++profile) {
        game_state game;
        uint32_t expected_ticks;
        uint32_t ticks = 0u;
        int index;

        game_init(&game);
        game.battle_speed = profile;
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(
                error, error_size,
                "battle-speed pressure setup failed");
        for (index = 1; index < FANTASY_PARTY_COUNT; ++index)
            game.party[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        game.party_atb[0].gauge = 0u;
        game.party_atb[0].phase = FANTASY_ATB_FILLING;
        game.party_atb[0].phase_ticks = 0u;
        increments[profile] = atb_increment(
            game.party[0].speed, FANTASY_TIME_NORMAL, profile);
        if (increments[profile] == 0u)
            return fail_test(
                error, error_size,
                "battle-speed profile produced zero pressure");
        expected_ticks =
            (FANTASY_ATB_GAUGE_MAX + increments[profile] - UINT32_C(1)) /
            increments[profile];
        while (game.party_atb[0].phase == FANTASY_ATB_FILLING &&
               ticks <= expected_ticks) {
            game_update(&game);
            ticks++;
            if (!game_validate(&game, NULL, 0u))
                return fail_test(
                    error, error_size,
                    "battle-speed pressure state became invalid");
        }
        if (ticks != expected_ticks ||
            game.atb_tick != expected_ticks ||
            game.party_atb[0].gauge != FANTASY_ATB_GAUGE_MAX ||
            game.party_atb[0].phase != FANTASY_ATB_SELECTING)
            return fail_test(
                error, error_size,
                "battle-speed ready timing diverged");
        ready_ticks[profile] = ticks;
        profile_mask |=
            UINT32_C(1) << (unsigned int)profile;
        test_cadence_mix(&rate_digest, increments[profile]);
        test_cadence_mix(&readiness_digest, ready_ticks[profile]);
    }
    for (profile = 1;
         profile < FANTASY_BATTLE_SPEED_COUNT;
         ++profile)
        if (increments[profile] <= increments[profile - 1] ||
            ready_ticks[profile] >= ready_ticks[profile - 1])
            return fail_test(
                error, error_size,
                "battle-speed pressure order is not strict");

    for (profile = 0;
         profile < FANTASY_BATTLE_SPEED_COUNT;
         ++profile) {
        game_state game;
        uint32_t current[TEST_BATTLE_SPEED_ACTION_FIELDS];
        uint32_t action_ticks = 0u;
        int hp_before;
        int index;

        game_init(&game);
        game.battle_speed = profile;
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(
                error, error_size,
                "battle-speed action setup failed");
        for (index = 1; index < FANTASY_PARTY_COUNT; ++index)
            game.party[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        hp_before = game.enemies[0].hp;
        game.selected_enemy = 0;
        if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
            game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
                GAME_EVENT_ATTACK)
            return fail_test(
                error, error_size,
                "battle-speed action was rejected");
        while (game.mode == GAME_MODE_ENCOUNTER &&
               game.battle_action.active &&
               action_ticks < UINT32_C(64)) {
            game_update(&game);
            action_ticks++;
        }
        current[0] =
            (uint32_t)(hp_before - game.enemies[0].hp);
        current[1] = action_ticks;
        current[2] = game.rng;
        current[3] = (uint32_t)game.last_effect_count;
        current[4] = (uint32_t)game.last_reaction_depth;
        current[5] = (uint32_t)game.battle_log_count;
        if (current[0] == 0u ||
            action_ticks >= UINT32_C(64) ||
            game.battle_action.active ||
            game.mode != GAME_MODE_ENCOUNTER ||
            !game_validate(&game, NULL, 0u))
            return fail_test(
                error, error_size,
                "battle-speed action did not resolve legally");
        if (profile == 0) {
            (void)memcpy(
                baseline_action, current, sizeof baseline_action);
        } else if (memcmp(
                       baseline_action, current,
                       sizeof baseline_action) != 0) {
            return fail_test(
                error, error_size,
                "battle-speed changed a non-time action result");
        }
        for (index = 0;
             index < TEST_BATTLE_SPEED_ACTION_FIELDS;
             ++index)
            test_cadence_mix(&action_digest, current[index]);
        action_mask |=
            UINT32_C(1) << (unsigned int)profile;
    }

    for (profile = 0;
         profile < FANTASY_BATTLE_SPEED_COUNT;
         ++profile) {
        game_state game;
        fantasy_party_member *reserve;
        uint32_t current[TEST_BATTLE_SPEED_REWARD_FIELDS];
        uint32_t active_progress_before;
        uint32_t reserve_progress_before;
        int active_xp_before;
        int reserve_xp_before;
        int gil_before;
        int potion_before;
        int index;

        game_init(&game);
        game.battle_speed = profile;
        if (!game_roster_set_condition(
                &game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY))
            return fail_test(
                error, error_size,
                "battle-speed reserve setup failed");
        reserve =
            game_roster_member_mut(&game, FANTASY_ROSTER_NYRA);
        if (!reserve)
            return fail_test(
                error, error_size,
                "battle-speed reserve is absent");
        gil_before = game.gil;
        active_xp_before = game.party[0].xp;
        reserve_xp_before = reserve->xp;
        active_progress_before =
            test_battle_speed_learning_total(&game.party[0]);
        reserve_progress_before =
            test_battle_speed_learning_total(reserve);
        potion_before = game.inventory[FANTASY_ITEM_POTION];
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(
                error, error_size,
                "battle-speed reward setup failed");
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].hp = 0;
        complete_battle(&game);
        reserve =
            game_roster_member_mut(&game, FANTASY_ROSTER_NYRA);
        if (!reserve)
            return fail_test(
                error, error_size,
                "battle-speed reserve was lost");
        current[0] = (uint32_t)(game.gil - gil_before);
        current[1] =
            (uint32_t)(game.party[0].xp - active_xp_before);
        current[2] =
            (uint32_t)(reserve->xp - reserve_xp_before);
        current[3] =
            test_battle_speed_learning_total(&game.party[0]) -
            active_progress_before;
        current[4] =
            test_battle_speed_learning_total(reserve) -
            reserve_progress_before;
        current[5] =
            (uint32_t)(game.inventory[FANTASY_ITEM_POTION] -
                       potion_before);
        current[6] = (uint32_t)game.pending_event;
        current[7] = (uint32_t)game.telemetry.victories;
        current[8] =
            (uint32_t)game.telemetry.learning_points_awarded;
        if (current[0] == 0u || current[1] == 0u ||
            current[2] == 0u || current[3] == 0u ||
            current[4] == 0u || current[5] == 0u ||
            game.mode != GAME_MODE_WORLD ||
            game.pending_event != GAME_EVENT_VICTORY ||
            !game_validate(&game, NULL, 0u))
            return fail_test(
                error, error_size,
                "battle-speed reward result is incomplete");
        if (profile == 0) {
            (void)memcpy(
                baseline_reward, current, sizeof baseline_reward);
        } else if (memcmp(
                       baseline_reward, current,
                       sizeof baseline_reward) != 0) {
            return fail_test(
                error, error_size,
                "battle-speed changed a reward result");
        }
        for (index = 0;
             index < TEST_BATTLE_SPEED_REWARD_FIELDS;
             ++index)
            test_cadence_mix(&reward_digest, current[index]);
        reward_mask |=
            UINT32_C(1) << (unsigned int)profile;
    }

    {
        game_state game;
        uint32_t gauge_before;
        uint32_t tick_before;
        uint32_t party_increment;
        int index;

        game_init(&game);
        for (index = 0; index < 3; ++index)
            if (game_adjust_battle_speed(&game, -1) !=
                GAME_EVENT_CONFIRM)
                return fail_test(
                    error, error_size,
                    "relaxed speed control was unreachable");
        if (game.battle_speed != 0 ||
            strstr(game.message, "RELAXED") == NULL)
            return fail_test(
                error, error_size,
                "relaxed speed control did not clamp visibly");
        pause_mask |= UINT32_C(1);
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(
                error, error_size,
                "battle-speed pause setup failed");
        for (index = 1; index < FANTASY_PARTY_COUNT; ++index)
            game.party[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        for (index = 0; index < 7; ++index)
            game_update(&game);
        gauge_before = game.party_atb[0].gauge;
        tick_before = game.atb_tick;
        party_increment = atb_increment(
            game.party[0].speed, FANTASY_TIME_NORMAL,
            game.battle_speed);
        if (game_toggle_battle_pause(&game) !=
            GAME_EVENT_CONFIRM)
            return fail_test(
                error, error_size,
                "manual pressure pause was unreachable");
        for (index = 0;
             index < TEST_BATTLE_SPEED_PAUSE_TICKS;
             ++index)
            game_update(&game);
        if (game.party_atb[0].gauge != gauge_before ||
            game.atb_tick != tick_before)
            return fail_test(
                error, error_size,
                "manual pressure pause advanced the clock");
        pause_mask |= UINT32_C(2);
        if (game_toggle_battle_pause(&game) !=
                GAME_EVENT_CONFIRM) {
            return fail_test(
                error, error_size,
                "manual pressure resume was unreachable");
        }
        game_update(&game);
        if (game.party_atb[0].gauge !=
                gauge_before + party_increment ||
            game.atb_tick != tick_before + UINT32_C(1))
            return fail_test(
                error, error_size,
                "manual pressure resume lost a tick");
        if (!test_ready_party_actor(
                &game, FANTASY_JOB_KNIGHT))
            return fail_test(
                error, error_size,
                "Wait pressure fixture did not ready");
        game.party[1].statuses &=
            ~FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        game.party_atb[1].gauge = UINT32_C(123);
        game.party_atb[1].phase = FANTASY_ATB_FILLING;
        game.party_atb[1].phase_ticks = 0u;
        gauge_before = game.party_atb[1].gauge;
        tick_before = game.atb_tick;
        party_increment = atb_increment(
            game.party[1].speed, FANTASY_TIME_NORMAL,
            game.battle_speed);
        if (game_cycle_spell(&game, 1) != GAME_EVENT_CONFIRM ||
            game.atb_context != FANTASY_ATB_CONTEXT_ABILITY_LIST)
            return fail_test(
                error, error_size,
                "Wait pressure context was unreachable");
        for (index = 0;
             index < TEST_BATTLE_SPEED_PAUSE_TICKS;
             ++index)
            game_update(&game);
        if (game.party_atb[1].gauge != gauge_before ||
            game.atb_tick != tick_before +
                TEST_BATTLE_SPEED_PAUSE_TICKS)
            return fail_test(
                error, error_size,
                "Wait mode did not pause pressure");
        pause_mask |= UINT32_C(4);
        if (game_toggle_atb_mode(&game) != GAME_EVENT_CONFIRM)
            return fail_test(
                error, error_size,
                "Active pressure control was unreachable");
        game_update(&game);
        if (game.party_atb[1].gauge !=
            gauge_before + party_increment)
            return fail_test(
                error, error_size,
                "Active mode did not resume pressure");
        pause_mask |= UINT32_C(8);
        if (!game_validate(&game, NULL, 0u))
            return fail_test(
                error, error_size,
                "battle-speed pause fixture became invalid");
    }

    if (profile_mask != full_mask ||
        action_mask != full_mask ||
        reward_mask != full_mask ||
        pause_mask != UINT32_C(15))
        return fail_test(
            error, error_size,
            "battle-speed coverage is incomplete");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x53504544));
    test_special_report_field(report, &report_offset, profile_mask);
    test_special_report_field(report, &report_offset, pause_mask);
    test_special_report_field(report, &report_offset, action_mask);
    test_special_report_field(report, &report_offset, reward_mask);
    test_special_report_field(report, &report_offset, rate_digest);
    test_special_report_field(
        report, &report_offset, readiness_digest);
    test_special_report_field(report, &report_offset, action_digest);
    test_special_report_field(report, &report_offset, reward_digest);
    test_special_report_field(
        report, &report_offset,
        increments[FANTASY_BATTLE_SPEED_COUNT / 2]);
    test_special_report_field(
        report, &report_offset, ready_ticks[0]);
    test_special_report_field(
        report, &report_offset,
        ready_ticks[FANTASY_BATTLE_SPEED_COUNT - 1]);
    test_special_report_field(
        report, &report_offset, baseline_action[0]);
    test_special_report_field(
        report, &report_offset, baseline_action[1]);
    test_special_report_field(
        report, &report_offset, baseline_reward[0]);
    test_special_report_field(
        report, &report_offset,
        baseline_reward[1] << 16u | baseline_reward[2]);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "battle-speed report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

enum {
    TEST_SAVE_BOUNDARY_COUNT = 11,
    TEST_SAVE_ACTION_PHASE_COUNT = 7,
    TEST_SAVE_EVENT_RESUME_COUNT = 7,
    TEST_SAVE_DOMAIN_COUNT = 25,
    TEST_SAVE_ROUND_TRIP_COUNT = 19
};

typedef enum test_save_domain {
    TEST_SAVE_DOMAIN_ROSTER_STATE = 0,
    TEST_SAVE_DOMAIN_PARTY_FORMATIONS = 1,
    TEST_SAVE_DOMAIN_MULTI_PARTY = 2,
    TEST_SAVE_DOMAIN_COMMAND_KITS = 3,
    TEST_SAVE_DOMAIN_ALTERNATE_FORMS = 4,
    TEST_SAVE_DOMAIN_INVENTORY_CURRENCY = 5,
    TEST_SAVE_DOMAIN_EQUIPMENT = 6,
    TEST_SAVE_DOMAIN_RNG = 7,
    TEST_SAVE_DOMAIN_ATB_GAUGES = 8,
    TEST_SAVE_DOMAIN_ACTION_QUEUE = 9,
    TEST_SAVE_DOMAIN_BATTLE_SCRIPT = 10,
    TEST_SAVE_DOMAIN_MAGIC_LEARNING = 11,
    TEST_SAVE_DOMAIN_SUMMON_STATE = 12,
    TEST_SAVE_DOMAIN_WORLD_VARIANTS = 13,
    TEST_SAVE_DOMAIN_VEHICLES = 14,
    TEST_SAVE_DOMAIN_PARTY_LOCATIONS = 15,
    TEST_SAVE_DOMAIN_ENCOUNTER_CADENCE = 16,
    TEST_SAVE_DOMAIN_EVENT_CONTINUATIONS = 17,
    TEST_SAVE_DOMAIN_PENDING_TRANSITIONS = 18,
    TEST_SAVE_DOMAIN_EVENT_ACTORS = 19,
    TEST_SAVE_DOMAIN_EVENT_CAMERA = 20,
    TEST_SAVE_DOMAIN_EVENT_VARIABLES = 21,
    TEST_SAVE_DOMAIN_STORY_FLAGS = 22,
    TEST_SAVE_DOMAIN_CHECKPOINT_WORLD = 23,
    TEST_SAVE_DOMAIN_SETTINGS = 24
} test_save_domain;

typedef enum test_save_event_resume {
    TEST_SAVE_EVENT_DIALOGUE = 0,
    TEST_SAVE_EVENT_WAIT = 1,
    TEST_SAVE_EVENT_CHOICE = 2,
    TEST_SAVE_EVENT_FORMATION = 3,
    TEST_SAVE_EVENT_SHOP = 4,
    TEST_SAVE_EVENT_ENCOUNTER = 5,
    TEST_SAVE_EVENT_CINEMATIC = 6
} test_save_event_resume;

static uint32_t test_save_bit(unsigned int index)
{
    return UINT32_C(1) << index;
}

static void test_save_mix(uint32_t *digest, uint32_t value)
{
    if (!digest) return;
    *digest = (*digest ^ value) * UINT32_C(16777619);
}

static bool test_save_drive_once(game_state *game)
{
    game_event result = GAME_EVENT_NONE;
    bool needs_result = true;
    if (!game) return false;
    switch (game->mode) {
    case GAME_MODE_WORLD:
        game_update(game);
        needs_result = false;
        break;
    case GAME_MODE_ENCOUNTER:
        if (game->event_script >= 0) {
            if (!test_finish_encounter_immediately(game, 128))
                return false;
            needs_result = false;
        } else {
            game_update(game);
            needs_result = false;
        }
        break;
    case GAME_MODE_DIALOGUE:
        result = game_action(game);
        break;
    case GAME_MODE_SHOP:
        result = game_shop_move(game, 1);
        break;
    case GAME_MODE_MENU:
        result = game_menu_move_slot(game, 1);
        break;
    case GAME_MODE_CINEMATIC:
        result = game_action(game);
        break;
    case GAME_MODE_CHRONICLE:
        result = game_action(game);
        break;
    case GAME_MODE_FORMATION:
        result = game->event_script >= 0 ?
            game_back(game) : game_formation_select_slot(game, 1);
        break;
    case GAME_MODE_EVENT:
        if (game->event_wait > 0) {
            game_update(game);
            needs_result = false;
        } else {
            result = game_action(game);
        }
        break;
    case GAME_MODE_CHOICE:
        result = game_move(game, 1, 0);
        break;
    case GAME_MODE_PROTECTED_LEDGER:
        result = game_action(game);
        break;
    default:
        return false;
    }
    if (needs_result &&
        (result == GAME_EVENT_NONE || result == GAME_EVENT_ERROR))
        return false;
    return game_validate(game, NULL, 0u);
}

static bool test_save_round_trip_boundary(
    const game_state *source, game_mode expected_mode,
    uint32_t *boundary_mask, uint32_t *payload_digest,
    uint32_t *continuation_digest, uint32_t *case_count,
    game_state *restored_result)
{
    game_state advanced;
    game_state restored;
    uint8_t source_payload[GAME_SAVE_BYTES];
    uint8_t restored_payload[GAME_SAVE_BYTES];
    uint8_t advanced_payload[GAME_SAVE_BYTES];
    uint8_t continued_payload[GAME_SAVE_BYTES];
    if (!source || source->mode != expected_mode ||
        !game_validate(source, NULL, 0u) ||
        game_save_encode(source, source_payload) != GAME_SAVE_BYTES ||
        !game_save_decode(
            &restored, source_payload, sizeof source_payload) ||
        restored.mode != expected_mode ||
        game_save_encode(
            &restored, restored_payload) != GAME_SAVE_BYTES ||
        memcmp(
            source_payload, restored_payload,
            GAME_SAVE_BYTES) != 0)
        return false;
    if (restored_result) *restored_result = restored;
    if (boundary_mask)
        *boundary_mask |= test_save_bit(
            (unsigned int)expected_mode);
    test_save_mix(payload_digest, (uint32_t)expected_mode);
    test_save_mix(
        payload_digest,
        kilixstate_crc32(source_payload, sizeof source_payload));

    advanced = *source;
    if (!test_save_drive_once(&advanced) ||
        !test_save_drive_once(&restored) ||
        game_save_encode(
            &advanced, advanced_payload) != GAME_SAVE_BYTES ||
        game_save_encode(
            &restored, continued_payload) != GAME_SAVE_BYTES ||
        memcmp(
            advanced_payload, continued_payload,
            GAME_SAVE_BYTES) != 0)
        return false;
    test_save_mix(
        continuation_digest,
        kilixstate_crc32(continued_payload, sizeof continued_payload));
    if (case_count) (*case_count)++;
    return true;
}

static bool test_prepare_save_world(
    game_state *game, int *failed_stage)
{
    fantasy_party_member *nyra;
    int lesson;
    int roster;
    int slot;
    if (failed_stage) *failed_stage = 0;
    if (!game) return false;
    game_init(game);
    test_unlock_all_gear(game);
    if (failed_stage) *failed_stage = 1;
    for (roster = FANTASY_ROSTER_NYRA;
         roster <= FANTASY_ROSTER_EDDA; ++roster)
        if (!game_roster_set_condition(
                game, roster, FANTASY_ROSTER_READY))
            return false;
    if (failed_stage) *failed_stage = 2;
    for (slot = 0; slot < FANTASY_PARTY_COUNT; ++slot) {
        if (!game_party_assign_owner(
                game, FANTASY_ROSTER_NYRA + slot, 1, slot) ||
            !game_party_assign_owner(
                game, FANTASY_ROSTER_KIVA + slot, 2, slot))
            return false;
    }
    if (failed_stage) *failed_stage = 3;
    game->party_required[1] =
        test_save_bit((unsigned int)FANTASY_ROSTER_NYRA);
    game->party_required[2] =
        test_save_bit((unsigned int)FANTASY_ROSTER_KIVA);
    if (!game_apply_form(game, FANTASY_ROSTER_MIRA, 0) ||
        !story_flag_assign(
            game, game_story_flag_find("principle.witness"), true) ||
        !game_set_world_state(
            game, FANTASY_WORLD_OVERPRINT, 0, 2, 2) ||
        !game_switch_party_group(game, 1) ||
        !game_set_world_state(
            game, FANTASY_WORLD_OVERPRINT, 1, 5, 4) ||
        !game_switch_party_group(game, 2) ||
        !game_set_world_state(
            game, FANTASY_WORLD_OVERPRINT, 2, 3, 9) ||
        !game_switch_party_group(game, 1) ||
        !game_optimize_gear(game, FANTASY_ROSTER_NYRA))
        return false;
    if (failed_stage) *failed_stage = 4;
    nyra = game_roster_member_mut(game, FANTASY_ROSTER_NYRA);
    if (!nyra || nyra->equipped_summon < 0 ||
        nyra->equipped_summon >= FANTASY_SUMMON_COUNT)
        return false;
    lesson =
        FANTASY_SUMMONS[nyra->equipped_summon].spells[0];
    if (lesson < 0 || lesson >= FANTASY_SPELL_COUNT)
        return false;
    if (failed_stage) *failed_stage = 5;
    nyra->spell_progress[lesson] = UINT8_C(37);
    nyra->learned_actions = UINT32_C(5);
    game->gil = 777;
    game->inventory[FANTASY_ITEM_POTION] = 17;
    game->inventory[FANTASY_ITEM_ETHER] = 9;
    game->quest_stage = 19;
    game->steps = UINT32_C(321);
    game->tick = UINT32_C(1234);
    game->rng = UINT32_C(0x6d2b79f5);
    game->world_flags |= GAME_WORLD_FLAG_FORMATION;
    game->event_flags |= GAME_WORLD_FLAG_FORMATION;
    game->vehicle_unlocked =
        (UINT32_C(1) << FANTASY_VEHICLE_COUNT) - UINT32_C(1);
    game->vehicle_zone[0] = 0;
    game->vehicle_x[0] = 4;
    game->vehicle_y[0] = 6;
    game->checkpoint_world = FANTASY_WORLD_OVERPRINT;
    game->checkpoint_zone = 1;
    game->checkpoint_x = 5;
    game->checkpoint_y = 4;
    if (game->encounter_region >= 0)
        game->encounter_meter =
            (uint16_t)(game->encounter_target / UINT16_C(2));
    game->atb_mode = FANTASY_ATB_ACTIVE;
    game->battle_speed = FANTASY_BATTLE_SPEED_COUNT - 1;
    game->message_speed = 4;
    game->accessibility_mode = 2;
    game->battle_settings =
        FANTASY_BATTLE_SETTING_CURSOR_MEMORY_BIT;
    if (failed_stage) *failed_stage = 6;
    if (!game_validate(game, NULL, 0u))
        return false;
    if (failed_stage) *failed_stage = 0;
    return true;
}

static bool test_save_world_domains_equal(
    const game_state *source, const game_state *restored,
    uint32_t *domain_mask)
{
    const fantasy_party_member *source_nyra;
    const fantasy_party_member *restored_nyra;
    const fantasy_party_member *source_mira;
    const fantasy_party_member *restored_mira;
    int index;
    if (!source || !restored || !domain_mask)
        return false;
    source_nyra =
        game_roster_member(source, FANTASY_ROSTER_NYRA);
    restored_nyra =
        game_roster_member(restored, FANTASY_ROSTER_NYRA);
    source_mira =
        game_roster_member(source, FANTASY_ROSTER_MIRA);
    restored_mira =
        game_roster_member(restored, FANTASY_ROSTER_MIRA);
    if (!source_nyra || !restored_nyra ||
        !source_mira || !restored_mira)
        return false;

    if (source_nyra->condition != restored_nyra->condition ||
        source_nyra->party_owner != restored_nyra->party_owner ||
        source_nyra->party_slot != restored_nyra->party_slot)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_ROSTER_STATE);

    if (memcmp(
            source->party_required, restored->party_required,
            sizeof source->party_required) != 0 ||
        memcmp(
            source->party_minimum, restored->party_minimum,
            sizeof source->party_minimum) != 0)
        return false;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (source->party[index].roster_id !=
                restored->party[index].roster_id ||
            source->party[index].row !=
                restored->party[index].row)
            return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_PARTY_FORMATIONS);

    if (source->active_party_group != 1 ||
        source->active_party_group != restored->active_party_group)
        return false;
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index)
        if (source->party[index].party_owner !=
                restored->party[index].party_owner ||
            source->party[index].party_slot !=
                restored->party[index].party_slot ||
            source->party[index].condition !=
                restored->party[index].condition)
            return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_MULTI_PARTY);

    if (source_nyra->learned_actions != UINT32_C(5) ||
        source_nyra->learned_actions !=
            restored_nyra->learned_actions)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_COMMAND_KITS);

    if (source_mira->form != 0 ||
        source_mira->form != restored_mira->form ||
        source_mira->form_ticks != restored_mira->form_ticks)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_ALTERNATE_FORMS);

    if (source->gil != 777 || source->gil != restored->gil ||
        memcmp(
            source->inventory, restored->inventory,
            sizeof source->inventory) != 0)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_INVENTORY_CURRENCY);

    if (source->gear_owned != restored->gear_owned ||
        memcmp(
            source->gear_inventory, restored->gear_inventory,
            sizeof source->gear_inventory) != 0)
        return false;
    for (index = 0;
         index < FANTASY_LOADOUT_SLOT_COUNT; ++index)
        if (member_gear_index(source_nyra, index) !=
            member_gear_index(restored_nyra, index))
            return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_EQUIPMENT);

    if (source->rng != UINT32_C(0x6d2b79f5) ||
        source->rng != restored->rng)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_RNG);

    if (source_nyra->learned_spells !=
            restored_nyra->learned_spells ||
        source_nyra->summon_learned_spells !=
            restored_nyra->summon_learned_spells ||
        memcmp(
            source_nyra->spell_progress,
            restored_nyra->spell_progress,
            sizeof source_nyra->spell_progress) != 0)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_MAGIC_LEARNING);

    if (source_nyra->equipped_summon !=
            restored_nyra->equipped_summon ||
        source_nyra->bonus_hp != restored_nyra->bonus_hp ||
        source_nyra->bonus_mp != restored_nyra->bonus_mp ||
        source_nyra->bonus_attack !=
            restored_nyra->bonus_attack ||
        source_nyra->bonus_magic !=
            restored_nyra->bonus_magic ||
        source_nyra->bonus_speed !=
            restored_nyra->bonus_speed)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_SUMMON_STATE);

    if (source->world_state != FANTASY_WORLD_OVERPRINT ||
        source->world_state != restored->world_state)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_WORLD_VARIANTS);

    if (source->vehicle_unlocked != restored->vehicle_unlocked ||
        memcmp(
            source->vehicle_zone, restored->vehicle_zone,
            sizeof source->vehicle_zone) != 0 ||
        memcmp(
            source->vehicle_x, restored->vehicle_x,
            sizeof source->vehicle_x) != 0 ||
        memcmp(
            source->vehicle_y, restored->vehicle_y,
            sizeof source->vehicle_y) != 0)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_VEHICLES);

    if (source->party_position_mask !=
            restored->party_position_mask ||
        memcmp(
            source->party_zone, restored->party_zone,
            sizeof source->party_zone) != 0 ||
        memcmp(
            source->party_x, restored->party_x,
            sizeof source->party_x) != 0 ||
        memcmp(
            source->party_y, restored->party_y,
            sizeof source->party_y) != 0 ||
        memcmp(
            source->party_vehicle, restored->party_vehicle,
            sizeof source->party_vehicle) != 0)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_PARTY_LOCATIONS);

    if (source->encounter_region != restored->encounter_region ||
        source->encounter_meter != restored->encounter_meter ||
        source->encounter_target != restored->encounter_target)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_ENCOUNTER_CADENCE);

    if (source->world_flags != restored->world_flags ||
        source->event_flags != restored->event_flags ||
        memcmp(
            source->extended_flags, restored->extended_flags,
            sizeof source->extended_flags) != 0 ||
        !game_story_flag(source, "principle.witness"))
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_STORY_FLAGS);

    if (source->checkpoint_world != restored->checkpoint_world ||
        source->checkpoint_zone != restored->checkpoint_zone ||
        source->checkpoint_x != restored->checkpoint_x ||
        source->checkpoint_y != restored->checkpoint_y)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_CHECKPOINT_WORLD);

    if (source->atb_mode != restored->atb_mode ||
        source->battle_speed != restored->battle_speed ||
        source->message_speed != restored->message_speed ||
        source->accessibility_mode != restored->accessibility_mode ||
        source->battle_settings != restored->battle_settings)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_SETTINGS);
    return true;
}

static bool test_save_action_equal(
    const fantasy_battle_action *source,
    const fantasy_battle_action *restored)
{
    return source && restored &&
           source->active == restored->active &&
           source->side == restored->side &&
           source->actor == restored->actor &&
           source->command == restored->command &&
           source->target_enemy == restored->target_enemy &&
           source->target_party == restored->target_party &&
           source->target_enemy_id ==
               restored->target_enemy_id &&
           source->target_party_id ==
               restored->target_party_id &&
           source->spell == restored->spell &&
           source->summon == restored->summon &&
           source->unique_command ==
               restored->unique_command &&
           source->command_input == restored->command_input &&
           source->phase == restored->phase &&
           source->phase_ticks == restored->phase_ticks;
}

static bool test_save_battle_domains_equal(
    const game_state *source, const game_state *restored,
    uint32_t *domain_mask)
{
    int index;
    if (!source || !restored || !domain_mask ||
        source->mode != GAME_MODE_ENCOUNTER ||
        restored->mode != GAME_MODE_ENCOUNTER)
        return false;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        if (source->party_atb[index].gauge !=
                restored->party_atb[index].gauge ||
            source->party_atb[index].phase !=
                restored->party_atb[index].phase ||
            source->party_atb[index].phase_ticks !=
                restored->party_atb[index].phase_ticks ||
            source->ready_queue[index] !=
                restored->ready_queue[index])
            return false;
    }
    for (index = 0; index < FANTASY_ENEMY_COUNT; ++index)
        if (source->enemy_atb[index].gauge !=
                restored->enemy_atb[index].gauge ||
            source->enemy_atb[index].phase !=
                restored->enemy_atb[index].phase ||
            source->enemy_atb[index].phase_ticks !=
                restored->enemy_atb[index].phase_ticks)
            return false;
    if (source->ready_count != restored->ready_count ||
        source->atb_tick != restored->atb_tick ||
        source->atb_context != restored->atb_context)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_ATB_GAUGES);

    if (!source->battle_action.active ||
        !test_save_action_equal(
            &source->battle_action, &restored->battle_action))
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_ACTION_QUEUE);

    if (source->encounter_id != restored->encounter_id ||
        source->enemy_count != restored->enemy_count ||
        source->boss_phase != restored->boss_phase ||
        source->formation != restored->formation ||
        source->objective != restored->objective ||
        source->objective_value != restored->objective_value ||
        source->objective_target != restored->objective_target ||
        source->objective_progress !=
            restored->objective_progress ||
        source->escape_allowed != restored->escape_allowed ||
        source->battle_flags != restored->battle_flags ||
        source->battle_terrain != restored->battle_terrain)
        return false;
    for (index = 0; index < source->enemy_count; ++index)
        if (source->enemies[index].actor_id !=
                restored->enemies[index].actor_id ||
            source->enemies[index].kind !=
                restored->enemies[index].kind ||
            source->enemies[index].phase !=
                restored->enemies[index].phase ||
            source->enemies[index].hp !=
                restored->enemies[index].hp)
            return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_BATTLE_SCRIPT);
    return true;
}

static bool test_save_event_domains_equal(
    const game_state *event_source,
    const game_state *event_restored,
    const game_state *cinematic_source,
    const game_state *cinematic_restored,
    const game_state *shop_source,
    const game_state *shop_restored,
    const game_state *encounter_source,
    const game_state *encounter_restored,
    uint32_t *domain_mask)
{
    int index;
    if (!event_source || !event_restored ||
        !cinematic_source || !cinematic_restored ||
        !shop_source || !shop_restored ||
        !encounter_source || !encounter_restored ||
        !domain_mask)
        return false;
    if (event_source->event_script < 0 ||
        event_source->event_script !=
            event_restored->event_script ||
        event_source->event_pc != event_restored->event_pc ||
        event_source->event_wait != event_restored->event_wait ||
        event_source->event_choice !=
            event_restored->event_choice ||
        event_source->event_audio_cue !=
            event_restored->event_audio_cue ||
        event_source->event_applied_mask !=
            event_restored->event_applied_mask)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_EVENT_CONTINUATIONS);

    if (cinematic_source->mode != GAME_MODE_CINEMATIC ||
        cinematic_source->cinematic_return_mode !=
            GAME_MODE_EVENT ||
        cinematic_source->event_script < 0 ||
        cinematic_source->event_script !=
            cinematic_restored->event_script ||
        cinematic_source->event_pc !=
            cinematic_restored->event_pc ||
        cinematic_source->cinematic_id !=
            cinematic_restored->cinematic_id ||
        shop_source->mode != GAME_MODE_SHOP ||
        shop_source->event_script < 0 ||
        shop_source->event_script !=
            shop_restored->event_script ||
        shop_source->event_pc !=
            shop_restored->event_pc ||
        shop_source->shop_id != shop_restored->shop_id ||
        encounter_source->mode != GAME_MODE_ENCOUNTER ||
        encounter_source->event_script < 0 ||
        encounter_source->event_script !=
            encounter_restored->event_script ||
        encounter_source->event_pc !=
            encounter_restored->event_pc)
        return false;
    *domain_mask |=
        test_save_bit(TEST_SAVE_DOMAIN_PENDING_TRANSITIONS);

    for (index = 0;
         index < FANTASY_EVENT_ACTOR_COUNT; ++index)
        if (event_source->event_actors[index].x !=
                event_restored->event_actors[index].x ||
            event_source->event_actors[index].y !=
                event_restored->event_actors[index].y ||
            event_source->event_actors[index].pose !=
                event_restored->event_actors[index].pose ||
            event_source->event_actors[index].visible !=
                event_restored->event_actors[index].visible)
            return false;
    if (event_source->event_actors[0].visible == 0)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_EVENT_ACTORS);

    if (event_source->event_camera_x == 0 ||
        event_source->event_camera_x !=
            event_restored->event_camera_x ||
        event_source->event_camera_y !=
            event_restored->event_camera_y)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_EVENT_CAMERA);

    if (event_source->event_variables[3] != 1234 ||
        memcmp(
            event_source->event_variables,
            event_restored->event_variables,
            sizeof event_source->event_variables) != 0)
        return false;
    *domain_mask |= test_save_bit(TEST_SAVE_DOMAIN_EVENT_VARIABLES);
    return true;
}

static bool test_prepare_save_event(
    game_state *game, const char *event_id)
{
    int event_index = test_event_index_by_id(event_id);
    const fantasy_event_data *event;
    int world;
    if (!game || event_index < 0) return false;
    event = &FANTASY_EVENTS[event_index];
    game_init(game);
    if (strcmp(event_id, "event.relay-conclave") == 0) {
        game->world_flags |= GAME_WORLD_FLAG_FORMATION;
        game->event_flags |= GAME_WORLD_FLAG_FORMATION;
    }
    for (world = FANTASY_WORLD_CROWNED;
         world < FANTASY_WORLD_STATE_COUNT; ++world)
        if ((event->world_mask &
             test_save_bit((unsigned int)world)) != 0u)
            break;
    if (world >= FANTASY_WORLD_STATE_COUNT ||
        !game_set_world_state(
            game, (fantasy_world_state)world,
            event->zone, event->x, event->y))
        return false;
    return start_event_script(game, event_index) !=
               GAME_EVENT_ERROR &&
           game->event_script == event_index &&
           game_validate(game, NULL, 0u);
}

bool game_save_boundary_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state world;
    game_state world_restored;
    game_state battle;
    game_state battle_restored;
    game_state phase;
    game_state cancelled;
    game_state dialogue;
    game_state dialogue_restored;
    game_state choice;
    game_state shop;
    game_state menu;
    game_state cinematic;
    game_state cinematic_restored;
    game_state chronicle;
    game_state formation;
    game_state event_shop;
    game_state event_shop_restored;
    game_state event_shop_continued;
    game_state event_shop_restored_continued;
    game_state event;
    game_state event_restored;
    game_state event_encounter;
    game_state event_encounter_restored;
    game_state ledger;
    uint8_t world_payload[GAME_SAVE_BYTES];
    uint8_t battle_payload[GAME_SAVE_BYTES];
    uint8_t event_payload[GAME_SAVE_BYTES];
    uint8_t event_shop_source_payload[GAME_SAVE_BYTES];
    uint8_t event_shop_restored_payload[GAME_SAVE_BYTES];
    uint8_t report[64] = {0};
    size_t report_offset = 0u;
    uint32_t boundary_mask = 0u;
    uint32_t phase_mask = 0u;
    uint32_t domain_mask = 0u;
    uint32_t event_resume_mask = 0u;
    uint32_t payload_digest = UINT32_C(2166136261);
    uint32_t continuation_digest = UINT32_C(2166136261);
    uint32_t case_count = 0u;
    int enemy;
    int fixture_stage = 0;
    int guard;

    if (!test_prepare_save_world(&world, &fixture_stage)) {
        if (error && error_size > 0u)
            (void)snprintf(
                error, error_size,
                "world save fixture failed at stage %d",
                fixture_stage);
        return false;
    }
    if (!test_save_round_trip_boundary(
            &world, GAME_MODE_WORLD, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, &world_restored))
        return fail_test(
            error, error_size,
            "world save round trip diverged");
    if (!test_save_world_domains_equal(
            &world, &world_restored, &domain_mask))
        return fail_test(
            error, error_size,
            "world save domains diverged");
    if (game_save_encode(
            &world, world_payload) != GAME_SAVE_BYTES)
        return fail_test(
            error, error_size,
            "world save payload did not encode");

    battle = world;
    if (game_begin_encounter_id(
            &battle, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "encounter save boundary could not start");
    for (enemy = 0; enemy < battle.enemy_count; ++enemy)
        set_status(
            &battle.enemies[enemy].statuses,
            battle.enemies[enemy].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    if (!test_ready_party_actor(&battle, 0) ||
        !test_ready_party_actor(&battle, 1) ||
        battle.ready_count != 2 ||
        game_battle_command(
            &battle, FANTASY_COMMAND_DEFEND) !=
            GAME_EVENT_DEFEND ||
        battle.battle_action.phase != FANTASY_ACTION_SELECTED ||
        !test_save_round_trip_boundary(
            &battle, GAME_MODE_ENCOUNTER, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, &battle_restored) ||
        !test_save_battle_domains_equal(
            &battle, &battle_restored, &domain_mask) ||
        game_save_encode(
            &battle, battle_payload) != GAME_SAVE_BYTES)
        return fail_test(
            error, error_size, "encounter save boundary diverged");
    phase_mask |= test_save_bit(FANTASY_ACTION_SELECTED);

    phase = battle;
    game_update(&phase);
    if (phase.battle_action.phase != FANTASY_ACTION_PREPARING ||
        !test_save_round_trip_boundary(
            &phase, GAME_MODE_ENCOUNTER, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "preparing action save boundary diverged");
    phase_mask |= test_save_bit(FANTASY_ACTION_PREPARING);
    while (phase.battle_action.phase ==
           FANTASY_ACTION_PREPARING)
        game_update(&phase);
    if (phase.battle_action.phase != FANTASY_ACTION_EXECUTING ||
        !test_save_round_trip_boundary(
            &phase, GAME_MODE_ENCOUNTER, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "executing action save boundary diverged");
    phase_mask |= test_save_bit(FANTASY_ACTION_EXECUTING);
    while (phase.battle_action.phase ==
           FANTASY_ACTION_EXECUTING)
        game_update(&phase);
    if (phase.battle_action.phase != FANTASY_ACTION_RESOLVING ||
        !test_save_round_trip_boundary(
            &phase, GAME_MODE_ENCOUNTER, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "resolving action save boundary diverged");
    phase_mask |= test_save_bit(FANTASY_ACTION_RESOLVING);
    game_update(&phase);
    if (phase.battle_action.phase != FANTASY_ACTION_RECOVERING ||
        !test_save_round_trip_boundary(
            &phase, GAME_MODE_ENCOUNTER, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "recovering action save boundary diverged");
    phase_mask |= test_save_bit(FANTASY_ACTION_RECOVERING);
    while (phase.battle_action.active)
        game_update(&phase);
    if (phase.battle_action.phase != FANTASY_ACTION_COMPLETE ||
        !test_save_round_trip_boundary(
            &phase, GAME_MODE_ENCOUNTER, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "complete action save boundary diverged");
    phase_mask |= test_save_bit(FANTASY_ACTION_COMPLETE);

    cancelled = world;
    if (game_begin_encounter_id(
            &cancelled, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "cancelled action save boundary could not start");
    for (enemy = 0; enemy < cancelled.enemy_count; ++enemy)
        set_status(
            &cancelled.enemies[enemy].statuses,
            cancelled.enemies[enemy].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    if (!test_ready_party_actor(&cancelled, 0) ||
        game_battle_command(
            &cancelled, FANTASY_COMMAND_DEFEND) !=
            GAME_EVENT_DEFEND)
        return fail_test(
            error, error_size,
            "cancelled action save boundary did not queue");
    game_update(&cancelled);
    apply_hp_change(
        &cancelled, test_party_actor(&cancelled, 0),
        -cancelled.party[0].hp);
    game_update(&cancelled);
    if (cancelled.battle_action.phase !=
            FANTASY_ACTION_CANCELLED ||
        !test_save_round_trip_boundary(
            &cancelled, GAME_MODE_ENCOUNTER, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "cancelled action save boundary diverged");
    phase_mask |= test_save_bit(FANTASY_ACTION_CANCELLED);

    if (!test_prepare_save_event(
            &dialogue, "event.blank-ink-disclosure") ||
        dialogue.mode != GAME_MODE_DIALOGUE ||
        !test_save_round_trip_boundary(
            &dialogue, GAME_MODE_DIALOGUE, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, &dialogue_restored))
        return fail_test(
            error, error_size,
            "event dialogue save boundary diverged");
    event_resume_mask |= test_save_bit(TEST_SAVE_EVENT_DIALOGUE);

    choice = dialogue;
    if (game_action(&choice) == GAME_EVENT_ERROR ||
        choice.mode != GAME_MODE_CHOICE ||
        !test_save_round_trip_boundary(
            &choice, GAME_MODE_CHOICE, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "event choice save boundary diverged");
    event_resume_mask |= test_save_bit(TEST_SAVE_EVENT_CHOICE);

    game_init(&shop);
    if (use_service(&shop, 0) != GAME_EVENT_CONFIRM ||
        shop.mode != GAME_MODE_SHOP ||
        !test_save_round_trip_boundary(
            &shop, GAME_MODE_SHOP, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size, "shop save boundary diverged");

    game_init(&menu);
    if (game_menu_action(&menu, 0) != GAME_EVENT_MENU ||
        !test_save_round_trip_boundary(
            &menu, GAME_MODE_MENU, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "equipment menu save boundary diverged");

    if (!test_prepare_save_event(
            &event, "event.overprint-awakening") ||
        event.mode != GAME_MODE_EVENT ||
        event.event_wait != 16)
        return fail_test(
            error, error_size,
            "authored event save boundary could not start");
    event.event_variables[3] = 1234;
    if (!test_save_round_trip_boundary(
            &event, GAME_MODE_EVENT, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, &event_restored) ||
        game_save_encode(
            &event, event_payload) != GAME_SAVE_BYTES)
        return fail_test(
            error, error_size,
            "authored event save boundary diverged");
    event_resume_mask |= test_save_bit(TEST_SAVE_EVENT_WAIT);

    cinematic = event;
    for (guard = 0;
         cinematic.mode != GAME_MODE_CINEMATIC &&
         guard < 64; ++guard) {
        if (cinematic.mode == GAME_MODE_EVENT &&
            cinematic.event_wait > 0)
            game_update(&cinematic);
        else if (cinematic.mode == GAME_MODE_EVENT ||
                 cinematic.mode == GAME_MODE_DIALOGUE)
            (void)game_action(&cinematic);
        else
            break;
    }
    if (cinematic.mode != GAME_MODE_CINEMATIC ||
        cinematic.cinematic_return_mode != GAME_MODE_EVENT ||
        !test_save_round_trip_boundary(
            &cinematic, GAME_MODE_CINEMATIC, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, &cinematic_restored))
        return fail_test(
            error, error_size,
            "event cinematic save boundary diverged");
    event_resume_mask |=
        test_save_bit(TEST_SAVE_EVENT_CINEMATIC);

    game_init(&chronicle);
    chronicle.world_flags |= UINT32_C(4096);
    if (game_begin_cinematic_id(
            &chronicle, "cin.crown-unbound") !=
            GAME_EVENT_CINEMATIC_START ||
        game_back(&chronicle) !=
            GAME_EVENT_CINEMATIC_COMPLETE ||
        game_open_chronicle(&chronicle) != GAME_EVENT_MENU ||
        !test_save_round_trip_boundary(
            &chronicle, GAME_MODE_CHRONICLE, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "Chronicle save boundary diverged");

    if (!test_prepare_save_event(
            &formation, "event.relay-conclave") ||
        formation.mode != GAME_MODE_FORMATION)
        return fail_test(
            error, error_size,
            "event formation save boundary could not start");
    if (!test_save_round_trip_boundary(
            &formation, GAME_MODE_FORMATION, &boundary_mask,
            &payload_digest, &continuation_digest,
            &case_count, NULL))
        return fail_test(
            error, error_size,
            "event formation save boundary diverged");
    event_resume_mask |=
        test_save_bit(TEST_SAVE_EVENT_FORMATION);

    if (!test_prepare_save_event(
            &event_shop, "event.census-of-rain") ||
        event_shop.mode != GAME_MODE_DIALOGUE ||
        game_action(&event_shop) == GAME_EVENT_ERROR ||
        event_shop.mode != GAME_MODE_DIALOGUE ||
        game_action(&event_shop) == GAME_EVENT_ERROR ||
        event_shop.mode != GAME_MODE_SHOP ||
        event_shop.shop_id != 2 ||
        !test_save_round_trip_boundary(
            &event_shop, GAME_MODE_SHOP,
            &boundary_mask, &payload_digest,
            &continuation_digest, &case_count,
            &event_shop_restored))
        return fail_test(
            error, error_size,
            "event shop-service save boundary diverged");
    event_shop_continued = event_shop;
    event_shop_restored_continued = event_shop_restored;
    if (game_back(&event_shop_continued) == GAME_EVENT_ERROR ||
        game_back(&event_shop_restored_continued) == GAME_EVENT_ERROR ||
        event_shop_continued.event_script >= 0 ||
        event_shop_restored_continued.event_script >= 0 ||
        event_shop_continued.mode != GAME_MODE_WORLD ||
        event_shop_restored_continued.mode != GAME_MODE_WORLD ||
        game_save_encode(
            &event_shop_continued,
            event_shop_source_payload) !=
            GAME_SAVE_BYTES ||
        game_save_encode(
            &event_shop_restored_continued,
            event_shop_restored_payload) !=
            GAME_SAVE_BYTES ||
        memcmp(
            event_shop_source_payload,
            event_shop_restored_payload,
            GAME_SAVE_BYTES) != 0)
        return fail_test(
            error, error_size,
            "event shop service did not resume exactly after close");
    event_resume_mask |=
        test_save_bit(TEST_SAVE_EVENT_SHOP);

    if (!test_prepare_save_event(
            &event_encounter, "event.crowned-wyrm") ||
        event_encounter.mode != GAME_MODE_DIALOGUE ||
        game_action(&event_encounter) != GAME_EVENT_ENCOUNTER ||
        event_encounter.mode != GAME_MODE_ENCOUNTER ||
        !test_save_round_trip_boundary(
            &event_encounter, GAME_MODE_ENCOUNTER,
            &boundary_mask, &payload_digest,
            &continuation_digest, &case_count,
            &event_encounter_restored))
        return fail_test(
            error, error_size,
            "event encounter save boundary diverged");
    event_resume_mask |=
        test_save_bit(TEST_SAVE_EVENT_ENCOUNTER);

    game_init(&ledger);
    if (!game_protected_record_grant(
            &ledger, FANTASY_PROTECTED_KEY_GOOD, 0) ||
        game_open_protected_ledger(&ledger) != GAME_EVENT_MENU ||
        !test_save_round_trip_boundary(
            &ledger, GAME_MODE_PROTECTED_LEDGER,
            &boundary_mask, &payload_digest,
            &continuation_digest, &case_count, NULL))
        return fail_test(
            error, error_size,
            "protected ledger save boundary diverged");

    if (!test_save_event_domains_equal(
            &event, &event_restored,
            &cinematic, &cinematic_restored,
            &event_shop, &event_shop_restored,
            &event_encounter, &event_encounter_restored,
            &domain_mask))
        return fail_test(
            error, error_size,
            "event continuation save domains diverged");

    if (boundary_mask !=
            (test_save_bit(TEST_SAVE_BOUNDARY_COUNT) -
             UINT32_C(1)) ||
        phase_mask !=
            (test_save_bit(TEST_SAVE_ACTION_PHASE_COUNT) -
             UINT32_C(1)) ||
        domain_mask !=
            (test_save_bit(TEST_SAVE_DOMAIN_COUNT) -
             UINT32_C(1)) ||
        event_resume_mask !=
            (test_save_bit(TEST_SAVE_EVENT_RESUME_COUNT) -
             UINT32_C(1)) ||
        case_count != TEST_SAVE_ROUND_TRIP_COUNT)
        return fail_test(
            error, error_size,
            "save boundary coverage is incomplete");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x53415645));
    test_special_report_field(report, &report_offset, boundary_mask);
    test_special_report_field(report, &report_offset, phase_mask);
    test_special_report_field(report, &report_offset, domain_mask);
    test_special_report_field(
        report, &report_offset, event_resume_mask);
    test_special_report_field(
        report, &report_offset, TEST_SAVE_BOUNDARY_COUNT);
    test_special_report_field(
        report, &report_offset, TEST_SAVE_ACTION_PHASE_COUNT);
    test_special_report_field(
        report, &report_offset, TEST_SAVE_DOMAIN_COUNT);
    test_special_report_field(report, &report_offset, case_count);
    test_special_report_field(
        report, &report_offset, payload_digest);
    test_special_report_field(
        report, &report_offset, continuation_digest);
    test_special_report_field(
        report, &report_offset,
        kilixstate_crc32(world_payload, sizeof world_payload));
    test_special_report_field(
        report, &report_offset,
        kilixstate_crc32(battle_payload, sizeof battle_payload));
    test_special_report_field(
        report, &report_offset,
        kilixstate_crc32(event_payload, sizeof event_payload));
    test_special_report_field(
        report, &report_offset, GAME_SAVE_VERSION);
    test_special_report_field(
        report, &report_offset, GAME_V11_FIELDS_BYTES);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "save boundary report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

enum {
    TEST_EVENT_BOUNDARY_PARTY_SWITCH = 0,
    TEST_EVENT_BOUNDARY_MAP_TRANSITION = 1,
    TEST_EVENT_BOUNDARY_MANUAL_SAVE_LOAD = 2,
    TEST_EVENT_BOUNDARY_LAST_COMMIT_RECOVERY = 3,
    TEST_EVENT_BOUNDARY_TRANSITION_CONTINUATION = 4,
    TEST_EVENT_BOUNDARY_SHOP_SERVICE = 5,
    TEST_EVENT_BOUNDARY_QUIT_RESTART = 6,
    TEST_EVENT_BOUNDARY_COUNT = 7
};

static bool test_event_boundary_store_init(
    kilixstate_store *store, const char *base_directory)
{
    kilixstate_options options;
    if (!store || !base_directory || base_directory[0] != '/')
        return false;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "event-boundary.save";
    options.max_payload = GAME_SAVE_BYTES;
    options.base_directory = base_directory;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

static bool test_event_boundary_payload(
    const game_state *game,
    uint8_t payload[GAME_SAVE_BYTES],
    uint32_t *crc)
{
    if (!game || !payload ||
        game_save_encode(game, payload) != GAME_SAVE_BYTES)
        return false;
    if (crc)
        *crc = kilixstate_crc32(payload, GAME_SAVE_BYTES);
    return true;
}

bool game_event_boundary_selftest(
    const char *base_directory, uint32_t *hash,
    char *error, size_t error_size)
{
    game_state transition;
    game_state transition_recovered;
    game_state transition_continued;
    game_state transition_recovered_continued;
    game_state shop;
    game_state shop_recovered;
    game_state shop_continued;
    game_state shop_recovered_continued;
    kilixstate_store store;
    const fantasy_event_data *event;
    const char *failure = NULL;
    uint8_t committed_payload[GAME_SAVE_BYTES];
    uint8_t loaded_payload[GAME_SAVE_BYTES];
    uint8_t continued_payload[GAME_SAVE_BYTES];
    uint8_t recovered_continued_payload[GAME_SAVE_BYTES];
    uint8_t report[64] = {0};
    uint32_t save_boundary_hash = 0u;
    uint32_t boundary_mask = 0u;
    uint32_t transition_crc = 0u;
    uint32_t transition_continued_crc = 0u;
    uint32_t shop_crc = 0u;
    uint32_t shop_continued_crc = 0u;
    size_t report_offset = 0u;
    kilixstate_result result;
    bool store_ready = false;
    int transition_event;
    int shop_event;

    (void)memset(&store, 0, sizeof store);
    if (!base_directory || base_directory[0] != '/')
        return fail_test(
            error, error_size,
            "event boundary store needs an absolute test directory");
    if (!game_save_boundary_selftest(
            &save_boundary_hash, error, error_size))
        return false;
    if (!test_prepare_save_world(&transition, NULL)) {
        failure = "event transition fixture setup failed";
        goto cleanup;
    }
    transition_event =
        test_event_index_by_id("event.rootward-consent");
    if (transition_event < 0) {
        failure = "event transition fixture is absent";
        goto cleanup;
    }
    event = &FANTASY_EVENTS[transition_event];
    if (!game_set_world_state(
            &transition, FANTASY_WORLD_OVERPRINT,
            event->zone, event->x, event->y) ||
        start_event_script(
            &transition, transition_event) == GAME_EVENT_ERROR ||
        transition.mode != GAME_MODE_DIALOGUE ||
        transition.event_script != transition_event ||
        transition.event_pc != 3 ||
        transition.active_party_group != 0 ||
        transition.zone != 11 ||
        transition.player_x != 8 ||
        transition.player_y != 4 ||
        !game_validate(&transition, NULL, 0u)) {
        failure = "party-switch and map-transition boundary did not suspend";
        goto cleanup;
    }
    boundary_mask |=
        test_save_bit(TEST_EVENT_BOUNDARY_PARTY_SWITCH) |
        test_save_bit(TEST_EVENT_BOUNDARY_MAP_TRANSITION);

    if (!test_event_boundary_store_init(
            &store, base_directory)) {
        failure = "event boundary store initialization failed";
        goto cleanup;
    }
    store_ready = true;
    result = kilixstate_remove(&store);
    if (result != KILIXSTATE_OK &&
        result != KILIXSTATE_NOT_FOUND) {
        failure = "event boundary stale state could not be cleared";
        goto cleanup;
    }
    if (game_save_store(&store, &transition) != KILIXSTATE_OK ||
        !test_event_boundary_payload(
            &transition, committed_payload,
            &transition_crc)) {
        failure = "manual event boundary save failed";
        goto cleanup;
    }
    game_init(&transition_recovered);
    if (game_load_store(
            &store, &transition_recovered) != KILIXSTATE_OK ||
        !test_event_boundary_payload(
            &transition_recovered, loaded_payload, NULL) ||
        memcmp(
            committed_payload, loaded_payload,
            GAME_SAVE_BYTES) != 0) {
        failure = "manual event boundary load diverged";
        goto cleanup;
    }
    boundary_mask |=
        test_save_bit(TEST_EVENT_BOUNDARY_MANUAL_SAVE_LOAD);

    transition_continued = transition;
    if (game_action(&transition_continued) !=
            GAME_EVENT_ENCOUNTER ||
        transition_continued.mode != GAME_MODE_ENCOUNTER) {
        failure = "event transition fixture could not advance";
        goto cleanup;
    }
    kilixstate_store_close(&store);
    store_ready = false;
    if (!test_event_boundary_store_init(
            &store, base_directory)) {
        failure = "event boundary recovery store could not reopen";
        goto cleanup;
    }
    store_ready = true;
    game_init(&transition_recovered);
    if (game_load_store(
            &store, &transition_recovered) != KILIXSTATE_OK ||
        !test_event_boundary_payload(
            &transition_recovered, loaded_payload, NULL) ||
        memcmp(
            committed_payload, loaded_payload,
            GAME_SAVE_BYTES) != 0) {
        failure = "last committed event boundary was not recovered";
        goto cleanup;
    }
    boundary_mask |=
        test_save_bit(TEST_EVENT_BOUNDARY_LAST_COMMIT_RECOVERY);

    transition_recovered_continued = transition_recovered;
    if (game_action(&transition_recovered_continued) !=
            GAME_EVENT_ENCOUNTER ||
        transition_recovered_continued.mode !=
            GAME_MODE_ENCOUNTER ||
        !test_event_boundary_payload(
            &transition_continued, continued_payload,
            &transition_continued_crc) ||
        !test_event_boundary_payload(
            &transition_recovered_continued,
            recovered_continued_payload, NULL) ||
        memcmp(
            continued_payload,
            recovered_continued_payload,
            GAME_SAVE_BYTES) != 0) {
        failure = "recovered transition did not continue in lockstep";
        goto cleanup;
    }
    boundary_mask |=
        test_save_bit(TEST_EVENT_BOUNDARY_TRANSITION_CONTINUATION);

    if (!test_prepare_save_event(
            &shop, "event.census-of-rain") ||
        shop.mode != GAME_MODE_DIALOGUE ||
        game_action(&shop) == GAME_EVENT_ERROR ||
        shop.mode != GAME_MODE_DIALOGUE ||
        game_action(&shop) == GAME_EVENT_ERROR ||
        shop.mode != GAME_MODE_SHOP ||
        shop.shop_id != 2 ||
        !game_validate(&shop, NULL, 0u)) {
        failure = "authored event shop boundary did not suspend";
        goto cleanup;
    }
    shop_event = shop.event_script;
    shop.quit = true;
    if (game_save_store(&store, &shop) != KILIXSTATE_OK ||
        !test_event_boundary_payload(
            &shop, committed_payload, &shop_crc)) {
        failure = "event quit boundary could not commit";
        goto cleanup;
    }
    kilixstate_store_close(&store);
    store_ready = false;
    if (!test_event_boundary_store_init(
            &store, base_directory)) {
        failure = "event quit boundary store could not reopen";
        goto cleanup;
    }
    store_ready = true;
    game_init(&shop_recovered);
    if (game_load_store(
            &store, &shop_recovered) != KILIXSTATE_OK ||
        shop_recovered.quit ||
        shop_recovered.mode != GAME_MODE_SHOP ||
        shop_recovered.event_script != shop_event ||
        shop_recovered.event_pc != shop.event_pc ||
        shop_recovered.shop_id != shop.shop_id ||
        !test_event_boundary_payload(
            &shop_recovered, loaded_payload, NULL) ||
        memcmp(
            committed_payload, loaded_payload,
            GAME_SAVE_BYTES) != 0) {
        failure = "event quit boundary did not restart exactly";
        goto cleanup;
    }
    boundary_mask |=
        test_save_bit(TEST_EVENT_BOUNDARY_SHOP_SERVICE) |
        test_save_bit(TEST_EVENT_BOUNDARY_QUIT_RESTART);

    shop_continued = shop;
    shop_continued.quit = false;
    shop_recovered_continued = shop_recovered;
    if (game_back(&shop_continued) == GAME_EVENT_ERROR ||
        game_back(&shop_recovered_continued) == GAME_EVENT_ERROR ||
        shop_continued.event_script >= 0 ||
        shop_recovered_continued.event_script >= 0 ||
        shop_continued.mode != GAME_MODE_WORLD ||
        shop_recovered_continued.mode != GAME_MODE_WORLD ||
        !test_event_boundary_payload(
            &shop_continued, continued_payload,
            &shop_continued_crc) ||
        !test_event_boundary_payload(
            &shop_recovered_continued,
            recovered_continued_payload, NULL) ||
        memcmp(
            continued_payload,
            recovered_continued_payload,
            GAME_SAVE_BYTES) != 0) {
        failure = "restarted event shop did not resume exactly";
        goto cleanup;
    }

cleanup:
    if (store_ready) {
        result = kilixstate_remove(&store);
        if (!failure && result != KILIXSTATE_OK)
            failure = "event boundary test state could not be removed";
        kilixstate_store_close(&store);
    }
    if (failure)
        return fail_test(error, error_size, failure);
    if (boundary_mask !=
        test_save_bit(TEST_EVENT_BOUNDARY_COUNT) -
            UINT32_C(1))
        return fail_test(
            error, error_size,
            "event boundary coverage is incomplete");

    test_special_report_field(
        report, &report_offset, UINT32_C(0x45564231));
    test_special_report_field(
        report, &report_offset, boundary_mask);
    test_special_report_field(
        report, &report_offset, TEST_EVENT_BOUNDARY_COUNT);
    test_special_report_field(
        report, &report_offset, save_boundary_hash);
    test_special_report_field(
        report, &report_offset, (uint32_t)transition_event);
    test_special_report_field(
        report, &report_offset, (uint32_t)transition.event_pc);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)transition.world_state << 24u |
        (uint32_t)transition.zone << 16u |
        (uint32_t)transition.player_x << 8u |
        (uint32_t)transition.player_y);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)transition.active_party_group);
    test_special_report_field(
        report, &report_offset, transition_crc);
    test_special_report_field(
        report, &report_offset, transition_continued_crc);
    test_special_report_field(
        report, &report_offset, (uint32_t)shop_event);
    test_special_report_field(
        report, &report_offset, (uint32_t)shop.event_pc);
    test_special_report_field(
        report, &report_offset,
        (uint32_t)shop.mode << 16u |
        (uint32_t)shop.shop_id);
    test_special_report_field(
        report, &report_offset, shop_crc);
    test_special_report_field(
        report, &report_offset, shop_continued_crc);
    test_special_report_field(
        report, &report_offset, GAME_SAVE_VERSION);
    if (report_offset != sizeof report)
        return fail_test(
            error, error_size,
            "event boundary report length drifted");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

static bool telemetry_test_command(
    game_state *game, int actor, fantasy_command command)
{
    game_event result;
    if (!test_ready_party_actor(game, actor)) return false;
    if (command == FANTASY_COMMAND_SKILL)
        game->selected_spell = FANTASY_SPELL_FIRE;
    if (command == FANTASY_COMMAND_UNIQUE)
        game->selected_unique = 0;
    result = game_battle_command(game, command);
    return result != GAME_EVENT_NONE &&
           result != GAME_EVENT_ERROR &&
           test_finish_battle_action(game, 64);
}

bool game_telemetry_selftest(game_state *game, char *error,
                             size_t error_size)
{
    static const char *const opening_events[] = {
        "event.ione-call",
        "event.reed-skiff-loan",
        "event.sen-ice-lesson",
        "event.pell-rootglass-warning",
        "event.rue-storm-notation",
        "event.glass-mural",
        "event.rootglass-sentinel",
        "event.oru-wyrm-sigils",
        "event.verse-resonance"
    };
    fantasy_party_member *nyra;
    fantasy_resolution resolution = {0};
    int lesson_spell;
    int index;
    int attempts;
    if (!game)
        return fail_test(error, error_size,
                         "telemetry fixture state is absent");
    game_init(game);
    game->gil = 600;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        game->party[index].xp = 240;
        if (!level_member(&game->party[index]) ||
            game->party[index].level != 5)
            return fail_test(
                error, error_size,
                "telemetry fixture could not establish active levels");
    }
    game->party[FANTASY_JOB_KNIGHT].xp =
        game->party[FANTASY_JOB_KNIGHT].level *
        FANTASY_XP_FACTOR - 1;
    if (!game_roster_set_condition(
            game, FANTASY_ROSTER_NYRA, FANTASY_ROSTER_READY))
        return fail_test(
            error, error_size,
            "telemetry fixture could not recruit reserve");
    nyra = game_roster_member_mut(game, FANTASY_ROSTER_NYRA);
    if (!nyra || nyra->equipped_summon < 0 ||
        nyra->equipped_summon >= FANTASY_SUMMON_COUNT)
        return fail_test(
            error, error_size,
            "telemetry fixture reserve summon is absent");
    lesson_spell =
        FANTASY_SUMMONS[nyra->equipped_summon].spells[0];
    if (lesson_spell < 0 || lesson_spell >= FANTASY_SPELL_COUNT)
        return fail_test(
            error, error_size,
            "telemetry fixture reserve lesson is absent");
    nyra->spell_progress[lesson_spell] =
        FANTASY_SPELL_PROGRESS_MAX - 1u;
    telemetry_reset(game);

    game->mode = GAME_MODE_SHOP;
    game->shop_id = 0;
    if (game_shop_buy(game, 0) != GAME_EVENT_PURCHASE ||
        game_shop_buy(game, 2) != GAME_EVENT_PURCHASE ||
        game_back(game) != GAME_EVENT_CONFIRM ||
        use_service(game, 1) != GAME_EVENT_REST)
        return fail_test(
            error, error_size,
            "telemetry fixture economy actions failed");

    if (game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "telemetry fixture victory encounter failed to start");
    for (index = 0; index < game->enemy_count; ++index) {
        game->enemies[index].max_hp = 5000;
        game->enemies[index].hp = 5000;
        set_status(
            &game->enemies[index].statuses,
            game->enemies[index].status_ticks,
            FANTASY_STATUS_STOP, 0u);
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        game->party[index].hp =
            maximum_int(1, game->party[index].max_hp / 4);
    if (!test_ready_party_actor(game, FANTASY_JOB_KNIGHT))
        return fail_test(
            error, error_size,
            "telemetry fixture could not open a command window");
    for (index = 0; index < 4; ++index) game_update(game);
    if (game_battle_command(game, FANTASY_COMMAND_UNIQUE) !=
            GAME_EVENT_MAGIC ||
        !test_finish_battle_action(game, 64) ||
        !telemetry_test_command(
            game, FANTASY_JOB_BLACK_MAGE, FANTASY_COMMAND_SKILL) ||
        !telemetry_test_command(
            game, FANTASY_JOB_WHITE_MAGE, FANTASY_COMMAND_DEFEND) ||
        !telemetry_test_command(
            game, FANTASY_JOB_RIGGER, FANTASY_COMMAND_ATTACK))
        return fail_test(
            error, error_size,
            "telemetry fixture party command sequence failed");
    apply_hp_change(
        game, test_party_actor(game, FANTASY_JOB_RIGGER),
        -game->party[FANTASY_JOB_RIGGER].max_hp);
    if (!test_finish_encounter_immediately(game, 128) ||
        game->mode != GAME_MODE_WORLD)
        return fail_test(
            error, error_size,
            "telemetry fixture victory did not resolve");

    restore_party(game, true);
    if (game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "telemetry fixture escape encounter failed to start");
    for (index = 0; index < game->enemy_count; ++index) {
        set_status(
            &game->enemies[index].statuses,
            game->enemies[index].status_ticks,
            FANTASY_STATUS_STOP, 0u);
        game->enemy_atb[index].gauge = 0u;
        game->enemy_atb[index].phase = FANTASY_ATB_FILLING;
    }
    game->enemy_atb[0].gauge = FANTASY_ATB_GAUGE_MAX;
    game->enemy_atb[0].phase = FANTASY_ATB_READY;
    game_update(game);
    if (!game->battle_action.active ||
        game->battle_action.side != FANTASY_ACTOR_ENEMY ||
        !test_finish_battle_action(game, 64))
        return fail_test(
            error, error_size,
            "telemetry fixture enemy action failed");
    for (attempts = 0;
         game->mode == GAME_MODE_ENCOUNTER &&
         attempts < FANTASY_ESCAPE_ATTEMPT_LIMIT;
         ++attempts) {
        game_event escaped;
        if (!test_ready_party_actor(game, FANTASY_JOB_KNIGHT))
            return fail_test(
                error, error_size,
                "telemetry fixture escape actor was not ready");
        escaped = game_back(game);
        if (escaped == GAME_EVENT_NONE || escaped == GAME_EVENT_ERROR)
            return fail_test(
                error, error_size,
                "telemetry fixture escape attempt failed");
    }
    if (game->mode != GAME_MODE_WORLD)
        return fail_test(
            error, error_size,
            "telemetry fixture escape did not resolve");

    if (game_begin_encounter_id(game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "telemetry fixture defeat encounter failed to start");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        apply_hp_change(
            game, test_party_actor(game, index),
            -game->party[index].max_hp);
    finish_resolution(game, &resolution);
    if (game->mode != GAME_MODE_WORLD)
        return fail_test(
            error, error_size,
            "telemetry fixture defeat did not resolve");

    for (index = 0;
         index < (int)(sizeof opening_events / sizeof opening_events[0]);
         ++index)
        if (!test_run_plain_event_id(game, opening_events[index]))
            return fail_test(
                error, error_size,
                "telemetry fixture opening event path failed");
    if (!test_run_script_event_id(
            game, "event.crowned-wyrm", false, false))
        return fail_test(
            error, error_size,
            "telemetry fixture cinematic event failed");
    if (!game_set_world_state(
            game, FANTASY_WORLD_OVERPRINT, 0, 2, 2) ||
        !game_set_world_state(
            game, FANTASY_WORLD_MANYROAD, 1, 2, 1))
        return fail_test(
            error, error_size,
            "telemetry fixture world transitions failed");
    game_update(game);

    if (game->telemetry.session_ticks == 0u ||
        game->telemetry.battle_ticks == 0u ||
        game->telemetry.ready_wait_ticks == 0u ||
        game->telemetry.enemy_ready_ticks == 0u ||
        game->telemetry.low_hp_ticks == 0u ||
        game->telemetry.party_commands[FANTASY_COMMAND_ATTACK] == 0u ||
        game->telemetry.party_commands[FANTASY_COMMAND_SKILL] == 0u ||
        game->telemetry.party_commands[FANTASY_COMMAND_DEFEND] == 0u ||
        game->telemetry.party_commands[FANTASY_COMMAND_UNIQUE] == 0u ||
        game->telemetry.enemy_actions == 0u ||
        game->telemetry.maximum_ready_queue == 0u)
        return fail_test(
            error, error_size,
            "telemetry fixture timing or command counters are empty");
    if (game->telemetry.xp_awarded == 0u ||
        game->telemetry.learning_points_awarded == 0u ||
        game->telemetry.spell_progress_gained == 0u ||
        game->telemetry.level_ups == 0u ||
        game->telemetry.catchup_levels == 0u ||
        game->telemetry.spells_learned == 0u)
        return fail_test(
            error, error_size,
            "telemetry fixture learning counters are empty");
    if (game->telemetry.gil_earned == 0u ||
        game->telemetry.gil_spent == 0u ||
        game->telemetry.defeat_gil_lost == 0u ||
        game->telemetry.purchases == 0u ||
        game->telemetry.inn_visits == 0u ||
        game->telemetry.items_acquired == 0u ||
        game->telemetry.gear_acquired == 0u)
        return fail_test(
            error, error_size,
            "telemetry fixture economy counters are empty");
    if (game->telemetry.events_completed == 0u ||
        game->telemetry.story_flags_gained == 0u ||
        game->telemetry.cinematics_completed == 0u ||
        game->telemetry.world_changes < 2u ||
        game->telemetry.maximum_quest_stage == 0u ||
        game->telemetry.encounters_started == 0u ||
        game->telemetry.victories == 0u ||
        game->telemetry.defeats == 0u ||
        game->telemetry.escapes == 0u ||
        game->telemetry.knockouts == 0u)
        return fail_test(
            error, error_size,
            "telemetry fixture progression or outcome counters are empty");
    if (!game_validate(game, error, error_size)) return false;
    {
        game_state restored;
        uint8_t payload[GAME_SAVE_BYTES];
        if (game_save_encode(game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            restored.telemetry.session_ticks != 0u ||
            restored.telemetry.encounters_started != 0u ||
            restored.telemetry.story_flags_gained != 0u ||
            restored.telemetry.maximum_quest_stage !=
                (uint32_t)restored.quest_stage)
            return fail_test(
                error, error_size,
                "telemetry crossed the save-session boundary");
    }
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}

static bool test_story_save_roundtrip(game_state *game)
{
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    if (!game ||
        game_save_encode(game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload))
        return false;
    *game = restored;
    return game_validate(game, NULL, 0u);
}

static bool test_phase6_story_profile(int profile, int *failed_stage)
{
    static const char *const scenario_orders[4][3] = {
        {
            "event.rootward-consent",
            "event.tideward-witness",
            "event.skyward-revision"
        },
        {
            "event.tideward-witness",
            "event.skyward-revision",
            "event.rootward-consent"
        },
        {
            "event.skyward-revision",
            "event.rootward-consent",
            "event.tideward-witness"
        },
        {
            "event.skyward-revision",
            "event.tideward-witness",
            "event.rootward-consent"
        }
    };
    static const char *const mechanism_orders[4][3] = {
        {"event.atlas-needle", "event.atlas-measure", "event.atlas-seal"},
        {"event.atlas-measure", "event.atlas-seal", "event.atlas-needle"},
        {"event.atlas-seal", "event.atlas-needle", "event.atlas-measure"},
        {"event.atlas-seal", "event.atlas-measure", "event.atlas-needle"}
    };
    static const char *const required_covenants[6] = {
        "event.covenant-lumen",
        "event.covenant-archive",
        "event.covenant-bracken",
        "event.covenant-sable",
        "event.covenant-mosswake",
        "event.covenant-orrery"
    };
    static const char *const optional_covenants[4] = {
        "event.covenant-bellweather",
        "event.covenant-emberstep",
        "event.covenant-orchard",
        "event.covenant-meridian"
    };
    game_state game;
    bool skip = profile == 0;
    bool choose_second = profile == 2;
    int index;
    int roster;
    game_init(&game);
    if (failed_stage) *failed_stage = 1;
    if (!test_run_plain_event_id(&game, "event.ione-call") ||
        !test_run_plain_event_id(&game, "event.reed-skiff-loan") ||
        !test_run_plain_event_id(&game, "event.sen-ice-lesson") ||
        !test_run_plain_event_id(&game, "event.pell-rootglass-warning") ||
        !test_run_plain_event_id(&game, "event.rue-storm-notation") ||
        !test_run_plain_event_id(&game, "event.glass-mural") ||
        !test_run_plain_event_id(&game, "event.rootglass-sentinel") ||
        !test_run_plain_event_id(&game, "event.oru-wyrm-sigils") ||
        !test_run_plain_event_id(&game, "event.verse-resonance") ||
        !test_run_script_event_id(
            &game, "event.crowned-wyrm", skip, false))
        return false;
    if (failed_stage) *failed_stage = 2;
    if (profile == 3 &&
        (!test_run_plain_event_id(
             &game, "event.rootglass-ether-coffer") ||
         !test_run_plain_event_id(
             &game, "event.archive-antidote-seal") ||
         !test_run_plain_event_id(
             &game, "event.crater-phoenix-cache")))
        return false;
    if (failed_stage) *failed_stage = 31;
    if (!test_run_script_event_id(
            &game, "event.lantern-cut-rescue", skip, false))
        return false;
    if (failed_stage) *failed_stage = 32;
    if (!test_run_script_event_id(
            &game, "event.reedmaze-weir", skip, false))
        return false;
    if (failed_stage) *failed_stage = 33;
    if (!test_run_script_event_id(
            &game, "event.drowned-registry", skip, false))
        return false;
    if (failed_stage) *failed_stage = 4;
    if (profile == 1 &&
        !game_formation_assign(
            &game, FANTASY_PARTY_COUNT - 1, FANTASY_ROSTER_NYRA))
        return false;
    if (failed_stage) *failed_stage = 5;
    if (!test_story_save_roundtrip(&game) ||
        !test_run_script_event_id(
            &game, "event.blackwake-lighthouse", skip, false))
        return false;
    if (failed_stage) *failed_stage = 6;
    if (profile == 3 &&
        !game_formation_assign(
            &game, FANTASY_PARTY_COUNT - 1, FANTASY_ROSTER_EDDA))
        return false;
    if (failed_stage) *failed_stage = 7;
    if (!test_run_script_event_id(
            &game, "event.blank-ink-disclosure",
            skip, choose_second) ||
        !test_run_script_event_id(
            &game, "event.census-of-rain", skip, false))
        return false;
    if (failed_stage) *failed_stage = 8;
    if (profile == 2 &&
        !game_formation_assign(
            &game, FANTASY_PARTY_COUNT - 1, FANTASY_ROSTER_KIVA))
        return false;
    if (failed_stage) *failed_stage = 91;
    if (!test_run_script_event_id(
            &game, "event.missing-names", skip, false))
        return false;
    if (failed_stage) *failed_stage = 92;
    if (!test_run_script_event_id(
            &game, "event.meridian-route-crisis", skip, false))
        return false;
    if (failed_stage) *failed_stage = 93;
    if (!test_run_script_event_id(
            &game, "event.overprint-decision",
            skip, choose_second))
        return false;
    if (failed_stage) *failed_stage = 94;
    if (!test_run_script_event_id(
            &game, "event.overprint-awakening", skip, false))
        return false;
    if (failed_stage) *failed_stage = 95;
    if (!test_story_save_roundtrip(&game))
        return false;
    if (failed_stage) *failed_stage = 10;
    if (game.world_state != FANTASY_WORLD_OVERPRINT ||
        game.zone != 0 || game.player_x != 2 || game.player_y != 2 ||
        game.quest_stage < 19 ||
        game.cinematic_seen !=
            (UINT32_C(1) | UINT32_C(2) |
             UINT32_C(4) | UINT32_C(8)) ||
        !game_story_flag(&game, "story.open-margin-complete") ||
        !game_story_flag(&game, "story.census-of-rain") ||
        !game_story_flag(&game, "story.missing-names-disclosed") ||
        !game_story_flag(&game, "story.overprint-decision") ||
        !game_story_flag(&game, "world.overprint-active") ||
        !game_story_flag(&game, "recruit.tamsin") ||
        !game_story_flag(&game, "recruit.nyra") ||
        !game_story_flag(&game, "recruit.edda") ||
        !game_story_flag(&game, "recruit.rue") ||
        game_roster_state(&game, FANTASY_ROSTER_NERAL_QUOIN) !=
            FANTASY_ROSTER_STATE_DEPARTED)
        return false;
    if (failed_stage) *failed_stage = 11;
    for (roster = FANTASY_ROSTER_NYRA;
         roster <= FANTASY_ROSTER_EDDA; ++roster)
        if (game_roster_state(&game, roster) ==
                FANTASY_ROSTER_STATE_UNRECRUITED ||
            game_roster_state(&game, roster) ==
                FANTASY_ROSTER_STATE_DEPARTED)
            return false;
    if (failed_stage) *failed_stage = 12;
    if (choose_second) {
        if (!game_story_flag(&game, "principle.revision") ||
            game_story_flag(&game, "principle.witness"))
            return false;
    } else if (!game_story_flag(&game, "principle.consent") ||
               !game_story_flag(&game, "principle.witness")) {
        return false;
    }
    if (failed_stage) *failed_stage = 13;
    if (profile == 3 &&
        (!game_story_flag(&game, "treasure.rootglass-ether") ||
         !game_story_flag(&game, "treasure.archive-antidote") ||
         !game_story_flag(&game, "treasure.crater-phoenix")))
        return false;
    if (failed_stage) *failed_stage = 15;
    if (!test_run_script_event_id(
            &game, "event.manyroad-overview", skip, false) ||
        !test_story_save_roundtrip(&game))
        return false;
    if (failed_stage) *failed_stage = 16;
    for (index = 0; index < 3; ++index) {
        if (failed_stage) *failed_stage = 160 + index;
        if (!test_run_script_event_id(
                &game, scenario_orders[profile][index],
                skip, false))
            return false;
    }
    if (failed_stage) *failed_stage = 17;
    if (!test_run_script_event_id(
            &game, "event.pale-orchard-reunion", skip, false) ||
        !test_story_save_roundtrip(&game) ||
        game.world_state != FANTASY_WORLD_MANYROAD)
        return false;
    if (failed_stage) *failed_stage = 18;
    for (index = 0; index < 6; ++index)
        if (!test_run_plain_event_id(
                &game, required_covenants[index]))
            return false;
    if (failed_stage) *failed_stage = 19;
    if (profile == 1 &&
        !test_run_script_event_id(
            &game, "event.phase-five-finale", false, false))
        return false;
    if (profile == 3) {
        for (index = 0; index < 4; ++index)
            if (!test_run_plain_event_id(
                    &game, optional_covenants[index]))
                return false;
        if (!test_run_plain_event_id(
                &game, "event.ten-covenant-federation"))
            return false;
    }
    if (failed_stage) *failed_stage = 20;
    if (!test_run_script_event_id(
            &game, "event.last-atlas-opening", skip, false))
        return false;
    for (index = 0; index < 3; ++index)
        if (!test_run_script_event_id(
                &game, mechanism_orders[profile][index],
                skip, false))
            return false;
    if (!test_run_script_event_id(
            &game, "event.cairn-refusal", skip, false))
        return false;
    if (failed_stage) *failed_stage = 21;
    if (!test_run_script_event_id(
            &game, "event.last-atlas-confrontation",
            skip, false) ||
        !test_story_save_roundtrip(&game))
        return false;
    if (failed_stage) *failed_stage = 22;
    if (game.world_state != FANTASY_WORLD_MANYROAD ||
        game.zone != 1 || game.player_x != 2 || game.player_y != 1 ||
        game.quest_stage != 99 ||
        game.cinematic_seen !=
            ((UINT32_C(1) << 11u) - UINT32_C(1)) ||
        !game_story_flag(&game, "story.manyroad-briefing") ||
        !game_story_flag(&game, "scenario.rootward-complete") ||
        !game_story_flag(&game, "scenario.tideward-complete") ||
        !game_story_flag(&game, "scenario.skyward-complete") ||
        !game_story_flag(&game, "story.pale-orchard-reunion") ||
        !game_story_flag(&game, "principle.consent") ||
        !game_story_flag(&game, "principle.witness") ||
        !game_story_flag(&game, "principle.revision") ||
        !game_story_flag(&game, "story.last-atlas-open") ||
        !game_story_flag(&game, "boss.atlas-needle") ||
        !game_story_flag(&game, "boss.atlas-measure") ||
        !game_story_flag(&game, "boss.atlas-seal") ||
        !game_story_flag(&game, "character.cairn-crown-refused") ||
        !game_story_flag(&game, "story.last-atlas-complete") ||
        game_roster_member(&game, FANTASY_ROSTER_MIRA)->form >= 0)
        return false;
    if (failed_stage) *failed_stage = 23;
    for (roster = FANTASY_ROSTER_ARDEN;
         roster <= FANTASY_ROSTER_EDDA; ++roster)
        if (game_roster_state(&game, roster) ==
                FANTASY_ROSTER_STATE_UNRECRUITED ||
            game_roster_state(&game, roster) ==
                FANTASY_ROSTER_STATE_DEPARTED ||
            game_roster_state(&game, roster) ==
                FANTASY_ROSTER_STATE_SEPARATED)
            return false;
    if (failed_stage) *failed_stage = 24;
    if ((profile == 3) !=
            game_story_flag(&game, "quoin.surrender-available") ||
        (profile == 1) !=
            game_story_flag(&game, "ending.open-margin") ||
        (profile == 3) !=
            game_story_flag(&game, "ending.living-atlas") ||
        (profile == 0 || profile == 2) !=
            game_story_flag(&game, "ending.common-road"))
        return false;
    if ((game_story_flag(&game, "ending.common-road") ? 1 : 0) +
        (game_story_flag(&game, "ending.open-margin") ? 1 : 0) +
        (game_story_flag(&game, "ending.living-atlas") ? 1 : 0) != 1)
        return false;
    return true;
}

static bool test_phase6_story_replays(char *error, size_t error_size)
{
    int profile;
    for (profile = 0; profile < 4; ++profile) {
        int failed_stage = 0;
        if (!test_phase6_story_profile(profile, &failed_stage)) {
            if (error && error_size > 0u)
                (void)snprintf(
                    error, error_size,
                    "Phase 6 story replay %d failed at stage %d",
                    profile, failed_stage);
            return false;
        }
    }
    return true;
}

static bool test_phase5_world_events(char *error, size_t error_size)
{
    game_state advanced;
    game_state skipped;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    int initial_gil;
    int index;
    int cinematic_guard;

    game_init(&advanced);
    game_init(&skipped);
    advanced.world_flags |= UINT32_C(4096) |
                            GAME_WORLD_FLAG_FORMATION;
    advanced.event_flags |= UINT32_C(4096) |
                            GAME_WORLD_FLAG_FORMATION;
    skipped.world_flags = advanced.world_flags;
    skipped.event_flags = advanced.event_flags;
    if (!story_flag_assign(
            &advanced,
            game_story_flag_find("story.overprint-decision"), true) ||
        !story_flag_assign(
            &skipped,
            game_story_flag_find("story.overprint-decision"), true) ||
        !game_roster_set_condition(
            &advanced, FANTASY_ROSTER_NERAL_QUOIN,
            FANTASY_ROSTER_GUEST) ||
        !game_roster_set_condition(
            &skipped, FANTASY_ROSTER_NERAL_QUOIN,
            FANTASY_ROSTER_GUEST) ||
        !game_set_world_state(
            &advanced, FANTASY_WORLD_CROWNED, 9, 17, 8) ||
        !game_set_world_state(
            &skipped, FANTASY_WORLD_CROWNED, 9, 17, 8))
        return fail_test(
            error, error_size,
            "world-transform event fixture could not be positioned");
    initial_gil = advanced.gil;
    if (game_action(&advanced) != GAME_EVENT_CONFIRM ||
        game_action(&skipped) != GAME_EVENT_CONFIRM ||
        advanced.mode != GAME_MODE_EVENT ||
        advanced.event_wait != 16 ||
        game_save_encode(&advanced, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_EVENT ||
        restored.event_wait != advanced.event_wait ||
        restored.event_pc != advanced.event_pc ||
        restored.event_script != advanced.event_script ||
        restored.event_actors[0].visible == 0)
        return fail_test(
            error, error_size,
            "resumable event camera boundary did not persist");
    advanced = restored;
    for (cinematic_guard = 0;
         advanced.event_script >= 0 &&
         advanced.mode != GAME_MODE_CINEMATIC &&
         cinematic_guard < 64; ++cinematic_guard) {
        if (advanced.mode == GAME_MODE_EVENT &&
            advanced.event_wait > 0)
            game_update(&advanced);
        else
            (void)game_action(&advanced);
    }
    if (advanced.mode != GAME_MODE_CINEMATIC ||
        advanced.cinematic_return_mode != GAME_MODE_EVENT ||
        advanced.event_script < 0 ||
        game_save_encode(&advanced, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_CINEMATIC ||
        restored.cinematic_return_mode != GAME_MODE_EVENT ||
        restored.event_script != advanced.event_script ||
        restored.event_pc != advanced.event_pc)
        return fail_test(
            error, error_size,
            "scripted cinematic continuation did not persist");
    advanced = restored;
    if (!drive_authored_event(&advanced, 128) ||
        game_back(&skipped) != GAME_EVENT_QUEST ||
        advanced.world_state != FANTASY_WORLD_OVERPRINT ||
        skipped.world_state != FANTASY_WORLD_OVERPRINT ||
        advanced.zone != 0 || advanced.player_x != 2 ||
        advanced.player_y != 2 ||
        skipped.zone != advanced.zone ||
        skipped.player_x != advanced.player_x ||
        skipped.player_y != advanced.player_y ||
        (advanced.world_flags & UINT32_C(32768)) == 0u ||
        advanced.world_flags != skipped.world_flags ||
        advanced.event_flags != skipped.event_flags ||
        advanced.cinematic_seen != skipped.cinematic_seen ||
        advanced.quest_stage != skipped.quest_stage ||
        advanced.vehicle_unlocked != skipped.vehicle_unlocked ||
        advanced.inventory[0] != skipped.inventory[0] ||
        advanced.gil != initial_gil ||
        skipped.gil != advanced.gil ||
        advanced.checkpoint_world != FANTASY_WORLD_OVERPRINT ||
        skipped.checkpoint_world != advanced.checkpoint_world ||
        game_roster_state(&advanced, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_SEPARATED ||
        game_roster_state(&skipped, FANTASY_ROSTER_NYRA) !=
            FANTASY_ROSTER_STATE_SEPARATED ||
        game_roster_state(&advanced, FANTASY_ROSTER_NERAL_QUOIN) !=
            FANTASY_ROSTER_STATE_DEPARTED ||
        game_roster_state(&skipped, FANTASY_ROSTER_NERAL_QUOIN) !=
            FANTASY_ROSTER_STATE_DEPARTED ||
        !game_validate(&skipped, NULL, 0u))
        return fail_test(
            error, error_size,
            "world-transform advance and skip postconditions diverged");

    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_OVERPRINT, 0, 3, 2) ||
        game_action(&advanced) == GAME_EVENT_ERROR ||
        advanced.mode != GAME_MODE_FORMATION ||
        advanced.event_script < 0 ||
        game_save_encode(&advanced, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_FORMATION ||
        game_back(&restored) == GAME_EVENT_ERROR ||
        !drive_authored_event(&restored, 32) ||
        restored.active_party_group != 1 ||
        (restored.world_flags & UINT32_C(65536)) == 0u)
        return fail_test(
            error, error_size,
            "three-party relay service boundary failed");
    advanced = restored;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (advanced.party[index].roster_id !=
            FANTASY_ROSTER_NYRA + index)
            return fail_test(
                error, error_size,
                "first relay party order is unstable");

    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_OVERPRINT, 0, 4, 6) ||
        game_vehicle_action(&advanced) != GAME_EVENT_QUEST ||
        advanced.vehicle_mode != 1 ||
        game_move(&advanced, 1, 0) == GAME_EVENT_ERROR ||
        game_vehicle_action(&advanced) != GAME_EVENT_QUEST ||
        advanced.vehicle_mode != 0)
        return fail_test(
            error, error_size,
            "reed-skiff movement or landing role failed");
    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_OVERPRINT, 8, 12, 6) ||
        game_action(&advanced) == GAME_EVENT_ERROR ||
        advanced.vehicle_mode != 2 ||
        (advanced.vehicle_unlocked & UINT32_C(2)) == 0u ||
        game_move(&advanced, 0, -1) != GAME_EVENT_CONFIRM ||
        advanced.player_y != 5 ||
        game_vehicle_action(&advanced) != GAME_EVENT_QUEST)
        return fail_test(
            error, error_size,
            "lantern-barge deep-water or landing role failed");
    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_OVERPRINT, 0, 3, 9) ||
        game_action(&advanced) == GAME_EVENT_ERROR ||
        advanced.vehicle_mode != 3 ||
        (advanced.vehicle_unlocked & UINT32_C(4)) == 0u ||
        game_move(&advanced, 1, 0) != GAME_EVENT_CONFIRM ||
        advanced.player_x != 5 ||
        game_vehicle_action(&advanced) != GAME_EVENT_QUEST)
        return fail_test(
            error, error_size,
            "rootstrider speed or ridge role failed");

    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_OVERPRINT, 2, 3, 9) ||
        game_action(&advanced) == GAME_EVENT_ERROR ||
        !drive_authored_event(&advanced, 32) ||
        advanced.active_party_group != 2 ||
        (advanced.world_flags & UINT32_C(524288)) == 0u)
        return fail_test(
            error, error_size,
            "second relay party event failed");
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (advanced.party[index].roster_id !=
            FANTASY_ROSTER_KIVA + index)
            return fail_test(
                error, error_size,
                "second relay party order is unstable");

    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_OVERPRINT, 4, 13, 8) ||
        game_action(&advanced) == GAME_EVENT_ERROR ||
        !drive_authored_event(&advanced, 32) ||
        advanced.world_state != FANTASY_WORLD_MANYROAD ||
        advanced.active_party_group != 0 ||
        (advanced.world_flags & UINT32_C(1048576)) == 0u ||
        (advanced.vehicle_unlocked & UINT32_C(8)) == 0u)
        return fail_test(
            error, error_size,
            "Manyroad transform or party reunion failed");
    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_MANYROAD, 3, 15, 8) ||
        game_action(&advanced) == GAME_EVENT_ERROR ||
        advanced.vehicle_mode != 4 ||
        game_move(&advanced, 1, 0) != GAME_EVENT_CONFIRM ||
        advanced.player_x != 18 ||
        game_vehicle_action(&advanced) != GAME_EVENT_QUEST ||
        (advanced.world_flags & UINT32_C(2097152)) == 0u)
        return fail_test(
            error, error_size,
            "starling-kite flight or landing role failed");

    if (use_service(&advanced, 3) != GAME_EVENT_CONFIRM ||
        use_service(&advanced, 5) != GAME_EVENT_REST ||
        advanced.checkpoint_world != FANTASY_WORLD_MANYROAD)
        return fail_test(
            error, error_size,
            "information or checkpoint service failed");

    if (!game_set_world_state(
            &advanced, FANTASY_WORLD_MANYROAD, 4, 13, 8) ||
        game_action(&advanced) != GAME_EVENT_CONFIRM ||
        game_action(&advanced) != GAME_EVENT_ENCOUNTER ||
        advanced.mode != GAME_MODE_ENCOUNTER ||
        advanced.event_script < 0 ||
        game_save_encode(&advanced, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.event_script < 0 ||
        !drive_authored_event(&restored, 64) ||
        (restored.world_flags & UINT32_C(4194304)) == 0u ||
        (restored.vehicle_unlocked & UINT32_C(15)) != UINT32_C(15))
        return fail_test(
            error, error_size,
            "final authored encounter or event continuation failed");
    return true;
}

bool game_genre_selftest(char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t v10[GAME_SAVE_BYTES];
    uint8_t v9[GAME_SAVE_BYTES];
    uint8_t v8[GAME_SAVE_BYTES];
    uint8_t v7[GAME_SAVE_BYTES];
    uint8_t v6[GAME_SAVE_BYTES];
    uint8_t v5[GAME_V5_BYTES];
    uint8_t v4[GAME_V4_BYTES];
    uint8_t v3[GAME_V4_BYTES];
    uint8_t v2[GAME_V2_BYTES];
    uint8_t legacy[GAME_LEGACY_BYTES] = {0};
    int hp;
    int gil;
    int old_target;
    int animation_ticks;
    int party_hp;
    int index;

    if (!test_phase2_target_matrix(error, error_size))
        return false;
    if (!test_phase2_formation_matrix(error, error_size))
        return false;
    if (!test_phase2_damage_and_reactions(error, error_size))
        return false;
    if (!test_phase2_effect_status_objective_matrix(error, error_size))
        return false;
    if (!test_phase3_roster_and_formation(error, error_size))
        return false;
    if (!test_phase3_multi_party(error, error_size))
        return false;
    if (!test_phase3_progression(error, error_size))
        return false;
    if (!test_phase3_command_modules(error, error_size))
        return false;
    if (!test_phase3_guest_and_form(error, error_size))
        return false;
    if (!test_phase4_equipment_magic_summons(error, error_size))
        return false;
    if (!test_phase5_world_events(error, error_size))
        return false;
    if (!test_phase6_story_replays(error, error_size))
        return false;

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
    game.gear_inventory[3]++;
    (void)game_menu_action(&game, 0);
    if (game_menu_action(&game, 0) != GAME_EVENT_EQUIP ||
        game.party[0].weapon != 3)
        return fail_test(error, error_size, "equipment menu failed");
    (void)game_back(&game);

    game.zone = 0;
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "formation did not start");
    if (!test_ready_party_actor(&game, FANTASY_JOB_BLACK_MAGE))
        return fail_test(error, error_size, "black mage gauge did not ready");
    old_target = game.selected_enemy;
    (void)game_cycle_target(&game, 1);
    if (game.selected_enemy == old_target)
        return fail_test(error, error_size, "target selection failed");
    game.selected_spell = FANTASY_SPELL_FIRE;
    hp = game.enemies[1].hp;
    game.selected_enemy = 1;
    if (game_battle_command(&game, FANTASY_COMMAND_SKILL) != GAME_EVENT_MAGIC ||
        game.enemies[1].hp != hp ||
        !test_finish_battle_action(&game, 64) ||
        game.enemies[1].hp >= hp)
        return fail_test(error, error_size, "elemental spell failed");
    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_battle_command(&game, FANTASY_COMMAND_ROW) != GAME_EVENT_ROW ||
        !test_finish_battle_action(&game, 64))
        return fail_test(error, error_size, "formation row failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "standard-attack pose setup failed");
    if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT))
        return fail_test(error, error_size,
                         "standard-attack actor did not ready");
    hp = game.enemies[game.selected_enemy].hp;
    if (game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK ||
        !test_finish_battle_action(&game, 64) ||
        game.enemies[0].hp >= hp ||
        game.standard_attack_ticks <= 0 ||
        game.standard_attack_actor != FANTASY_JOB_KNIGHT)
        return fail_test(error, error_size,
                         "standard-attack pose did not start");
    animation_ticks = game.standard_attack_ticks;
    game_update(&game);
    if (game.standard_attack_ticks != animation_ticks - 1)
        return fail_test(error, error_size,
                         "standard-attack pose did not advance");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "enemy-attack pose setup failed");
    party_hp = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        party_hp += game.party[index].hp;
    resolve_enemy_action(&game, 0);
    hp = 0;
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        hp += game.party[index].hp;
    if (game.enemy_attack_ticks != FANTASY_ENEMY_ATTACK_TICKS ||
        game.enemy_attack_actor != 0 ||
        game.enemy_attack_target < 0 ||
        game.enemy_attack_target >= FANTASY_PARTY_COUNT ||
        game.enemy_attack_damage < 1 ||
        hp >= party_hp ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "enemy damage did not expose its attack and hit poses");
    animation_ticks = game.enemy_attack_ticks;
    game_update(&game);
    if (game.enemy_attack_ticks != animation_ticks - 1)
        return fail_test(error, error_size,
                         "enemy-attack pose did not advance");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "audio victory setup failed");
    game.enemies[0].hp = 1;
    game.enemies[1].hp = 0;
    game.selected_enemy = 0;
    if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT))
        return fail_test(error, error_size, "victory actor did not ready");
    if (game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK)
        return fail_test(error, error_size, "victory action did not queue");
    while (game.mode == GAME_MODE_ENCOUNTER)
        game_update(&game);
    if (game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_VICTORY)
        return fail_test(error, error_size, "battle victory event failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "audio defeat setup failed");
    game.party[0].hp = 0;
    game.party[1].hp = 0;
    game.party[2].hp = 1;
    game.party[3].hp = 0;
    resolve_enemy_action(&game, 0);
    if (game.mode != GAME_MODE_WORLD ||
        game_take_pending_event(&game) != GAME_EVENT_DEFEAT)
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
        game_state recorded;
        game_state replayed;
        game_state cadence_a;
        game_state cadence_b;
        fantasy_battle_input inputs[2];
        uint8_t recorded_payload[GAME_SAVE_BYTES];
        uint8_t replayed_payload[GAME_SAVE_BYTES];
        uint32_t waiting_gauge;
        uint32_t through_tick;
        int tick_index;
        int input_count;
        int speed_profile;
        if (atb_increment(48, FANTASY_TIME_NORMAL, 2) != 192u ||
            atb_increment(48, FANTASY_TIME_HASTE, 2) != 288u ||
            atb_increment(48, FANTASY_TIME_SLOW, 2) != 128u ||
            atb_increment(48, FANTASY_TIME_STOP, 2) != 0u ||
            atb_increment(48, FANTASY_TIME_NORMAL, 0) != 144u ||
            atb_increment(48, FANTASY_TIME_NORMAL, 3) != 216u)
            return fail_test(error, error_size,
                             "ATB fixed-point timing vector drifted");
        game_init(&game);
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(error, error_size, "ATB vector setup failed");
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        game.party[1].statuses |=
            FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        game.party[2].statuses |=
            FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        game.party[3].statuses |=
            FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        for (tick_index = 0; tick_index < 348; ++tick_index)
            game_update(&game);
        if (game.party_atb[0].gauge != UINT32_C(65424) ||
            game.party_atb[0].phase != FANTASY_ATB_FILLING)
            return fail_test(error, error_size,
                             "ATB pre-ready golden vector drifted");
        game_update(&game);
        if (game.atb_tick != UINT32_C(349) ||
            game.party_atb[0].gauge != FANTASY_ATB_GAUGE_MAX ||
            game.party_atb[0].phase != FANTASY_ATB_SELECTING)
            return fail_test(error, error_size,
                             "ATB ready tick golden vector drifted");
        game.party[1].statuses &=
            ~FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        waiting_gauge = game.party_atb[1].gauge;
        (void)game_cycle_spell(&game, 1);
        for (tick_index = 0; tick_index < 10; ++tick_index)
            game_update(&game);
        if (game.party_atb[1].gauge != waiting_gauge)
            return fail_test(error, error_size,
                             "Wait mode advanced a menu-paused gauge");
        (void)game_toggle_atb_mode(&game);
        game_update(&game);
        if (game.party_atb[1].gauge <= waiting_gauge)
            return fail_test(error, error_size,
                             "Active mode failed to advance a menu gauge");
        waiting_gauge = game.party_atb[1].gauge;
        (void)game_toggle_battle_pause(&game);
        game_update(&game);
        if (game.party_atb[1].gauge != waiting_gauge)
            return fail_test(error, error_size,
                             "manual pause advanced the battle clock");
        (void)game_toggle_battle_pause(&game);
        game_set_focus(&game, false);
        game_update(&game);
        if (game.party_atb[1].gauge != waiting_gauge)
            return fail_test(error, error_size,
                             "focus loss advanced the battle clock");
        game_set_focus(&game, true);

        game_init(&game);
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(error, error_size,
                             "multi-ready setup failed");
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
            !test_ready_party_actor(&game, FANTASY_JOB_BLACK_MAGE) ||
            game.ready_count != 2 ||
            game.active_member != FANTASY_JOB_BLACK_MAGE)
            return fail_test(error, error_size,
                             "multi-ready actor switching failed");
        if (game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
                GAME_EVENT_ATTACK ||
            game.battle_action.actor != FANTASY_JOB_BLACK_MAGE ||
            game.ready_count != 1 ||
            game.ready_queue[0] != FANTASY_JOB_KNIGHT ||
            game.party_atb[FANTASY_JOB_KNIGHT].phase !=
                FANTASY_ATB_READY ||
            game_save_encode(&game, recorded_payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&replayed, recorded_payload,
                              sizeof recorded_payload) ||
            game_save_encode(&replayed, replayed_payload) !=
                GAME_SAVE_BYTES ||
            memcmp(recorded_payload, replayed_payload,
                   GAME_SAVE_BYTES) != 0)
            return fail_test(error, error_size,
                             "multi-ready action boundary did not round trip");
        if (!test_finish_battle_action(&game, 64) ||
            game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
                GAME_EVENT_ATTACK ||
            game.battle_action.actor != FANTASY_JOB_KNIGHT ||
            !test_finish_battle_action(&game, 64))
            return fail_test(error, error_size,
                             "multi-ready reverse-order actions failed");

        game_init(&game);
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(error, error_size,
                             "autopilot fallback setup failed");
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        game.party[FANTASY_JOB_BLACK_MAGE].statuses |=
            FANTASY_STATUS_BIT(FANTASY_STATUS_SILENCE);
        if (!test_ready_party_actor(
                &game, FANTASY_JOB_BLACK_MAGE))
            return fail_test(error, error_size,
                             "silenced autopilot actor did not ready");
        game_autopilot(&game);
        if (!game.battle_action.active ||
            game.battle_action.actor != FANTASY_JOB_BLACK_MAGE ||
            game.battle_action.command != FANTASY_COMMAND_ATTACK)
            return fail_test(error, error_size,
                             "silenced autopilot did not fall back to attack");

        game_init(&game);
        if (!game_equip_gear(
                &game, FANTASY_ROSTER_ARDEN, 4, -1) ||
            game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(error, error_size,
                             "poison interruption setup failed");
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        game.party[FANTASY_JOB_KNIGHT].hp = 3;
        game.party[FANTASY_JOB_KNIGHT].statuses |=
            FANTASY_STATUS_BIT(FANTASY_STATUS_POISON);
        if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
            game_battle_command(&game, FANTASY_COMMAND_DEFEND) !=
                GAME_EVENT_DEFEND ||
            !test_finish_battle_action(&game, 64) ||
            game.party_atb[FANTASY_JOB_KNIGHT].phase !=
                FANTASY_ATB_REMOVED ||
            game_save_encode(&game, recorded_payload) != GAME_SAVE_BYTES)
            return fail_test(error, error_size,
                             "poisoned action removal was not saveable");

        for (speed_profile = 0;
             speed_profile < FANTASY_BATTLE_SPEED_COUNT;
             ++speed_profile) {
            game_init(&recorded);
            game_init(&replayed);
            if (game_begin_encounter_id(&recorded, 0) !=
                    GAME_EVENT_ENCOUNTER ||
                game_begin_encounter_id(&replayed, 0) !=
                    GAME_EVENT_ENCOUNTER)
                return fail_test(error, error_size, "replay setup failed");
            recorded.battle_speed = speed_profile;
            replayed.battle_speed = speed_profile;
            for (index = 0; index < recorded.enemy_count; ++index) {
                recorded.enemies[index].statuses |=
                    FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
                replayed.enemies[index].statuses |=
                    FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
            }
            input_count = 0;
            while (recorded.mode == GAME_MODE_ENCOUNTER &&
                   input_count < 2) {
                if (!recorded.battle_action.active &&
                    recorded.party_atb[recorded.active_member].phase ==
                        FANTASY_ATB_SELECTING) {
                    if (game_battle_command_record(
                            &recorded, FANTASY_COMMAND_ATTACK,
                            &inputs[input_count]) != GAME_EVENT_ATTACK)
                        return fail_test(error, error_size,
                                         "recorded action was rejected");
                    input_count++;
                }
                game_update(&recorded);
            }
            if (input_count != 2)
                return fail_test(error, error_size,
                                 "deterministic input recording stalled");
            through_tick = recorded.atb_tick + UINT32_C(64);
            while (recorded.mode == GAME_MODE_ENCOUNTER &&
                   recorded.atb_tick < through_tick)
                game_update(&recorded);
            if (!game_battle_replay(&replayed, inputs, 2u, through_tick) ||
                game_save_encode(&recorded, recorded_payload) !=
                    GAME_SAVE_BYTES ||
                game_save_encode(&replayed, replayed_payload) !=
                    GAME_SAVE_BYTES ||
                memcmp(recorded_payload, replayed_payload,
                       GAME_SAVE_BYTES) != 0)
                return fail_test(error, error_size,
                                 "recorded ATB replay diverged");
        }

        game_init(&cadence_a);
        game_init(&cadence_b);
        if (game_begin_encounter_id(&cadence_a, 0) != GAME_EVENT_ENCOUNTER ||
            game_begin_encounter_id(&cadence_b, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(error, error_size, "cadence setup failed");
        for (tick_index = 0; tick_index < 600; ++tick_index)
            game_update(&cadence_a);
        for (tick_index = 0; tick_index < 20; ++tick_index) {
            int batched;
            for (batched = 0; batched < 30; ++batched)
                game_update(&cadence_b);
        }
        if (game_save_encode(&cadence_a, recorded_payload) !=
                GAME_SAVE_BYTES ||
            game_save_encode(&cadence_b, replayed_payload) !=
                GAME_SAVE_BYTES ||
            memcmp(recorded_payload, replayed_payload,
                   GAME_SAVE_BYTES) != 0)
            return fail_test(error, error_size,
                             "render-cadence-independent simulation diverged");
    }

    {
        game_state before_save;
        game_state after_load;
        uint8_t before_payload[GAME_SAVE_BYTES];
        uint8_t after_payload[GAME_SAVE_BYTES];
        int attempt;
        int escape_attempts;
        game_init(&game);
        if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER)
            return fail_test(error, error_size, "escape setup failed");
        for (index = 0; index < game.enemy_count; ++index)
            game.enemies[index].statuses |=
                FANTASY_STATUS_BIT(FANTASY_STATUS_STOP);
        escape_attempts = required_escape_attempts(&game);
        for (attempt = 0; attempt < escape_attempts; ++attempt) {
            if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
                game_back(&game) != GAME_EVENT_CONFIRM)
                return fail_test(error, error_size,
                                 "repeated escape attempt failed");
        }
        if (game.mode != GAME_MODE_WORLD)
            return fail_test(error, error_size,
                             "repeated escape did not leave battle");
        game_init(&game);
        if (game_begin_encounter_id(&game, 7) != GAME_EVENT_ENCOUNTER ||
            !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
            game_back(&game) != GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_ENCOUNTER)
            return fail_test(error, error_size,
                             "boss escape lock failed");

        game_init(&before_save);
        if (game_begin_encounter_id(&before_save, 0) !=
                GAME_EVENT_ENCOUNTER ||
            !test_ready_party_actor(&before_save, FANTASY_JOB_KNIGHT) ||
            game_battle_command(&before_save, FANTASY_COMMAND_ATTACK) !=
                GAME_EVENT_ATTACK)
            return fail_test(error, error_size,
                             "mid-action save setup failed");
        before_save.atb_mode = FANTASY_ATB_ACTIVE;
        before_save.battle_speed = 4;
        before_save.message_speed = 4;
        game_update(&before_save);
        game_update(&before_save);
        if (game_save_encode(&before_save, before_payload) !=
                GAME_SAVE_BYTES ||
            !game_save_decode(&after_load, before_payload,
                              sizeof before_payload) ||
            after_load.atb_mode != FANTASY_ATB_ACTIVE ||
            after_load.battle_speed != 4 ||
            after_load.message_speed != 4 ||
            !after_load.battle_action.active)
            return fail_test(error, error_size,
                             "mid-action version-8 save did not restore");
        for (attempt = 0; attempt < 64; ++attempt) {
            game_update(&before_save);
            game_update(&after_load);
        }
        if (game_save_encode(&before_save, before_payload) !=
                GAME_SAVE_BYTES ||
            game_save_encode(&after_load, after_payload) !=
                GAME_SAVE_BYTES ||
            memcmp(before_payload, after_payload, GAME_SAVE_BYTES) != 0)
            return fail_test(error, error_size,
                             "restored mid-action timeline diverged");
    }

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
        if (!make_v5_fixture(&game, v5))
            return fail_test(error, error_size,
                             "version-5 fixture construction failed");
        (void)memcpy(v4, v5, sizeof v4);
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
    if (!story_flag_assign(
            &game, game_story_flag_find("principle.witness"), true) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.world_flags != game.world_flags ||
        restored.extended_flags[0] != game.extended_flags[0] ||
        restored.extended_flags[1] != game.extended_flags[1] ||
        !game_story_flag(&restored, "principle.witness") ||
        restored.inventory[FANTASY_ITEM_ETHER] != 7 ||
        restored.accessibility_mode != 2)
        return fail_test(error, error_size, "version-11 save round-trip failed");
    if (encode_save_version(&game, v10, UINT32_C(10)) !=
            GAME_SAVE_BYTES ||
        !game_save_decode(&restored, v10, sizeof v10) ||
        restored.world_flags != game.world_flags ||
        restored.extended_flags[0] != 0u ||
        restored.extended_flags[1] != 0u ||
        restored.inventory[FANTASY_ITEM_ETHER] != 7 ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(error, error_size,
                         "version-10 story migration failed");
    game.world_flags |= WORLD_FLAG_SKIFF;
    game.vehicle_unlocked |= UINT32_C(1);
    if (encode_save_version(&game, v9, UINT32_C(9)) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, v9, sizeof v9) ||
        restored.world_flags != game.world_flags ||
        restored.inventory[FANTASY_ITEM_ETHER] != 7 ||
        (restored.party[1].learned_spells &
         (UINT32_C(1) << FANTASY_SPELL_THUNDER)) == 0u ||
        restored.accessibility_mode != 2 ||
        restored.world_state != FANTASY_WORLD_CROWNED ||
        restored.checkpoint_world != FANTASY_WORLD_CROWNED ||
        restored.vehicle_unlocked != UINT32_C(1) ||
        restored.party_position_mask !=
            (UINT32_C(1) << FANTASY_PARTY_GROUP_COUNT) - UINT32_C(1) ||
        restored.event_script != -1 ||
        restored.event_audio_cue != -1 ||
        restored.event_camera_x != 0 ||
        restored.event_camera_y != 0 ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(error, error_size,
                         "version-9 world migration failed");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 4087u, UINT32_C(0x80000000));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "unused semantic story flag accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 298u, get_u32(payload + 112u));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "duplicate stable roster identity accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 864u, UINT32_C(0));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "unrecruited party ownership accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 314u, UINT32_C(0));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "form without a duration accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 266u, UINT32_C(0x80000000));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "invalid saved command state accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 3146u, UINT32_C(2));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "out-of-kit command selection accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 3490u, game.party[0].actor_id);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "orphaned remembered command accepted");
    (void)game_save_encode(&game, payload);
    write_u16(payload, &(size_t){230u}, UINT16_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "inactive saved condition duration accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 3518u, UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "scanned-but-unseen bestiary entry accepted");
    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size,
                         "tactical save corruption setup failed");
    put_u32(payload + 3378u, (uint32_t)FANTASY_COMMAND_UNIQUE);
    put_u32(payload + 3406u, UINT32_C(4));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "foreign signature command accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 2970u, get_u32(payload + 2898u));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "duplicate saved enemy actor ID accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 3450u, (uint32_t)FANTASY_FORMATION_COUNT);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "invalid saved formation accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 3550u, (uint32_t)FANTASY_LOG_KIND_COUNT);
    put_u32(payload + 3554u, game.party[0].actor_id);
    put_u32(payload + 3558u, game.enemies[0].actor_id);
    put_u32(payload + 4010u, UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "invalid saved battle log entry accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 3118u, UINT32_C(4));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "oversized enemy formation accepted");
    (void)game_save_encode(&game, payload);
    put_u32(payload + 3158u, UINT32_C(3));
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

    game_init(&game);
    for (index = FANTASY_ROSTER_NYRA;
         index <= FANTASY_ROSTER_FEN; ++index)
        if (!game_roster_set_condition(
                &game, index, FANTASY_ROSTER_READY) ||
            !game_party_assign_owner(
                &game, index, 1, index - FANTASY_ROSTER_NYRA))
            return fail_test(error, error_size,
                             "version-8 migration setup failed");
    if (!game_switch_party_group(&game, 1) ||
        encode_save_version(&game, v8, UINT32_C(8)) !=
            GAME_SAVE_BYTES ||
        !game_save_decode(&restored, v8, sizeof v8) ||
        restored.active_party_group != 1 ||
        restored.party[0].roster_id != FANTASY_ROSTER_NYRA ||
        restored.party[0].offhand !=
            FANTASY_ROSTER_DATA[FANTASY_ROSTER_NYRA].initial_offhand ||
        restored.party[0].head !=
            FANTASY_ROSTER_DATA[FANTASY_ROSTER_NYRA].initial_head ||
        restored.party[0].equipped_summon !=
            FANTASY_ROSTER_DATA[FANTASY_ROSTER_NYRA].initial_summon ||
        restored.party[0].summon_learned_spells != 0u ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(error, error_size,
                         "version-8 roster/loadout migration failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK ||
        !make_v7_fixture(&game, v7) ||
        !game_save_decode(&restored, v7, sizeof v7) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.battle_action.target_enemy_id !=
            restored.enemies[restored.battle_action.target_enemy].actor_id ||
        restored.enemies[0].actor_id <=
            (uint32_t)FANTASY_ROSTER_COUNT ||
        !game_roster_member(&restored, FANTASY_ROSTER_EDDA))
        return fail_test(error, error_size,
                         "version-7 roster migration failed");

    game_init(&game);
    if (game_begin_encounter_id(&game, 1) != GAME_EVENT_ENCOUNTER ||
        !test_ready_party_actor(&game, FANTASY_JOB_KNIGHT))
        return fail_test(error, error_size,
                         "version-6 migration setup failed");
    game.party[FANTASY_JOB_KNIGHT].statuses |=
        FANTASY_STATUS_BIT(FANTASY_STATUS_POISON) |
        FANTASY_STATUS_BIT(FANTASY_STATUS_HASTE);
    if (game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK ||
        !make_v6_fixture(&game, v6) ||
        !game_save_decode(&restored, v6, sizeof v6) ||
        restored.formation != FANTASY_FORMATION_PREEMPTIVE ||
        !has_status(restored.party[FANTASY_JOB_KNIGHT].statuses,
                    FANTASY_STATUS_POISON) ||
        !has_status(restored.party[FANTASY_JOB_KNIGHT].statuses,
                    FANTASY_STATUS_HASTE) ||
        restored.battle_action.target_enemy_id == 0u)
        return fail_test(error, error_size,
                         "version-6 tactical migration failed");
    game_init(&game);
    if (!make_v5_fixture(&game, v5) ||
        !game_save_decode(&restored, v5, sizeof v5) ||
        strcmp(game_party_name(FANTASY_JOB_RIGGER), "Tamsin") != 0 ||
        restored.party[FANTASY_JOB_RIGGER].weapon != 3)
        return fail_test(error, error_size, "version-5 migration failed");
    (void)memcpy(v3, v5, sizeof v3);
    put_u32(v3 + 4u, UINT32_C(3));
    (void)memset(v3 + GAME_V3_FIELDS_BYTES, 0,
                 sizeof v3 - GAME_V3_FIELDS_BYTES);
    if (!game_save_decode(&restored, v3, sizeof v3) ||
        restored.cinematic_id != -1 ||
        restored.cinematic_seen != 0u ||
        restored.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size, "version-3 migration failed");
    game_init(&game);
    if (game_begin_encounter_id(&game, 0) != GAME_EVENT_ENCOUNTER ||
        !make_v5_fixture(&game, v5) ||
        !game_save_decode(&restored, v5, sizeof v5) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.ready_count != 1 ||
        restored.ready_queue[0] != restored.active_member ||
        restored.party_atb[restored.active_member].phase !=
            FANTASY_ATB_SELECTING)
        return fail_test(error, error_size,
                         "version-5 encounter migration failed");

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

static uint32_t test_world_topology_crc(int world)
{
    uint8_t rows[
        FANTASY_ZONE_COUNT * GAME_WORLD_ROWS * GAME_WORLD_COLUMNS];
    size_t offset = 0u;
    int zone;
    int y;
    for (zone = 0; zone < FANTASY_ZONE_COUNT; ++zone)
        for (y = 0; y < GAME_WORLD_ROWS; ++y) {
            (void)memcpy(
                rows + offset,
                FANTASY_ZONES[zone].variants[world].rows[y],
                GAME_WORLD_COLUMNS);
            offset += GAME_WORLD_COLUMNS;
        }
    return kilixstate_crc32(rows, sizeof rows);
}

static uint32_t test_world_names_crc(int world)
{
    uint8_t names[FANTASY_ZONE_COUNT * 64u] = {0};
    int zone;
    for (zone = 0; zone < FANTASY_ZONE_COUNT; ++zone)
        (void)snprintf(
            (char *)names + (size_t)zone * 64u, 64u, "%s",
            FANTASY_ZONES[zone].variants[world].name);
    return kilixstate_crc32(names, sizeof names);
}

static uint32_t test_world_encounters_crc(
    int world, int *available_count)
{
    uint8_t records[FANTASY_ZONE_COUNT * 8u * 4u] = {0};
    size_t offset = 0u;
    int count = 0;
    int zone;
    for (zone = 0; zone < FANTASY_ZONE_COUNT; ++zone) {
        int region_index =
            FANTASY_ZONES[zone].variants[world].encounter_region;
        uint32_t values[8] = {
            UINT32_MAX, 0u, 0u, 0u, UINT32_MAX, 0u, UINT32_MAX, UINT32_MAX
        };
        int field;
        if (region_index >= 0 &&
            region_index < FANTASY_ENCOUNTER_REGION_COUNT) {
            const fantasy_encounter_region_data *region =
                &FANTASY_ENCOUNTER_REGIONS[region_index];
            values[0] = (uint32_t)region_index;
            values[1] = (uint32_t)region->step_min;
            values[2] = (uint32_t)region->step_max;
            values[3] = region->terrain_mask;
            values[4] = (uint32_t)region->backdrop;
            values[5] = (uint32_t)region->encounter_count;
            values[6] = region->encounter_count > 0 ?
                (uint32_t)region->encounters[0] : UINT32_MAX;
            values[7] = region->encounter_count > 0 ?
                (uint32_t)region->encounters[
                    region->encounter_count - 1] : UINT32_MAX;
            count++;
        }
        for (field = 0; field < 8; ++field) {
            put_u32(records + offset, values[field]);
            offset += 4u;
        }
    }
    if (available_count) *available_count = count;
    return kilixstate_crc32(records, sizeof records);
}

static uint32_t test_world_services_crc(
    int world, int *available_count)
{
    uint8_t records[FANTASY_SERVICE_COUNT * 6u * 4u] = {0};
    size_t offset = 0u;
    uint32_t world_bit = UINT32_C(1) << (unsigned int)world;
    int count = 0;
    int service;
    for (service = 0; service < FANTASY_SERVICE_COUNT; ++service) {
        const fantasy_service_data *data = &FANTASY_SERVICES[service];
        uint32_t available =
            (data->world_mask & world_bit) != 0u ? 1u : 0u;
        uint32_t values[6] = {
            (uint32_t)service,
            available,
            (uint32_t)data->kind,
            (uint32_t)data->cost,
            data->shop_start >= 0 ?
                (uint32_t)data->shop_start : UINT32_MAX,
            (uint32_t)data->shop_count
        };
        int field;
        if (available != 0u) count++;
        for (field = 0; field < 6; ++field) {
            put_u32(records + offset, values[field]);
            offset += 4u;
        }
    }
    if (available_count) *available_count = count;
    return kilixstate_crc32(records, sizeof records);
}

static uint32_t test_world_visual_crc(int world)
{
    uint8_t records[(FANTASY_ZONE_COUNT + 1u) * 4u] = {0};
    int zone;
    put_u32(
        records,
        (uint32_t)FANTASY_WORLDS[world].backdrop);
    for (zone = 0; zone < FANTASY_ZONE_COUNT; ++zone)
        put_u32(
            records + ((size_t)zone + 1u) * 4u,
            (uint32_t)FANTASY_ZONES[zone]
                .variants[world].backdrop);
    return kilixstate_crc32(records, sizeof records);
}

static uint32_t test_world_music_crc(int world)
{
    uint8_t records[(FANTASY_ZONE_COUNT + 1u) * 4u] = {0};
    int zone;
    put_u32(
        records,
        (uint32_t)FANTASY_WORLDS[world].music);
    for (zone = 0; zone < FANTASY_ZONE_COUNT; ++zone)
        put_u32(
            records + ((size_t)zone + 1u) * 4u,
            (uint32_t)FANTASY_ZONES[zone]
                .variants[world].music);
    return kilixstate_crc32(records, sizeof records);
}

static bool test_world_signatures_are_distinct(
    const uint32_t values[FANTASY_WORLD_STATE_COUNT])
{
    return values[0] != values[1] &&
           values[0] != values[2] &&
           values[1] != values[2];
}

static bool test_transform_prior_state_equal(
    const game_state *before, const game_state *after)
{
    int party_group;
    if (!before || !after ||
        before->active_party_group != after->active_party_group ||
        memcmp(
            before->party_required, after->party_required,
            sizeof before->party_required) != 0 ||
        memcmp(
            before->party_minimum, after->party_minimum,
            sizeof before->party_minimum) != 0 ||
        before->party_position_mask != after->party_position_mask)
        return false;
    for (party_group = 0;
         party_group < FANTASY_PARTY_GROUP_COUNT; ++party_group)
        if (party_group != before->active_party_group &&
            (before->party_zone[party_group] !=
                 after->party_zone[party_group] ||
             before->party_x[party_group] !=
                 after->party_x[party_group] ||
             before->party_y[party_group] !=
                 after->party_y[party_group] ||
             before->party_vehicle[party_group] !=
                 after->party_vehicle[party_group]))
            return false;
    return before->gil == after->gil &&
           before->quest_stage == after->quest_stage &&
           before->world_flags == after->world_flags &&
           before->event_flags == after->event_flags &&
           memcmp(
               before->extended_flags, after->extended_flags,
               sizeof before->extended_flags) == 0 &&
           memcmp(
               before->inventory, after->inventory,
               sizeof before->inventory) == 0 &&
           before->gear_owned == after->gear_owned &&
           memcmp(
               before->gear_inventory, after->gear_inventory,
               sizeof before->gear_inventory) == 0 &&
           memcmp(
               before->party, after->party,
               sizeof before->party) == 0 &&
           before->vehicle_unlocked == after->vehicle_unlocked &&
           memcmp(
               before->vehicle_zone, after->vehicle_zone,
               sizeof before->vehicle_zone) == 0 &&
           memcmp(
               before->vehicle_x, after->vehicle_x,
               sizeof before->vehicle_x) == 0 &&
           memcmp(
               before->vehicle_y, after->vehicle_y,
               sizeof before->vehicle_y) == 0 &&
           before->checkpoint_world == after->checkpoint_world &&
           before->checkpoint_zone == after->checkpoint_zone &&
           before->checkpoint_x == after->checkpoint_x &&
           before->checkpoint_y == after->checkpoint_y &&
           before->atb_mode == after->atb_mode &&
           before->battle_speed == after->battle_speed &&
           before->message_speed == after->message_speed &&
           before->accessibility_mode == after->accessibility_mode &&
           before->battle_settings == after->battle_settings;
}

static void test_world_transform_report_field(
    uint8_t report[128], size_t *offset, uint32_t value)
{
    if (!report || !offset || *offset + 4u > 128u) return;
    put_u32(report + *offset, value);
    *offset += 4u;
}

bool game_world_transform_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    game_state before;
    game_state restored;
    uint8_t current[GAME_SAVE_BYTES];
    uint8_t v10[GAME_SAVE_BYTES];
    uint8_t v9[GAME_SAVE_BYTES];
    uint8_t report[128] = {0};
    uint32_t topology[FANTASY_WORLD_STATE_COUNT];
    uint32_t names[FANTASY_WORLD_STATE_COUNT];
    uint32_t encounters[FANTASY_WORLD_STATE_COUNT];
    uint32_t services[FANTASY_WORLD_STATE_COUNT];
    uint32_t visuals[FANTASY_WORLD_STATE_COUNT];
    uint32_t music[FANTASY_WORLD_STATE_COUNT];
    int encounter_counts[FANTASY_WORLD_STATE_COUNT] = {0};
    int service_counts[FANTASY_WORLD_STATE_COUNT] = {0};
    uint32_t world_changes_before;
    size_t offset = 0u;
    int traversal_cases = 0;
    int world;
    int zone;

    if (!test_phase5_world_events(error, error_size))
        return false;

    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world) {
        topology[world] = test_world_topology_crc(world);
        names[world] = test_world_names_crc(world);
        encounters[world] = test_world_encounters_crc(
            world, &encounter_counts[world]);
        services[world] = test_world_services_crc(
            world, &service_counts[world]);
        visuals[world] = test_world_visual_crc(world);
        music[world] = test_world_music_crc(world);
    }
    if (!test_world_signatures_are_distinct(topology) ||
        !test_world_signatures_are_distinct(names) ||
        !test_world_signatures_are_distinct(encounters) ||
        !test_world_signatures_are_distinct(services) ||
        !test_world_signatures_are_distinct(visuals) ||
        !test_world_signatures_are_distinct(music))
        return fail_test(
            error, error_size,
            "transformed world domain signatures are not distinct");

    game_init(&game);
    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world) {
        for (zone = 0; zone < FANTASY_ZONE_COUNT; ++zone) {
            const fantasy_zone_variant_data *variant =
                &FANTASY_ZONES[zone].variants[world];
            int start_x = -1;
            int start_y = -1;
            int dx = 0;
            int dy = 0;
            int y;
            int x;
            for (y = 0; y < GAME_WORLD_ROWS && start_x < 0; ++y)
                for (x = 0; x < GAME_WORLD_COLUMNS; ++x) {
                    static const int directions[4][2] = {
                        {1, 0}, {-1, 0}, {0, 1}, {0, -1}
                    };
                    int direction;
                    if (tile_terrain(variant->rows[y][x]) !=
                        FANTASY_TERRAIN_LAND)
                        continue;
                    for (direction = 0; direction < 4; ++direction) {
                        int next_x = x + directions[direction][0];
                        int next_y = y + directions[direction][1];
                        if (next_x < 0 ||
                            next_x >= GAME_WORLD_COLUMNS ||
                            next_y < 0 ||
                            next_y >= GAME_WORLD_ROWS ||
                            tile_terrain(
                                variant->rows[next_y][next_x]) !=
                                FANTASY_TERRAIN_LAND)
                            continue;
                        start_x = x;
                        start_y = y;
                        dx = directions[direction][0];
                        dy = directions[direction][1];
                        break;
                    }
                    if (start_x >= 0) break;
                }
            if (start_x < 0 ||
                !game_set_world_state(
                    &game, (fantasy_world_state)world,
                    zone, start_x, start_y))
                return fail_test(
                    error, error_size,
                    "world variant has no traversable runtime position");
            if (strcmp(game_zone_name(&game), variant->name) != 0 ||
                game.encounter_region != variant->encounter_region ||
                game_world_music(&game) != variant->music ||
                game_world_backdrop(&game) != variant->backdrop ||
                game_encounter_backdrop(&game) !=
                    (variant->encounter_region >= 0 ?
                     FANTASY_ENCOUNTER_REGIONS[
                         variant->encounter_region].backdrop :
                     variant->backdrop) ||
                game_move(&game, dx, dy) != GAME_EVENT_CONFIRM ||
                !game_validate(&game, NULL, 0u))
                return fail_test(
                    error, error_size,
                    "world variant traversal or presentation binding failed");
            traversal_cases++;
        }
    }
    if (traversal_cases !=
        FANTASY_WORLD_STATE_COUNT * FANTASY_ZONE_COUNT)
        return fail_test(
            error, error_size,
            "world traversal matrix did not visit every variant");

    if (!test_prepare_save_world(&game, NULL))
        return fail_test(
            error, error_size,
            "transformation retention fixture setup failed");
    before = game;
    world_changes_before = game.telemetry.world_changes;
    if (!game_set_world_state(
            &game, FANTASY_WORLD_MANYROAD, 0, 2, 2) ||
        game.world_state != FANTASY_WORLD_MANYROAD ||
        game.checkpoint_world != FANTASY_WORLD_OVERPRINT ||
        game.vehicle_mode != 0 ||
        game.party_zone[game.active_party_group] != 0 ||
        game.party_x[game.active_party_group] != 2 ||
        game.party_y[game.active_party_group] != 2 ||
        game.party_vehicle[game.active_party_group] != 0 ||
        game.encounter_region !=
            FANTASY_ZONES[0]
                .variants[FANTASY_WORLD_MANYROAD].encounter_region ||
        game_world_music(&game) != GAME_MUSIC_MANYROAD ||
        game_world_backdrop(&game) != 3 ||
        game.telemetry.world_changes != world_changes_before + 1u ||
        !test_transform_prior_state_equal(&before, &game) ||
        !game_validate(&game, NULL, 0u))
        return fail_test(
            error, error_size,
            "major transformation did not retain prior campaign state");

    if (game_save_encode(&game, current) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, current, sizeof current) ||
        restored.world_state != FANTASY_WORLD_MANYROAD ||
        restored.zone != 0 ||
        restored.player_x != 2 ||
        restored.player_y != 2 ||
        restored.encounter_region != game.encounter_region ||
        !test_transform_prior_state_equal(&game, &restored) ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(
            error, error_size,
            "current transformed save did not round-trip retained state");

    if (encode_save_version(&game, v10, UINT32_C(10)) !=
            GAME_SAVE_BYTES ||
        !game_save_decode(&restored, v10, sizeof v10) ||
        restored.world_state != FANTASY_WORLD_MANYROAD ||
        restored.checkpoint_world != FANTASY_WORLD_OVERPRINT ||
        restored.gil != game.gil ||
        restored.quest_stage != game.quest_stage ||
        restored.world_flags != game.world_flags ||
        memcmp(
            restored.inventory, game.inventory,
            sizeof game.inventory) != 0 ||
        restored.gear_owned != game.gear_owned ||
        memcmp(
            restored.gear_inventory, game.gear_inventory,
            sizeof game.gear_inventory) != 0 ||
        memcmp(
            restored.party, game.party,
            sizeof game.party) != 0 ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(
            error, error_size,
            "version-10 transformed save migration lost retained state");

    if (encode_save_version(&game, v9, UINT32_C(9)) !=
            GAME_SAVE_BYTES ||
        !game_save_decode(&restored, v9, sizeof v9) ||
        restored.world_state != FANTASY_WORLD_CROWNED ||
        restored.checkpoint_world != FANTASY_WORLD_CROWNED ||
        restored.gil != game.gil ||
        restored.quest_stage != game.quest_stage ||
        restored.world_flags != game.world_flags ||
        memcmp(
            restored.inventory, game.inventory,
            sizeof game.inventory) != 0 ||
        restored.gear_owned != game.gear_owned ||
        memcmp(
            restored.gear_inventory, game.gear_inventory,
            sizeof game.gear_inventory) != 0 ||
        memcmp(
            restored.party, game.party,
            sizeof game.party) != 0 ||
        restored.encounter_region !=
            FANTASY_ZONES[restored.zone]
                .variants[FANTASY_WORLD_CROWNED].encounter_region ||
        !game_validate(&restored, NULL, 0u))
        return fail_test(
            error, error_size,
            "version-9 world migration lost meaningful prior state");

    test_world_transform_report_field(
        report, &offset, UINT32_C(0x57545231));
    test_world_transform_report_field(
        report, &offset,
        (uint32_t)FANTASY_WORLD_STATE_COUNT << 16u |
        (uint32_t)FANTASY_ZONE_COUNT);
    test_world_transform_report_field(
        report, &offset, (uint32_t)traversal_cases);
    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world)
        test_world_transform_report_field(
            report, &offset, topology[world]);
    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world)
        test_world_transform_report_field(
            report, &offset, names[world]);
    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world)
        test_world_transform_report_field(
            report, &offset, encounters[world]);
    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world)
        test_world_transform_report_field(
            report, &offset, services[world]);
    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world)
        test_world_transform_report_field(
            report, &offset, visuals[world]);
    for (world = 0; world < FANTASY_WORLD_STATE_COUNT; ++world)
        test_world_transform_report_field(
            report, &offset, music[world]);
    test_world_transform_report_field(report, &offset, UINT32_C(1));
    test_world_transform_report_field(report, &offset, UINT32_C(0xff));
    test_world_transform_report_field(report, &offset, UINT32_C(0x7));
    test_world_transform_report_field(
        report, &offset,
        kilixstate_crc32(current, sizeof current));
    test_world_transform_report_field(
        report, &offset, kilixstate_crc32(v10, sizeof v10));
    test_world_transform_report_field(
        report, &offset, kilixstate_crc32(v9, sizeof v9));
    test_world_transform_report_field(
        report, &offset,
        (uint32_t)game.world_state << 24u |
        (uint32_t)game_world_music(&game) << 16u |
        (uint32_t)game_world_backdrop(&game) << 8u |
        (uint32_t)game.encounter_region);
    test_world_transform_report_field(
        report, &offset,
        (uint32_t)service_counts[0] << 16u |
        (uint32_t)service_counts[1] << 8u |
        (uint32_t)service_counts[2]);
    test_world_transform_report_field(
        report, &offset,
        (uint32_t)encounter_counts[0] << 16u |
        (uint32_t)encounter_counts[1] << 8u |
        (uint32_t)encounter_counts[2]);
    test_world_transform_report_field(
        report, &offset, game.telemetry.world_changes);
    test_world_transform_report_field(
        report, &offset,
        (uint32_t)GAME_MUSIC_TRACK_COUNT << 16u |
        (uint32_t)GAME_GRAPHICS_BACKDROP_COUNT);
    if (offset != sizeof report)
        return fail_test(
            error, error_size,
            "world transformation report field count is incomplete");
    if (hash) *hash = kilixstate_crc32(report, sizeof report);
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
    game->vehicle_mode = 0;
    game->party_vehicle[game->active_party_group] = 0;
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
    game.player_x = 4;
    game.player_y = 6;
    if (game_action(&game) == GAME_EVENT_NONE ||
        (game.world_flags & WORLD_FLAG_SKIFF) == 0u)
        return fail_test(error, error_size, "campaign path: skiff failed");
    if (!complete_test_dialogue(&game, 0, 14, 9, UINT32_C(4)) ||
        !complete_test_dialogue(&game, 1, 5, 7, UINT32_C(8)) ||
        !complete_test_dialogue(&game, 1, 13, 7, UINT32_C(16)) ||
        !complete_test_dialogue(
            &game, 2, 5, 9, GAME_WORLD_FLAG_FORMATION))
        return fail_test(error, error_size, "campaign path: middle quests failed");
    game.zone = 2;
    game.player_x = 18;
    game.player_y = 10;
    if (game_action(&game) != GAME_EVENT_ENCOUNTER) {
        return fail_test(error, error_size, "campaign path: sentinel missing");
    }
    for (tick = 0; tick < game.enemy_count; ++tick) {
        game.enemies[tick].hp = tick == 0 ? 1 : 0;
        if (tick != 0)
            game.enemy_atb[tick].phase = FANTASY_ATB_REMOVED;
    }
    if (!test_ready_party_actor(&game, FANTASY_JOB_KNIGHT) ||
        game_battle_command(&game, FANTASY_COMMAND_ATTACK) !=
            GAME_EVENT_ATTACK)
        return fail_test(error, error_size,
                         "campaign path: sentinel action failed");
    while (game.mode == GAME_MODE_ENCOUNTER) game_update(&game);
    if ((game.world_flags & UINT32_C(128)) == 0u)
        return fail_test(error, error_size, "campaign path: sentinel flag failed");
    if (!complete_test_dialogue(&game, 3, 13, 4, UINT32_C(512)) ||
        !complete_test_dialogue(&game, 4, 5, 9, UINT32_C(2048)))
        return fail_test(error, error_size, "campaign path: final quests failed");
    if (!game_set_world_state(
            &game, FANTASY_WORLD_CROWNED, 4, 17, 10) ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.event_script < 0 ||
        !drive_authored_event(&game, 256))
        return fail_test(error, error_size, "campaign path: final boss missing");
    if (game.mode != GAME_MODE_WORLD ||
        (game.world_flags & UINT32_C(4096)) == 0u ||
        (game.world_flags &
         (WORLD_FLAG_CAIRN | WORLD_FLAG_ROUTE_ANOMALIES)) !=
         (WORLD_FLAG_CAIRN | WORLD_FLAG_ROUTE_ANOMALIES) ||
        (game.cinematic_seen & UINT32_C(1)) == 0u ||
        game_roster_state(&game, FANTASY_ROSTER_CAIRN) !=
            FANTASY_ROSTER_STATE_GUEST ||
        game.quest_stage < 9)
        return fail_test(error, error_size, "campaign path: finale flag failed");
    game.player_x = 9;
    game.player_y = 6;
    if (game_action(&game) != GAME_EVENT_REST)
        return fail_test(error, error_size, "campaign path: final checkpoint failed");
    if (!test_run_script_event_id(
            &game, "event.lantern-cut-rescue", false, false) ||
        !test_run_script_event_id(
            &game, "event.reedmaze-weir", false, false) ||
        !test_run_script_event_id(
            &game, "event.drowned-registry", false, false) ||
        !test_run_script_event_id(
            &game, "event.blackwake-lighthouse", false, false) ||
        !test_run_script_event_id(
            &game, "event.blank-ink-disclosure", false, false) ||
        !test_run_script_event_id(
            &game, "event.census-of-rain", false, false) ||
        !test_run_script_event_id(
            &game, "event.missing-names", false, false) ||
        !test_run_script_event_id(
            &game, "event.meridian-route-crisis", false, false) ||
        !test_run_script_event_id(
            &game, "event.overprint-decision", false, false) ||
        !test_run_script_event_id(
            &game, "event.overprint-awakening", false, false))
        return fail_test(
            error, error_size,
            "campaign path: Open Margin or Census spine failed");
    if (game.world_state != FANTASY_WORLD_OVERPRINT ||
        game.quest_stage < 19 ||
        !game_story_flag(&game, "story.overprint-decision") ||
        !game_story_flag(&game, "world.overprint-active"))
        return fail_test(
            error, error_size,
            "campaign path: Overprint transition failed");
    if (!test_run_script_event_id(
            &game, "event.manyroad-overview", false, false) ||
        !test_run_script_event_id(
            &game, "event.rootward-consent", false, false) ||
        !test_run_script_event_id(
            &game, "event.tideward-witness", false, false) ||
        !test_run_script_event_id(
            &game, "event.skyward-revision", false, false) ||
        !test_run_script_event_id(
            &game, "event.pale-orchard-reunion", false, false) ||
        !test_run_plain_event_id(&game, "event.covenant-lumen") ||
        !test_run_plain_event_id(&game, "event.covenant-archive") ||
        !test_run_plain_event_id(&game, "event.covenant-bracken") ||
        !test_run_plain_event_id(&game, "event.covenant-sable") ||
        !test_run_plain_event_id(&game, "event.covenant-mosswake") ||
        !test_run_plain_event_id(&game, "event.covenant-orrery") ||
        !test_run_script_event_id(
            &game, "event.last-atlas-opening", false, false) ||
        !test_run_script_event_id(
            &game, "event.atlas-needle", false, false) ||
        !test_run_script_event_id(
            &game, "event.atlas-measure", false, false) ||
        !test_run_script_event_id(
            &game, "event.atlas-seal", false, false) ||
        !test_run_script_event_id(
            &game, "event.cairn-refusal", false, false) ||
        !test_run_script_event_id(
            &game, "event.last-atlas-confrontation", false, false))
        return fail_test(
            error, error_size,
            "campaign path: Manyroad or Last Atlas spine failed");
    if (game_protected_record_owned_count(
            &game, FANTASY_PROTECTED_KEY_GOOD) !=
            FANTASY_KEY_GOOD_COUNT ||
        game_protected_record_owned_count(
            &game, FANTASY_PROTECTED_COVENANT) != 6)
        return fail_test(
            error, error_size,
            "campaign path: protected key or covenant records diverged");
    if (game.world_state != FANTASY_WORLD_MANYROAD ||
        game.zone != 1 || game.quest_stage != 99 ||
        !game_story_flag(&game, "story.last-atlas-complete") ||
        !game_story_flag(&game, "ending.common-road") ||
        game_story_flag(&game, "ending.open-margin") ||
        game_story_flag(&game, "ending.living-atlas") ||
        game.cinematic_seen !=
            ((UINT32_C(1) << 11u) - UINT32_C(1)))
        return fail_test(
            error, error_size,
            "campaign path: common ending or traversable postgame failed");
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
