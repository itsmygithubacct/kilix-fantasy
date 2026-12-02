#include "game.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>

#if defined(__GNUC__) || defined(__clang__)
#define TELEMETRY_PRINTF_FORMAT \
    __attribute__((format(printf, 2, 3)))
#else
#define TELEMETRY_PRINTF_FORMAT
#endif

typedef struct telemetry_writer {
    char *data;
    size_t capacity;
    size_t length;
    bool valid;
} telemetry_writer;

static void telemetry_append(telemetry_writer *writer,
                             const char *format, ...)
    TELEMETRY_PRINTF_FORMAT;

static void telemetry_append(telemetry_writer *writer,
                             const char *format, ...)
{
    va_list arguments;
    int written;
    size_t remaining;
    if (!writer || !writer->valid || !format ||
        writer->length >= writer->capacity) {
        if (writer) writer->valid = false;
        return;
    }
    remaining = writer->capacity - writer->length;
    va_start(arguments, format);
    written = vsnprintf(
        writer->data + writer->length, remaining, format, arguments);
    va_end(arguments);
    if (written < 0 || (size_t)written >= remaining) {
        writer->valid = false;
        return;
    }
    writer->length += (size_t)written;
}

static void telemetry_u32_array(telemetry_writer *writer,
                                const uint32_t *values, size_t count)
{
    size_t index;
    telemetry_append(writer, "[");
    for (index = 0u; index < count; ++index)
        telemetry_append(
            writer, index == 0u ? "%" PRIu32 : ",%" PRIu32,
            values[index]);
    telemetry_append(writer, "]");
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

static uint32_t current_story_flag_count(const game_state *game)
{
    uint32_t count;
    int index;
    if (!game) return 0u;
    count = telemetry_bit_count(game->world_flags);
    for (index = 0;
         index < FANTASY_STORY_FLAG_WORD_COUNT - 1; ++index)
        count += telemetry_bit_count(game->extended_flags[index]);
    return count;
}

static uint32_t reported_story_flags_gained(const game_state *game)
{
    uint32_t count;
    int index;
    if (!game) return 0u;
    count = game->telemetry.story_flags_gained;
    for (index = 0; index < FANTASY_STORY_FLAG_WORD_COUNT; ++index) {
        uint32_t current =
            index == 0 ? game->world_flags :
            game->extended_flags[index - 1];
        count += telemetry_bit_count(
            current &
            ~game->telemetry.observed_story_flags[index]);
    }
    return count;
}

size_t game_telemetry_format(const game_state *game, char *report,
                             size_t report_size)
{
    const fantasy_telemetry *telemetry;
    telemetry_writer writer = {
        report, report_size, 0u, report != NULL && report_size > 0u
    };
    uint32_t maximum_quest_stage;
    if (!game || !writer.valid) return 0u;
    telemetry = &game->telemetry;
    maximum_quest_stage = telemetry->maximum_quest_stage;
    if (game->quest_stage > 0 &&
        (uint32_t)game->quest_stage > maximum_quest_stage)
        maximum_quest_stage = (uint32_t)game->quest_stage;
    telemetry_append(
        &writer,
        "{\"schema_version\":%u,\"game\":\"kilix-fantasy\","
        "\"scope\":\"explicit-local-session\","
        "\"privacy\":{\"network\":false,\"timestamps\":false,"
        "\"free_text\":false,\"catalog_indices_only\":true},"
        "\"catalog_dimensions\":{\"commands\":%d,\"roster\":%d,"
        "\"gear\":%d,\"summons\":%d},"
        "\"time\":{\"ticks\":%" PRIu64 ",\"battle_ticks\":%" PRIu64
        "},"
        "\"atb\":{\"ready_wait_ticks\":%" PRIu64
        ",\"enemy_ready_ticks\":%" PRIu64
        ",\"low_hp_ticks\":%" PRIu64
        ",\"enemy_actions\":%" PRIu32
        ",\"maximum_ready_queue\":%" PRIu32 "},"
        "\"commands\":",
        GAME_TELEMETRY_SCHEMA_VERSION,
        FANTASY_COMMAND_COUNT, FANTASY_ROSTER_COUNT,
        FANTASY_GEAR_COUNT, FANTASY_SUMMON_COUNT,
        telemetry->session_ticks, telemetry->battle_ticks,
        telemetry->ready_wait_ticks, telemetry->enemy_ready_ticks,
        telemetry->low_hp_ticks, telemetry->enemy_actions,
        telemetry->maximum_ready_queue);
    telemetry_u32_array(
        &writer, telemetry->party_commands, FANTASY_COMMAND_COUNT);
    telemetry_append(&writer, ",\"builds\":{\"roster_encounters\":");
    telemetry_u32_array(
        &writer, telemetry->roster_encounters, FANTASY_ROSTER_COUNT);
    telemetry_append(&writer, ",\"gear_encounters\":");
    telemetry_u32_array(
        &writer, telemetry->gear_encounters, FANTASY_GEAR_COUNT);
    telemetry_append(&writer, ",\"summon_encounters\":");
    telemetry_u32_array(
        &writer, telemetry->summon_encounters, FANTASY_SUMMON_COUNT);
    telemetry_append(
        &writer,
        "},\"learning\":{\"xp_awarded\":%" PRIu64
        ",\"points_awarded\":%" PRIu64
        ",\"spell_progress_gained\":%" PRIu64
        ",\"level_ups\":%" PRIu32
        ",\"catchup_levels\":%" PRIu32
        ",\"spells_learned\":%" PRIu32 "},"
        "\"economy\":{\"marks_earned\":%" PRIu64
        ",\"marks_spent\":%" PRIu64
        ",\"defeat_marks_lost\":%" PRIu64
        ",\"purchases\":%" PRIu32
        ",\"inn_visits\":%" PRIu32
        ",\"items_acquired\":%" PRIu32
        ",\"gear_acquired\":%" PRIu32 "},"
        "\"progression\":{\"events_completed\":%" PRIu32
        ",\"story_flags_gained\":%" PRIu32
        ",\"story_flags_set\":%" PRIu32
        ",\"cinematics_completed\":%" PRIu32
        ",\"world_changes\":%" PRIu32
        ",\"maximum_quest_stage\":%" PRIu32
        ",\"current_quest_stage\":%d,\"current_world\":%d},"
        "\"outcomes\":{\"encounters\":%" PRIu32
        ",\"victories\":%" PRIu32
        ",\"defeats\":%" PRIu32
        ",\"escapes\":%" PRIu32
        ",\"knockouts\":%" PRIu32 "}}\n",
        telemetry->xp_awarded, telemetry->learning_points_awarded,
        telemetry->spell_progress_gained, telemetry->level_ups,
        telemetry->catchup_levels, telemetry->spells_learned,
        telemetry->marks_earned, telemetry->marks_spent,
        telemetry->defeat_marks_lost, telemetry->purchases,
        telemetry->inn_visits, telemetry->items_acquired,
        telemetry->gear_acquired, telemetry->events_completed,
        reported_story_flags_gained(game), current_story_flag_count(game),
        telemetry->cinematics_completed, telemetry->world_changes,
        maximum_quest_stage, game->quest_stage, (int)game->world_state,
        telemetry->encounters_started, telemetry->victories,
        telemetry->defeats, telemetry->escapes, telemetry->knockouts);
    if (!writer.valid) {
        report[0] = '\0';
        return 0u;
    }
    return writer.length;
}

#undef TELEMETRY_PRINTF_FORMAT
