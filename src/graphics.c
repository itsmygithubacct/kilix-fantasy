#include "game.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define GRAPHICS_PATH_BYTES 512u
#define GRAPHICS_MANIFEST_LIMIT (1024u * 1024u)
#define GRAPHICS_CACHE_BYTES (128u * 1024u * 1024u)
#define CHARACTER_CELL 222u

typedef struct sprite_metrics {
    int left;
    int right;
    int top;
    int bottom;
    double spine_x;
} sprite_metrics;

typedef struct atlas_expectation {
    const char *id;
    uint32_t columns;
    uint32_t rows;
} atlas_expectation;

static const atlas_expectation ATLAS_EXPECTATIONS[
    GAME_GRAPHICS_ATLAS_COUNT] = {
    {"characters", 8u, 4u},
    {"enemies", 3u, 9u},
    {"environment", 8u, 4u},
    {"interface", 8u, 4u},
    {"items-effects", 8u, 4u},
    {"portraits", 4u, 2u}
};

static const char *const BACKDROP_IDS[GAME_GRAPHICS_BACKDROP_COUNT] = {
    "verdant-march",
    "rootglass-hollow",
    "sky-archive",
    "crown-crater"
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

static bool measure_sprite(const ki_td_rgba8 *image, sprite_metrics *metrics)
{
    uint64_t spine_total = 0u;
    uint64_t spine_pixels = 0u;
    int y;
    if (!ki_td_rgba8_is_valid(image) || !metrics) return false;
    metrics->left = image->width;
    metrics->right = -1;
    metrics->top = image->height;
    metrics->bottom = -1;
    for (y = 0; y < image->height; ++y) {
        const uint8_t *pixels =
            image->pixels + (size_t)y * image->stride;
        int x;
        for (x = 0; x < image->width; ++x) {
            if (pixels[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
            if (x < metrics->left) metrics->left = x;
            if (x > metrics->right) metrics->right = x;
            if (y < metrics->top) metrics->top = y;
            if (y > metrics->bottom) metrics->bottom = y;
        }
    }
    if (metrics->bottom < metrics->top ||
        metrics->right < metrics->left)
        return false;
    {
        int upper_bottom =
            metrics->top + (metrics->bottom - metrics->top + 1) * 2 / 5;
        for (y = metrics->top; y <= upper_bottom; ++y) {
            const uint8_t *pixels =
                image->pixels + (size_t)y * image->stride;
            int x;
            for (x = metrics->left; x <= metrics->right; ++x) {
                if (pixels[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
                spine_total += (uint64_t)(unsigned int)x;
                ++spine_pixels;
            }
        }
    }
    metrics->spine_x = spine_pixels > 0u ?
        (double)spine_total / (double)spine_pixels :
        ((double)metrics->left + (double)metrics->right) * 0.5;
    return true;
}

static void copy_cell(uint8_t *destination, const ki_td_rgba8 *source)
{
    int y;
    for (y = 0; y < source->height; ++y)
        (void)memcpy(
            destination + (size_t)y * CHARACTER_CELL * 4u,
            source->pixels + (size_t)y * source->stride,
            (size_t)CHARACTER_CELL * 4u);
}

static bool build_leg_motion_cell(uint8_t *destination,
                                  const ki_td_rgba8 *base,
                                  const ki_td_rgba8 *step,
                                  bool mirror_step)
{
    sprite_metrics base_metrics;
    sprite_metrics step_metrics;
    int half_width;
    int left;
    int right;
    int split;
    int step_split;
    int offset_y;
    int y;
    if (!destination || !measure_sprite(base, &base_metrics) ||
        !measure_sprite(step, &step_metrics))
        return false;
    copy_cell(destination, base);
    half_width =
        (base_metrics.right - base_metrics.left + 1) * 31 / 100;
    if (half_width < 24) half_width = 24;
    left = (int)(base_metrics.spine_x + 0.5) - half_width;
    right = (int)(base_metrics.spine_x + 0.5) + half_width;
    if (left < 0) left = 0;
    if (right >= (int)CHARACTER_CELL)
        right = (int)CHARACTER_CELL - 1;
    split = base_metrics.bottom -
        (base_metrics.bottom - base_metrics.top + 1) * 34 / 100;
    step_split = step_metrics.bottom -
        (step_metrics.bottom - step_metrics.top + 1) * 34 / 100;
    offset_y = base_metrics.bottom - step_metrics.bottom;
    for (y = split; y < (int)CHARACTER_CELL; ++y) {
        int source_y = y - offset_y;
        int x;
        for (x = left; x <= right; ++x) {
            uint8_t *output =
                destination +
                ((size_t)y * CHARACTER_CELL + (size_t)x) * 4u;
            double aligned_x =
                (double)x - base_metrics.spine_x + step_metrics.spine_x;
            int source_x;
            (void)memset(output, 0, 4u);
            if (mirror_step)
                aligned_x = step_metrics.spine_x -
                            (aligned_x - step_metrics.spine_x);
            source_x = (int)(aligned_x + 0.5);
            if (source_y < step_split || source_y < 0 ||
                source_y >= step->height || source_x < 0 ||
                source_x >= step->width)
                continue;
            (void)memcpy(
                output,
                step->pixels + (size_t)source_y * step->stride +
                    (size_t)source_x * 4u,
                4u);
        }
    }
    return true;
}

/*
 * The authored front-walk cells rotate the whole pose. Preserve the frontal
 * idle pose above the knees and alternately retract one existing leg so the
 * hero walks straight without the torso sliding sideways.
 */
static bool build_straight_step_cell(uint8_t *destination,
                                     const ki_td_rgba8 *base,
                                     bool lift_left)
{
    sprite_metrics metrics;
    int half_width;
    int center;
    int left;
    int right;
    int split;
    int lift;
    int leg_height;
    int y;
    if (!destination || !measure_sprite(base, &metrics)) return false;
    copy_cell(destination, base);
    center = (int)(metrics.spine_x + 0.5);
    half_width = (metrics.right - metrics.left + 1) * 24 / 100;
    if (half_width < 20) half_width = 20;
    left = center - half_width;
    right = center + half_width;
    if (left < 0) left = 0;
    if (right >= (int)CHARACTER_CELL)
        right = (int)CHARACTER_CELL - 1;
    leg_height = (metrics.bottom - metrics.top + 1) * 27 / 100;
    split = metrics.bottom - leg_height;
    lift = (metrics.bottom - metrics.top + 24) / 24;
    if (lift < 5) lift = 5;
    for (y = split; y < (int)CHARACTER_CELL; ++y) {
        int x;
        for (x = left; x <= right; ++x)
            (void)memset(
                destination +
                    ((size_t)y * CHARACTER_CELL + (size_t)x) * 4u,
                0, 4u);
    }
    for (y = split; y <= metrics.bottom; ++y) {
        int x;
        for (x = left; x <= right; ++x) {
            bool pixel_is_left = x < center;
            int shift = pixel_is_left == lift_left && leg_height > 0 ?
                lift * (y - split) / leg_height : 0;
            int target_y = y - shift;
            if (target_y < 0 || target_y >= (int)CHARACTER_CELL)
                continue;
            (void)memcpy(
                destination +
                    ((size_t)target_y * CHARACTER_CELL + (size_t)x) * 4u,
                base->pixels + (size_t)y * base->stride +
                    (size_t)x * 4u,
                4u);
        }
    }
    return true;
}

static bool build_full_mirror(uint8_t *destination,
                              const ki_td_rgba8 *source)
{
    uint32_t y;
    if (!destination || !ki_td_rgba8_is_valid(source)) return false;
    for (y = 0u; y < CHARACTER_CELL; ++y) {
        uint32_t x;
        for (x = 0u; x < CHARACTER_CELL; ++x) {
            const uint8_t *pixel =
                source->pixels + (size_t)y * source->stride +
                (size_t)(CHARACTER_CELL - 1u - x) * 4u;
            uint8_t *output =
                destination +
                ((size_t)y * CHARACTER_CELL + (size_t)x) * 4u;
            (void)memcpy(output, pixel, 4u);
        }
    }
    return true;
}

static bool build_hero_motion_cells(game_graphics *graphics)
{
    const size_t cell_bytes =
        (size_t)CHARACTER_CELL * CHARACTER_CELL * 4u;
    int row;
    graphics->hero_motion_pixels = malloc(
        cell_bytes * FANTASY_PARTY_COUNT *
        GAME_HERO_MOTION_VARIANT_COUNT);
    if (!graphics->hero_motion_pixels) return false;
    for (row = 0; row < FANTASY_PARTY_COUNT; ++row) {
        ki_td_rgba8 cells[6];
        int column;
        int variant;
        for (column = 0; column < 6; ++column)
            if (!game_graphics_cell(graphics, GAME_ATLAS_CHARACTERS,
                                    column, row, &cells[column]))
                return false;
        for (variant = 0;
             variant < GAME_HERO_MOTION_VARIANT_COUNT; ++variant) {
            uint8_t *destination =
                graphics->hero_motion_pixels +
                ((size_t)row * GAME_HERO_MOTION_VARIANT_COUNT +
                 (size_t)variant) * cell_bytes;
            bool built;
            if (variant == GAME_HERO_MOTION_DOWN_A)
                built = build_straight_step_cell(
                    destination, &cells[0], false);
            else if (variant == GAME_HERO_MOTION_DOWN_B)
                built = build_straight_step_cell(
                    destination, &cells[0], true);
            else if (variant == GAME_HERO_MOTION_UP_STEP)
                built = build_leg_motion_cell(
                    destination, &cells[3], &cells[3], true);
            else
                built = build_full_mirror(
                    destination,
                    &cells[
                        variant == GAME_HERO_MOTION_MIRRORED_SIDE ? 4 : 5]);
            if (!built) return false;
            graphics->hero_motion_cells[row][variant] =
                ki_td_rgba8_make(destination, (int)CHARACTER_CELL,
                                 (int)CHARACTER_CELL);
        }
    }
    return true;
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

    if (!kilix_asset_cache_init(&graphics->cache,
                                (size_t)(GAME_GRAPHICS_RESOURCE_COUNT +
                                         GAME_CINEMATIC_CAPACITY),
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
            record->rows != expected->rows ||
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
        const kilix_asset_manifest_bitmap *record =
            kilix_asset_manifest_find_bitmap(&graphics->manifest,
                                             BACKDROP_IDS[index]);
        const kilix_asset_image *image = NULL;
        if (!record || record->width != 320u || record->height != 180u ||
            !resolve_png(&locator, &graphics->cache, &limits, record->path,
                         &image) ||
            image->width != record->width || image->height != record->height)
            continue;
        graphics->backdrops[index] = image;
    }
    for (index = 0; index < game_cinematic_count(); ++index) {
        const fantasy_cinematic_data *cinematic = game_cinematic_at(index);
        const kilix_asset_manifest_bitmap *record =
            cinematic ?
            kilix_asset_manifest_find_bitmap(&graphics->manifest,
                                             cinematic->id) : NULL;
        const kilix_asset_image *image = NULL;
        if (!cinematic || !record ||
            strcmp(record->path, cinematic->runtime_path) != 0 ||
            record->width != 320u || record->height != 180u ||
            !resolve_png(&locator, &graphics->cache, &limits, record->path,
                         &image) ||
            image->width != record->width || image->height != record->height)
            continue;
        graphics->cinematics[index] = image;
    }
    if (!build_hero_motion_cells(graphics)) {
        game_graphics_shutdown(graphics);
        return false;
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
    if (!graphics) return;
    free(graphics->hero_motion_pixels);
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
    for (index = 0; index < game_cinematic_count(); ++index)
        if (kilix_asset_image_is_valid(graphics->cinematics[index]))
            ++count;
    return count;
}

size_t game_graphics_runtime_bytes(const game_graphics *graphics)
{
    const size_t motion_bytes =
        (size_t)CHARACTER_CELL * (size_t)CHARACTER_CELL * 4u *
        (size_t)FANTASY_PARTY_COUNT *
        (size_t)GAME_HERO_MOTION_VARIANT_COUNT;
    if (!graphics || !graphics->cache_ready ||
        !graphics->hero_motion_pixels ||
        graphics->cache.byte_count > SIZE_MAX - motion_bytes)
        return 0u;
    return graphics->cache.byte_count + motion_bytes;
}

bool game_graphics_cell(const game_graphics *graphics,
                        game_graphics_atlas atlas, int column, int row,
                        ki_td_rgba8 *image)
{
    kilix_asset_region region;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || atlas < GAME_ATLAS_CHARACTERS ||
        atlas > GAME_ATLAS_PORTRAITS || column < 0 || row < 0)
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

bool game_graphics_hero_motion_cell(
    const game_graphics *graphics, int row,
    game_hero_motion_variant variant, ki_td_rgba8 *image)
{
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || row < 0 || row >= FANTASY_PARTY_COUNT ||
        variant < GAME_HERO_MOTION_DOWN_A ||
        variant > GAME_HERO_MOTION_MIRRORED_WALK)
        return false;
    *image = graphics->hero_motion_cells[row][variant];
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
        asset->width > (uint32_t)INT_MAX ||
        asset->height > (uint32_t)INT_MAX)
        return false;
    *image = ki_td_rgba8_make(asset->pixels, (int)asset->width,
                              (int)asset->height);
    image->stride = asset->stride;
    return ki_td_rgba8_is_valid(image);
}

bool game_graphics_cinematic(const game_graphics *graphics, int index,
                             ki_td_rgba8 *image)
{
    const kilix_asset_image *asset;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || index < 0 ||
        index >= game_cinematic_count())
        return false;
    asset = graphics->cinematics[index];
    if (!kilix_asset_image_is_valid(asset) ||
        asset->width != 320u || asset->height != 180u)
        return false;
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
    size_t expected_loaded = (size_t)GAME_GRAPHICS_RESOURCE_COUNT +
                             (size_t)game_cinematic_count();
    if (loaded_resources) *loaded_resources = loaded;
    if (!complete || loaded != expected_loaded) {
        game_graphics_shutdown(&graphics);
        return false;
    }
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_expectation *expected = &ATLAS_EXPECTATIONS[index];
        if (!game_graphics_cell(
                &graphics, (game_graphics_atlas)index,
                (int)expected->columns - 1, (int)expected->rows - 1,
                &image) ||
            !image_has_visible_pixel(&image)) {
            game_graphics_shutdown(&graphics);
            return false;
        }
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        if (!game_graphics_hero_motion_cell(
                &graphics, index,
                (game_hero_motion_variant)(
                    index % GAME_HERO_MOTION_VARIANT_COUNT),
                &image) ||
            !image_has_visible_pixel(&image)) {
            game_graphics_shutdown(&graphics);
            return false;
        }
    }
    for (index = 0; index < game_enemy_catalog_count(); ++index) {
        int column;
        int sprite = game_enemy_sprite(index);
        if (
            sprite < 0 ||
            sprite >= FANTASY_ENEMY_SPRITE_ROW_COUNT
        ) {
            game_graphics_shutdown(&graphics);
            return false;
        }
        for (column = 0; column < 3; ++column)
            if (!game_graphics_cell(
                    &graphics, GAME_ATLAS_ENEMIES,
                    column, sprite, &image) ||
                !image_has_visible_pixel(&image)) {
                game_graphics_shutdown(&graphics);
                return false;
            }
    }
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index) {
        if (!game_graphics_backdrop(&graphics, index, &image) ||
            image.width != 320 || image.height != 180 ||
            !image_has_visible_pixel(&image)) {
            game_graphics_shutdown(&graphics);
            return false;
        }
    }
    for (index = 0; index < game_cinematic_count(); ++index) {
        if (!game_graphics_cinematic(&graphics, index, &image) ||
            image.width != 320 || image.height != 180 ||
            !image_has_visible_pixel(&image)) {
            game_graphics_shutdown(&graphics);
            return false;
        }
    }
    game_graphics_shutdown(&graphics);
    return true;
}
