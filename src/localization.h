#ifndef KILIX_FANTASY_LOCALIZATION_H
#define KILIX_FANTASY_LOCALIZATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GAME_LOCALIZATION_SCHEMA_VERSION 1u
#define GAME_LOCALIZATION_MAX_LINES 16u
#define GAME_LOCALIZATION_LINE_BYTES 64u
#define GAME_LOCALIZATION_REPORT_BYTES 96u
#define GAME_LOCALIZATION_EXPECTED_CRC UINT32_C(0xbec1ad8f)
#define GAME_LOCALIZATION_RENDER_EXPECTED_CRC UINT32_C(0xa529458b)

typedef enum game_localization_domain {
    GAME_LOCALIZATION_DIALOGUE = 0,
    GAME_LOCALIZATION_BATTLE = 1,
    GAME_LOCALIZATION_EQUIPMENT = 2,
    GAME_LOCALIZATION_ABILITY = 3,
    GAME_LOCALIZATION_DOMAIN_COUNT = 4
} game_localization_domain;

typedef struct game_localized_string {
    const char *id;
    const char *text;
    game_localization_domain domain;
} game_localized_string;

typedef struct game_localized_template {
    const char *id;
    const char *one;
    const char *other;
    game_localization_domain domain;
    size_t variable_count;
    const char *variable_names[3];
    const char *variable_samples[3];
} game_localized_template;

typedef struct game_localization_argument {
    const char *name;
    const char *value;
} game_localization_argument;

const char *game_localization_lookup(const char *id);
bool game_localization_format(
    const char *id, int count,
    const game_localization_argument *arguments, size_t argument_count,
    char *text, size_t text_size);
bool game_localization_pseudo(
    const char *source, char *text, size_t text_size);
size_t game_localization_wrap(
    const char *text, size_t columns, size_t line_capacity,
    char lines[][GAME_LOCALIZATION_LINE_BYTES], bool *complete);
bool game_localization_layout(
    game_localization_domain domain, size_t *columns, size_t *lines);
bool game_localization_stress_sample(
    game_localization_domain domain,
    char *id, size_t id_size, char *text, size_t text_size);
bool game_localization_selftest(
    uint32_t *hash, char *error, size_t error_size);

#endif
