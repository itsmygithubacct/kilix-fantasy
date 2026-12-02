#include "save_system.h"

#include <stdio.h>
#include <string.h>

static const char *const SAVE_ENTRY_FILENAMES[GAME_SAVE_ENTRY_COUNT] = {
    "slot-1.save", "slot-2.save", "slot-3.save",
    "autosave.save", "recovery.save"
};

static bool init_state_store_named(
    kilixstate_store *store, const char *base, const char *filename)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = filename;
    options.max_payload = GAME_SAVE_BYTES;
    options.base_directory = base;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

bool game_save_legacy_store_init(kilixstate_store *store, const char *base)
{
    return init_state_store_named(store, base, "campaign.save");
}

void game_save_system_close(game_save_system *system)
{
    int index;
    if (!system) return;
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        if (system->entry_ready[index])
            kilixstate_store_close(&system->entries[index]);
        system->entry_ready[index] = false;
    }
    if (system->legacy_ready)
        kilixstate_store_close(&system->legacy);
    system->legacy_ready = false;
    system->ready = false;
}

bool game_save_system_init(
    game_save_system *system, const char *base_directory)
{
    int index;
    if (!system) return false;
    (void)memset(system, 0, sizeof *system);
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        if (!init_state_store_named(
                &system->entries[index], base_directory,
                SAVE_ENTRY_FILENAMES[index])) {
            game_save_system_close(system);
            return false;
        }
        system->entry_ready[index] = true;
    }
    if (!game_save_legacy_store_init(&system->legacy, base_directory)) {
        game_save_system_close(system);
        return false;
    }
    system->legacy_ready = true;
    system->ready = true;
    return true;
}

static void game_save_preview_set(
    game_save_preview *preview, game_save_preview_status status)
{
    if (!preview) return;
    (void)memset(preview, 0, sizeof *preview);
    preview->status = status;
}

void game_save_system_refresh(
    game_save_system *system, game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    int index;
    if (!game) return;
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        game_save_preview *preview = &game->save_previews[index];
        game_state loaded;
        kilixstate_result result;
        if (!system || !system->ready ||
            !system->entry_ready[index]) {
            game_save_preview_set(
                preview, GAME_SAVE_PREVIEW_UNAVAILABLE);
            continue;
        }
        game_init(&loaded);
        result = game_load_store(&system->entries[index], &loaded);
        if (result == KILIXSTATE_NOT_FOUND) {
            game_save_preview_set(preview, GAME_SAVE_PREVIEW_EMPTY);
            continue;
        }
        if (result != KILIXSTATE_OK) {
            game_save_preview_set(
                preview, result == KILIXSTATE_CORRUPT ?
                GAME_SAVE_PREVIEW_CORRUPT :
                GAME_SAVE_PREVIEW_UNAVAILABLE);
            continue;
        }
        game_save_preview_set(preview, GAME_SAVE_PREVIEW_VALID);
        preview->tick = loaded.tick;
        preview->steps = loaded.steps;
        preview->quest_stage = loaded.quest_stage;
        preview->leader_roster_id = loaded.party[0].roster_id;
        preview->leader_level = loaded.party[0].level;
        preview->world_state = loaded.world_state;
        (void)snprintf(
            preview->location, sizeof preview->location, "%s",
            game_zone_name(&loaded));
        if (game_save_encode(&loaded, payload) != GAME_SAVE_BYTES) {
            game_save_preview_set(
                preview, GAME_SAVE_PREVIEW_CORRUPT);
            continue;
        }
        preview->payload_crc =
            kilixstate_crc32(payload, sizeof payload);
    }
}

kilixstate_result game_save_system_manual_save(
    game_save_system *system, int entry, const game_state *game)
{
    if (!system || !system->ready)
        return KILIXSTATE_NOT_INITIALIZED;
    if (!game || entry < 0 ||
        entry >= GAME_MANUAL_SAVE_SLOT_COUNT)
        return KILIXSTATE_INVALID;
    return game_save_store(&system->entries[entry], game);
}

kilixstate_result game_save_system_load(
    game_save_system *system, int entry, game_state *game)
{
    if (!system || !system->ready)
        return KILIXSTATE_NOT_INITIALIZED;
    if (!game || entry < 0 || entry >= GAME_SAVE_ENTRY_COUNT)
        return KILIXSTATE_INVALID;
    return game_load_store(&system->entries[entry], game);
}

static bool game_save_snapshot(
    const game_state *game, game_state *snapshot)
{
    if (!game || !snapshot) return false;
    *snapshot = *game;
    if (snapshot->input_system_open ==
        GAME_INPUT_OVERLAY_FIELD_GUIDE) {
        (void)game_close_field_guide(snapshot);
    }
    if (snapshot->input_system_open ==
        GAME_INPUT_OVERLAY_SAVE_BROWSER) {
        (void)game_close_save_browser(snapshot);
    }
    if (snapshot->input_system_open == GAME_INPUT_OVERLAY_SYSTEM) {
        (void)game_close_system_menu(snapshot);
    } else if (snapshot->input_system_open ==
               GAME_INPUT_OVERLAY_BATTLE_SETTINGS) {
        (void)game_close_battle_settings(snapshot);
    } else if (snapshot->input_system_open ==
               GAME_INPUT_OVERLAY_SETTINGS) {
        (void)game_close_settings(snapshot);
    } else if (snapshot->input_system_open ==
               GAME_INPUT_OVERLAY_AIR_DESTINATIONS) {
        (void)game_close_air_destinations(snapshot);
    }
    return snapshot->input_system_open == GAME_INPUT_OVERLAY_NONE &&
           game_validate(snapshot, NULL, 0u);
}

kilixstate_result game_save_system_autosave(
    game_save_system *system, const game_state *game)
{
    game_state previous;
    game_state snapshot;
    kilixstate_result loaded;
    kilixstate_result saved;
    if (!system || !system->ready)
        return KILIXSTATE_NOT_INITIALIZED;
    if (!game_save_snapshot(game, &snapshot))
        return KILIXSTATE_INVALID;
    game_init(&previous);
    loaded = game_load_store(
        &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], &previous);
    if (loaded == KILIXSTATE_OK) {
        saved = game_save_store(
            &system->entries[GAME_SAVE_ENTRY_RECOVERY], &previous);
        if (saved != KILIXSTATE_OK) return saved;
    }
    return game_save_store(
        &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], &snapshot);
}

kilixstate_result game_save_system_startup_load(
    game_save_system *system, game_state *game)
{
    kilixstate_result autosave_result;
    kilixstate_result recovery_result;
    kilixstate_result legacy_result;
    if (!system || !system->ready || !game)
        return KILIXSTATE_NOT_INITIALIZED;
    autosave_result = game_load_store(
        &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], game);
    if (autosave_result == KILIXSTATE_OK) {
        game_save_system_refresh(system, game);
        return KILIXSTATE_OK;
    }
    recovery_result = game_load_store(
        &system->entries[GAME_SAVE_ENTRY_RECOVERY], game);
    if (recovery_result == KILIXSTATE_OK) {
        (void)game_save_store(
            &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], game);
        game_save_system_refresh(system, game);
        return KILIXSTATE_OK;
    }
    legacy_result = game_load_store(&system->legacy, game);
    if (legacy_result == KILIXSTATE_OK) {
        (void)game_save_store(
            &system->entries[GAME_SAVE_ENTRY_AUTOSAVE], game);
        game_save_system_refresh(system, game);
        return KILIXSTATE_OK;
    }
    game_save_system_refresh(system, game);
    if (autosave_result != KILIXSTATE_NOT_FOUND)
        return autosave_result;
    if (recovery_result != KILIXSTATE_NOT_FOUND)
        return recovery_result;
    return legacy_result;
}

bool game_save_system_remove_all(game_save_system *system)
{
    kilixstate_result result;
    bool success = true;
    int index;
    if (!system || !system->ready) return false;
    for (index = 0; index < GAME_SAVE_ENTRY_COUNT; ++index) {
        result = kilixstate_remove(&system->entries[index]);
        if (result != KILIXSTATE_OK &&
            result != KILIXSTATE_NOT_FOUND)
            success = false;
    }
    result = kilixstate_remove(&system->legacy);
    if (result != KILIXSTATE_OK &&
        result != KILIXSTATE_NOT_FOUND)
        success = false;
    return success;
}

