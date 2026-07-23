#include "game.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zlib.h>

#define GRAPHICS_PATH_BYTES 512u
#define PNG_FILE_LIMIT (16u * 1024u * 1024u)
#define PNG_RAW_LIMIT (96u * 1024u * 1024u)
#define PNG_MAX_DIMENSION 4096u

typedef struct atlas_spec {
    const char *path;
    int width;
    int height;
    int columns;
    int rows;
} atlas_spec;

static const atlas_spec ATLAS_SPECS[GAME_GRAPHICS_ATLAS_COUNT] = {
    {"assets/graphics/atlases/characters.png", 1776, 888, 8, 4},
    {"assets/graphics/atlases/enemies.png", 1023, 1539, 3, 9},
    {"assets/graphics/atlases/environment.png", 1776, 888, 8, 4},
    {"assets/graphics/atlases/interface.png", 1536, 1024, 8, 4},
    {"assets/graphics/atlases/items-effects.png", 1536, 1024, 8, 4},
    {"assets/graphics/atlases/portraits.png", 1776, 888, 4, 2}
};

static const char *const BACKDROP_PATHS[GAME_GRAPHICS_BACKDROP_COUNT] = {
    "assets/graphics/bitmaps/backdrops/verdant-march.ppm",
    "assets/graphics/bitmaps/backdrops/rootglass-hollow.ppm",
    "assets/graphics/bitmaps/backdrops/sky-archive.ppm",
    "assets/graphics/bitmaps/backdrops/crown-crater.ppm"
};

static uint32_t read_be32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] << 24 |
           (uint32_t)bytes[1] << 16 |
           (uint32_t)bytes[2] << 8 |
           (uint32_t)bytes[3];
}

static bool read_file(const char *path, uint8_t **bytes, size_t *size)
{
    FILE *stream;
    uint8_t *contents = NULL;
    long length;
    size_t byte_count;
    bool result = false;
    if (!path || !bytes || !size) return false;
    *bytes = NULL;
    *size = 0u;
    stream = fopen(path, "rb");
    if (!stream) return false;
    if (fseek(stream, 0L, SEEK_END) != 0) goto done;
    length = ftell(stream);
    if (length <= 0L || length > (long)PNG_FILE_LIMIT) goto done;
    if (fseek(stream, 0L, SEEK_SET) != 0) goto done;
    byte_count = (size_t)length;
    contents = malloc(byte_count);
    if (!contents || fread(contents, 1u, byte_count, stream) != byte_count)
        goto done;
    *bytes = contents;
    *size = byte_count;
    contents = NULL;
    result = true;
done:
    if (fclose(stream) != 0) result = false;
    if (!result) {
        free(contents);
        free(*bytes);
        *bytes = NULL;
        *size = 0u;
    }
    return result;
}

static uint8_t paeth_predictor(uint8_t left, uint8_t above,
                               uint8_t upper_left)
{
    int prediction = (int)left + (int)above - (int)upper_left;
    int left_distance = prediction - (int)left;
    int above_distance = prediction - (int)above;
    int diagonal_distance = prediction - (int)upper_left;
    if (left_distance < 0) left_distance = -left_distance;
    if (above_distance < 0) above_distance = -above_distance;
    if (diagonal_distance < 0) diagonal_distance = -diagonal_distance;
    if (left_distance <= above_distance && left_distance <= diagonal_distance)
        return left;
    if (above_distance <= diagonal_distance) return above;
    return upper_left;
}

static bool unfilter_png(uint8_t *bytes, size_t row_bytes, int height,
                         unsigned int bytes_per_pixel)
{
    int y;
    if (!bytes || row_bytes == 0u || height <= 0 || bytes_per_pixel == 0u)
        return false;
    for (y = 0; y < height; ++y) {
        size_t source_row = (size_t)y * (row_bytes + 1u);
        size_t output_row = (size_t)y * row_bytes;
        uint8_t filter = bytes[source_row];
        size_t x;
        if (filter > 4u) return false;
        for (x = 0u; x < row_bytes; ++x) {
            uint8_t raw = bytes[source_row + 1u + x];
            uint8_t left = x >= (size_t)bytes_per_pixel ?
                bytes[output_row + x - (size_t)bytes_per_pixel] : UINT8_C(0);
            uint8_t above = y > 0 ?
                bytes[output_row - row_bytes + x] : UINT8_C(0);
            uint8_t upper_left = y > 0 && x >= (size_t)bytes_per_pixel ?
                bytes[output_row - row_bytes + x -
                      (size_t)bytes_per_pixel] : UINT8_C(0);
            uint8_t predictor = UINT8_C(0);
            if (filter == 1u) predictor = left;
            else if (filter == 2u) predictor = above;
            else if (filter == 3u)
                predictor = (uint8_t)(((unsigned int)left +
                                       (unsigned int)above) / 2u);
            else if (filter == 4u)
                predictor = paeth_predictor(left, above, upper_left);
            bytes[output_row + x] =
                (uint8_t)((unsigned int)raw + (unsigned int)predictor);
        }
    }
    return true;
}

static bool load_png(game_bitmap *bitmap, const char *path)
{
    static const uint8_t signature[8] = {
        UINT8_C(137), UINT8_C(80), UINT8_C(78), UINT8_C(71),
        UINT8_C(13), UINT8_C(10), UINT8_C(26), UINT8_C(10)
    };
    uint8_t *file_bytes = NULL;
    uint8_t *idat = NULL;
    uint8_t *inflated = NULL;
    uint8_t *rgba = NULL;
    size_t file_size = 0u;
    size_t idat_size = 0u;
    size_t cursor = sizeof signature;
    int width = 0;
    int height = 0;
    unsigned int channels = 0u;
    bool seen_header = false;
    bool seen_end = false;
    bool result = false;
    if (!bitmap || !path) return false;
    *bitmap = (game_bitmap){0};
    if (!read_file(path, &file_bytes, &file_size) ||
        file_size < sizeof signature ||
        memcmp(file_bytes, signature, sizeof signature) != 0)
        goto done;
    while (cursor < file_size) {
        uint32_t chunk_length;
        size_t chunk_size;
        const uint8_t *type;
        const uint8_t *chunk;
        uint32_t expected_crc;
        uLong actual_crc;
        if (file_size - cursor < 12u) goto done;
        chunk_length = read_be32(file_bytes + cursor);
        cursor += 4u;
        type = file_bytes + cursor;
        cursor += 4u;
        chunk_size = (size_t)chunk_length;
        if (chunk_size > file_size - cursor - 4u || chunk_size > UINT_MAX)
            goto done;
        chunk = file_bytes + cursor;
        expected_crc = read_be32(chunk + chunk_size);
        actual_crc = crc32(0L, Z_NULL, 0);
        actual_crc = crc32(actual_crc, type, 4u);
        actual_crc = crc32(actual_crc, chunk, (uInt)chunk_size);
        if ((uint32_t)actual_crc != expected_crc) goto done;
        cursor += chunk_size + 4u;

        if (memcmp(type, "IHDR", 4u) == 0) {
            uint32_t raw_width;
            uint32_t raw_height;
            unsigned int color_type;
            if (seen_header || chunk_size != 13u) goto done;
            raw_width = read_be32(chunk);
            raw_height = read_be32(chunk + 4u);
            color_type = chunk[9];
            if (raw_width == 0u || raw_height == 0u ||
                raw_width > PNG_MAX_DIMENSION ||
                raw_height > PNG_MAX_DIMENSION || chunk[8] != 8u ||
                (color_type != 2u && color_type != 6u) ||
                chunk[10] != 0u || chunk[11] != 0u || chunk[12] != 0u)
                goto done;
            width = (int)raw_width;
            height = (int)raw_height;
            channels = color_type == 6u ? 4u : 3u;
            seen_header = true;
        } else if (memcmp(type, "IDAT", 4u) == 0) {
            uint8_t *next;
            if (!seen_header || chunk_size > PNG_FILE_LIMIT - idat_size)
                goto done;
            next = realloc(idat, idat_size + chunk_size);
            if (!next) goto done;
            idat = next;
            (void)memcpy(idat + idat_size, chunk, chunk_size);
            idat_size += chunk_size;
        } else if (memcmp(type, "IEND", 4u) == 0) {
            if (chunk_size != 0u) goto done;
            seen_end = true;
            break;
        } else if ((type[0] & UINT8_C(0x20)) == 0u) {
            goto done;
        }
    }
    if (!seen_header || !seen_end || idat_size == 0u || cursor != file_size)
        goto done;
    {
        size_t row_bytes = (size_t)width * (size_t)channels;
        size_t inflated_size;
        size_t pixel_count;
        uLongf decoded_size;
        int zlib_result;
        if (row_bytes > PNG_RAW_LIMIT - 1u ||
            (size_t)height > PNG_RAW_LIMIT / (row_bytes + 1u))
            goto done;
        inflated_size = (row_bytes + 1u) * (size_t)height;
        if (inflated_size > PNG_RAW_LIMIT || inflated_size > (size_t)ULONG_MAX ||
            idat_size > (size_t)ULONG_MAX)
            goto done;
        inflated = malloc(inflated_size);
        if (!inflated) goto done;
        decoded_size = (uLongf)inflated_size;
        zlib_result = uncompress(inflated, &decoded_size, idat,
                                 (uLong)idat_size);
        if (zlib_result != Z_OK || decoded_size != (uLongf)inflated_size ||
            !unfilter_png(inflated, row_bytes, height, channels))
            goto done;
        pixel_count = (size_t)width * (size_t)height;
        if (pixel_count > SIZE_MAX / 4u) goto done;
        rgba = malloc(pixel_count * 4u);
        if (!rgba) goto done;
        if (channels == 4u) {
            (void)memcpy(rgba, inflated, pixel_count * 4u);
        } else {
            size_t index;
            for (index = 0u; index < pixel_count; ++index) {
                rgba[index * 4u] = inflated[index * 3u];
                rgba[index * 4u + 1u] = inflated[index * 3u + 1u];
                rgba[index * 4u + 2u] = inflated[index * 3u + 2u];
                rgba[index * 4u + 3u] = UINT8_C(255);
            }
        }
    }
    bitmap->pixels = rgba;
    bitmap->width = width;
    bitmap->height = height;
    rgba = NULL;
    result = true;
done:
    free(file_bytes);
    free(idat);
    free(inflated);
    free(rgba);
    if (!result) *bitmap = (game_bitmap){0};
    return result;
}

static bool load_ppm(game_bitmap *bitmap, const char *path)
{
    sr_canvas canvas = {0};
    size_t pixel_count;
    uint8_t *rgba;
    if (!bitmap || !path) return false;
    *bitmap = (game_bitmap){0};
    if (!sr_load_ppm(&canvas, path)) return false;
    pixel_count = (size_t)canvas.w * (size_t)canvas.h;
    if (pixel_count > SIZE_MAX / 4u) {
        sr_canvas_free(&canvas);
        return false;
    }
    rgba = malloc(pixel_count * 4u);
    if (!rgba || !sr_pack_rgba(&canvas, rgba, pixel_count * 4u)) {
        free(rgba);
        sr_canvas_free(&canvas);
        return false;
    }
    bitmap->pixels = rgba;
    bitmap->width = canvas.w;
    bitmap->height = canvas.h;
    sr_canvas_free(&canvas);
    return true;
}

static bool make_path(char path[GRAPHICS_PATH_BYTES], const char *root,
                      const char *relative)
{
    const char *base = root && root[0] != '\0' ? root : ".";
    int written = snprintf(path, GRAPHICS_PATH_BYTES, "%s/%s", base, relative);
    return written >= 0 && (size_t)written < GRAPHICS_PATH_BYTES;
}

static void free_bitmap(game_bitmap *bitmap)
{
    if (!bitmap) return;
    free(bitmap->pixels);
    *bitmap = (game_bitmap){0};
}

bool game_graphics_init(game_graphics *graphics, const char *asset_root)
{
    char path[GRAPHICS_PATH_BYTES];
    int index;
    if (!graphics) return false;
    (void)memset(graphics, 0, sizeof *graphics);
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_spec *spec = &ATLAS_SPECS[index];
        game_bitmap *bitmap = &graphics->atlases[index];
        if (!make_path(path, asset_root, spec->path) ||
            !load_png(bitmap, path) || bitmap->width != spec->width ||
            bitmap->height != spec->height)
            free_bitmap(bitmap);
    }
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index) {
        game_bitmap *bitmap = &graphics->backdrops[index];
        if (!make_path(path, asset_root, BACKDROP_PATHS[index]) ||
            !load_ppm(bitmap, path) || bitmap->width != 320 ||
            bitmap->height != 180)
            free_bitmap(bitmap);
    }
    return game_graphics_loaded_count(graphics) ==
           (size_t)GAME_GRAPHICS_RESOURCE_COUNT;
}

void game_graphics_shutdown(game_graphics *graphics)
{
    int index;
    if (!graphics) return;
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index)
        free_bitmap(&graphics->atlases[index]);
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index)
        free_bitmap(&graphics->backdrops[index]);
}

size_t game_graphics_loaded_count(const game_graphics *graphics)
{
    size_t count = 0u;
    int index;
    if (!graphics) return 0u;
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index)
        if (graphics->atlases[index].pixels) count++;
    for (index = 0; index < GAME_GRAPHICS_BACKDROP_COUNT; ++index)
        if (graphics->backdrops[index].pixels) count++;
    return count;
}

bool game_graphics_cell(const game_graphics *graphics,
                        game_graphics_atlas atlas, int column, int row,
                        ki_td_rgba8 *image)
{
    const atlas_spec *spec;
    const game_bitmap *bitmap;
    int cell_width;
    int cell_height;
    size_t offset;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || atlas < GAME_ATLAS_CHARACTERS ||
        atlas > GAME_ATLAS_PORTRAITS)
        return false;
    spec = &ATLAS_SPECS[atlas];
    bitmap = &graphics->atlases[atlas];
    if (!bitmap->pixels || bitmap->width != spec->width ||
        bitmap->height != spec->height || column < 0 ||
        column >= spec->columns || row < 0 || row >= spec->rows)
        return false;
    cell_width = bitmap->width / spec->columns;
    cell_height = bitmap->height / spec->rows;
    offset = ((size_t)row * (size_t)cell_height * (size_t)bitmap->width +
              (size_t)column * (size_t)cell_width) * 4u;
    image->pixels = bitmap->pixels + offset;
    image->width = cell_width;
    image->height = cell_height;
    image->stride = (size_t)bitmap->width * 4u;
    return ki_td_rgba8_is_valid(image);
}

bool game_graphics_backdrop(const game_graphics *graphics, int index,
                            ki_td_rgba8 *image)
{
    const game_bitmap *bitmap;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image || index < 0 ||
        index >= GAME_GRAPHICS_BACKDROP_COUNT)
        return false;
    bitmap = &graphics->backdrops[index];
    if (!bitmap->pixels) return false;
    *image = ki_td_rgba8_make(bitmap->pixels, bitmap->width, bitmap->height);
    return ki_td_rgba8_is_valid(image);
}

static bool image_has_visible_pixel(const ki_td_rgba8 *image)
{
    int y;
    if (!ki_td_rgba8_is_valid(image)) return false;
    for (y = 0; y < image->height; ++y) {
        int x;
        const uint8_t *row = image->pixels + (size_t)y * image->stride;
        for (x = 0; x < image->width; ++x)
            if (row[(size_t)x * 4u + 3u] >= UINT8_C(8)) return true;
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
    if (loaded_resources) *loaded_resources = loaded;
    if (!complete || loaded != (size_t)GAME_GRAPHICS_RESOURCE_COUNT) {
        game_graphics_shutdown(&graphics);
        return false;
    }
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_spec *spec = &ATLAS_SPECS[index];
        if (!game_graphics_cell(&graphics, (game_graphics_atlas)index,
                                spec->columns - 1, spec->rows - 1, &image) ||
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
    game_graphics_shutdown(&graphics);
    return true;
}
