#include "game.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GRAPHICS_PATH_BYTES 512u
#define GRAPHICS_MANIFEST_LIMIT (1024u * 1024u)
#define GRAPHICS_CACHE_BYTES (128u * 1024u * 1024u)

typedef struct atlas_expectation {
    const char *id;
    uint32_t columns;
    uint32_t rows;
} atlas_expectation;

static const atlas_expectation ATLAS_EXPECTATIONS[
    GAME_GRAPHICS_ATLAS_COUNT] = {
    {
        "characters",
        GAME_FIELD_POSE_COLUMN_COUNT,
        GAME_FIELD_CHARACTER_ROW_COUNT
    },
    {
        "enemies",
        GAME_ENEMY_ATLAS_COLUMNS,
        GAME_ENEMY_ATLAS_ROWS
    },
    {"environment", 128u, 38u},
    {"interface", 8u, 4u},
    {"items-effects", 8u, 4u},
    {
        "portraits",
        GAME_PORTRAIT_IDENTITY_COUNT,
        GAME_PORTRAIT_EXPRESSION_COUNT
    },
    {"vehicles", 4u, 2u},
    {
        "party-battle",
        GAME_BATTLE_POSE_COLUMN_COUNT,
        GAME_FIELD_ROSTER_ROW_COUNT
    },
    /* Painted rows land one identity at a time, so the row count is the
     * manifest's to declare: zero here means "any positive prefix". */
    {"painted-characters", GAME_FIELD_POSE_COLUMN_COUNT, 0u},
    {"painted-battle", GAME_BATTLE_POSE_COLUMN_COUNT, 0u}
};

static bool resolve_png(const kilix_asset_locator *locator,
                        kilix_asset_cache *cache,
                        const kilix_asset_limits *limits,
                        const char *relative_path,
                        const kilix_asset_image **image)
{
    char path[GRAPHICS_PATH_BYTES];
    return kilix_asset_resolve(locator, relative_path, path, sizeof path) ==
               KILIX_ASSET_OK &&
           kilix_asset_cache_load_png(cache, path, limits, image) ==
               KILIX_ASSET_OK;
}

/*
 * The retained backdrop pack includes a P6 companion for every PNG. The
 * pinned shared decoder deliberately accepts only grayscale/RGB/RGBA PNGs,
 * while a subset of the reviewed reductions is indexed-color. Prefer PNG,
 * then decode the already-authored P6 companion into the same bounded RGBA8
 * representation; this changes no pixels and adds no image pipeline.
 */
static bool resolve_backdrop_ppm(
    const kilix_asset_locator *locator, const char *png_relative_path,
    uint32_t expected_width, uint32_t expected_height,
    kilix_asset_image *image)
{
    char relative_path[GRAPHICS_PATH_BYTES];
    char path[GRAPHICS_PATH_BYTES];
    FILE *stream = NULL;
    uint8_t *pixels = NULL;
    uint8_t row[GAME_BACKDROP_SOURCE_WIDTH * 3u];
    unsigned int width;
    unsigned int height;
    unsigned int maximum;
    int separator;
    size_t relative_length;
    size_t rgba_size;
    uint32_t y;
    bool complete = false;
    if (!locator || !png_relative_path || !image ||
        expected_width != GAME_BACKDROP_SOURCE_WIDTH ||
        expected_height != GAME_BACKDROP_SOURCE_HEIGHT)
        return false;
    relative_length = strlen(png_relative_path);
    if (relative_length < 4u ||
        strcmp(png_relative_path + relative_length - 4u, ".png") != 0 ||
        relative_length >= sizeof relative_path)
        return false;
    memcpy(relative_path, png_relative_path, relative_length + 1u);
    memcpy(relative_path + relative_length - 3u, "ppm", 3u);
    if (kilix_asset_resolve(
            locator, relative_path, path, sizeof path) != KILIX_ASSET_OK)
        return false;
    stream = fopen(path, "rb");
    if (!stream || fscanf(
            stream, "P6 %u %u %u", &width, &height, &maximum) != 3 ||
        width != expected_width || height != expected_height ||
        maximum != UINT8_MAX)
        goto finished;
    separator = fgetc(stream);
    if (separator != '\n') goto finished;
    rgba_size = (size_t)expected_width * (size_t)expected_height * 4u;
    pixels = malloc(rgba_size);
    if (!pixels) goto finished;
    for (y = 0u; y < expected_height; ++y) {
        size_t x;
        if (fread(row, 1u, sizeof row, stream) != sizeof row)
            goto finished;
        for (x = 0u; x < (size_t)expected_width; ++x) {
            size_t source = x * 3u;
            size_t destination =
                ((size_t)y * (size_t)expected_width + x) * 4u;
            pixels[destination] = row[source];
            pixels[destination + 1u] = row[source + 1u];
            pixels[destination + 2u] = row[source + 2u];
            pixels[destination + 3u] = UINT8_MAX;
        }
    }
    if (fgetc(stream) != EOF || ferror(stream)) goto finished;
    image->pixels = pixels;
    image->width = expected_width;
    image->height = expected_height;
    image->stride = (size_t)expected_width * 4u;
    image->byte_count = rgba_size;
    pixels = NULL;
    complete = true;
finished:
    free(pixels);
    if (stream && fclose(stream) != 0) complete = false;
    if (!complete) kilix_asset_image_clear(image);
    return complete;
}

bool game_graphics_init(game_graphics *graphics, const char *asset_root)
{
    kilix_asset_locator locator;
    kilix_asset_limits limits;
    char manifest_path[GRAPHICS_PATH_BYTES];
    int index;

    if (!graphics) return false;
    (void)memset(graphics, 0, sizeof *graphics);
    kilix_asset_locator_init(&locator);
    locator.environment_variable = "KILIX_FANTASY_ASSET_ROOT";
    locator.source_root =
        asset_root && asset_root[0] != '\0' ? asset_root : ".";
    kilix_asset_limits_init(&limits);
    limits.max_file_bytes = 32u * 1024u * 1024u;
    limits.max_image_bytes = 64u * 1024u * 1024u;
    limits.max_dimension = 4096u;

    /* Slot headroom for one optional painted plate per backdrop record. */
    if (!kilix_asset_cache_init(&graphics->cache,
                                (size_t)(GAME_GRAPHICS_RESOURCE_COUNT +
                                         GAME_GRAPHICS_BACKDROP_COUNT),
                                GRAPHICS_CACHE_BYTES))
        return false;
    graphics->cache_ready = true;
    if (kilix_asset_resolve(&locator, "assets/graphics/manifest.json",
                            manifest_path, sizeof manifest_path) !=
            KILIX_ASSET_OK ||
        kilix_asset_manifest_load_json(&graphics->manifest, manifest_path,
                                       GRAPHICS_MANIFEST_LIMIT) !=
            KILIX_ASSET_OK ||
        !graphics->manifest.game ||
        strcmp(graphics->manifest.game, "kilix-fantasy") != 0)
        return false;

    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_expectation *expected = &ATLAS_EXPECTATIONS[index];
        const kilix_asset_manifest_atlas *record =
            kilix_asset_manifest_find_atlas(&graphics->manifest,
                                            expected->id);
        const kilix_asset_image *image = NULL;
        if (!record || record->columns != expected->columns ||
            (expected->rows != 0u && record->rows != expected->rows) ||
            record->rows == 0u ||
            !resolve_png(&locator, &graphics->cache, &limits, record->path,
                         &image) ||
            image->width != record->width ||
            image->height != record->height ||
            !kilix_asset_atlas_init_grid(&graphics->atlases[index], image,
                                         record->columns, record->rows))
            continue;
        graphics->atlas_images[index] = image;
    }
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index) {
        char identifier[96];
        const kilix_asset_manifest_bitmap *record =
            game_backdrop_asset_id(
                index, identifier, sizeof identifier
            ) ?
            kilix_asset_manifest_find_bitmap(
                &graphics->manifest, identifier
            ) : NULL;
        const kilix_asset_image *image = NULL;
        if (record && record->width == GAME_BACKDROP_SOURCE_WIDTH &&
            record->height == GAME_BACKDROP_SOURCE_HEIGHT &&
            !resolve_png(&locator, &graphics->cache, &limits, record->path,
                         &image) &&
            resolve_backdrop_ppm(
                &locator, record->path, record->width, record->height,
                &graphics->fallback_backdrops[index]))
            image = &graphics->fallback_backdrops[index];
        if (record) {
            char painted_id[112];
            const kilix_asset_manifest_bitmap *painted;
            const kilix_asset_image *plate = NULL;
            (void)snprintf(painted_id, sizeof painted_id, "painted.%s",
                           identifier);
            painted = kilix_asset_manifest_find_bitmap(&graphics->manifest,
                                                       painted_id);
            if (painted && painted->width > 0u && painted->height > 0u &&
                resolve_png(&locator, &graphics->cache, &limits,
                            painted->path, &plate) &&
                plate->width == painted->width &&
                plate->height == painted->height)
                graphics->painted_backdrops[index] = plate;
        }
        if (!record || record->width != GAME_BACKDROP_SOURCE_WIDTH ||
            record->height != GAME_BACKDROP_SOURCE_HEIGHT || !image ||
            image->width != record->width || image->height != record->height)
            continue;
        graphics->backdrops[index] = image;
    }
    for (index = 0;
         index < (int)(sizeof graphics->painted_fields /
                       sizeof graphics->painted_fields[0]);
         ++index) {
        char field_id[48];
        const kilix_asset_manifest_bitmap *record;
        const kilix_asset_image *plate = NULL;
        (void)snprintf(field_id, sizeof field_id, "painted.field.z%02d.w%d",
                       index / FANTASY_WORLD_STATE_COUNT,
                       index % FANTASY_WORLD_STATE_COUNT);
        record = kilix_asset_manifest_find_bitmap(&graphics->manifest,
                                                  field_id);
        if (record && record->width > 0u && record->height > 0u &&
            resolve_png(&locator, &graphics->cache, &limits, record->path,
                        &plate) &&
            plate->width == record->width &&
            plate->height == record->height)
            graphics->painted_fields[index] = plate;
    }
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index)
        if (!kilix_asset_image_is_valid(graphics->atlas_images[index]))
            return false;
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index)
        if (!kilix_asset_image_is_valid(graphics->backdrops[index]))
            return false;
    return true;
}

void game_graphics_shutdown(game_graphics *graphics)
{
    int index;
    if (!graphics) return;
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index)
        kilix_asset_image_clear(&graphics->fallback_backdrops[index]);
    kilix_asset_manifest_clear(&graphics->manifest);
    if (graphics->cache_ready) kilix_asset_cache_clear(&graphics->cache);
    (void)memset(graphics, 0, sizeof *graphics);
}

size_t game_graphics_loaded_count(const game_graphics *graphics)
{
    size_t count = 0u;
    int index;
    if (!graphics) return 0u;
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index)
        if (kilix_asset_image_is_valid(graphics->atlas_images[index]))
            ++count;
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index)
        if (kilix_asset_image_is_valid(graphics->backdrops[index]))
            ++count;
    return count;
}

size_t game_graphics_runtime_bytes(const game_graphics *graphics)
{
    size_t bytes;
    int index;
    if (!graphics || !graphics->cache_ready) return 0u;
    bytes = graphics->cache.byte_count;
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index)
        bytes += graphics->fallback_backdrops[index].byte_count;
    return bytes;
}

bool game_graphics_cell(const game_graphics *graphics,
                        game_graphics_atlas atlas, int column, int row,
                        ki_td_rgba8 *image)
{
    kilix_asset_region region;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || atlas < GAME_ATLAS_CHARACTERS ||
        atlas > GAME_ATLAS_PAINTED_BATTLE || column < 0 || row < 0)
        return false;
    region = kilix_asset_atlas_cell(&graphics->atlases[atlas],
                                    (uint32_t)column, (uint32_t)row);
    if (!kilix_asset_region_is_valid(&region) ||
        region.width > (uint32_t)INT_MAX ||
        region.height > (uint32_t)INT_MAX)
        return false;
    *image = ki_td_rgba8_make(region.pixels, (int)region.width,
                              (int)region.height);
    image->stride = region.stride;
    return ki_td_rgba8_is_valid(image);
}

bool game_graphics_enemy_cell(
    const game_graphics *graphics, int pose, int identity,
    ki_td_rgba8 *image, int *anchor_x, int *anchor_y)
{
    ki_td_rgba8 cell;
    int column;
    int row;
    int left;
    int right = -1;
    int top;
    int bottom = -1;
    int y;
    if (image) *image = (ki_td_rgba8){0};
    if (anchor_x) *anchor_x = 0;
    if (anchor_y) *anchor_y = 0;
    if (!image || !anchor_x || !anchor_y ||
        pose < 0 || pose >= GAME_ENEMY_POSE_COUNT ||
        identity < 0 || identity >= GAME_ENEMY_VISUAL_IDENTITY_COUNT)
        return false;
    column =
        (identity % GAME_ENEMY_IDENTITIES_PER_ATLAS_ROW) *
        GAME_ENEMY_POSE_COUNT + pose;
    row = identity / GAME_ENEMY_IDENTITIES_PER_ATLAS_ROW;
    if (
        !game_graphics_cell(
            graphics, GAME_ATLAS_ENEMIES, column, row, &cell)
    )
        return false;
    left = cell.width;
    top = cell.height;
    for (y = 0; y < cell.height; ++y) {
        const uint8_t *pixels =
            cell.pixels + (size_t)y * cell.stride;
        int x;
        for (x = 0; x < cell.width; ++x) {
            if (pixels[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
    }
    if (right < left || bottom < top) return false;
    *image = ki_td_rgba8_make(
        cell.pixels + (size_t)top * cell.stride + (size_t)left * 4u,
        right - left + 1, bottom - top + 1);
    image->stride = cell.stride;
    *anchor_x = cell.width / 2 - left;
    /* Spec 9.3: actors must not float.  The anchor is the contact row of
     * the trimmed CONTENT, not of the storage cell -- measuring from the
     * cell bottom left every enemy hanging above its own shadow by the
     * count of empty rows the atlas happened to pad below it.          */
    *anchor_y = bottom - top;
    return ki_td_rgba8_is_valid(image);
}

bool game_graphics_backdrop(const game_graphics *graphics, int index,
                            ki_td_rgba8 *image)
{
    const kilix_asset_image *asset;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || index < 0 ||
        index >= GAME_GRAPHICS_BACKDROP_COUNT)
        return false;
    asset = graphics->backdrops[index];
    if (!kilix_asset_image_is_valid(asset) ||
        asset->width != GAME_BACKDROP_SOURCE_WIDTH ||
        asset->height != GAME_BACKDROP_SOURCE_HEIGHT)
        return false;
    *image = ki_td_rgba8_make(asset->pixels, (int)asset->width,
                              (int)asset->height);
    image->stride = asset->stride;
    return ki_td_rgba8_is_valid(image);
}

bool game_graphics_painted_backdrop(const game_graphics *graphics, int index,
                                    ki_td_rgba8 *image)
{
    const kilix_asset_image *asset;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || index < 0 ||
        index >= GAME_GRAPHICS_BACKDROP_COUNT)
        return false;
    asset = graphics->painted_backdrops[index];
    if (!kilix_asset_image_is_valid(asset)) return false;
    *image = ki_td_rgba8_make(asset->pixels, (int)asset->width,
                              (int)asset->height);
    image->stride = asset->stride;
    return ki_td_rgba8_is_valid(image);
}

bool game_graphics_painted_field(const game_graphics *graphics, int zone,
                                 int world, ki_td_rgba8 *image)
{
    const kilix_asset_image *asset;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || zone < 0 ||
        world < 0 || world >= FANTASY_WORLD_STATE_COUNT ||
        (size_t)(zone * FANTASY_WORLD_STATE_COUNT + world) >=
            sizeof graphics->painted_fields /
            sizeof graphics->painted_fields[0])
        return false;
    asset = graphics->painted_fields[zone * FANTASY_WORLD_STATE_COUNT +
                                     world];
    if (!kilix_asset_image_is_valid(asset)) return false;
    *image = ki_td_rgba8_make(asset->pixels, (int)asset->width,
                              (int)asset->height);
    image->stride = asset->stride;
    return ki_td_rgba8_is_valid(image);
}

static bool image_has_visible_pixel(const ki_td_rgba8 *image)
{
    int y;
    if (!ki_td_rgba8_is_valid(image)) return false;
    for (y = 0; y < image->height; ++y) {
        int x;
        const uint8_t *pixels =
            image->pixels + (size_t)y * image->stride;
        for (x = 0; x < image->width; ++x)
            if (pixels[(size_t)x * 4u + 3u] >= UINT8_C(8)) return true;
    }
    return false;
}

bool game_graphics_selftest(size_t *loaded_resources)
{
    game_graphics graphics;
    ki_td_rgba8 image;
    int index;
    bool complete = game_graphics_init(&graphics, ".");
    size_t loaded = game_graphics_loaded_count(&graphics);
    size_t expected_loaded = (size_t)GAME_GRAPHICS_RESOURCE_COUNT;
    if (loaded_resources) *loaded_resources = loaded;
    if (!complete || loaded != expected_loaded) {
        game_graphics_shutdown(&graphics);
        return false;
    }
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_expectation *expected = &ATLAS_EXPECTATIONS[index];
        /* Variable-row atlases guarantee only their first row. */
        int probe_row =
            expected->rows != 0u ? (int)expected->rows - 1 : 0;
        if (!game_graphics_cell(
                &graphics, (game_graphics_atlas)index,
                (int)expected->columns - 1, probe_row,
                &image) ||
            !image_has_visible_pixel(&image)) {
            game_graphics_shutdown(&graphics);
            return false;
        }
    }
    for (index = 0; index < GAME_ENEMY_VISUAL_IDENTITY_COUNT; ++index) {
        int pose;
        for (pose = 0; pose < GAME_ENEMY_POSE_COUNT; ++pose) {
            int anchor_x;
            int anchor_y;
            if (!game_graphics_enemy_cell(
                    &graphics, pose, index, &image,
                    &anchor_x, &anchor_y) ||
                !image_has_visible_pixel(&image) ||
                anchor_x < 0 || anchor_x >= GAME_ENEMY_CELL_WIDTH ||
                anchor_y < 0 || anchor_y >= GAME_ENEMY_CELL_HEIGHT) {
                game_graphics_shutdown(&graphics);
                return false;
            }
        }
    }
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index) {
        if (!game_graphics_backdrop(&graphics, index, &image) ||
            image.width != GAME_BACKDROP_SOURCE_WIDTH ||
            image.height != GAME_BACKDROP_SOURCE_HEIGHT ||
            !image_has_visible_pixel(&image)) {
            game_graphics_shutdown(&graphics);
            return false;
        }
    }
    game_graphics_shutdown(&graphics);
    return true;
}
