#include "production.h"

#include <stdio.h>
#include <string.h>

#define GAME_RUNTIME_LOG_HEADER "kilix-fantasy log v1\n"
#define GAME_RUNTIME_LOG_LINE_CAPACITY 64u

static const char *const RUNTIME_LOG_EVENTS[GAME_RUNTIME_LOG_EVENT_COUNT] = {
    "startup",
    "storage",
    "terminal",
    "recovery",
    "shutdown",
    "log-reset",
    "log-rotate"
};

static const char *const RUNTIME_LOG_STATUSES[GAME_RUNTIME_LOG_STATUS_COUNT] = {
    "ok",
    "unavailable",
    "recovered",
    "error",
    "signal"
};

static bool production_fail(
    char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static void production_put_u32(uint8_t *destination, uint32_t value)
{
    destination[0] = (uint8_t)(value & UINT32_C(0xff));
    destination[1] = (uint8_t)((value >> 8u) & UINT32_C(0xff));
    destination[2] = (uint8_t)((value >> 16u) & UINT32_C(0xff));
    destination[3] = (uint8_t)((value >> 24u) & UINT32_C(0xff));
}

static bool runtime_log_valid(
    const uint8_t *bytes, size_t byte_count, uint32_t *line_count)
{
    const size_t header_size = sizeof GAME_RUNTIME_LOG_HEADER - 1u;
    uint32_t lines = 0u;
    size_t index;
    if (!bytes || byte_count < header_size ||
        memcmp(bytes, GAME_RUNTIME_LOG_HEADER, header_size) != 0 ||
        bytes[byte_count - 1u] != (uint8_t)'\n')
        return false;
    for (index = 0u; index < byte_count; ++index) {
        if (bytes[index] == (uint8_t)'\n') {
            lines++;
        } else if (bytes[index] < (uint8_t)' ' ||
                   bytes[index] > (uint8_t)'~') {
            return false;
        }
    }
    if (line_count) *line_count = lines > 0u ? lines - 1u : 0u;
    return true;
}

static bool runtime_log_append(
    uint8_t *bytes, size_t *byte_count, uint32_t sequence,
    game_runtime_log_event event, game_runtime_log_status status)
{
    char line[GAME_RUNTIME_LOG_LINE_CAPACITY];
    int length;
    if (!bytes || !byte_count ||
        event < GAME_RUNTIME_LOG_STARTUP ||
        event >= GAME_RUNTIME_LOG_EVENT_COUNT ||
        status < GAME_RUNTIME_LOG_OK ||
        status >= GAME_RUNTIME_LOG_STATUS_COUNT)
        return false;
    length = snprintf(
        line, sizeof line, "%08u %s %s\n",
        sequence, RUNTIME_LOG_EVENTS[event], RUNTIME_LOG_STATUSES[status]);
    if (length < 0 || (size_t)length >= sizeof line ||
        *byte_count > GAME_RUNTIME_LOG_CAPACITY ||
        GAME_RUNTIME_LOG_CAPACITY - *byte_count < (size_t)length)
        return false;
    (void)memcpy(bytes + *byte_count, line, (size_t)length);
    *byte_count += (size_t)length;
    return true;
}

bool game_runtime_log_init(
    game_runtime_log *log, const char *base_directory)
{
    kilixstate_options options;
    if (!log) return false;
    (void)memset(log, 0, sizeof *log);
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "session.log";
    options.base_directory = base_directory;
    options.max_payload = GAME_RUNTIME_LOG_CAPACITY;
    options.format = KILIXSTATE_FORMAT_RAW;
    log->ready =
        kilixstate_store_init(&log->store, &options) == KILIXSTATE_OK;
    return log->ready;
}

void game_runtime_log_close(game_runtime_log *log)
{
    if (!log) return;
    if (log->ready) kilixstate_store_close(&log->store);
    log->ready = false;
}

bool game_runtime_log_remove(game_runtime_log *log)
{
    kilixstate_result result;
    if (!log || !log->ready) return false;
    result = kilixstate_remove(&log->store);
    return result == KILIXSTATE_OK || result == KILIXSTATE_NOT_FOUND;
}

bool game_runtime_log_record(
    game_runtime_log *log, game_runtime_log_event event,
    game_runtime_log_status status)
{
    uint8_t bytes[GAME_RUNTIME_LOG_CAPACITY];
    size_t byte_count = 0u;
    size_t header_size = sizeof GAME_RUNTIME_LOG_HEADER - 1u;
    uint32_t line_count = 0u;
    kilixstate_result loaded;
    bool reset = false;
    if (!log || !log->ready) return false;
    loaded = kilixstate_load(
        &log->store, bytes, sizeof bytes, &byte_count);
    if (loaded == KILIXSTATE_NOT_FOUND) {
        (void)memcpy(bytes, GAME_RUNTIME_LOG_HEADER, header_size);
        byte_count = header_size;
    } else if (loaded != KILIXSTATE_OK ||
               !runtime_log_valid(bytes, byte_count, &line_count)) {
        (void)memcpy(bytes, GAME_RUNTIME_LOG_HEADER, header_size);
        byte_count = header_size;
        line_count = 0u;
        reset = true;
    }
    if (reset) {
        if (!runtime_log_append(
                bytes, &byte_count, ++line_count,
                GAME_RUNTIME_LOG_RESET, GAME_RUNTIME_LOG_ERROR))
            return false;
    }
    if (!runtime_log_append(
            bytes, &byte_count, line_count + 1u, event, status)) {
        (void)memcpy(bytes, GAME_RUNTIME_LOG_HEADER, header_size);
        byte_count = header_size;
        line_count = 0u;
        if (!runtime_log_append(
                bytes, &byte_count, ++line_count,
                GAME_RUNTIME_LOG_ROTATE, GAME_RUNTIME_LOG_OK) ||
            !runtime_log_append(
                bytes, &byte_count, line_count + 1u, event, status))
            return false;
    }
    return kilixstate_save(
        &log->store, bytes, byte_count) == KILIXSTATE_OK;
}

bool game_runtime_log_snapshot(
    game_runtime_log *log, char *bytes, size_t capacity,
    size_t *byte_count)
{
    size_t loaded_size = 0u;
    uint32_t line_count;
    kilixstate_result loaded;
    if (byte_count) *byte_count = 0u;
    if (!log || !log->ready || !bytes || capacity < 2u)
        return false;
    loaded = kilixstate_load(
        &log->store, bytes, capacity - 1u, &loaded_size);
    if (loaded != KILIXSTATE_OK ||
        !runtime_log_valid(
            (const uint8_t *)bytes, loaded_size, &line_count))
        return false;
    bytes[loaded_size] = '\0';
    if (byte_count) *byte_count = loaded_size;
    return true;
}

static uint32_t soak_command_count(const game_state *game)
{
    uint32_t total = 0u;
    int command;
    for (command = 0; command < FANTASY_COMMAND_COUNT; ++command)
        total += game->telemetry.party_commands[command];
    return total;
}

bool game_soak_selftest(
    unsigned int hours, game_soak_result *result,
    char *error, size_t error_size)
{
    static const uint32_t validate_interval = UINT32_C(3600);
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t restored_payload[GAME_SAVE_BYTES];
    uint8_t report[GAME_SOAK_REPORT_BYTES] = {0};
    uint32_t mode_mask = 0u;
    uint32_t checkpoints = 0u;
    uint32_t encounters = 0u;
    uint32_t victories = 0u;
    uint32_t defeats = 0u;
    uint32_t commands = 0u;
    uint32_t campaigns = 0u;
    uint64_t battle_ticks = 0u;
    uint32_t total_ticks;
    uint32_t hour_tick;
    unsigned int hour;
    if (!result || hours == 0u ||
        hours > GAME_SOAK_QUALIFICATION_HOURS)
        return production_fail(
            error, error_size, "soak duration is outside the contract");
    if (hours > UINT32_MAX / GAME_SOAK_TICKS_PER_HOUR)
        return production_fail(
            error, error_size, "soak tick count overflowed");
    total_ticks = (uint32_t)hours * GAME_SOAK_TICKS_PER_HOUR;
    for (hour = 0u; hour < hours; ++hour) {
        uint32_t hour_mode_mask = 0u;
        uint32_t hour_commands;
        uint32_t campaign_hash = 0u;
        game_init(&game);
        if (!game_campaign_selftest(
                &campaign_hash, error, error_size) ||
            campaign_hash != GAME_EXPECTED_CAMPAIGN_CRC)
            return production_fail(
                error, error_size,
                "soak campaign replay diverged");
        campaigns++;
        for (hour_tick = 0u;
             hour_tick < GAME_SOAK_TICKS_PER_HOUR; ++hour_tick) {
            game_autopilot(&game);
            game_update(&game);
            if (game.mode >= GAME_MODE_WORLD &&
                game.mode <= GAME_MODE_INVENTORY) {
                uint32_t mode_bit =
                    UINT32_C(1) << (unsigned int)game.mode;
                mode_mask |= mode_bit;
                hour_mode_mask |= mode_bit;
            } else {
                return production_fail(
                    error, error_size, "soak entered an invalid mode");
            }
            if ((hour_tick + 1u) % validate_interval == 0u &&
                !game_validate(&game, error, error_size))
                return false;
        }
        hour_commands = soak_command_count(&game);
        if ((hour_mode_mask &
             (UINT32_C(1) << GAME_MODE_WORLD)) == 0u ||
            (hour_mode_mask &
             (UINT32_C(1) << GAME_MODE_ENCOUNTER)) == 0u ||
            game.telemetry.encounters_started == 0u ||
            game.telemetry.battle_ticks == 0u ||
            hour_commands == 0u ||
            game.telemetry.victories + game.telemetry.defeats == 0u ||
            !game_validate(&game, error, error_size)) {
            if (error && error_size > 0u)
                (void)snprintf(
                    error, error_size,
                    "soak hour=%u modes=%08x encounters=%u battle=%llu "
                    "commands=%u victories=%u defeats=%u",
                    hour + 1u, hour_mode_mask,
                    game.telemetry.encounters_started,
                    (unsigned long long)game.telemetry.battle_ticks,
                    hour_commands, game.telemetry.victories,
                    game.telemetry.defeats);
            return false;
        }
        if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(
                &restored, payload, sizeof payload) ||
            game_save_encode(
                &restored, restored_payload) != GAME_SAVE_BYTES ||
            memcmp(payload, restored_payload, sizeof payload) != 0)
            return production_fail(
                error, error_size,
                "soak save checkpoint did not round trip");
        production_put_u32(
            report + 32u + (size_t)hour * 4u,
            kilixstate_crc32(payload, sizeof payload) ^ campaign_hash);
        checkpoints++;
        encounters += game.telemetry.encounters_started;
        victories += game.telemetry.victories;
        defeats += game.telemetry.defeats;
        commands += hour_commands;
        battle_ticks += game.telemetry.battle_ticks;
    }
    production_put_u32(report, UINT32_C(0x534f414b));
    production_put_u32(
        report + 4u, GAME_RUNTIME_LOG_SCHEMA_VERSION);
    production_put_u32(report + 8u, (uint32_t)hours);
    production_put_u32(report + 12u, total_ticks);
    production_put_u32(report + 16u, encounters);
    production_put_u32(
        report + 20u,
        victories << 16u | (defeats & UINT32_C(0xffff)));
    production_put_u32(report + 24u, commands);
    production_put_u32(report + 28u, mode_mask);
    result->hash = kilixstate_crc32(report, sizeof report);
    result->hours = (uint32_t)hours;
    result->ticks = total_ticks;
    result->encounters = encounters;
    result->victories = victories;
    result->defeats = defeats;
    result->commands = commands;
    result->campaigns = campaigns;
    result->battle_ticks = battle_ticks;
    result->modes = mode_mask;
    result->checkpoints = checkpoints;
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}
