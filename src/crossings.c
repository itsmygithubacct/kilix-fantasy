#include "game.h"

/*
 * Seven Crowned World paintings supply scenery and ground materials, not
 * collision information. Trace banks from the very same rows as movement.
 * A foot rests at the south edge of its cell, so a little of the ground must
 * continue below the foot, even along the last walkable row.
 *
 * Coordinates here are in quarter world units, the 1280 x 768 plate grid.
 * The sheet contains eight paintings, with a small inset at each cut.
 */
enum { CELL = 64, LIP = 10, SWATCH = 432, BOARD_W = GAME_WORLD_COLUMNS * CELL,
       BOARD_H = GAME_WORLD_ROWS * CELL };

typedef struct crossing_style {
    int zone;
    int surface;
    int ground_x, ground_y, ground_width, ground_height;
    uint32_t bank;
} crossing_style;

/* Quiet regions of the original plates, clear of the old rings, monuments,
 * and vehicle stands. Overlap the ends of each strip when sampling beyond it. */
static const crossing_style crossings[] = {
    { 6, 0,  421, 450, 433, 230, 0x9d8641 }, /* Bracken Ferry */
    { 7, 1,   0,   0,   0,   0, 0x9dad9c }, /* Registry paving lives on the sheet */
    { 8, 2, 105, 103, 980, 262, 0x886449 }, /* Blackwake */
    {10, 3, 457, 413, 369, 277, 0xb3a74b }, /* Mosswake */
    {11, 4, 104, 353, 727, 298, 0xcba35f }, /* Parliament Root */
    {13, 5, 445, 339, 335, 224, 0xdde4bb }, /* Pale Orchard */
    {16, 6, 350, 343, 532, 243, 0xd69861 }  /* Emberstep */
};

static const crossing_style *style_for(const game_state *game)
{
    if (game && game->world_state == FANTASY_WORLD_CROWNED) {
        for (size_t i = 0; i < sizeof crossings / sizeof *crossings; ++i)
            if (crossings[i].zone == game->zone) return &crossings[i];
    }
    return NULL;
}

bool game_uses_crossings(const game_state *game)
{
    return style_for(game) != NULL;
}

static uint32_t sample(const ki_td_rgba8 *image, int x, int y)
{
    const uint8_t *p = image->pixels + (size_t)y * image->stride + (size_t)x * 4u;
    return UINT32_C(0xff000000) | ((uint32_t)p[0] << 16) |
        ((uint32_t)p[1] << 8) | (uint32_t)p[2];
}

static uint32_t mix_rgb(uint32_t a, uint32_t b, uint32_t weight)
{
    uint32_t rb = UINT32_C(0xff00ff);
    uint32_t g = UINT32_C(0x00ff00);
    uint32_t keep = 256u - weight;
    return UINT32_C(0xff000000) |
        ((((a & rb) * keep + (b & rb) * weight) >> 8) & rb) |
        ((((a & g) * keep + (b & g) * weight) >> 8) & g);
}

/* A short overlap hides the joins without mirroring conspicuous leaves,
 * flowers or grain. Never sample outside the selected rectangle. */
static uint32_t texture(const ki_td_rgba8 *image, int x, int y,
                        int left, int top, int width, int height)
{
    const int seam = 32;
    int w = width - seam, h = height - seam;
    int u = x % w, v = y % h;
    int sx = left + u, sy = top + v;
    uint32_t rgb = sample(image, sx, sy);
    if (u < seam)
        rgb = mix_rgb(sample(image, sx + w, sy), rgb, (uint32_t)u * 8u);
    if (v < seam) {
        uint32_t previous = sample(image, sx, sy + h);
        if (u < seam)
            previous = mix_rgb(sample(image, sx + w, sy + h), previous, (uint32_t)u * 8u);
        rgb = mix_rgb(previous, rgb, (uint32_t)v * 8u);
    }
    return rgb;
}

static uint32_t material(const ki_td_rgba8 *sheet, int id, int x, int y)
{
    int left = (id % 4) * sheet->width / 4 + 6;
    int top = (id / 4) * sheet->height / 2 + 6;
    return texture(sheet, x, y, left, top, SWATCH, SWATCH);
}

enum { FLOOR, RIM, MARSH, SEA, RIDGE, RUIN };
typedef uint8_t terrain_grid[GAME_WORLD_ROWS][GAME_WORLD_COLUMNS];

static bool map_terrain(const game_state *game, terrain_grid grid)
{
    for (int y = 0; y < GAME_WORLD_ROWS; ++y) {
        for (int x = 0; x < GAME_WORLD_COLUMNS; ++x) {
            uint8_t kind = FLOOR;
            switch (game_zone_tile(game, x, y)) {
            case '#':
                kind = x == 0 || y == 0 || x == GAME_WORLD_COLUMNS - 1 ||
                    y == GAME_WORLD_ROWS - 1 ? RIM : RUIN;
                break;
            case '~': kind = MARSH; break;
            case '=': kind = SEA; break;
            case '^': kind = RIDGE; break;
            default: break;
            }
            if (kind != RIM && (x == 0 || y == 0 ||
                x == GAME_WORLD_COLUMNS - 1 || y == GAME_WORLD_ROWS - 1))
                return false;
            grid[y][x] = kind;
        }
    }
    return true;
}

static int smaller(int a, int b) { return a < b ? a : b; }

static uint32_t field_pixel(const crossing_style *style,
                            const ki_td_rgba8 *plate, const ki_td_rgba8 *sheet,
                            terrain_grid grid, int u, int v)
{
    int x = u / CELL;
    int y = v < LIP ? 0 : (v - LIP) / CELL;
    uint8_t kind = grid[y][x];
    bool registry = style->surface == 1;
    if (kind == RIM) {
        /* Retain the hand-painted frame, moving the southern bank below
         * the last foot line. Use the actual canopy, not the empty centre. */
        if (v >= BOARD_H - CELL + LIP)
            v = BOARD_H - CELL + (v - BOARD_H + CELL - LIP) * CELL / (CELL - LIP);
        return sample(plate, u, v);
    }
    int dx = u % CELL;
    int dy = (v - LIP) % CELL;
    int west = grid[y][x - 1] != kind ? dx : CELL;
    int east = grid[y][x + 1] != kind ? CELL - 1 - dx : CELL;
    int north = grid[y - 1][x] != kind ? dy : CELL;
    int south = grid[y + 1][x] != kind ? CELL - 1 - dy : CELL;
    int horizontal = smaller(west, east), vertical = smaller(north, south);
    int edge = smaller(horizontal, vertical);
    uint32_t floor_color;
    if (registry)
        floor_color = mix_rgb(material(sheet, 7, 2 * u, 2 * v), 0x71745d, 68);
    else
        floor_color = texture(plate, u, v, style->ground_x, style->ground_y,
                              style->ground_width, style->ground_height);

    if (kind == FLOOR) {
        /* Recess the pools and lift the opposite, walkable side of the quay. */
        if (edge < 3) return mix_rgb(floor_color, style->bank, 99);
        if (edge < 9) return mix_rgb(floor_color, 0x101018, (uint32_t)(9 - edge) * 12u);
        return floor_color;
    }
    int index = kind == MARSH && style->surface == 2 ? 0 : style->surface;
    uint32_t surface = material(sheet, index, u + 97, v + 103);
    /* Taper exposed corners. A round cut never crosses the cell centre or
     * intrudes on the NPC gap in the right bank. */
    int bevel = registry ? 7 : 23;
    if (horizontal + vertical < bevel) {
        if (horizontal + vertical < bevel - 5) return floor_color;
        edge = 0;
    }
    if (!registry && edge < 14) {
        /* Follow the painted grain along natural banks. Keep the bevel on the
         * obstacle side so a narrow approach never loses a standing place. */
        int grain = (int)((floor_color >> 11) & 7u);
        if (edge < grain) return mix_rgb(floor_color, style->bank, 113);
        if (edge < grain + 3) return mix_rgb(surface, 0x130f18, 153);
    }
    if (kind == RIDGE) {
        if (edge < 4) return mix_rgb(surface, 0x1b0d14, 180);
        if (north < 9) return mix_rgb(surface, style->bank, 105);
        if (south < 15) return mix_rgb(surface, 0x120b13, 124);
        return surface;
    }
    if (kind == RUIN) surface = mix_rgb(surface, 0x0a101d, 114);
    if (edge < 4) return mix_rgb(surface, 0x13101b, 175);
    if (north < 16) return mix_rgb(surface, 0x0d0920, (uint32_t)(16 - north) * 10u);
    if (south < 7) return mix_rgb(surface, style->bank, 95);
    return surface;
}

bool game_draw_crossings(ki_td_soft_renderer *renderer, const ki_td_view *view,
                         const game_state *game, const game_graphics *graphics,
                         const ki_td_rgba8 *plate)
{
    const crossing_style *style = style_for(game);
    ki_td_rgba8 sheet;
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    terrain_grid grid;
    if (!canvas || !canvas->px || !view || !style ||
        !ki_td_rgba8_is_valid(plate) || plate->width != BOARD_W || plate->height != BOARD_H ||
        !game_graphics_crossings(graphics, &sheet)) return false;
    if (!map_terrain(game, grid)) return false;
    int left = ki_td_screen_x(view, 0), top = ki_td_screen_y(view, 0);
    int right = ki_td_screen_x(view, BOARD_W / 4), bottom = ki_td_screen_y(view, BOARD_H / 4);
    if (right <= left || bottom <= top) return false;
    int x0 = left < canvas->clip_x0 ? canvas->clip_x0 : left;
    int y0 = top < canvas->clip_y0 ? canvas->clip_y0 : top;
    int x1 = smaller(canvas->clip_x1, right), y1 = smaller(canvas->clip_y1, bottom);
    for (int y = y0; y < y1; ++y) {
        int v = (int)((int64_t)(y - top) * BOARD_H / (bottom - top));
        uint32_t *row = canvas->px + (size_t)y * (size_t)canvas->w;
        for (int x = x0; x < x1; ++x) {
            int u = (int)((int64_t)(x - left) * BOARD_W / (right - left));
            row[x] = field_pixel(style, plate, &sheet, grid, u, v);
        }
    }
    return true;
}
