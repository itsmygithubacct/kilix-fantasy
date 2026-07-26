#include "localization.h"

#include "kilix_game_kit.h"

#include <stdio.h>
#include <string.h>

#include "generated_localization.h"

static bool localization_fail(
    char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static uint32_t localization_mix_byte(uint32_t hash, unsigned char value)
{
    hash ^= (uint32_t)value;
    return hash * UINT32_C(16777619);
}

static uint32_t localization_mix_text(uint32_t hash, const char *text)
{
    const unsigned char *cursor =
        (const unsigned char *)(text ? text : "");
    while (*cursor != '\0')
        hash = localization_mix_byte(hash, *cursor++);
    return localization_mix_byte(hash, UINT8_C(255));
}

static void localization_put_u32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)(value & UINT32_C(0xff));
    bytes[1] = (uint8_t)((value >> 8u) & UINT32_C(0xff));
    bytes[2] = (uint8_t)((value >> 16u) & UINT32_C(0xff));
    bytes[3] = (uint8_t)((value >> 24u) & UINT32_C(0xff));
}

const char *game_localization_lookup(const char *id)
{
    size_t low = 0u;
    size_t high = GAME_LOCALIZED_STRING_COUNT;
    if (!id || id[0] == '\0') return NULL;
    while (low < high) {
        size_t middle = low + (high - low) / 2u;
        int comparison =
            strcmp(id, GAME_LOCALIZED_STRINGS[middle].id);
        if (comparison == 0)
            return GAME_LOCALIZED_STRINGS[middle].text;
        if (comparison < 0)
            high = middle;
        else
            low = middle + 1u;
    }
    return NULL;
}

static const game_localized_template *localization_template(
    const char *id)
{
    size_t index;
    if (!id || id[0] == '\0') return NULL;
    for (index = 0u;
         index < GAME_LOCALIZED_TEMPLATE_COUNT; ++index)
        if (strcmp(id, GAME_LOCALIZED_TEMPLATES[index].id) == 0)
            return &GAME_LOCALIZED_TEMPLATES[index];
    return NULL;
}

static const char *localization_argument_value(
    const game_localization_argument *arguments, size_t argument_count,
    const char *name)
{
    size_t index;
    if (!name) return NULL;
    for (index = 0u; index < argument_count; ++index)
        if (arguments[index].name && arguments[index].value &&
            strcmp(arguments[index].name, name) == 0)
            return arguments[index].value;
    return NULL;
}

static bool localization_append(
    char *text, size_t text_size, size_t *offset,
    const char *value, size_t value_size)
{
    if (!text || !offset || !value ||
        *offset >= text_size ||
        value_size >= text_size - *offset)
        return false;
    (void)memcpy(text + *offset, value, value_size);
    *offset += value_size;
    text[*offset] = '\0';
    return true;
}

bool game_localization_format(
    const char *id, int count,
    const game_localization_argument *arguments, size_t argument_count,
    char *text, size_t text_size)
{
    const game_localized_template *template = localization_template(id);
    const char *source;
    size_t offset = 0u;
    size_t cursor = 0u;
    size_t index;
    if (!text || text_size == 0u) return false;
    text[0] = '\0';
    if (!template ||
        argument_count != template->variable_count ||
        (argument_count > 0u && !arguments))
        return false;
    for (index = 0u; index < argument_count; ++index) {
        size_t duplicate;
        if (!arguments[index].name || !arguments[index].value)
            return false;
        for (duplicate = index + 1u;
             duplicate < argument_count; ++duplicate)
            if (arguments[duplicate].name &&
                strcmp(
                    arguments[index].name,
                    arguments[duplicate].name) == 0)
                return false;
    }
    for (index = 0u; index < template->variable_count; ++index)
        if (!localization_argument_value(
                arguments, argument_count,
                template->variable_names[index]))
            return false;
    source = count == 1 ? template->one : template->other;
    while (source[cursor] != '\0') {
        if (source[cursor] == '{') {
            const char *value;
            char name[32];
            char count_text[24];
            size_t end = cursor + 1u;
            size_t name_size;
            while (source[end] != '\0' && source[end] != '}') end++;
            if (source[end] != '}') goto failed;
            name_size = end - cursor - 1u;
            if (name_size == 0u || name_size >= sizeof name)
                goto failed;
            (void)memcpy(name, source + cursor + 1u, name_size);
            name[name_size] = '\0';
            if (strcmp(name, "count") == 0) {
                (void)snprintf(
                    count_text, sizeof count_text, "%d", count);
                value = count_text;
            } else {
                value = localization_argument_value(
                    arguments, argument_count, name);
                if (!value) goto failed;
            }
            if (!localization_append(
                    text, text_size, &offset, value, strlen(value)))
                goto failed;
            cursor = end + 1u;
        } else {
            if (!localization_append(
                    text, text_size, &offset, source + cursor, 1u))
                goto failed;
            cursor++;
        }
    }
    return true;

failed:
    text[0] = '\0';
    return false;
}

bool game_localization_pseudo(
    const char *source, char *text, size_t text_size)
{
    const unsigned char *input =
        (const unsigned char *)(source ? source : "");
    size_t required = 3u;
    size_t offset = 0u;
    if (!text || text_size == 0u) return false;
    text[0] = '\0';
    while (*input != '\0') {
        bool vowel =
            *input == (unsigned char)'A' ||
            *input == (unsigned char)'E' ||
            *input == (unsigned char)'I' ||
            *input == (unsigned char)'O' ||
            *input == (unsigned char)'U' ||
            *input == (unsigned char)'a' ||
            *input == (unsigned char)'e' ||
            *input == (unsigned char)'i' ||
            *input == (unsigned char)'o' ||
            *input == (unsigned char)'u';
        if (*input < 32u || *input > 126u) return false;
        if (required > SIZE_MAX - (vowel ? 2u : 1u))
            return false;
        required += vowel ? 2u : 1u;
        input++;
    }
    if (required > text_size) return false;
    input = (const unsigned char *)(source ? source : "");
    text[offset++] = '[';
    while (*input != '\0') {
        unsigned char glyph = *input++;
        bool vowel =
            glyph == (unsigned char)'A' ||
            glyph == (unsigned char)'E' ||
            glyph == (unsigned char)'I' ||
            glyph == (unsigned char)'O' ||
            glyph == (unsigned char)'U' ||
            glyph == (unsigned char)'a' ||
            glyph == (unsigned char)'e' ||
            glyph == (unsigned char)'i' ||
            glyph == (unsigned char)'o' ||
            glyph == (unsigned char)'u';
        text[offset++] = (char)glyph;
        if (vowel) text[offset++] = '~';
    }
    text[offset++] = ']';
    text[offset] = '\0';
    return true;
}

size_t game_localization_wrap(
    const char *text, size_t columns, size_t line_capacity,
    char lines[][GAME_LOCALIZATION_LINE_BYTES], bool *complete)
{
    size_t count = 0u;
    size_t cursor = 0u;
    size_t length;
    if (complete) *complete = false;
    if (!text || !lines || line_capacity == 0u ||
        line_capacity > GAME_LOCALIZATION_MAX_LINES ||
        columns == 0u ||
        columns >= GAME_LOCALIZATION_LINE_BYTES)
        return 0u;
    length = strlen(text);
    while (cursor < length && count < line_capacity) {
        size_t remaining;
        size_t take;
        while (cursor < length && text[cursor] == ' ') cursor++;
        if (cursor >= length) break;
        remaining = length - cursor;
        take = remaining < columns ? remaining : columns;
        if (take < remaining) {
            size_t split = take;
            while (
                split > columns / 2u &&
                text[cursor + split] != ' ')
                split--;
            if (split > columns / 2u) take = split;
        }
        (void)memcpy(lines[count], text + cursor, take);
        lines[count][take] = '\0';
        cursor += take;
        while (cursor < length && text[cursor] == ' ') cursor++;
        count++;
    }
    if (complete) *complete = cursor == length;
    return count;
}

bool game_localization_layout(
    game_localization_domain domain, size_t *columns, size_t *lines)
{
    static const size_t column_counts[GAME_LOCALIZATION_DOMAIN_COUNT] = {
        38u, 47u, 38u, 47u
    };
    static const size_t line_counts[GAME_LOCALIZATION_DOMAIN_COUNT] = {
        5u, 3u, 3u, 3u
    };
    if (domain < GAME_LOCALIZATION_DIALOGUE ||
        domain >= GAME_LOCALIZATION_DOMAIN_COUNT ||
        !columns || !lines)
        return false;
    *columns = column_counts[domain];
    *lines = line_counts[domain];
    return true;
}

bool game_localization_stress_sample(
    game_localization_domain domain,
    char *id, size_t id_size, char *text, size_t text_size)
{
    const game_localized_string *selected = NULL;
    size_t selected_size = 0u;
    size_t index;
    if (
        domain < GAME_LOCALIZATION_DIALOGUE ||
        domain >= GAME_LOCALIZATION_DOMAIN_COUNT ||
        !id || id_size == 0u || !text || text_size == 0u
    )
        return false;
    id[0] = '\0';
    text[0] = '\0';
    for (index = 0u; index < GAME_LOCALIZED_STRING_COUNT; ++index) {
        const game_localized_string *candidate =
            &GAME_LOCALIZED_STRINGS[index];
        char pseudo[256];
        size_t pseudo_size;
        if (
            candidate->domain != domain ||
            !game_localization_pseudo(
                candidate->text, pseudo, sizeof pseudo)
        )
            continue;
        pseudo_size = strlen(pseudo);
        if (
            !selected || pseudo_size > selected_size ||
            (pseudo_size == selected_size &&
             strcmp(candidate->id, selected->id) < 0)
        ) {
            selected = candidate;
            selected_size = pseudo_size;
        }
    }
    if (
        !selected ||
        strlen(selected->id) >= id_size ||
        !game_localization_pseudo(
            selected->text, text, text_size)
    )
        return false;
    (void)snprintf(id, id_size, "%s", selected->id);
    return true;
}

static bool localization_fixture(
    uint8_t report[GAME_LOCALIZATION_REPORT_BYTES],
    char *error, size_t error_size)
{
    uint32_t id_hashes[GAME_LOCALIZATION_DOMAIN_COUNT] = {
        UINT32_C(2166136261), UINT32_C(2166136261),
        UINT32_C(2166136261), UINT32_C(2166136261)
    };
    uint32_t text_hashes[GAME_LOCALIZATION_DOMAIN_COUNT] = {
        UINT32_C(2166136261), UINT32_C(2166136261),
        UINT32_C(2166136261), UINT32_C(2166136261)
    };
    uint32_t pseudo_hashes[GAME_LOCALIZATION_DOMAIN_COUNT] = {
        UINT32_C(2166136261), UINT32_C(2166136261),
        UINT32_C(2166136261), UINT32_C(2166136261)
    };
    uint32_t template_hash = UINT32_C(2166136261);
    uint32_t format_hash = UINT32_C(2166136261);
    uint32_t counts[GAME_LOCALIZATION_DOMAIN_COUNT] = {0u, 0u, 0u, 0u};
    uint32_t maximum_source[GAME_LOCALIZATION_DOMAIN_COUNT] = {
        0u, 0u, 0u, 0u
    };
    uint32_t maximum_pseudo[GAME_LOCALIZATION_DOMAIN_COUNT] = {
        0u, 0u, 0u, 0u
    };
    size_t index;
    size_t word = 0u;
    unsigned int plural_templates = 0u;
    if (!report)
        return localization_fail(
            error, error_size, "localization report is absent");
    (void)memset(report, 0, GAME_LOCALIZATION_REPORT_BYTES);
    for (index = 0u; index < GAME_LOCALIZED_STRING_COUNT; ++index) {
        const game_localized_string *record =
            &GAME_LOCALIZED_STRINGS[index];
        char pseudo[256];
        char wrapped[GAME_LOCALIZATION_MAX_LINES]
                    [GAME_LOCALIZATION_LINE_BYTES] = {{0}};
        size_t columns;
        size_t lines;
        size_t line_count;
        size_t glyph;
        size_t source_size;
        size_t pseudo_size;
        bool complete = false;
        if (
            !record->id || !record->text ||
            record->domain < GAME_LOCALIZATION_DIALOGUE ||
            record->domain >= GAME_LOCALIZATION_DOMAIN_COUNT ||
            (index > 0u &&
             strcmp(
                 GAME_LOCALIZED_STRINGS[index - 1u].id,
                 record->id) >= 0) ||
            game_localization_lookup(record->id) != record->text ||
            !game_localization_layout(
                record->domain, &columns, &lines) ||
            !game_localization_pseudo(
                record->text, pseudo, sizeof pseudo)
        )
            return localization_fail(
                error, error_size,
                "localized string identity or lookup drifted");
        line_count = game_localization_wrap(
            pseudo, columns, lines, wrapped, &complete);
        if (!complete || line_count == 0u)
            return localization_fail(
                error, error_size,
                "pseudolocalized string was clipped");
        for (glyph = 0u; pseudo[glyph] != '\0'; ++glyph)
            if ((unsigned char)pseudo[glyph] < 32u ||
                (unsigned char)pseudo[glyph] > 126u)
                return localization_fail(
                    error, error_size,
                    "pseudolocale used an unsupported glyph");
        source_size = strlen(record->text);
        pseudo_size = strlen(pseudo);
        if (source_size > UINT32_MAX || pseudo_size > UINT32_MAX)
            return localization_fail(
                error, error_size,
                "localized string length overflowed its report");
        counts[record->domain]++;
        if ((uint32_t)source_size > maximum_source[record->domain])
            maximum_source[record->domain] = (uint32_t)source_size;
        if ((uint32_t)pseudo_size > maximum_pseudo[record->domain])
            maximum_pseudo[record->domain] = (uint32_t)pseudo_size;
        id_hashes[record->domain] =
            localization_mix_text(
                id_hashes[record->domain], record->id);
        text_hashes[record->domain] =
            localization_mix_text(
                text_hashes[record->domain], record->text);
        pseudo_hashes[record->domain] =
            localization_mix_text(
                pseudo_hashes[record->domain], pseudo);
    }
    if (
        counts[GAME_LOCALIZATION_DIALOGUE] !=
            GAME_LOCALIZED_DIALOGUE_COUNT ||
        counts[GAME_LOCALIZATION_BATTLE] !=
            GAME_LOCALIZED_BATTLE_COUNT ||
        counts[GAME_LOCALIZATION_EQUIPMENT] !=
            GAME_LOCALIZED_EQUIPMENT_COUNT ||
        counts[GAME_LOCALIZATION_ABILITY] !=
            GAME_LOCALIZED_ABILITY_COUNT ||
        strcmp(
            game_localization_lookup("ability.spell.fire.name"),
            "Fire") != 0 ||
        game_localization_lookup("ability.spell.missing.name") != NULL
    )
        return localization_fail(
            error, error_size,
            "localized catalog coverage drifted");
    for (index = 0u;
         index < GAME_LOCALIZED_TEMPLATE_COUNT; ++index) {
        const game_localized_template *template =
            &GAME_LOCALIZED_TEMPLATES[index];
        game_localization_argument arguments[3] = {{0}};
        char one[256];
        char other[256];
        char pseudo[384];
        char wrapped[GAME_LOCALIZATION_MAX_LINES]
                    [GAME_LOCALIZATION_LINE_BYTES] = {{0}};
        size_t columns;
        size_t lines;
        size_t argument;
        bool complete = false;
        for (argument = 0u;
             argument < template->variable_count; ++argument) {
            arguments[argument].name =
                template->variable_names[argument];
            arguments[argument].value =
                template->variable_samples[argument];
        }
        if (
            template->domain < GAME_LOCALIZATION_DIALOGUE ||
            template->domain >= GAME_LOCALIZATION_DOMAIN_COUNT ||
            template->variable_count > 3u ||
            !game_localization_format(
                template->id, 1, arguments,
                template->variable_count, one, sizeof one) ||
            !game_localization_format(
                template->id, 999999, arguments,
                template->variable_count, other, sizeof other) ||
            !game_localization_pseudo(other, pseudo, sizeof pseudo) ||
            !game_localization_layout(
                template->domain, &columns, &lines) ||
            game_localization_wrap(
                pseudo, columns, lines, wrapped, &complete) == 0u ||
            !complete
        )
            return localization_fail(
                error, error_size,
                "localized variable template or layout drifted");
        if (strcmp(template->one, template->other) != 0)
            plural_templates++;
        template_hash = localization_mix_text(
            template_hash, template->id);
        template_hash = localization_mix_text(
            template_hash, template->one);
        template_hash = localization_mix_text(
            template_hash, template->other);
        format_hash = localization_mix_text(format_hash, one);
        format_hash = localization_mix_text(format_hash, other);
    }
    {
        game_localization_argument duplicate_arguments[2] = {
            {"source", "A"}, {"source", "B"}
        };
        game_localization_argument null_name_arguments[2] = {
            {NULL, "A"}, {"source", "B"}
        };
        game_localization_argument unknown_arguments[2] = {
            {"source", "A"}, {"unknown", "B"}
        };
        char rejected[8];
        if (
            plural_templates < 2u ||
            game_localization_format(
                "battle.hit-points", 2, NULL, 0u,
                rejected, sizeof rejected) ||
            game_localization_format(
                "localization.unknown", 1, NULL, 0u,
                rejected, sizeof rejected) ||
            game_localization_format(
                "battle.hit-points", 2,
                duplicate_arguments, 2u,
                rejected, sizeof rejected) ||
            game_localization_format(
                "battle.hit-points", 2,
                null_name_arguments, 2u,
                rejected, sizeof rejected) ||
            game_localization_format(
                "battle.hit-points", 2,
                unknown_arguments, 2u,
                rejected, sizeof rejected) ||
            game_localization_pseudo(
                "A deliberately long value", rejected,
                sizeof rejected)
        )
            return localization_fail(
                error, error_size,
                "localization negative boundary was accepted");
    }
#define LOCALIZATION_REPORT_WORD(value) \
    do { \
        localization_put_u32(report + word * 4u, (uint32_t)(value)); \
        word++; \
    } while (0)
    LOCALIZATION_REPORT_WORD(UINT32_C(0x4c4f4331));
    LOCALIZATION_REPORT_WORD(
        (uint32_t)GAME_LOCALIZED_STRING_COUNT |
        ((uint32_t)GAME_LOCALIZED_TEMPLATE_COUNT << 24u));
    for (index = 0u; index < GAME_LOCALIZATION_DOMAIN_COUNT; ++index)
        LOCALIZATION_REPORT_WORD(counts[index]);
    for (index = 0u; index < GAME_LOCALIZATION_DOMAIN_COUNT; ++index)
        LOCALIZATION_REPORT_WORD(id_hashes[index]);
    for (index = 0u; index < GAME_LOCALIZATION_DOMAIN_COUNT; ++index)
        LOCALIZATION_REPORT_WORD(text_hashes[index]);
    for (index = 0u; index < GAME_LOCALIZATION_DOMAIN_COUNT; ++index)
        LOCALIZATION_REPORT_WORD(pseudo_hashes[index]);
    for (index = 0u; index < GAME_LOCALIZATION_DOMAIN_COUNT; ++index)
        LOCALIZATION_REPORT_WORD(
            maximum_source[index] |
            (maximum_pseudo[index] << 16u));
    LOCALIZATION_REPORT_WORD(template_hash);
    LOCALIZATION_REPORT_WORD(
        format_hash ^ (uint32_t)plural_templates);
#undef LOCALIZATION_REPORT_WORD
    if (word * 4u != GAME_LOCALIZATION_REPORT_BYTES)
        return localization_fail(
            error, error_size,
            "localization report length drifted");
    return true;
}

bool game_localization_selftest(
    uint32_t *hash, char *error, size_t error_size)
{
    uint8_t first[GAME_LOCALIZATION_REPORT_BYTES] = {0};
    uint8_t second[GAME_LOCALIZATION_REPORT_BYTES] = {0};
    if (
        !localization_fixture(first, error, error_size) ||
        !localization_fixture(second, error, error_size)
    )
        return false;
    if (memcmp(first, second, sizeof first) != 0)
        return localization_fail(
            error, error_size,
            "localization deterministic audits diverged");
    if (hash)
        *hash = kilixstate_crc32(first, sizeof first);
    if (error && error_size > 0u) error[0] = '\0';
    return true;
}
