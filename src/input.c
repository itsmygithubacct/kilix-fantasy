#include "input.h"
#include "localization.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const ACTION_NAMES[GAME_INPUT_ACTION_COUNT] = {
    "up", "down", "left", "right", "confirm", "cancel",
    "detail", "context", "command-previous", "command-next",
    "menu", "formation", "chronicle", "party", "vehicle",
    "accessibility", "begin-battle", "atb-mode", "pause", "target",
    "unique", "speed-down", "speed-up", "message-down", "message-up",
    "save", "load", "quit", "command-1", "command-2", "command-3",
    "command-4", "command-5", "command-6", "command-7", "command-8",
    "signature-1", "signature-2", "signature-3", "signature-4",
    "withdraw"
};

const char *game_input_action_name(game_input_action action)
{
    return action >= GAME_INPUT_UP && action < GAME_INPUT_ACTION_COUNT ?
           ACTION_NAMES[(int)action] : "unknown";
}

static bool bind_key(kittyin_action_map *map, game_input_action action,
                     uint32_t key, uint32_t modifiers)
{
    return kittyin_action_map_bind_key(
        map, (uint16_t)action, key, modifiers);
}

static bool bind_button(kittyin_action_map *map, game_input_action action,
                        uint8_t button)
{
    return kittyin_action_map_bind_gamepad_button(
        map, (uint16_t)action, KITTYIN_GAMEPAD_ANY, button);
}

static bool bind_axis(kittyin_action_map *map, game_input_action action,
                      uint8_t axis, int direction)
{
    return kittyin_action_map_bind_gamepad_axis(
        map, (uint16_t)action, KITTYIN_GAMEPAD_ANY, axis, direction);
}

static bool bind_default_actions(kittyin_action_map *map)
{
    bool valid = true;

    valid = bind_key(map, GAME_INPUT_UP, KITTYKB_KEY_UP, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_UP, (uint32_t)'w', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_DOWN, KITTYKB_KEY_DOWN, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_DOWN, (uint32_t)'s', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_LEFT, KITTYKB_KEY_LEFT, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_LEFT, (uint32_t)'a', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_RIGHT, KITTYKB_KEY_RIGHT, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_RIGHT, (uint32_t)'d', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_CONFIRM, KITTYKB_KEY_ENTER, 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_CONFIRM, (uint32_t)' ', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_CANCEL, KITTYKB_KEY_ESCAPE, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_DETAIL, (uint32_t)'r', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_CONTEXT, (uint32_t)'e', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_MENU, (uint32_t)'i', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_FORMATION, (uint32_t)'f', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_CHRONICLE, (uint32_t)'c', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_PARTY, (uint32_t)'g', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_VEHICLE, (uint32_t)'v', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_ACCESSIBILITY, (uint32_t)'h', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_BEGIN_BATTLE, (uint32_t)'b', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_ATB_MODE, (uint32_t)'m', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_PAUSE, (uint32_t)'p', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_TARGET, (uint32_t)'t', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_UNIQUE, (uint32_t)'u', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_SPEED_DOWN, (uint32_t)'[', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_SPEED_UP, (uint32_t)']', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_MESSAGE_DOWN, (uint32_t)',', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_MESSAGE_UP, (uint32_t)'.', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_SAVE, KITTYKB_KEY_F5, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_LOAD, KITTYKB_KEY_F9, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_QUIT, (uint32_t)'q', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_WITHDRAW, KITTYKB_KEY_BACKSPACE, 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_1, (uint32_t)'1', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_2, (uint32_t)'2', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_3, (uint32_t)'3', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_4, (uint32_t)'4', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_5, (uint32_t)'5', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_6, (uint32_t)'6', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_7, (uint32_t)'7', 0u) && valid;
    valid = bind_key(map, GAME_INPUT_COMMAND_8, (uint32_t)'8', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_SIGNATURE_1, (uint32_t)'z', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_SIGNATURE_2, (uint32_t)'x', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_SIGNATURE_3, (uint32_t)'c', 0u) && valid;
    valid = bind_key(
        map, GAME_INPUT_SIGNATURE_4, (uint32_t)'v', 0u) && valid;

    valid = bind_axis(map, GAME_INPUT_LEFT, 0u, -1) && valid;
    valid = bind_axis(map, GAME_INPUT_RIGHT, 0u, 1) && valid;
    valid = bind_axis(map, GAME_INPUT_UP, 1u, -1) && valid;
    valid = bind_axis(map, GAME_INPUT_DOWN, 1u, 1) && valid;
    valid = bind_axis(map, GAME_INPUT_LEFT, 6u, -1) && valid;
    valid = bind_axis(map, GAME_INPUT_RIGHT, 6u, 1) && valid;
    valid = bind_axis(map, GAME_INPUT_UP, 7u, -1) && valid;
    valid = bind_axis(map, GAME_INPUT_DOWN, 7u, 1) && valid;
    valid = bind_button(map, GAME_INPUT_CONFIRM, 0u) && valid;
    valid = bind_button(map, GAME_INPUT_CANCEL, 1u) && valid;
    valid = bind_button(map, GAME_INPUT_DETAIL, 2u) && valid;
    valid = bind_button(map, GAME_INPUT_CONTEXT, 3u) && valid;
    valid = bind_button(map, GAME_INPUT_COMMAND_PREVIOUS, 4u) && valid;
    valid = bind_button(map, GAME_INPUT_COMMAND_NEXT, 5u) && valid;
    valid = bind_button(map, GAME_INPUT_CHRONICLE, 6u) && valid;
    valid = bind_button(map, GAME_INPUT_MENU, 7u) && valid;
    valid = bind_button(map, GAME_INPUT_ACCESSIBILITY, 8u) && valid;
    valid = bind_button(map, GAME_INPUT_PARTY, 9u) && valid;
    valid = bind_button(map, GAME_INPUT_VEHICLE, 10u) && valid;
    return valid;
}

bool game_input_init(game_input *input)
{
    if (input == NULL) return false;
    (void)memset(input, 0, sizeof *input);
    kittyin_action_map_init(&input->actions);
    kittyin_gamepads_init(&input->gamepads);
    input->initialized = bind_default_actions(&input->actions);
    return input->initialized;
}

void game_input_shutdown(game_input *input)
{
    if (input == NULL) return;
    kittyin_gamepads_close(&input->gamepads);
    input->initialized = false;
}

static char *trim_text(char *text)
{
    char *end;

    while (text != NULL && isspace((unsigned char)*text) != 0) ++text;
    if (text == NULL || *text == '\0') return text;
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1]) != 0) --end;
    *end = '\0';
    return text;
}

static void uppercase_ascii(char *text)
{
    size_t index;

    if (text == NULL) return;
    for (index = 0u; text[index] != '\0'; ++index)
        text[index] = (char)toupper((unsigned char)text[index]);
}

static bool parse_bounded_integer(const char *text, long minimum,
                                  long maximum, long *value)
{
    char *end = NULL;
    long parsed;

    if (text == NULL || text[0] == '\0' || value == NULL) return false;
    errno = 0;
    parsed = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        parsed < minimum || parsed > maximum) return false;
    *value = parsed;
    return true;
}

static bool parse_key_name(const char *name, uint32_t *key)
{
    static const struct {
        const char *name;
        uint32_t key;
    } named[] = {
        {"UP", KITTYKB_KEY_UP}, {"DOWN", KITTYKB_KEY_DOWN},
        {"LEFT", KITTYKB_KEY_LEFT}, {"RIGHT", KITTYKB_KEY_RIGHT},
        {"ENTER", KITTYKB_KEY_ENTER}, {"ESCAPE", KITTYKB_KEY_ESCAPE},
        {"SPACE", (uint32_t)' '}, {"TAB", KITTYKB_KEY_TAB},
        {"BACKSPACE", KITTYKB_KEY_BACKSPACE},
        {"LBRACKET", (uint32_t)'['}, {"RBRACKET", (uint32_t)']'},
        {"COMMA", (uint32_t)','}, {"PERIOD", (uint32_t)'.'}
    };
    size_t index;

    if (name == NULL || key == NULL) return false;
    for (index = 0u; index < sizeof named / sizeof named[0]; ++index)
        if (strcmp(name, named[index].name) == 0) {
            *key = named[index].key;
            return true;
        }
    if (name[0] == 'F' && name[1] != '\0') {
        long function;

        if (parse_bounded_integer(name + 1, 1, 12, &function)) {
            *key = (uint32_t)KITTYKB_KEY_F1 +
                   (uint32_t)(function - 1);
            return true;
        }
    }
    if (name[0] != '\0' && name[1] == '\0') {
        unsigned char character = (unsigned char)name[0];

        if (character >= (unsigned char)'A' &&
            character <= (unsigned char)'Z')
            character = (unsigned char)tolower(character);
        *key = (uint32_t)character;
        return true;
    }
    return false;
}

static bool parse_key_binding(const char *token, uint32_t *key,
                              uint32_t *modifiers)
{
    char copy[80];
    char *cursor;
    char *separator;
    size_t length;

    if (token == NULL || key == NULL || modifiers == NULL) return false;
    length = strlen(token);
    if (length == 0u || length >= sizeof copy) return false;
    (void)memcpy(copy, token, length + 1u);
    uppercase_ascii(copy);
    *modifiers = 0u;
    cursor = copy;
    while ((separator = strchr(cursor, '+')) != NULL) {
        *separator = '\0';
        if (strcmp(cursor, "CTRL") == 0)
            *modifiers |= KITTYKB_MOD_CTRL;
        else if (strcmp(cursor, "SHIFT") == 0)
            *modifiers |= KITTYKB_MOD_SHIFT;
        else if (strcmp(cursor, "ALT") == 0)
            *modifiers |= KITTYKB_MOD_ALT;
        else if (strcmp(cursor, "SUPER") == 0)
            *modifiers |= KITTYKB_MOD_SUPER;
        else
            return false;
        cursor = separator + 1;
    }
    return parse_key_name(cursor, key);
}

static bool parse_controller_binding(const char *token, uint8_t *control,
                                     int *direction, bool *axis)
{
    char copy[40];
    char *end = NULL;
    long parsed;
    size_t length;

    if (token == NULL || control == NULL ||
        direction == NULL || axis == NULL) return false;
    length = strlen(token);
    if (length < 2u || length >= sizeof copy) return false;
    (void)memcpy(copy, token, length + 1u);
    uppercase_ascii(copy);
    errno = 0;
    parsed = strtol(copy + 1, &end, 10);
    if (errno != 0 || end == copy + 1 ||
        parsed < 0 || parsed > UINT8_MAX) return false;
    if (copy[0] == 'B' && *end == '\0') {
        *control = (uint8_t)parsed;
        *direction = 0;
        *axis = false;
        return true;
    }
    if (copy[0] == 'A' &&
        (end[0] == '-' || end[0] == '+') && end[1] == '\0') {
        *control = (uint8_t)parsed;
        *direction = end[0] == '-' ? -1 : 1;
        *axis = true;
        return true;
    }
    return false;
}

static int action_by_name(const char *name)
{
    int action;

    for (action = 0; action < GAME_INPUT_ACTION_COUNT; ++action)
        if (strcmp(name, ACTION_NAMES[action]) == 0) return action;
    return -1;
}

static bool bind_config_list(kittyin_action_map *map, int action,
                             kittyin_device_kind device, const char *value)
{
    char copy[224];
    char *cursor;
    size_t length;
    bool any = false;

    if (map == NULL || action < 0 || action >= GAME_INPUT_ACTION_COUNT ||
        value == NULL) return false;
    length = strlen(value);
    if (length == 0u || length >= sizeof copy) return false;
    (void)memcpy(copy, value, length + 1u);
    (void)kittyin_action_map_unbind(
        map, (uint16_t)action, device);
    cursor = copy;
    while (cursor != NULL) {
        char *separator = strchr(cursor, ',');
        char *token;

        if (separator != NULL) *separator = '\0';
        token = trim_text(cursor);
        if (token == NULL || token[0] == '\0') return false;
        if (strcmp(token, "none") == 0 ||
            strcmp(token, "NONE") == 0) {
            if (any || separator != NULL) return false;
            return true;
        }
        if (device == KITTYIN_DEVICE_KEYBOARD) {
            uint32_t key;
            uint32_t modifiers;

            if (!parse_key_binding(token, &key, &modifiers) ||
                !kittyin_action_map_bind_key(
                    map, (uint16_t)action, key, modifiers))
                return false;
        } else {
            uint8_t control;
            int direction;
            bool axis;

            if (!parse_controller_binding(
                    token, &control, &direction, &axis))
                return false;
            if (axis) {
                if (!kittyin_action_map_bind_gamepad_axis(
                        map, (uint16_t)action, KITTYIN_GAMEPAD_ANY,
                        control, direction))
                    return false;
            } else if (!kittyin_action_map_bind_gamepad_button(
                           map, (uint16_t)action, KITTYIN_GAMEPAD_ANY,
                           control)) {
                return false;
            }
        }
        any = true;
        cursor = separator != NULL ? separator + 1 : NULL;
    }
    return any;
}

static bool config_required_bindings(const kittyin_action_map *map)
{
    static const game_input_action keyboard[] = {
        GAME_INPUT_UP, GAME_INPUT_DOWN, GAME_INPUT_LEFT, GAME_INPUT_RIGHT,
        GAME_INPUT_CONFIRM, GAME_INPUT_CANCEL, GAME_INPUT_MENU
    };
    static const game_input_action controller[] = {
        GAME_INPUT_UP, GAME_INPUT_DOWN, GAME_INPUT_LEFT, GAME_INPUT_RIGHT,
        GAME_INPUT_CONFIRM, GAME_INPUT_CANCEL, GAME_INPUT_DETAIL,
        GAME_INPUT_CONTEXT, GAME_INPUT_COMMAND_PREVIOUS,
        GAME_INPUT_COMMAND_NEXT, GAME_INPUT_MENU
    };
    size_t index;

    for (index = 0u; index < sizeof keyboard / sizeof keyboard[0]; ++index)
        if (!kittyin_action_map_has_binding(
                map, (uint16_t)keyboard[index],
                KITTYIN_DEVICE_KEYBOARD))
            return false;
    for (index = 0u;
         index < sizeof controller / sizeof controller[0]; ++index)
        if (!kittyin_action_map_has_binding(
                map, (uint16_t)controller[index],
                KITTYIN_DEVICE_GAMEPAD))
            return false;
    return true;
}

static void set_config_error(char *error, size_t error_size,
                             size_t line, const char *message)
{
    if (error == NULL || error_size == 0u) return;
    if (line > 0u)
        (void)snprintf(
            error, error_size, "controls line %zu: %s", line, message);
    else
        (void)snprintf(error, error_size, "%s", message);
}

static bool apply_config_entry(kittyin_action_map *map, const char *key,
                               const char *value, bool *saw_version)
{
    static const char keyboard_prefix[] = "keyboard.";
    static const char controller_prefix[] = "controller.";
    long parsed;

    if (strcmp(key, "version") == 0) {
        if (!parse_bounded_integer(
                value, GAME_INPUT_CONFIG_VERSION,
                GAME_INPUT_CONFIG_VERSION, &parsed))
            return false;
        *saw_version = true;
        return true;
    }
    if (strcmp(key, "repeat-delay-ms") == 0) {
        if (!parse_bounded_integer(value, 50, 5000, &parsed))
            return false;
        return kittyin_action_map_set_repeat(
            map, (uint32_t)parsed, map->repeat_interval_ms);
    }
    if (strcmp(key, "repeat-interval-ms") == 0) {
        if (!parse_bounded_integer(value, 16, 1000, &parsed))
            return false;
        return kittyin_action_map_set_repeat(
            map, map->repeat_delay_ms, (uint32_t)parsed);
    }
    if (strcmp(key, "dead-zone") == 0) {
        if (!parse_bounded_integer(value, 1, INT16_MAX, &parsed))
            return false;
        return kittyin_action_map_set_dead_zone(map, (int)parsed);
    }
    if (strncmp(key, keyboard_prefix,
                sizeof keyboard_prefix - 1u) == 0) {
        int action = action_by_name(
            key + sizeof keyboard_prefix - 1u);
        return bind_config_list(
            map, action, KITTYIN_DEVICE_KEYBOARD, value);
    }
    if (strncmp(key, controller_prefix,
                sizeof controller_prefix - 1u) == 0) {
        int action = action_by_name(
            key + sizeof controller_prefix - 1u);
        return bind_config_list(
            map, action, KITTYIN_DEVICE_GAMEPAD, value);
    }
    return false;
}

bool game_input_load_config(game_input *input, const char *path,
                            bool required, char *error, size_t error_size)
{
    kittyin_action_map candidate;
    FILE *stream;
    char line[256];
    size_t line_number = 0u;
    bool saw_version = false;
    bool valid = true;

    if (error != NULL && error_size > 0u) error[0] = '\0';
    if (input == NULL || !input->initialized ||
        path == NULL || path[0] == '\0') {
        set_config_error(error, error_size, 0u,
                         "controls path is invalid");
        return false;
    }
    stream = fopen(path, "r");
    if (stream == NULL) {
        if (!required && errno == ENOENT) return true;
        set_config_error(error, error_size, 0u,
                         "controls file could not be opened");
        return false;
    }
    candidate = input->actions;
    while (fgets(line, sizeof line, stream) != NULL) {
        char *key;
        char *value;
        char *separator;

        ++line_number;
        if (strchr(line, '\n') == NULL && !feof(stream)) {
            set_config_error(error, error_size, line_number,
                             "line exceeds 255 bytes");
            valid = false;
            break;
        }
        key = trim_text(line);
        if (key == NULL || key[0] == '\0' || key[0] == '#') continue;
        separator = strchr(key, '=');
        if (separator == NULL) {
            set_config_error(error, error_size, line_number,
                             "expected key=value");
            valid = false;
            break;
        }
        *separator = '\0';
        value = trim_text(separator + 1);
        key = trim_text(key);
        if (key == NULL || value == NULL || key[0] == '\0' ||
            value[0] == '\0' ||
            !apply_config_entry(
                &candidate, key, value, &saw_version)) {
            set_config_error(error, error_size, line_number,
                             "unknown or invalid control binding");
            valid = false;
            break;
        }
    }
    if (ferror(stream) != 0) {
        set_config_error(error, error_size, line_number,
                         "controls file read failed");
        valid = false;
    }
    (void)fclose(stream);
    if (valid && !saw_version) {
        set_config_error(error, error_size, 0u,
                         "controls version is required");
        valid = false;
    }
    if (valid && !config_required_bindings(&candidate)) {
        set_config_error(
            error, error_size, 0u,
            "controls must retain navigation, confirm, cancel, and menu bindings");
        valid = false;
    }
    if (!valid) return false;
    input->actions = candidate;
    return true;
}

size_t game_input_key(game_input *input, const kittykb_event *key,
                      kittyin_action_event *events, size_t capacity)
{
    if (input == NULL || !input->initialized || key == NULL) return 0u;
    /* Older controls files also bound the terminal interrupt to Quit. */
    if (key->key == 3u ||
        ((key->modifiers & KITTYKB_MOD_CTRL) != 0u &&
         (kittykb_event_matches_key(key, 'c') ||
          kittykb_event_matches_key(key, 'C'))))
        return 0u;
    return kittyin_action_map_key(
        &input->actions, key, events, capacity);
}

static size_t append_mapped_count(size_t count, size_t capacity,
                                  size_t added)
{
    return added > capacity - count ? capacity : count + added;
}

size_t game_input_poll(game_input *input, int64_t now_ms,
                       uint32_t elapsed_ms, kittyin_action_event *events,
                       size_t capacity)
{
    kittyin_gamepad_event gamepad;
    size_t count = 0u;

    if (input == NULL || !input->initialized ||
        (events == NULL && capacity != 0u)) return 0u;
    kittyin_gamepads_poll(&input->gamepads, now_ms);
    while (kittyin_gamepads_next(&input->gamepads, &gamepad)) {
        const size_t room = capacity - count;
        size_t added = kittyin_action_map_gamepad(
            &input->actions, &gamepad,
            room > 0u ? events + count : NULL, room);

        count = append_mapped_count(count, capacity, added);
    }
    {
        const size_t room = capacity - count;
        size_t added = kittyin_action_map_advance(
            &input->actions, elapsed_ms,
            room > 0u ? events + count : NULL, room);

        count = append_mapped_count(count, capacity, added);
    }
    return count;
}

size_t game_input_release_all(game_input *input,
                              kittyin_action_event *events,
                              size_t capacity)
{
    if (input == NULL || !input->initialized) return 0u;
    return kittyin_action_map_release_all(
        &input->actions, events, capacity);
}

game_prompt_device game_input_prompt_device(const game_input *input)
{
    return input != NULL &&
           kittyin_action_map_active_device(&input->actions) ==
               KITTYIN_DEVICE_GAMEPAD ?
           GAME_PROMPT_CONTROLLER : GAME_PROMPT_KEYBOARD;
}

static bool repeatable_action(game_input_action action)
{
    return action == GAME_INPUT_UP || action == GAME_INPUT_DOWN ||
           action == GAME_INPUT_LEFT || action == GAME_INPUT_RIGHT ||
           action == GAME_INPUT_COMMAND_PREVIOUS ||
           action == GAME_INPUT_COMMAND_NEXT;
}

static int large_text_dialogue_page_count(const game_state *game)
{
    char lines[8][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    const char *body;
    const char *speaker_name;
    size_t line_count;
    bool complete = false;
    if (!game || game->mode != GAME_MODE_DIALOGUE ||
        game->accessibility_mode != GAME_ACCESSIBILITY_LARGE_TEXT)
        return 1;
    body = game->message;
    speaker_name = game_dialogue_speaker_name(game);
    if (speaker_name) {
        size_t name_length = strlen(speaker_name);
        if (strncmp(body, speaker_name, name_length) == 0 &&
            body[name_length] == ':') {
            body += name_length + 1u;
            while (*body == ' ') ++body;
        }
    }
    line_count = game_localization_wrap(
        body, 22u, 8u, lines, &complete);
    if (!complete || line_count == 0u) return 1;
    return (int)((line_count + 3u) / 4u);
}

static bool advance_large_text_dialogue_page(game_state *game)
{
    int page_count = large_text_dialogue_page_count(game);
    if (!game || page_count <= 1) {
        if (game) game->accessibility_page = 0;
        return false;
    }
    if (game->accessibility_page + 1 < page_count) {
        game->accessibility_page++;
        return true;
    }
    game->accessibility_page = 0;
    return false;
}

static int signature_for_direction(game_input_action action)
{
    if (action == GAME_INPUT_UP) return 0;
    if (action == GAME_INPUT_RIGHT) return 1;
    if (action == GAME_INPUT_DOWN) return 2;
    return 3;
}

static game_event apply_direction(game_state *game,
                                  const kittyin_action_event *event,
                                  game_input_action action)
{
    const bool controller =
        event->device == KITTYIN_DEVICE_GAMEPAD;

    if (game->mode == GAME_MODE_SHOP) {
        if (action == GAME_INPUT_UP || action == GAME_INPUT_LEFT)
            return game_shop_move(game, -1);
        return game_shop_move(game, 1);
    }
    if (game->mode == GAME_MODE_INVENTORY)
        return game_move_inventory(
            game,
            action == GAME_INPUT_LEFT ? -1 :
            (action == GAME_INPUT_RIGHT ? 1 : 0),
            action == GAME_INPUT_UP ? -1 :
            (action == GAME_INPUT_DOWN ? 1 : 0));
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (controller &&
            game->input_command_cursor == FANTASY_COMMAND_UNIQUE)
            return game_set_command_input(
                game, signature_for_direction(action));
        if (action == GAME_INPUT_UP)
            return game_cycle_ready_actor(game, -1);
        if (action == GAME_INPUT_DOWN)
            return game_cycle_ready_actor(game, 1);
        return game_cycle_target(
            game, action == GAME_INPUT_LEFT ? -1 : 1);
    }
    if (game->mode == GAME_MODE_MENU)
        game->accessibility_page = 0;
    if (action == GAME_INPUT_UP) return game_move(game, 0, -1);
    if (action == GAME_INPUT_DOWN) return game_move(game, 0, 1);
    if (action == GAME_INPUT_LEFT) return game_move(game, -1, 0);
    return game_move(game, 1, 0);
}

static game_event apply_detail(game_state *game,
                               const kittyin_action_event *event)
{
    if (game->mode == GAME_MODE_SHOP)
        return game_shop_toggle_mode(game);
    if (game->mode == GAME_MODE_WORLD &&
        event->device == KITTYIN_DEVICE_GAMEPAD)
        return game_begin_encounter(game);
    if (game->mode == GAME_MODE_FORMATION)
        return game_formation_toggle_row(game);
    if (game->mode == GAME_MODE_MENU)
        return game_party_information_page(game) ==
               FANTASY_PARTY_INFORMATION_MAGIC ?
               game_menu_cycle_ability_sort(game, 1) :
               game_menu_cycle_spell(game, 1);
    if (game->mode != GAME_MODE_ENCOUNTER)
        return GAME_EVENT_NONE;
    if (event->device != KITTYIN_DEVICE_GAMEPAD)
        return game_cycle_spell(game, 1);
    if (game->input_command_cursor == FANTASY_COMMAND_UNIQUE)
        return game_cycle_unique_command(game, 1);
    if (game->input_command_cursor == FANTASY_COMMAND_SUMMON)
        return game_cycle_summon(game, 1);
    if (game->input_command_cursor == FANTASY_COMMAND_MAGIC)
        return game_cycle_spell(game, 1);
    if (game->input_command_cursor == FANTASY_COMMAND_ITEM)
        return game_cycle_item(game, 1);
    return game_cycle_target(game, 1);
}

static game_event apply_context(game_state *game)
{
    if (game->mode == GAME_MODE_SHOP)
        return game_shop_toggle_mode(game);
    if (game->mode == GAME_MODE_WORLD)
        return game_open_formation(game);
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_cycle_target(game, 1);
    if (game->mode == GAME_MODE_FORMATION)
        return game_formation_toggle_row(game);
    if (game->mode == GAME_MODE_MENU)
        return game_menu_cast_spell(game);
    return GAME_EVENT_NONE;
}

static game_event apply_confirm(game_state *game,
                                const kittyin_action_event *event)
{
    (void)event;
    if (game->mode == GAME_MODE_DIALOGUE &&
        advance_large_text_dialogue_page(game))
        return GAME_EVENT_CONFIRM;
    if (game->mode == GAME_MODE_SHOP)
        return game_shop_confirm(game);
    if (game->mode == GAME_MODE_INVENTORY)
        return game_use_inventory_item(game);
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_confirm_battle_command(game);
    return game_action(game);
}

static game_input_outcome apply_system_menu(
    game_state *game, game_input_action action)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };

    if (action >= GAME_INPUT_UP && action <= GAME_INPUT_RIGHT) {
        outcome.event = game_move_system_menu(
            game, action == GAME_INPUT_UP ||
                  action == GAME_INPUT_LEFT ? -1 : 1);
    } else if (action == GAME_INPUT_CANCEL) {
        outcome.event = game_close_system_menu(game);
    } else if (action == GAME_INPUT_CONFIRM) {
        int selected = game->input_system_cursor;

        if (selected == 0)
            outcome.event = game_close_system_menu(game);
        else if (selected == 1)
            outcome.event = game_open_save_browser(game, false);
        else if (selected == 2)
            outcome.event = game_open_save_browser(game, true);
        else if (selected == 3) {
            (void)game_close_system_menu(game);
            outcome.event = game_open_inventory(game);
        } else if (selected == 4) {
            (void)game_close_system_menu(game);
            outcome.event = game_open_protected_ledger(game);
        } else if (selected == 5) {
            outcome.event = game_open_field_guide(game);
        } else if (selected == 6) {
            (void)game_close_system_menu(game);
            outcome.event = game_open_settings(game);
        } else if (selected == 7) {
            (void)game_close_system_menu(game);
            outcome.event = game_open_battle_settings(game);
        } else if (selected == 8) {
            (void)game_close_system_menu(game);
            outcome.request = GAME_INPUT_REQUEST_QUIT;
        }
    } else if (action == GAME_INPUT_ACCESSIBILITY) {
        outcome.event = game_toggle_accessibility(game);
    } else if (action == GAME_INPUT_DETAIL) {
        outcome.event = game_open_help(game);
    } else if (action == GAME_INPUT_SAVE ||
               action == GAME_INPUT_LOAD ||
               action == GAME_INPUT_QUIT) {
        (void)game_close_system_menu(game);
        game->save_entry_cursor = 0;
        outcome.request =
            action == GAME_INPUT_SAVE ? GAME_INPUT_REQUEST_SAVE :
            (action == GAME_INPUT_LOAD ? GAME_INPUT_REQUEST_LOAD :
             GAME_INPUT_REQUEST_QUIT);
    }
    return outcome;
}

static game_input_outcome apply_help_overlay(
    game_state *game, game_input_action action)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };
    if (game->accessibility_mode == GAME_ACCESSIBILITY_LARGE_TEXT &&
        (action == GAME_INPUT_UP || action == GAME_INPUT_DOWN ||
         action == GAME_INPUT_LEFT || action == GAME_INPUT_RIGHT)) {
        game->accessibility_page =
            (game->accessibility_page + 1) % 2;
        outcome.event = GAME_EVENT_CONFIRM;
    } else if (action == GAME_INPUT_CANCEL ||
        action == GAME_INPUT_CONFIRM ||
        action == GAME_INPUT_DETAIL ||
        action == GAME_INPUT_MENU) {
        outcome.event = game_close_help(game);
    } else if (action == GAME_INPUT_ACCESSIBILITY) {
        outcome.event = game_toggle_accessibility(game);
    }
    return outcome;
}

static game_input_outcome apply_save_browser(
    game_state *game, game_input_action action)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };

    if (action >= GAME_INPUT_UP && action <= GAME_INPUT_RIGHT) {
        outcome.event = game_move_save_browser(
            game, action == GAME_INPUT_UP ||
                  action == GAME_INPUT_LEFT ? -1 : 1);
    } else if (action == GAME_INPUT_CANCEL ||
               action == GAME_INPUT_MENU) {
        outcome.event = game_close_save_browser(game);
    } else if (action == GAME_INPUT_CONFIRM) {
        bool load = game->save_browser_load != 0;
        if (game_accept_save_browser(game)) {
            outcome.request = load ?
                GAME_INPUT_REQUEST_LOAD : GAME_INPUT_REQUEST_SAVE;
        } else {
            outcome.event = GAME_EVENT_ERROR;
        }
    } else if (action == GAME_INPUT_ACCESSIBILITY) {
        outcome.event = game_toggle_accessibility(game);
    } else if (action == GAME_INPUT_SAVE ||
               action == GAME_INPUT_LOAD ||
               action == GAME_INPUT_QUIT) {
        game->input_system_open = GAME_INPUT_OVERLAY_NONE;
        game->input_system_cursor = 0;
        game->save_entry_cursor = 0;
        outcome.request =
            action == GAME_INPUT_SAVE ? GAME_INPUT_REQUEST_SAVE :
            (action == GAME_INPUT_LOAD ? GAME_INPUT_REQUEST_LOAD :
             GAME_INPUT_REQUEST_QUIT);
    }
    return outcome;
}

static game_input_outcome apply_field_guide(
    game_state *game, game_input_action action)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };
    if (action == GAME_INPUT_UP || action == GAME_INPUT_DOWN) {
        outcome.event = game_move_field_guide(
            game, 0, action == GAME_INPUT_UP ? -1 : 1);
    } else if (action == GAME_INPUT_LEFT ||
               action == GAME_INPUT_RIGHT) {
        outcome.event = game_move_field_guide(
            game, action == GAME_INPUT_LEFT ? -1 : 1, 0);
    } else if (action == GAME_INPUT_CANCEL ||
               action == GAME_INPUT_MENU) {
        outcome.event = game_close_field_guide(game);
    } else if (action == GAME_INPUT_ACCESSIBILITY) {
        outcome.event = game_toggle_accessibility(game);
    }
    return outcome;
}

static game_input_outcome apply_battle_settings_menu(
    game_state *game, game_input_action action)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };
    if (action == GAME_INPUT_UP || action == GAME_INPUT_DOWN) {
        outcome.event = game_move_battle_settings(
            game, action == GAME_INPUT_UP ? -1 : 1);
    } else if (action == GAME_INPUT_LEFT ||
               action == GAME_INPUT_RIGHT) {
        outcome.event = game_adjust_battle_setting(
            game, action == GAME_INPUT_LEFT ? -1 : 1);
    } else if (action == GAME_INPUT_CONFIRM) {
        outcome.event = game_adjust_battle_setting(game, 1);
    } else if (action == GAME_INPUT_CANCEL ||
               action == GAME_INPUT_MENU) {
        outcome.event = game_close_battle_settings(game);
    }
    return outcome;
}

static game_input_outcome apply_settings_menu(
    game_state *game, game_input_action action)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };
    if (action == GAME_INPUT_UP || action == GAME_INPUT_DOWN) {
        outcome.event = game_move_settings(
            game, action == GAME_INPUT_UP ? -1 : 1);
    } else if (action == GAME_INPUT_LEFT ||
               action == GAME_INPUT_RIGHT) {
        outcome.event = game_adjust_setting(
            game, action == GAME_INPUT_LEFT ? -1 : 1);
    } else if (action == GAME_INPUT_CONFIRM) {
        outcome.event = game_adjust_setting(game, 1);
    } else if (action == GAME_INPUT_CANCEL ||
               action == GAME_INPUT_MENU) {
        outcome.event = game_close_settings(game);
    }
    return outcome;
}

static game_input_outcome apply_air_destination_menu(
    game_state *game, game_input_action action)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };
    if (action >= GAME_INPUT_UP && action <= GAME_INPUT_RIGHT) {
        outcome.event = game_move_air_destination(
            game, action == GAME_INPUT_UP ||
                  action == GAME_INPUT_LEFT ? -1 : 1);
    } else if (action == GAME_INPUT_CONFIRM) {
        outcome.event = game_confirm_air_destination(game);
    } else if (action == GAME_INPUT_CANCEL ||
               action == GAME_INPUT_VEHICLE) {
        outcome.event = game_close_air_destinations(game);
    }
    return outcome;
}

game_input_outcome game_input_apply(game_state *game,
                                    const kittyin_action_event *event)
{
    game_input_outcome outcome = {
        GAME_EVENT_NONE, GAME_INPUT_REQUEST_NONE
    };
    game_input_action action;

    if (game == NULL || event == NULL ||
        event->action >= GAME_INPUT_ACTION_COUNT ||
        event->phase == KITTYIN_ACTION_RELEASE)
        return outcome;
    action = (game_input_action)event->action;
    if (event->phase == KITTYIN_ACTION_REPEAT &&
        !repeatable_action(action))
        return outcome;
    game_set_prompt_device(
        game, event->device == KITTYIN_DEVICE_GAMEPAD ?
        GAME_PROMPT_CONTROLLER : GAME_PROMPT_KEYBOARD);
    if (game->input_system_open ==
        GAME_INPUT_OVERLAY_SYSTEM)
        return apply_system_menu(game, action);
    if (game->input_system_open ==
        GAME_INPUT_OVERLAY_HELP)
        return apply_help_overlay(game, action);
    if (game->input_system_open ==
        GAME_INPUT_OVERLAY_SAVE_BROWSER)
        return apply_save_browser(game, action);
    if (game->input_system_open ==
        GAME_INPUT_OVERLAY_FIELD_GUIDE)
        return apply_field_guide(game, action);
    if (game->input_system_open ==
        GAME_INPUT_OVERLAY_BATTLE_SETTINGS)
        return apply_battle_settings_menu(game, action);
    if (game->input_system_open ==
        GAME_INPUT_OVERLAY_SETTINGS)
        return apply_settings_menu(game, action);
    if (game->input_system_open ==
        GAME_INPUT_OVERLAY_AIR_DESTINATIONS)
        return apply_air_destination_menu(game, action);

    if (action >= GAME_INPUT_UP && action <= GAME_INPUT_RIGHT) {
        outcome.event = apply_direction(game, event, action);
    } else if (action == GAME_INPUT_CONFIRM) {
        outcome.event = apply_confirm(game, event);
    } else if (action == GAME_INPUT_CANCEL) {
        if (game->mode == GAME_MODE_WORLD)
            outcome.event = game_open_system_menu(game);
        else if (game->mode == GAME_MODE_ENCOUNTER &&
                 event->device == KITTYIN_DEVICE_KEYBOARD)
            outcome.event = game_open_battle_settings(game);
        else
            outcome.event = game_back(game);
    } else if (action == GAME_INPUT_WITHDRAW) {
        if (game->mode == GAME_MODE_ENCOUNTER)
            outcome.event = game_back(game);
    } else if (action == GAME_INPUT_DETAIL) {
        outcome.event = apply_detail(game, event);
    } else if (action == GAME_INPUT_CONTEXT) {
        outcome.event = apply_context(game);
    } else if (action == GAME_INPUT_COMMAND_PREVIOUS ||
               action == GAME_INPUT_COMMAND_NEXT) {
        if (game->mode == GAME_MODE_MENU &&
            game->accessibility_mode ==
                GAME_ACCESSIBILITY_LARGE_TEXT) {
            game->accessibility_page +=
                action == GAME_INPUT_COMMAND_PREVIOUS ? -1 : 1;
            if (game->accessibility_page < 0)
                game->accessibility_page = 3;
            game->accessibility_page %= 4;
            outcome.event = GAME_EVENT_CONFIRM;
        } else if (game->mode == GAME_MODE_ENCOUNTER)
            outcome.event = game_select_input_command(
                game, action == GAME_INPUT_COMMAND_PREVIOUS ? -1 : 1);
        else if (game->mode == GAME_MODE_WORLD)
            outcome.event = game_adjust_battle_speed(
                game, action == GAME_INPUT_COMMAND_PREVIOUS ? -1 : 1);
    } else if (action == GAME_INPUT_MENU) {
        outcome.event = game->mode == GAME_MODE_ENCOUNTER ?
            game_open_battle_settings(game) :
            game_menu_action(game, 0);
    } else if (action == GAME_INPUT_FORMATION) {
        outcome.event = game_open_formation(game);
    } else if (action == GAME_INPUT_CHRONICLE) {
        outcome.event =
            game->mode == GAME_MODE_ENCOUNTER &&
            event->device == KITTYIN_DEVICE_GAMEPAD ?
            game_toggle_atb_mode(game) : game_open_chronicle(game);
    } else if (action == GAME_INPUT_PARTY) {
        if (game->mode == GAME_MODE_MENU)
            game->accessibility_page = 0;
        outcome.event =
            game->mode == GAME_MODE_ENCOUNTER &&
            event->device == KITTYIN_DEVICE_GAMEPAD ?
            game_adjust_message_speed(game, -1) :
            game->mode == GAME_MODE_MENU ?
            game_menu_cycle_information_page(game, 1) :
            game_cycle_party_group(game, 1);
    } else if (action == GAME_INPUT_VEHICLE) {
        outcome.event =
            game->mode == GAME_MODE_ENCOUNTER &&
            event->device == KITTYIN_DEVICE_GAMEPAD ?
            game_adjust_message_speed(game, 1) :
            game_vehicle_action(game);
    } else if (action == GAME_INPUT_ACCESSIBILITY) {
        outcome.event = game_toggle_accessibility(game);
    } else if (action == GAME_INPUT_BEGIN_BATTLE) {
        outcome.event = game_begin_encounter(game);
    } else if (action == GAME_INPUT_ATB_MODE) {
        if (game->mode == GAME_MODE_ENCOUNTER)
            outcome.event = game_toggle_atb_mode(game);
    } else if (action == GAME_INPUT_PAUSE) {
        if (game->mode == GAME_MODE_ENCOUNTER)
            outcome.event = game_toggle_battle_pause(game);
    } else if (action == GAME_INPUT_TARGET) {
        outcome.event = game_cycle_target(game, 1);
    } else if (action == GAME_INPUT_UNIQUE) {
        outcome.event = game_cycle_unique_command(game, 1);
    } else if (action == GAME_INPUT_SPEED_DOWN ||
               action == GAME_INPUT_SPEED_UP) {
        outcome.event = game_adjust_battle_speed(
            game, action == GAME_INPUT_SPEED_DOWN ? -1 : 1);
    } else if (action == GAME_INPUT_MESSAGE_DOWN ||
               action == GAME_INPUT_MESSAGE_UP) {
        outcome.event = game_adjust_message_speed(
            game, action == GAME_INPUT_MESSAGE_DOWN ? -1 : 1);
    } else if (action == GAME_INPUT_SAVE) {
        game->save_entry_cursor = 0;
        outcome.request = GAME_INPUT_REQUEST_SAVE;
    } else if (action == GAME_INPUT_LOAD) {
        game->save_entry_cursor = 0;
        outcome.request = GAME_INPUT_REQUEST_LOAD;
    } else if (action == GAME_INPUT_QUIT) {
        outcome.request = GAME_INPUT_REQUEST_QUIT;
    } else if (action >= GAME_INPUT_COMMAND_1 &&
               action <= GAME_INPUT_COMMAND_8) {
        int command = (int)action - (int)GAME_INPUT_COMMAND_1;

        if (game->mode == GAME_MODE_SHOP && command < 4)
            outcome.event = game_shop_buy(game, command);
        else if (command == FANTASY_COMMAND_ATTACK &&
                 game->mode != GAME_MODE_ENCOUNTER)
            outcome.event = game_standard_attack(game);
        else if (game->mode == GAME_MODE_ENCOUNTER) {
            if (game->input_command_cursor != command)
                game->input_turn_armed = 0;
            game->input_command_cursor = command;
            outcome.event = game_confirm_battle_command(game);
        }
    } else if (action >= GAME_INPUT_SIGNATURE_1 &&
               action <= GAME_INPUT_SIGNATURE_4) {
        outcome.event = game_set_command_input(
            game, (int)action - (int)GAME_INPUT_SIGNATURE_1);
    }
    return outcome;
}

static bool fail_input_test(char *error, size_t error_size,
                            const char *message)
{
    if (error != NULL && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static void report_u32(uint8_t report[64], size_t *offset, uint32_t value)
{
    if (report == NULL || offset == NULL || *offset + 4u > 64u) return;
    report[*offset] = (uint8_t)(value & UINT32_C(0xff));
    report[*offset + 1u] =
        (uint8_t)((value >> 8u) & UINT32_C(0xff));
    report[*offset + 2u] =
        (uint8_t)((value >> 16u) & UINT32_C(0xff));
    report[*offset + 3u] =
        (uint8_t)((value >> 24u) & UINT32_C(0xff));
    *offset += 4u;
}

static kittyin_action_event test_action(game_input_action action,
                                        kittyin_device_kind device)
{
    return (kittyin_action_event){
        (uint16_t)action, KITTYIN_ACTION_PRESS, device,
        device == KITTYIN_DEVICE_GAMEPAD ? 0u : KITTYIN_GAMEPAD_ANY
    };
}

static bool input_air_destination_walk(char *error, size_t error_size)
{
    game_state game;
    kittyin_action_event action;
    game_input_outcome outcome;

    game_init(&game);
    if (!game_set_world_state(
            &game, FANTASY_WORLD_MANYROAD, 3, 14, 8))
        return fail_input_test(
            error, error_size, "air-route input setup failed");
    game.vehicle_unlocked |= UINT32_C(1) << 3;

    action = test_action(
        GAME_INPUT_VEHICLE, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_QUEST ||
        game.vehicle_mode != 4)
        return fail_input_test(
            error, error_size, "controller could not board air vehicle");
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open !=
            GAME_INPUT_OVERLAY_AIR_DESTINATIONS ||
        game.input_system_cursor != 0)
        return fail_input_test(
            error, error_size,
            "controller could not open air-route overlay");

    action = test_action(GAME_INPUT_DOWN, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_CONFIRM ||
        game.input_system_cursor != 1)
        return fail_input_test(
            error, error_size,
            "controller could not navigate air-route overlay");
    action = test_action(
        GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_ERROR ||
        game.input_system_open !=
            GAME_INPUT_OVERLAY_AIR_DESTINATIONS ||
        game.input_system_cursor != 1)
        return fail_input_test(
            error, error_size,
            "locked air route did not retain controller focus");

    action = test_action(
        GAME_INPUT_VEHICLE, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE ||
        game.vehicle_mode != 4)
        return fail_input_test(
            error, error_size,
            "vehicle button did not resume free flight");
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open !=
            GAME_INPUT_OVERLAY_AIR_DESTINATIONS)
        return fail_input_test(
            error, error_size,
            "air-route overlay did not reopen after free flight");
    action = test_action(
        GAME_INPUT_CANCEL, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE ||
        game.vehicle_mode != 4)
        return fail_input_test(
            error, error_size,
            "cancel did not resume free flight");
    return game_validate(&game, error, error_size);
}

static bool input_action_walk(kittyin_device_kind device,
                              uint32_t fields[8], char *error,
                              size_t error_size)
{
    game_state game;
    kittyin_action_event action;
    game_input_outcome outcome;
    uint32_t steps_before;
    int row_before;
    int marks_before;
    int guard;

    game_init(&game);
    steps_before = game.steps;
    action = test_action(GAME_INPUT_RIGHT, device);
    (void)game_input_apply(&game, &action);
    if (game.steps == steps_before) {
        action = test_action(GAME_INPUT_DOWN, device);
        (void)game_input_apply(&game, &action);
    }
    if (game.steps == steps_before)
        return fail_input_test(
            error, error_size, "semantic field movement did not advance");
    fields[0] = game.steps - steps_before;

    action = test_action(GAME_INPUT_CANCEL, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open == 0)
        return fail_input_test(
            error, error_size, "system menu did not open");
    action = test_action(GAME_INPUT_DETAIL, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_HELP)
        return fail_input_test(
            error, error_size, "contextual Help was unreachable");
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_SYSTEM)
        return fail_input_test(
            error, error_size, "contextual Help did not return to the menu");
    action = test_action(GAME_INPUT_DOWN, device);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_CONFIRM, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        outcome.request != GAME_INPUT_REQUEST_NONE ||
        game.input_system_open != GAME_INPUT_OVERLAY_SAVE_BROWSER ||
        game.save_browser_load != 0 ||
        game.save_entry_cursor != 0)
        return fail_input_test(
            error, error_size, "manual save browser was unreachable");
    outcome = game_input_apply(&game, &action);
    if (outcome.request != GAME_INPUT_REQUEST_SAVE ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE)
        return fail_input_test(
            error, error_size, "system menu save action was unreachable");

    game.party[0].hp--;
    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_DOWN, device);
    (void)game_input_apply(&game, &action);
    (void)game_input_apply(&game, &action);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_CONFIRM, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.mode != GAME_MODE_INVENTORY ||
        game.input_system_open != 0)
        return fail_input_test(
            error, error_size,
            "system menu inventory route was unreachable");
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_ITEM ||
        game.party[0].hp != game.party[0].max_hp)
        return fail_input_test(
            error, error_size,
            "inventory item use did not use semantic input");
    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);
    if (game.mode != GAME_MODE_WORLD)
        return fail_input_test(
            error, error_size,
            "inventory cancel did not return to the field");

    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_DOWN, device);
    (void)game_input_apply(&game, &action);
    (void)game_input_apply(&game, &action);
    (void)game_input_apply(&game, &action);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_CONFIRM, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.mode != GAME_MODE_PROTECTED_LEDGER ||
        game.input_system_open != 0)
        return fail_input_test(
            error, error_size,
            "system menu protected ledger was unreachable");
    action = test_action(GAME_INPUT_RIGHT, device);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_DOWN, device);
    (void)game_input_apply(&game, &action);
    if (game.menu_index != FANTASY_PROTECTED_COVENANT ||
        game.menu_slot != 1)
        return fail_input_test(
            error, error_size,
            "protected ledger navigation did not use semantic input");
    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);
    if (game.mode != GAME_MODE_WORLD)
        return fail_input_test(
            error, error_size,
            "protected ledger did not close through semantic input");

    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_DOWN, device);
    for (guard = 0; guard < 5; ++guard)
        (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_CONFIRM, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_FIELD_GUIDE ||
        game.field_guide_page != GAME_FIELD_GUIDE_LEADS)
        return fail_input_test(
            error, error_size,
            "system menu Field Guide was unreachable");
    action = test_action(GAME_INPUT_LEFT, device);
    if (game_input_apply(&game, &action).event !=
            GAME_EVENT_CONFIRM ||
        game.field_guide_page != GAME_FIELD_GUIDE_TUTORIALS)
        return fail_input_test(
            error, error_size,
            "Field Guide page navigation was unreachable");
    action = test_action(GAME_INPUT_DOWN, device);
    if (game_input_apply(&game, &action).event !=
            GAME_EVENT_CONFIRM ||
        game.field_guide_cursor != 1)
        return fail_input_test(
            error, error_size,
            "Field Guide entry navigation was unreachable");
    action = test_action(GAME_INPUT_CANCEL, device);
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_SYSTEM ||
        game.input_system_cursor != 5)
        return fail_input_test(
            error, error_size,
            "Field Guide did not return to the system menu");
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE)
        return fail_input_test(
            error, error_size,
            "Field Guide route did not return to the field");

    action = test_action(GAME_INPUT_MENU, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.mode != GAME_MODE_MENU)
        return fail_input_test(
            error, error_size, "controller did not open the loadout menu");
    action = test_action(GAME_INPUT_PARTY, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_CONFIRM ||
        game_party_information_page(&game) !=
            FANTASY_PARTY_INFORMATION_STATUS)
        return fail_input_test(
            error, error_size,
            "semantic party-information page action was unreachable");
    game.menu_index = FANTASY_JOB_NAMEKEEPER;
    game.menu_spell = FANTASY_SPELL_CURE;
    game.party[FANTASY_JOB_NAMEKEEPER].learned_spells |=
        UINT32_C(1) << FANTASY_SPELL_CURE;
    game.party[FANTASY_JOB_NAMEKEEPER].mp =
        game.party[FANTASY_JOB_NAMEKEEPER].max_mp;
    game.party[0].hp =
        game.party[0].hp > 20 ? game.party[0].hp - 20 : 1;
    {
        int hp_before = game.party[0].hp;
        action = test_action(GAME_INPUT_CONTEXT, device);
        if (game_input_apply(&game, &action).event != GAME_EVENT_MAGIC ||
            game.party[0].hp <= hp_before)
            return fail_input_test(
                error, error_size,
                "semantic field-spell action was unreachable");
    }
    game.party[FANTASY_JOB_NAMEKEEPER]
        .spell_progress[FANTASY_SPELL_FIRE] = 45u;
    action = test_action(GAME_INPUT_PARTY, device);
    for (guard = 0; guard < 4; ++guard)
        outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_CONFIRM ||
        game_party_information_page(&game) !=
            FANTASY_PARTY_INFORMATION_MAGIC ||
        game_ability_browser_count(&game) < 2)
        return fail_input_test(
            error, error_size,
            "semantic ability browser was unreachable");
    {
        int selected_before =
            game_ability_browser_selected_index(&game);
        action = test_action(GAME_INPUT_DOWN, device);
        if (game_input_apply(&game, &action).event !=
                GAME_EVENT_CONFIRM ||
            game_ability_browser_selected_index(&game) ==
                selected_before)
            return fail_input_test(
                error, error_size,
                "semantic ability navigation was unreachable");
    }
    action = test_action(GAME_INPUT_DETAIL, device);
    if (game_input_apply(&game, &action).event !=
            GAME_EVENT_CONFIRM ||
        game_ability_browser_sort(&game) != FANTASY_ABILITY_SORT_NAME)
        return fail_input_test(
            error, error_size,
            "semantic ability sort action was unreachable");
    action = test_action(GAME_INPUT_CONFIRM, device);
    if (game_input_apply(&game, &action).event !=
            GAME_EVENT_CONFIRM ||
        game_ability_browser_filter(&game) !=
            FANTASY_ABILITY_FILTER_LEARNED)
        return fail_input_test(
            error, error_size,
            "semantic ability filter action was unreachable");
    game.menu_spell =
        FANTASY_PARTY_INFORMATION_MAGIC * FANTASY_SPELL_COUNT +
        FANTASY_SPELL_CURE;
    game.party[0].hp =
        game.party[0].hp > 20 ? game.party[0].hp - 20 : 1;
    {
        int hp_before = game.party[0].hp;
        action = test_action(GAME_INPUT_CONTEXT, device);
        if (game_input_apply(&game, &action).event != GAME_EVENT_MAGIC ||
            game.party[0].hp <= hp_before)
            return fail_input_test(
                error, error_size,
                "ability-browser field cast was unreachable");
    }
    game.menu_spell = FANTASY_SPELL_CURE;
    game.menu_slot = 0;
    for (guard = 0;
         guard < FANTASY_LOADOUT_FOCUS_SWAP; ++guard) {
        action = test_action(GAME_INPUT_DOWN, device);
        if (game_input_apply(&game, &action).event !=
                GAME_EVENT_CONFIRM)
            return fail_input_test(
                error, error_size,
                "loadout management focus was unreachable");
    }
    {
        int target_before = game.formation_cursor;
        action = test_action(GAME_INPUT_DETAIL, device);
        if (game_input_apply(&game, &action).event !=
                GAME_EVENT_CONFIRM ||
            game.formation_cursor == target_before)
            return fail_input_test(
                error, error_size,
                "loadout swap target action was unreachable");
    }
    action = test_action(GAME_INPUT_DOWN, device);
    if (game_input_apply(&game, &action).event !=
            GAME_EVENT_CONFIRM ||
        game.menu_slot != FANTASY_LOADOUT_FOCUS_SORT)
        return fail_input_test(
            error, error_size,
            "loadout sort focus was unreachable");
    action = test_action(GAME_INPUT_CONFIRM, device);
    if (game_input_apply(&game, &action).event !=
            GAME_EVENT_CONFIRM ||
        game_loadout_strategy(&game) != FANTASY_LOADOUT_POWER)
        return fail_input_test(
            error, error_size,
            "loadout sort action was unreachable");
    game.menu_spell = FANTASY_SPELL_CURE;
    game.menu_slot = 0;
    action = test_action(GAME_INPUT_DOWN, device);
    (void)game_input_apply(&game, &action);
    fields[1] = (uint32_t)game.menu_slot;
    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);
    if (game.mode != GAME_MODE_WORLD)
        return fail_input_test(
            error, error_size, "controller did not close the loadout menu");

    game.world_flags |= GAME_WORLD_FLAG_FORMATION;
    action = test_action(
        device == KITTYIN_DEVICE_GAMEPAD ?
        GAME_INPUT_CONTEXT : GAME_INPUT_FORMATION, device);
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.mode != GAME_MODE_FORMATION)
        return fail_input_test(
            error, error_size, "keyboard did not open formation");
    row_before = game.party[game.formation_slot].row;
    action = test_action(GAME_INPUT_DETAIL, device);
    if (game_input_apply(&game, &action).event != GAME_EVENT_ROW ||
        game.party[game.formation_slot].row == row_before)
        return fail_input_test(
            error, error_size, "controller formation row action failed");
    fields[2] = (uint32_t)game.party[game.formation_slot].row;
    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);

    game.mode = GAME_MODE_SHOP;
    game.shop_id = 0;
    game.menu_index = 0;
    game.menu_slot = 0;
    game.marks = 10000;
    marks_before = game.marks;
    action = test_action(GAME_INPUT_DOWN, device);
    if (game_input_apply(&game, &action).event != GAME_EVENT_CONFIRM ||
        game.menu_index != 1)
        return fail_input_test(
            error, error_size, "controller shop navigation failed");
    action = test_action(GAME_INPUT_CONFIRM, device);
    if (game_input_apply(&game, &action).event != GAME_EVENT_PURCHASE ||
        game.marks >= marks_before)
        return fail_input_test(
            error, error_size, "controller shop purchase failed");
    fields[3] = (uint32_t)(marks_before - game.marks);
    action = test_action(GAME_INPUT_DETAIL, device);
    if (
        game_input_apply(&game, &action).event != GAME_EVENT_CONFIRM ||
        !game_shop_is_selling(&game)
    )
        return fail_input_test(
            error, error_size, "shop sell tab was unreachable");
    action = test_action(GAME_INPUT_DETAIL, device);
    if (
        game_input_apply(&game, &action).event != GAME_EVENT_CONFIRM ||
        game_shop_is_selling(&game)
    )
        return fail_input_test(
            error, error_size, "shop buy tab was unreachable");
    action = test_action(GAME_INPUT_CANCEL, device);
    (void)game_input_apply(&game, &action);

    if (game_begin_encounter(&game) != GAME_EVENT_ENCOUNTER)
        return fail_input_test(
            error, error_size, "input walk could not begin battle");
    for (guard = 0; guard < 10000 && game.ready_count == 0; ++guard)
        game_update(&game);
    if (game.ready_count == 0)
        return fail_input_test(
            error, error_size, "input walk battle never became ready");
    action = test_action(GAME_INPUT_COMMAND_NEXT, device);
    if (game_input_apply(&game, &action).event != GAME_EVENT_CONFIRM ||
        game.input_command_cursor != FANTASY_COMMAND_MAGIC)
        return fail_input_test(
            error, error_size, "controller command cursor did not advance");
    action = test_action(
        GAME_INPUT_COMMAND_PREVIOUS, device);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_RIGHT, device);
    (void)game_input_apply(&game, &action);
    action = test_action(GAME_INPUT_CONFIRM, device);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_ATTACK || !game.battle_action.active)
        return fail_input_test(
            error, error_size, "controller battle confirmation failed");
    fields[4] = (uint32_t)game.input_command_cursor;
    fields[5] = (uint32_t)game.prompt_device;
    fields[6] = game.atb_tick;
    fields[7] = (uint32_t)outcome.event;
    return game_validate(&game, error, error_size);
}

static bool input_context_walk(game_input *input,
                               kittyin_action_event events[
                                   GAME_INPUT_EVENT_CAPACITY],
                               char *error, size_t error_size)
{
    game_state game;
    kittykb_event key = {0};
    kittyin_action_event action;
    size_t count;
    size_t index;
    fantasy_atb_mode atb_mode;
    int message_speed;

    game_init(&game);
    key.key = (uint32_t)'1';
    key.action = KITTYKB_ACTION_PRESS;
    count = game_input_key(
        input, &key, events, GAME_INPUT_EVENT_CAPACITY);
    if (count != 1u ||
        game_input_apply(&game, events).event != GAME_EVENT_ATTACK ||
        game.standard_attack_ticks <= 0)
        return fail_input_test(
            error, error_size,
            "keyboard practice attack context regressed");

    game_init(&game);
    if (game_begin_encounter(&game) != GAME_EVENT_ENCOUNTER)
        return fail_input_test(
            error, error_size, "context walk could not begin battle");
    atb_mode = game.atb_mode;
    key.key = (uint32_t)'c';
    count = game_input_key(
        input, &key, events, GAME_INPUT_EVENT_CAPACITY);
    for (index = 0u; index < count; ++index)
        (void)game_input_apply(&game, events + index);
    if (count != 2u || game.atb_mode != atb_mode ||
        game.command_input != 2)
        return fail_input_test(
            error, error_size,
            "keyboard contextual signature C diverged");
    message_speed = game.message_speed;
    key.key = (uint32_t)'v';
    count = game_input_key(
        input, &key, events, GAME_INPUT_EVENT_CAPACITY);
    for (index = 0u; index < count; ++index)
        (void)game_input_apply(&game, events + index);
    if (count != 2u || game.message_speed != message_speed ||
        game.command_input != 3)
        return fail_input_test(
            error, error_size,
            "keyboard contextual signature V diverged");

    action = test_action(
        GAME_INPUT_CHRONICLE, KITTYIN_DEVICE_GAMEPAD);
    (void)game_input_apply(&game, &action);
    if (game.atb_mode == atb_mode)
        return fail_input_test(
            error, error_size, "controller ATB toggle was unreachable");
    action = test_action(GAME_INPUT_PARTY, KITTYIN_DEVICE_GAMEPAD);
    (void)game_input_apply(&game, &action);
    if (game.message_speed != message_speed - 1)
        return fail_input_test(
            error, error_size,
            "controller message-speed decrease was unreachable");
    action = test_action(GAME_INPUT_VEHICLE, KITTYIN_DEVICE_GAMEPAD);
    (void)game_input_apply(&game, &action);
    if (game.message_speed != message_speed)
        return fail_input_test(
            error, error_size,
            "controller message-speed increase was unreachable");
    return game_validate(&game, error, error_size);
}

bool game_input_selftest(uint32_t *hash, char *error, size_t error_size)
{
    static const struct {
        uint32_t key;
        game_input_action action;
    } keyboard_matrix[] = {
        {KITTYKB_KEY_UP, GAME_INPUT_UP},
        {KITTYKB_KEY_DOWN, GAME_INPUT_DOWN},
        {KITTYKB_KEY_LEFT, GAME_INPUT_LEFT},
        {KITTYKB_KEY_RIGHT, GAME_INPUT_RIGHT},
        {KITTYKB_KEY_ENTER, GAME_INPUT_CONFIRM},
        {KITTYKB_KEY_BACKSPACE, GAME_INPUT_WITHDRAW},
        {KITTYKB_KEY_ESCAPE, GAME_INPUT_CANCEL},
        {(uint32_t)'r', GAME_INPUT_DETAIL},
        {(uint32_t)'i', GAME_INPUT_MENU},
        {(uint32_t)'f', GAME_INPUT_FORMATION},
        {(uint32_t)'c', GAME_INPUT_CHRONICLE}
    };
    static const struct {
        uint8_t button;
        game_input_action action;
    } controller_matrix[] = {
        {0u, GAME_INPUT_CONFIRM},
        {1u, GAME_INPUT_CANCEL},
        {2u, GAME_INPUT_DETAIL},
        {3u, GAME_INPUT_CONTEXT},
        {4u, GAME_INPUT_COMMAND_PREVIOUS},
        {5u, GAME_INPUT_COMMAND_NEXT},
        {6u, GAME_INPUT_CHRONICLE},
        {7u, GAME_INPUT_MENU}
    };
    game_input input;
    kittyin_action_event events[GAME_INPUT_EVENT_CAPACITY];
    kittyin_gamepad_event gamepad = {0};
    kittykb_event key = {0};
    uint8_t report[64] = {0};
    uint32_t walk[8] = {0};
    uint32_t keyboard_walk[8] = {0};
    size_t count;
    size_t index;
    size_t offset = 0u;

    if (!game_input_init(&input))
        return fail_input_test(
            error, error_size, "default semantic bindings did not fit");
    {
        static const uint32_t letters[] = {3u, 'c', 'C', 0x0441u};
        kittykb_event shortcut = {0};
        size_t letter;

        shortcut.action = KITTYKB_ACTION_PRESS;
        for (letter = 0u; letter < sizeof letters / sizeof letters[0];
             ++letter) {
            shortcut.key = letters[letter];
            shortcut.modifiers = letter == 0u ? 0u : KITTYKB_MOD_CTRL;
            shortcut.base_layout_key = letter == 3u ?
                (uint32_t)'c' : KITTYKB_KEY_NONE;
            if (game_input_key(&input, &shortcut, events,
                               GAME_INPUT_EVENT_CAPACITY) != 0u)
                return fail_input_test(
                    error, error_size, "Ctrl+C triggered a game action");
        }
    }
    key.key = (uint32_t)'w';
    key.action = KITTYKB_ACTION_PRESS;
    count = game_input_key(
        &input, &key, events, GAME_INPUT_EVENT_CAPACITY);
    if (count != 1u || events[0].action != GAME_INPUT_UP ||
        events[0].device != KITTYIN_DEVICE_KEYBOARD)
        return fail_input_test(
            error, error_size, "keyboard semantic mapping failed");
    gamepad.kind = KITTYIN_GAMEPAD_CONNECTED;
    gamepad.gamepad = 0u;
    (void)kittyin_action_map_gamepad(
        &input.actions, &gamepad, events, GAME_INPUT_EVENT_CAPACITY);
    gamepad.kind = KITTYIN_GAMEPAD_AXIS;
    gamepad.control = 1u;
    gamepad.value = -32767;
    count = kittyin_action_map_gamepad(
        &input.actions, &gamepad, events, GAME_INPUT_EVENT_CAPACITY);
    if (count != 1u || events[0].action != GAME_INPUT_UP ||
        events[0].device != KITTYIN_DEVICE_GAMEPAD ||
        game_input_prompt_device(&input) != GAME_PROMPT_CONTROLLER)
        return fail_input_test(
            error, error_size, "controller semantic mapping failed");
    count = kittyin_action_map_advance(
        &input.actions, input.actions.repeat_delay_ms,
        events, GAME_INPUT_EVENT_CAPACITY);
    if (count != 1u || events[0].phase != KITTYIN_ACTION_REPEAT)
        return fail_input_test(
            error, error_size, "controller held repeat failed");
    gamepad.kind = KITTYIN_GAMEPAD_DISCONNECTED;
    count = kittyin_action_map_gamepad(
        &input.actions, &gamepad, events, GAME_INPUT_EVENT_CAPACITY);
    if (count != 1u || events[0].phase != KITTYIN_ACTION_RELEASE ||
        game_input_prompt_device(&input) != GAME_PROMPT_KEYBOARD)
        return fail_input_test(
            error, error_size, "controller disconnect did not release input");

    for (index = 0u;
         index < sizeof keyboard_matrix / sizeof keyboard_matrix[0];
         ++index) {
        key = (kittykb_event){0};
        key.key = keyboard_matrix[index].key;
        key.action = KITTYKB_ACTION_PRESS;
        count = game_input_key(
            &input, &key, events, GAME_INPUT_EVENT_CAPACITY);
        {
            size_t match;
            bool found = false;

            for (match = 0u; match < count; ++match)
                if (events[match].action ==
                        keyboard_matrix[index].action &&
                    events[match].device == KITTYIN_DEVICE_KEYBOARD)
                    found = true;
            if (!found)
                return fail_input_test(
                    error, error_size, "keyboard device matrix failed");
        }
    }
    gamepad = (kittyin_gamepad_event){0};
    gamepad.kind = KITTYIN_GAMEPAD_CONNECTED;
    gamepad.gamepad = 0u;
    (void)kittyin_action_map_gamepad(
        &input.actions, &gamepad, events, GAME_INPUT_EVENT_CAPACITY);
    for (index = 0u;
         index < sizeof controller_matrix / sizeof controller_matrix[0];
         ++index) {
        gamepad.kind = KITTYIN_GAMEPAD_BUTTON;
        gamepad.control = controller_matrix[index].button;
        gamepad.value = 1;
        count = kittyin_action_map_gamepad(
            &input.actions, &gamepad, events, GAME_INPUT_EVENT_CAPACITY);
        if (count != 1u ||
            events[0].action != controller_matrix[index].action ||
            events[0].device != KITTYIN_DEVICE_GAMEPAD)
            return fail_input_test(
                error, error_size, "controller device matrix failed");
        gamepad.value = 0;
        (void)kittyin_action_map_gamepad(
            &input.actions, &gamepad, events, GAME_INPUT_EVENT_CAPACITY);
    }

    if (kittyin_action_map_unbind(
            &input.actions, GAME_INPUT_CONFIRM,
            KITTYIN_DEVICE_KEYBOARD) < 1u ||
        !kittyin_action_map_bind_key(
            &input.actions, GAME_INPUT_CONFIRM, (uint32_t)'k', 0u))
        return fail_input_test(
            error, error_size, "runtime keyboard remap failed");
    key.key = KITTYKB_KEY_ENTER;
    if (game_input_key(
            &input, &key, events, GAME_INPUT_EVENT_CAPACITY) != 0u)
        return fail_input_test(
            error, error_size, "removed keyboard binding remained active");
    key.key = (uint32_t)'k';
    count = game_input_key(
        &input, &key, events, GAME_INPUT_EVENT_CAPACITY);
    if (count != 1u || events[0].action != GAME_INPUT_CONFIRM)
        return fail_input_test(
            error, error_size, "replacement keyboard binding was inactive");
    if (!input_context_walk(&input, events, error, error_size))
        return false;
    if (!input_air_destination_walk(error, error_size))
        return false;
    if (!input_action_walk(
            KITTYIN_DEVICE_KEYBOARD, keyboard_walk,
            error, error_size) ||
        !input_action_walk(
            KITTYIN_DEVICE_GAMEPAD, walk, error, error_size))
        return false;
    for (index = 0u; index < sizeof walk / sizeof walk[0]; ++index) {
        if (index == 5u) continue;
        if (walk[index] != keyboard_walk[index])
            return fail_input_test(
                error, error_size,
                "keyboard/controller action walks diverged");
    }
    if (keyboard_walk[5] != (uint32_t)GAME_PROMPT_KEYBOARD ||
        walk[5] != (uint32_t)GAME_PROMPT_CONTROLLER)
        return fail_input_test(
            error, error_size, "action walk prompt device did not switch");

    report_u32(report, &offset, UINT32_C(0x494e5031));
    report_u32(report, &offset, (uint32_t)GAME_INPUT_ACTION_COUNT);
    report_u32(report, &offset, (uint32_t)input.actions.binding_count);
    report_u32(report, &offset, (uint32_t)input.actions.axis_dead_zone);
    report_u32(report, &offset, input.actions.repeat_delay_ms);
    report_u32(report, &offset, input.actions.repeat_interval_ms);
    report_u32(report, &offset, (uint32_t)KITTYIN_GAMEPAD_CAPACITY);
    report_u32(report, &offset, (uint32_t)GAME_PROMPT_CONTROLLER);
    report_u32(report, &offset, walk[0]);
    report_u32(report, &offset, walk[1]);
    report_u32(report, &offset, walk[2]);
    report_u32(report, &offset, walk[3]);
    report_u32(report, &offset, walk[4]);
    report_u32(report, &offset, walk[5]);
    report_u32(report, &offset, walk[6]);
    report_u32(report, &offset, walk[7]);
    if (offset != sizeof report)
        return fail_input_test(
            error, error_size, "input replay report length drifted");
    if (hash != NULL)
        *hash = kilixstate_crc32(report, sizeof report);
    if (error != NULL && error_size > 0u) error[0] = '\0';
    game_input_shutdown(&input);
    return true;
}

bool game_battle_settings_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    kittyin_action_event action;
    game_input_outcome outcome;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t report[64] = {0};
    size_t offset = 0u;
    uint32_t party_gauge;
    uint32_t enemy_gauge;
    uint32_t settings_tick;
    uint32_t payload_crc;
    uint32_t memory_payload_crc;
    uint32_t memory_word;
    size_t encoded_size;
    int navigation_steps = 0;
    int confirmation_steps = 0;
    int guard;
    int index;

    game_init(&game);
    action = test_action(
        GAME_INPUT_CANCEL, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_SYSTEM)
        return fail_input_test(
            error, error_size,
            "controller could not open the system settings route");
    action = test_action(
        GAME_INPUT_DOWN, KITTYIN_DEVICE_GAMEPAD);
    for (index = 0; index < 7; ++index) {
        (void)game_input_apply(&game, &action);
        navigation_steps++;
    }
    action = test_action(
        GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open !=
            GAME_INPUT_OVERLAY_BATTLE_SETTINGS ||
        game.input_system_cursor != 0)
        return fail_input_test(
            error, error_size,
            "controller could not enter battle settings");

    for (index = 0; index < GAME_BATTLE_SETTING_COUNT; ++index) {
        action = test_action(
            GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
        if (game_input_apply(&game, &action).event !=
                GAME_EVENT_CONFIRM)
            return fail_input_test(
                error, error_size,
                "controller could not adjust a battle setting");
        navigation_steps++;
        if (index + 1 < GAME_BATTLE_SETTING_COUNT) {
            action = test_action(
                GAME_INPUT_DOWN, KITTYIN_DEVICE_GAMEPAD);
            if (game_input_apply(&game, &action).event !=
                    GAME_EVENT_CONFIRM)
                return fail_input_test(
                    error, error_size,
                    "controller could not move through battle settings");
            navigation_steps++;
        }
    }
    if (game.atb_mode != FANTASY_ATB_ACTIVE ||
        game.battle_settings != FANTASY_BATTLE_SETTING_MASK_ALL ||
        game.prompt_device != GAME_PROMPT_CONTROLLER ||
        GAME_AUTO_BATTLE_OFFERED != 0)
        return fail_input_test(
            error, error_size,
            "battle settings did not apply the declared policy");
    action = test_action(
        GAME_INPUT_CANCEL, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.atb_mode != FANTASY_ATB_ACTIVE ||
        restored.battle_settings !=
            FANTASY_BATTLE_SETTING_MASK_ALL)
        return fail_input_test(
            error, error_size,
            "battle setting persistence diverged");

    game = restored;
    game.party[0].learned_spells |= UINT32_C(1) << 13u;
    game.selected_party = 2;
    game.selected_spell = 13;
    game.selected_unique = 0;
    game.command_input = 3;
    if (game_begin_encounter_id(&game, 0) !=
            GAME_EVENT_ENCOUNTER ||
        game.selected_party != 2 ||
        game.selected_spell != 13 ||
        game.selected_unique != 0 ||
        game.command_input != 3)
        return fail_input_test(
            error, error_size,
            "cursor memory did not enter the encounter");
    game.party_atb[0].gauge = FANTASY_ATB_GAUGE_MAX - UINT32_C(1);
    game_update(&game);
    if (game.ready_count < 1 ||
        game.active_member != 0 ||
        game.party_atb[0].phase != FANTASY_ATB_SELECTING)
        return fail_input_test(
            error, error_size,
            "pause-on-ready fixture did not become ready");
    party_gauge = game.party_atb[1].gauge;
    enemy_gauge = game.enemy_atb[0].gauge;
    game_update(&game);
    if (game.party_atb[1].gauge != party_gauge ||
        game.enemy_atb[0].gauge != enemy_gauge)
        return fail_input_test(
            error, error_size,
            "pause-on-ready advanced an uncommitted gauge");

    if (game_cycle_spell(&game, 1) != GAME_EVENT_CONFIRM ||
        game.atb_context != FANTASY_ATB_CONTEXT_ABILITY_LIST)
        return fail_input_test(
            error, error_size,
            "nested ability context was not reachable");
    action = test_action(GAME_INPUT_CANCEL, KITTYIN_DEVICE_KEYBOARD);
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_BATTLE_SETTINGS ||
        game.atb_context != FANTASY_ATB_CONTEXT_SETTINGS ||
        game.escape_progress != 0)
        return fail_input_test(
            error, error_size, "Escape did not open the battle menu");
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE ||
        game.atb_context != FANTASY_ATB_CONTEXT_ABILITY_LIST ||
        game.escape_progress != 0)
        return fail_input_test(
            error, error_size, "Escape did not resume the same battle");
    action = test_action(
        GAME_INPUT_MENU, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open !=
            GAME_INPUT_OVERLAY_BATTLE_SETTINGS ||
        game.atb_context != FANTASY_ATB_CONTEXT_SETTINGS ||
        game.input_settings_context !=
            FANTASY_ATB_CONTEXT_ABILITY_LIST)
        return fail_input_test(
            error, error_size,
            "battle settings were not reachable during combat");
    settings_tick = game.atb_tick;
    game_update(&game);
    if (game.atb_tick != settings_tick)
        return fail_input_test(
            error, error_size,
            "open battle settings did not hard-pause simulation");
    action = test_action(
        GAME_INPUT_CANCEL, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE ||
        game.atb_context != FANTASY_ATB_CONTEXT_ABILITY_LIST ||
        game.input_settings_context != FANTASY_ATB_CONTEXT_NONE)
        return fail_input_test(
            error, error_size,
            "battle settings did not restore command context");
    if (game_cycle_spell(&game, -1) != GAME_EVENT_CONFIRM ||
        game.selected_spell != 13)
        return fail_input_test(
            error, error_size,
            "ability cursor did not survive settings context");

    action = test_action(
        GAME_INPUT_COMMAND_NEXT, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&game, &action).event != GAME_EVENT_CONFIRM ||
        game.input_command_cursor != FANTASY_COMMAND_MAGIC)
        return fail_input_test(
            error, error_size,
            "command-memory selection was unreachable");
    action = test_action(
        GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    confirmation_steps++;
    if (outcome.event != GAME_EVENT_CONFIRM ||
        game.input_turn_armed != 1 ||
        game.battle_action.active)
        return fail_input_test(
            error, error_size,
            "turn confirmation did not arm before commitment");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.input_turn_armed != 1 ||
        restored.input_command_cursor != FANTASY_COMMAND_MAGIC)
        return fail_input_test(
            error, error_size,
            "armed turn confirmation did not round-trip");
    game = restored;
    outcome = game_input_apply(&game, &action);
    confirmation_steps++;
    if (outcome.event != GAME_EVENT_MAGIC ||
        game.input_turn_armed != 0 ||
        !game.battle_action.active ||
        game.battle_action.command != FANTASY_COMMAND_MAGIC ||
        ((game.party[0].command_state &
          FANTASY_COMMAND_MEMORY_MASK) >>
         FANTASY_COMMAND_MEMORY_SHIFT) !=
            (uint32_t)FANTASY_COMMAND_MAGIC)
        return fail_input_test(
            error, error_size,
            "confirmed command did not enter per-roster memory");

    if (!game_validate(&game, error, error_size))
        return false;
    encoded_size = game_save_encode(&game, payload);
    if (encoded_size != GAME_SAVE_BYTES)
        return fail_input_test(
            error, error_size,
            "remembered combat state could not be encoded");
    if (!game_save_decode(&restored, payload, sizeof payload))
        return fail_input_test(
            error, error_size,
            "remembered combat state could not be decoded");
    if (restored.battle_settings !=
            FANTASY_BATTLE_SETTING_MASK_ALL ||
        restored.input_command_cursor != FANTASY_COMMAND_MAGIC ||
        restored.selected_party != 2 ||
        restored.selected_spell != 13 ||
        restored.selected_unique != 0 ||
        restored.command_input != 3 ||
        ((restored.party[0].command_state &
          FANTASY_COMMAND_MEMORY_MASK) >>
         FANTASY_COMMAND_MEMORY_SHIFT) !=
            (uint32_t)FANTASY_COMMAND_MAGIC)
        return fail_input_test(
            error, error_size,
            "command and cursor memory did not round-trip");
    if (!game_validate(&restored, error, error_size))
        return false;
    payload_crc = kilixstate_crc32(payload, sizeof payload);

    game = restored;
    for (guard = 0; game.battle_action.active && guard < 64; ++guard)
        game_update(&game);
    if (game.battle_action.active)
        return fail_input_test(
            error, error_size,
            "first remembered command did not complete");
    game.party_atb[1].gauge =
        FANTASY_ATB_GAUGE_MAX - UINT32_C(1);
    game_update(&game);
    if (game.active_member != 1 ||
        game.party_atb[1].phase != FANTASY_ATB_SELECTING ||
        game.input_command_cursor != FANTASY_COMMAND_ATTACK)
        return fail_input_test(
            error, error_size,
            "second roster memory fixture did not become ready");
    action = test_action(
        GAME_INPUT_COMMAND_4, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    confirmation_steps++;
    if (outcome.event != GAME_EVENT_CONFIRM ||
        game.input_turn_armed != 1)
        return fail_input_test(
            error, error_size,
            "second roster confirmation did not arm");
    outcome = game_input_apply(&game, &action);
    confirmation_steps++;
    if (outcome.event != GAME_EVENT_DEFEND ||
        game.input_turn_armed != 0 ||
        !game.battle_action.active)
        return fail_input_test(
            error, error_size,
            "second roster command did not commit");
    memory_word =
        ((game.party[0].command_state &
          FANTASY_COMMAND_MEMORY_MASK) >>
         FANTASY_COMMAND_MEMORY_SHIFT) << 8u |
        ((game.party[1].command_state &
          FANTASY_COMMAND_MEMORY_MASK) >>
         FANTASY_COMMAND_MEMORY_SHIFT);
    if (memory_word !=
        ((uint32_t)FANTASY_COMMAND_MAGIC << 8u |
         (uint32_t)FANTASY_COMMAND_DEFEND) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.input_command_cursor != FANTASY_COMMAND_DEFEND ||
        ((restored.party[0].command_state &
          FANTASY_COMMAND_MEMORY_MASK) >>
         FANTASY_COMMAND_MEMORY_SHIFT) !=
            (uint32_t)FANTASY_COMMAND_MAGIC ||
        ((restored.party[1].command_state &
          FANTASY_COMMAND_MEMORY_MASK) >>
         FANTASY_COMMAND_MEMORY_SHIFT) !=
            (uint32_t)FANTASY_COMMAND_DEFEND)
        return fail_input_test(
            error, error_size,
            "per-roster command memory diverged");
    memory_payload_crc =
        kilixstate_crc32(payload, sizeof payload);

    report_u32(report, &offset, UINT32_C(0x42535431));
    report_u32(
        report, &offset, (uint32_t)GAME_BATTLE_SETTING_COUNT);
    report_u32(report, &offset, game.battle_settings);
    report_u32(report, &offset, (uint32_t)game.atb_mode);
    report_u32(report, &offset, (uint32_t)navigation_steps);
    report_u32(report, &offset, (uint32_t)GAME_AUTO_BATTLE_OFFERED);
    report_u32(report, &offset, memory_word);
    report_u32(report, &offset, (uint32_t)game.selected_party);
    report_u32(report, &offset, (uint32_t)game.selected_spell);
    report_u32(report, &offset, (uint32_t)game.command_input);
    report_u32(report, &offset, party_gauge);
    report_u32(report, &offset, enemy_gauge);
    report_u32(report, &offset, memory_payload_crc);
    report_u32(report, &offset, (uint32_t)confirmation_steps);
    report_u32(
        report, &offset,
        (uint32_t)restored.input_command_cursor);
    report_u32(report, &offset, payload_crc);
    if (offset != sizeof report)
        return fail_input_test(
            error, error_size,
            "battle settings report length drifted");
    if (hash != NULL)
        *hash = kilixstate_crc32(report, sizeof report);
    if (error != NULL && error_size > 0u) error[0] = '\0';
    return true;
}

static void settings_report_u32(
    uint8_t report[GAME_SETTINGS_REPORT_BYTES],
    size_t *offset, uint32_t value)
{
    if (!report || !offset ||
        *offset + 4u > GAME_SETTINGS_REPORT_BYTES)
        return;
    report[*offset] = (uint8_t)(value & UINT32_C(0xff));
    report[*offset + 1u] =
        (uint8_t)((value >> 8u) & UINT32_C(0xff));
    report[*offset + 2u] =
        (uint8_t)((value >> 16u) & UINT32_C(0xff));
    report[*offset + 3u] =
        (uint8_t)((value >> 24u) & UINT32_C(0xff));
    *offset += 4u;
}

bool game_settings_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    game_state invalid;
    game_state standard;
    game_state reduced;
    game_state disabled;
    game_state scale_game;
    game_state timing;
    game_state large_dialogue;
    game_state large_help;
    game_state large_menu;
    game_audio audio;
    kittyin_action_event action;
    game_input_outcome outcome;
    ki_td_view view;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t report[GAME_SETTINGS_REPORT_BYTES] = {0};
    char labels[GAME_SETTING_COUNT][48] = {{0}};
    size_t report_offset = 0u;
    uint32_t label_crc;
    uint32_t payload_crc;
    uint32_t scale_vector = 0u;
    uint32_t flash_vector;
    uint32_t encounter_mask = 0u;
    uint32_t audio_vector;
    uint32_t audio_signature;
    uint32_t timing_tick;
    uint32_t pagination_vector = 0u;
    int navigation_steps = 0;
    int adjustment_steps = 0;
    int index;
    int repeat;

    game_init(&game);
    action = test_action(
        GAME_INPUT_CANCEL, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_SYSTEM)
        return fail_input_test(
            error, error_size,
            "controller could not open the game-settings route");
    action = test_action(
        GAME_INPUT_DOWN, KITTYIN_DEVICE_GAMEPAD);
    for (index = 0; index < 6; ++index) {
        (void)game_input_apply(&game, &action);
        navigation_steps++;
    }
    action = test_action(
        GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
    outcome = game_input_apply(&game, &action);
    if (outcome.event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_SETTINGS ||
        game.input_system_cursor != 0)
        return fail_input_test(
            error, error_size,
            "controller could not enter game settings");

    for (index = 0; index <= GAME_SETTING_MESSAGE_SPEED; ++index) {
        if (index > 0) {
            action = test_action(
                GAME_INPUT_DOWN, KITTYIN_DEVICE_GAMEPAD);
            if (game_input_apply(&game, &action).event !=
                    GAME_EVENT_CONFIRM)
                return fail_input_test(
                    error, error_size,
                    "controller could not navigate game settings");
            navigation_steps++;
        }
        action = test_action(
            GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
        for (repeat = 0;
             repeat < (index == GAME_SETTING_PRESENTATION ? 3 : 1);
             ++repeat) {
            if (game_input_apply(&game, &action).event !=
                    GAME_EVENT_CONFIRM)
                return fail_input_test(
                    error, error_size,
                    "controller could not adjust a game setting");
            adjustment_steps++;
        }
    }
    for (index = GAME_SETTING_MUSIC_VOLUME;
         index <= GAME_SETTING_AMBIENCE_VOLUME; ++index) {
        int changes =
            index == GAME_SETTING_MUSIC_VOLUME ? 2 :
            (index == GAME_SETTING_EFFECTS_VOLUME ? 1 : 3);
        action = test_action(
            GAME_INPUT_DOWN, KITTYIN_DEVICE_GAMEPAD);
        if (game_input_apply(&game, &action).event !=
                GAME_EVENT_CONFIRM)
            return fail_input_test(
                error, error_size,
                "controller could not reach an audio bus");
        navigation_steps++;
        action = test_action(
            GAME_INPUT_LEFT, KITTYIN_DEVICE_GAMEPAD);
        for (repeat = 0; repeat < changes; ++repeat) {
            if (game_input_apply(&game, &action).event !=
                    GAME_EVENT_CONFIRM)
                return fail_input_test(
                    error, error_size,
                    "controller could not adjust an audio bus");
            adjustment_steps++;
        }
    }
    if (game.accessibility_mode != GAME_ACCESSIBILITY_LARGE_TEXT ||
        game.presentation_settings != UINT16_C(0x6555) ||
        game.battle_speed != 3 ||
        game.message_speed != 3 ||
        game.prompt_device != GAME_PROMPT_CONTROLLER)
        return fail_input_test(
            error, error_size,
            "game settings did not apply the declared matrix");
    for (index = 0; index < GAME_SETTING_COUNT; ++index)
        game_setting_label(
            &game, index, labels[index], sizeof labels[index]);
    label_crc = kilixstate_crc32(labels, sizeof labels);
    /* The declared matrix leaves the profile in large text, so the fitted
     * canvas is the accessibility one; the centred origin is derived from it
     * rather than restated, so a canvas move cannot silently pass here. */
    if (!game_fit_view(&game, 1280, 960, &view) ||
        view.scale != 1.0f ||
        view.origin_x !=
            (1280 - GAME_ACCESSIBILITY_LOGICAL_WIDTH) / 2 ||
        view.origin_y !=
            (960 - GAME_ACCESSIBILITY_LOGICAL_HEIGHT) / 2)
        return fail_input_test(
            error, error_size,
            "requested one-times viewport scale diverged");

    action = test_action(
        GAME_INPUT_CANCEL, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&game, &action).event != GAME_EVENT_MENU ||
        game.input_system_open != GAME_INPUT_OVERLAY_NONE ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.presentation_settings != game.presentation_settings ||
        restored.accessibility_mode != game.accessibility_mode ||
        restored.battle_speed != game.battle_speed ||
        restored.message_speed != game.message_speed)
        return fail_input_test(
            error, error_size,
            "version-12 game settings did not round-trip");
    payload_crc = kilixstate_crc32(payload, sizeof payload);
    invalid = restored;
    invalid.presentation_settings =
        (uint16_t)(
            (invalid.presentation_settings &
             (uint16_t)~(UINT16_C(7) <<
                         GAME_SETTING_MUSIC_VOLUME_SHIFT)) |
            (UINT16_C(7) <<
             GAME_SETTING_MUSIC_VOLUME_SHIFT));
    if (game_validate(&invalid, NULL, 0u) ||
        game_save_encode(&invalid, payload) != 0u)
        return fail_input_test(
            error, error_size,
            "invalid packed audio level was accepted");

    standard = restored;
    if (game_open_settings(&standard) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size, "standard-flash settings did not open");
    standard.input_system_cursor = GAME_SETTING_FLASH;
    if (game_adjust_setting(&standard, -1) != GAME_EVENT_CONFIRM ||
        game_close_settings(&standard) != GAME_EVENT_MENU ||
        game_begin_encounter_id(&standard, 0) != GAME_EVENT_ENCOUNTER ||
        standard.flash_ticks != 8)
        return fail_input_test(
            error, error_size, "standard flash policy diverged");
    reduced = restored;
    if (game_begin_encounter_id(&reduced, 0) != GAME_EVENT_ENCOUNTER ||
        reduced.flash_ticks != 2)
        return fail_input_test(
            error, error_size, "reduced flash policy diverged");
    disabled = restored;
    if (game_open_settings(&disabled) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size, "disabled-flash settings did not open");
    disabled.input_system_cursor = GAME_SETTING_FLASH;
    if (game_adjust_setting(&disabled, 1) != GAME_EVENT_CONFIRM ||
        game_close_settings(&disabled) != GAME_EVENT_MENU ||
        game_begin_encounter_id(&disabled, 0) != GAME_EVENT_ENCOUNTER ||
        disabled.flash_ticks != 0)
        return fail_input_test(
            error, error_size, "disabled flash policy diverged");
    flash_vector =
        (uint32_t)standard.flash_ticks |
        (uint32_t)reduced.flash_ticks << 8u |
        (uint32_t)disabled.flash_ticks << 16u;

    for (index = GAME_DISPLAY_SCALE_AUTO;
         index <= GAME_DISPLAY_SCALE_3X; ++index) {
        game_init(&scale_game);
        if (index > GAME_DISPLAY_SCALE_AUTO) {
            if (game_open_settings(&scale_game) != GAME_EVENT_MENU)
                return fail_input_test(
                    error, error_size,
                    "viewport-scale settings did not open");
            scale_game.input_system_cursor =
                GAME_SETTING_DISPLAY_SCALE;
            for (repeat = 0; repeat < index; ++repeat)
                if (game_adjust_setting(&scale_game, 1) !=
                        GAME_EVENT_CONFIRM)
                    return fail_input_test(
                        error, error_size,
                        "viewport-scale choice was unreachable");
            if (game_close_settings(&scale_game) != GAME_EVENT_MENU)
                return fail_input_test(
                    error, error_size,
                    "viewport-scale settings did not close");
        }
        /* The matrix has to be exercised on a framebuffer that can actually
         * express every choice, so it is derived from the canvas: at four
         * times the logical canvas, auto fits 4x and the 1x/2x/3x requests
         * each clamp to exactly what they asked for. */
        if (!game_fit_view(
                &scale_game, GAME_LOGICAL_WIDTH * 4,
                GAME_LOGICAL_HEIGHT * 4, &view) ||
            view.scale != (float)(
                index == GAME_DISPLAY_SCALE_AUTO ? 4 : index))
            return fail_input_test(
                error, error_size,
                "viewport-scale matrix diverged");
        scale_vector |=
            (uint32_t)(int)view.scale <<
            (unsigned int)(index * 8);
    }

    game_init(&standard);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (!game_remove_all_gear(
                &standard, standard.party[index].roster_id))
            return fail_input_test(
                error, error_size,
                "standard encounter gear fixture diverged");
    standard.encounter_meter =
        (uint16_t)(standard.encounter_target - UINT16_C(1));
    if (game_move(&standard, 0, 1) != GAME_EVENT_ENCOUNTER)
        return fail_input_test(
            error, error_size,
            "standard encounter option diverged");
    encounter_mask |= UINT32_C(1);
    game_init(&reduced);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (!game_remove_all_gear(
                &reduced, reduced.party[index].roster_id))
            return fail_input_test(
                error, error_size,
                "reduced encounter gear fixture diverged");
    if (game_open_settings(&reduced) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size, "reduced encounters did not open");
    reduced.input_system_cursor = GAME_SETTING_ENCOUNTERS;
    if (game_adjust_setting(&reduced, 1) != GAME_EVENT_CONFIRM ||
        game_close_settings(&reduced) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size, "reduced encounters were unreachable");
    reduced.encounter_meter =
        (uint16_t)(
            (uint32_t)reduced.encounter_target * UINT32_C(2) -
            UINT32_C(1));
    if (game_move(&reduced, 0, 1) != GAME_EVENT_ENCOUNTER)
        return fail_input_test(
            error, error_size,
            "reduced encounter option diverged");
    encounter_mask |= UINT32_C(2);
    game_init(&disabled);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (!game_remove_all_gear(
                &disabled, disabled.party[index].roster_id))
            return fail_input_test(
                error, error_size,
                "disabled encounter gear fixture diverged");
    if (game_open_settings(&disabled) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size, "disabled encounters did not open");
    disabled.input_system_cursor = GAME_SETTING_ENCOUNTERS;
    if (game_adjust_setting(&disabled, 1) != GAME_EVENT_CONFIRM ||
        game_adjust_setting(&disabled, 1) != GAME_EVENT_CONFIRM ||
        game_close_settings(&disabled) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size, "disabled encounters were unreachable");
    disabled.encounter_meter = disabled.encounter_target;
    if (game_move(&disabled, 0, 1) != GAME_EVENT_CONFIRM ||
        disabled.mode != GAME_MODE_WORLD ||
        disabled.encounter_meter != disabled.encounter_target)
        return fail_input_test(
            error, error_size,
            "disabled encounter option diverged");
    encounter_mask |= UINT32_C(4);

    if (!game_audio_init(&audio, false))
        return fail_input_test(
            error, error_size,
            "settings audio fixture could not initialize");
    if (!game_audio_sync_state(&audio, &restored) ||
        audio.runtime.buses[
            KILIX_GAME_AUDIO_BUS_MUSIC].target != 0.50f ||
        audio.runtime.buses[
            KILIX_GAME_AUDIO_BUS_SFX].target != 0.75f ||
        audio.runtime.buses[
            KILIX_GAME_AUDIO_BUS_AMBIENCE].target != 0.25f ||
        audio.runtime.buses[
            KILIX_GAME_AUDIO_BUS_UI].target != 0.75f) {
        game_audio_shutdown(&audio);
        return fail_input_test(
            error, error_size,
            "independent audio bus levels diverged");
    }
    audio_vector =
        UINT32_C(50) |
        UINT32_C(75) << 8u |
        UINT32_C(25) << 16u |
        UINT32_C(75) << 24u;
    audio_signature = audio.observed_settings;
    game_audio_shutdown(&audio);

    game_init(&timing);
    if (game_begin_encounter_id(&timing, 0) !=
            GAME_EVENT_ENCOUNTER ||
        game_toggle_atb_mode(&timing) != GAME_EVENT_CONFIRM ||
        game_open_settings(&timing) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size,
            "timing-assist pause fixture did not open");
    timing_tick = timing.atb_tick;
    game_update(&timing);
    if (timing.atb_tick != timing_tick ||
        timing.atb_context != FANTASY_ATB_CONTEXT_SETTINGS ||
        game_close_settings(&timing) != GAME_EVENT_MENU ||
        game_toggle_battle_pause(&timing) != GAME_EVENT_CONFIRM ||
        timing.manual_pause != 1)
        return fail_input_test(
            error, error_size,
            "timing slowdown or pause assist diverged");

    game_init(&large_dialogue);
    large_dialogue.accessibility_mode =
        GAME_ACCESSIBILITY_LARGE_TEXT;
    large_dialogue.mode = GAME_MODE_DIALOGUE;
    large_dialogue.dialogue_event = -1;
    (void)snprintf(
        large_dialogue.message, sizeof large_dialogue.message,
        "Large text keeps every word on focused pages before a "
        "confirmation can advance the underlying story state.");
    action = test_action(
        GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&large_dialogue, &action).event !=
            GAME_EVENT_CONFIRM ||
        large_dialogue.mode != GAME_MODE_DIALOGUE ||
        large_dialogue.accessibility_page != 1)
        return fail_input_test(
            error, error_size,
            "large-text dialogue did not stop at its second page");
    if (game_input_apply(&large_dialogue, &action).event !=
            GAME_EVENT_NONE ||
        large_dialogue.mode != GAME_MODE_WORLD ||
        large_dialogue.accessibility_page != 0)
        return fail_input_test(
            error, error_size,
            "large-text dialogue did not converge after its final page");
    pagination_vector |= UINT32_C(1);

    game_init(&large_help);
    large_help.accessibility_mode = GAME_ACCESSIBILITY_LARGE_TEXT;
    if (game_open_system_menu(&large_help) != GAME_EVENT_MENU ||
        game_open_help(&large_help) != GAME_EVENT_MENU)
        return fail_input_test(
            error, error_size,
            "large-text Help fixture did not open");
    action = test_action(
        GAME_INPUT_RIGHT, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&large_help, &action).event !=
            GAME_EVENT_CONFIRM ||
        large_help.accessibility_page != 1)
        return fail_input_test(
            error, error_size,
            "large-text Help page navigation was unreachable");
    action = test_action(
        GAME_INPUT_CONFIRM, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&large_help, &action).event !=
            GAME_EVENT_MENU ||
        large_help.input_system_open != GAME_INPUT_OVERLAY_SYSTEM ||
        large_help.accessibility_page != 0)
        return fail_input_test(
            error, error_size,
            "large-text Help did not return to System");
    pagination_vector |= UINT32_C(2);

    game_init(&large_menu);
    large_menu.accessibility_mode = GAME_ACCESSIBILITY_LARGE_TEXT;
    large_menu.mode = GAME_MODE_MENU;
    action = test_action(
        GAME_INPUT_COMMAND_NEXT, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&large_menu, &action).event !=
            GAME_EVENT_CONFIRM ||
        large_menu.accessibility_page != 1)
        return fail_input_test(
            error, error_size,
            "large-text party detail pagination was unreachable");
    action = test_action(
        GAME_INPUT_DOWN, KITTYIN_DEVICE_GAMEPAD);
    if (game_input_apply(&large_menu, &action).event !=
            GAME_EVENT_CONFIRM ||
        large_menu.accessibility_page != 0)
        return fail_input_test(
            error, error_size,
            "large-text detail page did not reset with selection");
    pagination_vector |= UINT32_C(4);

    settings_report_u32(
        report, &report_offset, UINT32_C(0x53455431));
    settings_report_u32(
        report, &report_offset, (uint32_t)GAME_SETTING_COUNT);
    settings_report_u32(
        report, &report_offset, (uint32_t)navigation_steps);
    settings_report_u32(
        report, &report_offset, (uint32_t)adjustment_steps);
    settings_report_u32(
        report, &report_offset,
        (uint32_t)restored.presentation_settings);
    settings_report_u32(
        report, &report_offset,
        (uint32_t)restored.accessibility_mode);
    settings_report_u32(
        report, &report_offset,
        (uint32_t)restored.battle_speed << 16u |
        (uint32_t)restored.message_speed);
    settings_report_u32(report, &report_offset, label_crc);
    settings_report_u32(report, &report_offset, payload_crc);
    settings_report_u32(report, &report_offset, scale_vector);
    settings_report_u32(
        report, &report_offset,
        (uint32_t)view.origin_x << 16u |
        (uint32_t)view.origin_y);
    settings_report_u32(report, &report_offset, flash_vector);
    settings_report_u32(report, &report_offset, encounter_mask);
    settings_report_u32(report, &report_offset, audio_vector);
    settings_report_u32(report, &report_offset, audio_signature);
    settings_report_u32(report, &report_offset, timing_tick);
    settings_report_u32(report, &report_offset, UINT32_C(12));
    settings_report_u32(report, &report_offset, UINT32_C(1));
    settings_report_u32(
        report, &report_offset,
        (uint32_t)GAME_COLOR_CUES_SHAPES_AND_TEXT + UINT32_C(1));
    settings_report_u32(
        report, &report_offset,
        (uint32_t)GAME_ENCOUNTERS_OFF + UINT32_C(1));
    settings_report_u32(
        report, &report_offset,
        (uint32_t)GAME_FLASH_OFF + UINT32_C(1));
    settings_report_u32(
        report, &report_offset,
        UINT32_C(3) << 16u |
        ((uint32_t)GAME_SETTING_AUDIO_LEVEL_MAX + UINT32_C(1)));
    settings_report_u32(
        report, &report_offset,
        UINT32_C(15) | pagination_vector << 8u);
    settings_report_u32(
        report, &report_offset,
        (uint32_t)game.prompt_device);
    if (report_offset != sizeof report)
        return fail_input_test(
            error, error_size,
            "game settings report length drifted");
    if (hash != NULL)
        *hash = kilixstate_crc32(report, sizeof report);
    if (error != NULL && error_size > 0u) error[0] = '\0';
    return true;
}
