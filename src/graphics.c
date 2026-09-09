#include "game.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GRAPHICS_PATH_BYTES 512u
#define GRAPHICS_MANIFEST_LIMIT (1024u * 1024u)
#define GRAPHICS_CACHE_BYTES (128u * 1024u * 1024u)

struct game_painted_cache {
    char source_root[GRAPHICS_PATH_BYTES];
    kilix_asset_image field;
    kilix_asset_image backdrop;
    int field_key;
    int backdrop_key;
    size_t peak_bytes;
};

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
    /* Every cast member and NPC now requires its complete painted row. */
    {"painted-characters", GAME_FIELD_POSE_COLUMN_COUNT,
        GAME_FIELD_CHARACTER_ROW_COUNT},
    {"painted-battle", GAME_BATTLE_POSE_COLUMN_COUNT,
        GAME_FIELD_ROSTER_ROW_COUNT},
    {"enemies-painted", GAME_ENEMY_ATLAS_COLUMNS, GAME_ENEMY_ATLAS_ROWS},
    {"painted-effects", 6u, 8u}
};

/* Retain legacy source records and enum values without loading their pixels.
 * All runtime characters and enemies require complete painted sprite banks. */
static bool atlas_is_resident(int index)
{
    return index != GAME_ATLAS_CHARACTERS &&
           index != GAME_ATLAS_ENEMIES &&
           index != GAME_ATLAS_PARTY_BATTLE;
}

static bool read_enemy_cell(
    const game_graphics *graphics, int pose, int identity,
    ki_td_rgba8 *image, int *anchor_x, int *anchor_y);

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
    /* The complete painted field roster is 68 rows of 92-pixel cells. */
    limits.max_dimension = GAME_FIELD_CHARACTER_ROW_COUNT * GAME_PAINTED_FIELD_CELL_SIZE;

    if (!kilix_asset_cache_init(&graphics->cache,
                                (size_t)GAME_GRAPHICS_RESOURCE_COUNT,
                                GRAPHICS_CACHE_BYTES))
        return false;
    graphics->cache_ready = true;
    graphics->painted = calloc(1u, sizeof *graphics->painted);
    if (!graphics->painted) return false;
    if (strlen(locator.source_root) >= sizeof graphics->painted->source_root)
        return false;
    (void)snprintf(graphics->painted->source_root,
                   sizeof graphics->painted->source_root,
                   "%s", locator.source_root);
    graphics->painted->field_key = -1;
    graphics->painted->backdrop_key = -1;
    if (kilix_asset_resolve(&locator, "assets/graphics/manifest.json",
                            manifest_path, sizeof manifest_path) !=
            KILIX_ASSET_OK ||
        kilix_asset_manifest_load_json(&graphics->manifest, manifest_path,
                                       GRAPHICS_MANIFEST_LIMIT) !=
            KILIX_ASSET_OK ||
        !graphics->manifest.game ||
        strcmp(graphics->manifest.game, "kilix-fantasy") != 0)
        return false;
    /* Resolve the root once. Later scene loads must use the same package as
     * its manifest, even if an environment override changes in the process. */
    {
        const char *suffix = "assets/graphics/manifest.json";
        size_t length = strlen(manifest_path);
        size_t suffix_length = strlen(suffix);
        if (length < suffix_length ||
            strcmp(manifest_path + length - suffix_length, suffix) != 0)
            return false;
        length -= suffix_length;
        if (length == 0u) {
            (void)snprintf(graphics->painted->source_root,
                           sizeof graphics->painted->source_root, ".");
        } else {
            (void)memcpy(graphics->painted->source_root, manifest_path, length);
            graphics->painted->source_root[length] = '\0';
        }
        locator.environment_variable = NULL;
        locator.source_root = graphics->painted->source_root;
    }

    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_expectation *expected = &ATLAS_EXPECTATIONS[index];
        const kilix_asset_manifest_atlas *record =
            kilix_asset_manifest_find_atlas(&graphics->manifest,
                                            expected->id);
        const kilix_asset_image *image = NULL;
        if (!atlas_is_resident(index)) continue;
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
        if (!record || record->width != GAME_BACKDROP_SOURCE_WIDTH ||
            record->height != GAME_BACKDROP_SOURCE_HEIGHT || !image ||
            image->width != record->width || image->height != record->height)
            continue;
        graphics->backdrops[index] = image;
    }
    /* Atlases remain resident. Measure each silhouette once instead of
     * rescanning three poses for every clamp and action on every frame. */
    for (index = 0; index < GAME_ENEMY_VISUAL_IDENTITY_COUNT; ++index) {
        int pose;
        for (pose = 0; pose < GAME_ENEMY_POSE_COUNT; ++pose) {
            game_graphics_enemy_pose *sprite = &graphics->enemies[index][pose];
            (void)read_enemy_cell(graphics, pose, index, &sprite->image,
                                  &sprite->anchor_x, &sprite->anchor_y);
        }
    }
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index)
        if (atlas_is_resident(index) &&
            !kilix_asset_image_is_valid(graphics->atlas_images[index]))
            return false;
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index)
        if (!kilix_asset_image_is_valid(graphics->backdrops[index]))
            return false;
    graphics->painted->peak_bytes = game_graphics_runtime_bytes(graphics);
    return true;
}

void game_graphics_shutdown(game_graphics *graphics)
{
    int index;
    if (!graphics) return;
    if (graphics->painted) {
        kilix_asset_image_clear(&graphics->painted->field);
        kilix_asset_image_clear(&graphics->painted->backdrop);
        free(graphics->painted);
    }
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
    if (graphics->painted)
        bytes += graphics->painted->field.byte_count +
                 graphics->painted->backdrop.byte_count;
    return bytes;
}

size_t game_graphics_peak_bytes(const game_graphics *graphics)
{
    size_t current = game_graphics_runtime_bytes(graphics);
    return graphics && graphics->painted &&
           graphics->painted->peak_bytes > current ?
           graphics->painted->peak_bytes : current;
}

static const kilix_asset_image *painted_scene_image(
    const game_graphics *graphics, const char *identifier,
    kilix_asset_image *slot, int *previous_key, int key)
{
    const kilix_asset_manifest_bitmap *record;
    kilix_asset_locator locator;
    kilix_asset_limits limits;
    char path[GRAPHICS_PATH_BYTES];
    size_t resident;
    if (*previous_key == key)
        return kilix_asset_image_is_valid(slot) ? slot : NULL;
    /* A missing or rejected scene is remembered, so a failure cannot turn
     * into repeated disk access on every frame. The next scene retries. */
    *previous_key = key;
    kilix_asset_image_clear(slot);
    record = kilix_asset_manifest_find_bitmap(&graphics->manifest, identifier);
    if (!record || record->width == 0u || record->height == 0u) return NULL;
    resident = game_graphics_runtime_bytes(graphics);
    if (resident >= GRAPHICS_CACHE_BYTES) return NULL;
    kilix_asset_locator_init(&locator);
    locator.source_root = graphics->painted->source_root;
    kilix_asset_limits_init(&limits);
    limits.max_file_bytes = 32u * 1024u * 1024u;
    limits.max_image_bytes = GRAPHICS_CACHE_BYTES - resident;
    if (limits.max_image_bytes > 64u * 1024u * 1024u)
        limits.max_image_bytes = 64u * 1024u * 1024u;
    limits.max_dimension = 4096u;
    if (kilix_asset_resolve(&locator, record->path, path, sizeof path) !=
            KILIX_ASSET_OK ||
        kilix_asset_image_load_png(slot, path, &limits) != KILIX_ASSET_OK ||
        slot->width != record->width || slot->height != record->height) {
        kilix_asset_image_clear(slot);
        return NULL;
    }
    resident = game_graphics_runtime_bytes(graphics);
    if (resident > graphics->painted->peak_bytes)
        graphics->painted->peak_bytes = resident;
    return slot;
}

bool game_graphics_cell(const game_graphics *graphics,
                        game_graphics_atlas atlas, int column, int row,
                        ki_td_rgba8 *image)
{
    kilix_asset_region region;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || atlas < GAME_ATLAS_CHARACTERS ||
        atlas >= GAME_GRAPHICS_ATLAS_COUNT || column < 0 || row < 0)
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

static bool read_enemy_cell(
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
    if (!game_graphics_cell(
            graphics, GAME_ATLAS_PAINTED_ENEMIES, column, row, &cell) ||
        cell.width != 204 || cell.height != GAME_ENEMY_CELL_HEIGHT)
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

bool game_graphics_enemy_cell(
    const game_graphics *graphics, int pose, int identity,
    ki_td_rgba8 *image, int *anchor_x, int *anchor_y)
{
    const game_graphics_enemy_pose *sprite;
    if (image) *image = (ki_td_rgba8){0};
    if (anchor_x) *anchor_x = 0;
    if (anchor_y) *anchor_y = 0;
    if (!graphics || !image || !anchor_x || !anchor_y ||
        pose < 0 || pose >= GAME_ENEMY_POSE_COUNT ||
        identity < 0 || identity >= GAME_ENEMY_VISUAL_IDENTITY_COUNT)
        return false;
    sprite = &graphics->enemies[identity][pose];
    *image = sprite->image;
    *anchor_x = sprite->anchor_x;
    *anchor_y = sprite->anchor_y;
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
    char base_id[96];
    char identifier[112];
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !graphics->painted || !image || index < 0 ||
        index >= GAME_GRAPHICS_BACKDROP_COUNT)
        return false;
    if (!game_backdrop_asset_id(index, base_id, sizeof base_id)) return false;
    (void)snprintf(identifier, sizeof identifier, "painted.%s", base_id);
    asset = painted_scene_image(
        graphics, identifier, &graphics->painted->backdrop,
        &graphics->painted->backdrop_key, index);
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
    char identifier[48];
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !graphics->painted || !image || zone < 0 || zone >= 97 ||
        world < 0 || world >= FANTASY_WORLD_STATE_COUNT)
        return false;
    (void)snprintf(identifier, sizeof identifier,
                   "painted.field.z%02d.w%d", zone, world);
    asset = painted_scene_image(
        graphics, identifier, &graphics->painted->field,
        &graphics->painted->field_key, zone * FANTASY_WORLD_STATE_COUNT + world);
    if (!kilix_asset_image_is_valid(asset)) return false;
    *image = ki_td_rgba8_make(asset->pixels, (int)asset->width,
                              (int)asset->height);
    image->stride = asset->stride;
    return ki_td_rgba8_is_valid(image);
}

/* Story stages share the streamed backdrop slot. Their semantic IDs and cache
 * keys are separate from battle locations, so returning from either kind of
 * scene cannot leave the other one's floor under the cast. */
bool game_graphics_painted_cinematic(const game_graphics *graphics, int index,
                                     ki_td_rgba8 *image)
{
    const fantasy_cinematic_data *scene = game_cinematic_at(index);
    const kilix_asset_image *asset;
    char identifier[112];
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !graphics->painted || !image || !scene) return false;
    (void)snprintf(identifier, sizeof identifier, "painted.%s", scene->id);
    /* Unpainted story stages still use their battle-location backdrop. Avoid
     * evicting that slot for an absent optional binding on every frame. */
    if (!kilix_asset_manifest_find_bitmap(&graphics->manifest, identifier))
        return false;
    asset = painted_scene_image(
        graphics, identifier, &graphics->painted->backdrop,
        &graphics->painted->backdrop_key, GAME_GRAPHICS_BACKDROP_COUNT + index);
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

static uint32_t image_pixel_hash(const ki_td_rgba8 *image)
{
    uint32_t hash = UINT32_C(2166136261);
    int y;
    for (y = 0; y < image->height; ++y) {
        size_t x;
        for (x = 0u; x < (size_t)image->width * 4u; ++x) {
            hash ^= image->pixels[(size_t)y * image->stride + x];
            hash *= UINT32_C(16777619);
        }
    }
    return hash;
}

/* Visit the complete authored scene registry, evict both scene slots and
 * return to the first field. This catches eager residency, stale views,
 * failed reloads and missing-asset handling independently of render CRCs. */
static bool painted_cache_selftest(game_graphics *graphics)
{
    size_t base = game_graphics_runtime_bytes(graphics);
    size_t largest_field = 0u;
    size_t largest_backdrop = 0u;
    size_t index;
    ki_td_rgba8 image;
    uint32_t first_hash;
    if (!game_graphics_painted_field(graphics, 0, 0, &image)) return false;
    first_hash = image_pixel_hash(&image);
    largest_field = image.stride * (size_t)image.height;
    for (index = 0u; index < graphics->manifest.bitmap_count; ++index) {
        const kilix_asset_manifest_bitmap *record =
            &graphics->manifest.bitmaps[index];
        int zone;
        int world;
        bool found = false;
        bool field = false;
        if (sscanf(record->id, "painted.field.z%d.w%d", &zone, &world) == 2) {
            field = true;
            found = game_graphics_painted_field(graphics, zone, world, &image);
        } else if (strncmp(record->id, "painted.cin.", 12u) == 0) {
            int cinematic;
            for (cinematic = 0; game_cinematic_at(cinematic); ++cinematic) {
                if (strcmp(game_cinematic_at(cinematic)->id,
                           record->id + 8) == 0) {
                    found = game_graphics_painted_cinematic(
                        graphics, cinematic, &image);
                    break;
                }
            }
        } else if (strncmp(record->id, "painted.", 8u) == 0) {
            int backdrop;
            for (backdrop = 0; backdrop < GAME_GRAPHICS_BACKDROP_COUNT;
                 ++backdrop) {
                char identifier[96];
                if (game_backdrop_asset_id(backdrop, identifier,
                                            sizeof identifier) &&
                    strcmp(identifier, record->id + 8) == 0) {
                    found = game_graphics_painted_backdrop(
                        graphics, backdrop, &image);
                    break;
                }
            }
        } else {
            continue;
        }
        if (!found || image.width != (int)record->width ||
            image.height != (int)record->height ||
            !image_has_visible_pixel(&image)) return false;
        if (field && image.stride * (size_t)image.height > largest_field)
            largest_field = image.stride * (size_t)image.height;
        if (!field && image.stride * (size_t)image.height > largest_backdrop)
            largest_backdrop = image.stride * (size_t)image.height;
        if (game_graphics_runtime_bytes(graphics) >
            base + largest_field + largest_backdrop) return false;
    }
    if (game_graphics_painted_field(graphics, -1, 0, &image) ||
        game_graphics_painted_field(graphics, 0, FANTASY_WORLD_STATE_COUNT,
                                     &image) ||
        game_graphics_painted_backdrop(graphics, GAME_GRAPHICS_BACKDROP_COUNT,
                                        &image) ||
        game_graphics_painted_cinematic(graphics, -1, &image) ||
        game_graphics_painted_cinematic(graphics, INT_MAX, &image)) return false;
    /* An absent semantic ID must clear the previous scene and stay absent
     * on repeated lookup, without affecting the other scene slot. */
    if (painted_scene_image(graphics, "painted.missing-selftest",
                            &graphics->painted->field,
                            &graphics->painted->field_key, -2) ||
        painted_scene_image(graphics, "painted.missing-selftest",
                            &graphics->painted->field,
                            &graphics->painted->field_key, -2) ||
        graphics->painted->field.byte_count != 0u) return false;
    if (!game_graphics_painted_field(graphics, 0, 0, &image) ||
        image_pixel_hash(&image) != first_hash) return false;
    return game_graphics_peak_bytes(graphics) <= GRAPHICS_CACHE_BYTES &&
           game_graphics_peak_bytes(graphics) <=
               base + largest_field + largest_backdrop;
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
        if (!atlas_is_resident(index)) {
            if (graphics.atlas_images[index] != NULL ||
                game_graphics_cell(&graphics, (game_graphics_atlas)index,
                                     0, 0, &image)) {
                game_graphics_shutdown(&graphics);
                return false;
            }
            continue;
        }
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
                anchor_x < 0 || anchor_x >= 204 ||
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
    complete = painted_cache_selftest(&graphics);
    game_graphics_shutdown(&graphics);
    return complete;
}
