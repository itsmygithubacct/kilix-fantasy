#include "game.h"
#include "font5x7.h"
#include "localization.h"
#include "title.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAP_X 0.0f
#define MAP_Y 0.0f
#define TILE_W 16.0f
#define TILE_H 16.0f
#define FIELD_PAD_X 4
#define FIELD_PAD_Y 4
/*
 * Field camera magnification. Classic console role-playing games frame 16x14 tiles, which puts
 * a 24px character at 11% of the canvas; against this project's painted
 * environment art the party reads as shrunken. Halving the framed tile count
 * doubles every world pixel without touching a single source raster: sprites
 * and tiles stay 1:1 square pixels and the interface keeps drawing at the
 * unzoomed canvas scale. On the 480x270 painted canvas the zoomed frame is
 * 15x8 tiles, which is the closest the wider canvas gets to the 16-wide
 * classic console framing. Battle is excluded: its layout is composed for the
 * full 480x180 battlefield.
 */
#define FIELD_CAMERA_ZOOM 2
#define KFUI_FONT_HEIGHT 8
#define LARGE_TEXT_COLUMNS 26u
#define LARGE_TEXT_CARD_LINES 8u
#define LARGE_TEXT_DIALOGUE_LINES 4u
#define HELP_CONTROL_ROWS 6
#define HELP_BATTLE_ROWS 3

typedef struct fantasy_native_cinematic_keyframe {
    int frame;
    int value;
} fantasy_native_cinematic_keyframe;

typedef struct fantasy_native_cinematic_track {
    int count;
    fantasy_native_cinematic_keyframe keys[4];
} fantasy_native_cinematic_track;

typedef struct fantasy_native_cinematic_layer {
    int kind;
    int column;
    int row;
    int x;
    int y;
    int x2;
    int y2;
    int width;
    int height;
    uint32_t color;
    int alpha;
    uint32_t page_mask;
    int mirror;
    int parallax;
    const char *text;
    fantasy_native_cinematic_track x_track;
    fantasy_native_cinematic_track y_track;
    fantasy_native_cinematic_track alpha_track;
} fantasy_native_cinematic_layer;

typedef struct fantasy_native_cinematic_scene {
    const char *id;
    int backdrop;
    int page_count;
    int loop_frames;
    int reduced_motion_frame;
    int actor_size;
    uint32_t tint_color;
    fantasy_native_cinematic_track camera_x;
    fantasy_native_cinematic_track camera_y;
    fantasy_native_cinematic_track tint_alpha;
    const fantasy_native_cinematic_layer *layers;
    int layer_count;
} fantasy_native_cinematic_scene;

enum {
    FANTASY_NATIVE_LAYER_RECT = 0,
    FANTASY_NATIVE_LAYER_LINE = 1,
    FANTASY_NATIVE_LAYER_ELLIPSE = 2,
    FANTASY_NATIVE_LAYER_CHARACTER = 3,
    FANTASY_NATIVE_LAYER_ITEM_EFFECT = 4,
    FANTASY_NATIVE_LAYER_VEHICLE = 5,
    FANTASY_NATIVE_LAYER_ENEMY = 6,
    FANTASY_NATIVE_LAYER_PARTY_BATTLE = 7,
    FANTASY_NATIVE_LAYER_ENVIRONMENT = 8,
    FANTASY_NATIVE_LAYER_INTERFACE = 9,
    FANTASY_NATIVE_LAYER_LABEL = 10
};

#include "generated_native_cinematics.h"

static uint32_t present_color(const game_state *game, uint32_t normal,
                              uint32_t contrast)
{
    return game &&
           game->accessibility_mode == GAME_ACCESSIBILITY_HIGH_CONTRAST ?
           contrast : normal;
}

static bool uses_large_text_canvas(const game_state *game)
{
    return game &&
           game->accessibility_mode == GAME_ACCESSIBILITY_LARGE_TEXT;
}

static int battle_actor_size(const game_state *game)
{
    return uses_large_text_canvas(game) ?
        (GAME_BATTLE_ACTOR_SIZE * 4 + 2) / 5 : GAME_BATTLE_ACTOR_SIZE;
}

static int presentation_width(const game_state *game)
{
    return uses_large_text_canvas(game) ?
           GAME_ACCESSIBILITY_LOGICAL_WIDTH : GAME_LOGICAL_WIDTH;
}

static int presentation_height(const game_state *game)
{
    return uses_large_text_canvas(game) ?
           GAME_ACCESSIBILITY_LOGICAL_HEIGHT : GAME_LOGICAL_HEIGHT;
}

static int battlefield_height(const game_state *game)
{
    return uses_large_text_canvas(game) ?
           GAME_ACCESSIBILITY_BATTLEFIELD_HEIGHT :
           GAME_BATTLEFIELD_HEIGHT;
}

/* The 2:1 battle split is a proportion, not one shared pixel count, so the
 * large-text canvas keeps the same grammar at its own size. */
static int battle_ui_height(const game_state *game)
{
    return uses_large_text_canvas(game) ?
           GAME_ACCESSIBILITY_BATTLE_UI_HEIGHT :
           GAME_BATTLE_UI_HEIGHT;
}

/* Spec 8.1: the field frames exactly the whole tiles the fitted logical canvas
 * can show, so the framed tile count follows the canvas instead of a literal
 * that has to be re-derived every time the canvas moves. */
static int field_view_columns(const game_state *game)
{
    return presentation_width(game) / (int)TILE_W;
}

static int field_view_rows(const game_state *game)
{
    return presentation_height(game) / (int)TILE_H;
}

static void field_camera_offset(const game_state *game, int zoom, int *x, int *y)
{
    int columns = field_view_columns(game) / zoom;
    int rows = field_view_rows(game) / zoom;
    int maximum_x = GAME_WORLD_COLUMNS * (int)TILE_W - presentation_width(game) / zoom;
    int maximum_y = GAME_WORLD_ROWS * (int)TILE_H - presentation_height(game) / zoom;
    int camera_x = (game->player_x - columns / 2 + game->event_camera_x) * (int)TILE_W;
    int camera_y = (game->player_y - rows / 2 + game->event_camera_y) * (int)TILE_H;
    /* Reserve the lower edge for the dialogue window. */
    if (game->mode == GAME_MODE_DIALOGUE && !uses_large_text_canvas(game))
        camera_y += (int)TILE_H;
    if (maximum_x < 0) maximum_x = 0;
    if (maximum_y < 0) maximum_y = 0;
    if (camera_x < 0) camera_x = 0;
    if (camera_y < 0) camera_y = 0;
    if (camera_x > maximum_x) camera_x = maximum_x;
    if (camera_y > maximum_y) camera_y = maximum_y;
    *x = -camera_x;
    *y = -camera_y;
}

static uint32_t tile_color(const game_state *game, char tile)
{
    switch (tile) {
    case '#': return present_color(game, GAME_PROFILE.wall, UINT32_C(0xd8b76a));
    case '~': return present_color(game, GAME_PROFILE.hazard, UINT32_C(0x258cff));
    case '=': return present_color(game, UINT32_C(0x155493), UINT32_C(0x38a8ff));
    case '^': return present_color(game, UINT32_C(0x7d6b75), UINT32_C(0xe0c39a));
    case '%': return present_color(game, UINT32_C(0x8f3058), UINT32_C(0xff4f8b));
    case '+': return present_color(game, UINT32_C(0xa87532), UINT32_C(0xffd166));
    case 'A': return present_color(game, UINT32_C(0x3b99a5), UINT32_C(0x00ffff));
    case 'P': return present_color(game, UINT32_C(0x7752a5), UINT32_C(0xc49bff));
    case 'N':
    case 'C': return present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    case 'S': return UINT32_C(0xe0a044);
    case 'V': return UINT32_C(0x79c7a5);
    case '!': return UINT32_C(0xe8d157);
    case 'B': return present_color(game, GAME_PROFILE.enemy, UINT32_C(0xff4f8b));
    case '>': return UINT32_C(0xb7a2ff);
    default:
        if (game->world_state == FANTASY_WORLD_OVERPRINT)
            return present_color(
                game, UINT32_C(0x315c62), UINT32_C(0x2aa7a0));
        if (game->world_state == FANTASY_WORLD_MANYROAD)
            return present_color(
                game, UINT32_C(0x587744), UINT32_C(0x86c85b));
        return present_color(game, GAME_PROFILE.ground, UINT32_C(0x238c48));
    }
}

static uint32_t vehicle_color(int vehicle)
{
    static const uint32_t colors[FANTASY_VEHICLE_COUNT] = {
        UINT32_C(0x79c7a5), UINT32_C(0xe9a85a),
        UINT32_C(0xb28a5b), UINT32_C(0x9fc8ff)
    };
    return vehicle >= 0 && vehicle < FANTASY_VEHICLE_COUNT ?
           colors[vehicle] : UINT32_C(0x79c7a5);
}

static uint8_t kfui_glyph_row(unsigned char character, int row)
{
    if (character < 32u || character > 126u)
        character = (unsigned char)'?';
    if (row < 0 || row >= 7) return 0u;
    return (uint8_t)(
        KILIX_FONT5X7[character - 32u][row] << 3
    );
}

static int kfui_glyph_bounds(unsigned char character, int *left, int *right)
{
    int first = SR_FONT_W;
    int last = -1;
    int row;
    if (character == ' ') {
        if (left) *left = 0;
        if (right) *right = 2;
        return 3;
    }
    for (row = 0; row < KFUI_FONT_HEIGHT; ++row) {
        uint8_t bits = kfui_glyph_row(character, row);
        int column;
        for (column = 0; column < SR_FONT_W; ++column) {
            if ((bits & (uint8_t)(UINT8_C(0x80) >> column)) == 0u)
                continue;
            if (column < first) first = column;
            if (column > last) last = column;
        }
    }
    if (last < first) {
        first = 1;
        last = 5;
    }
    if (left) *left = first;
    if (right) *right = last;
    return last - first + 2;
}

static int kfui_text_width(const char *text)
{
    int width = 0;
    if (!text) return 0;
    while (*text != '\0') {
        width += kfui_glyph_bounds((unsigned char)*text, NULL, NULL);
        ++text;
    }
    return width > 0 ? width - 1 : 0;
}

static void draw_canvas_kfui_text_pass(
    sr_canvas *canvas, const ki_td_view *view,
    float x, float y, const char *text,
    uint32_t color, int scale)
{
    float pen_x = x;
    float pixel_size;
    if (!canvas || !view || !text || scale < 1) return;
    pixel_size = view->scale * (float)scale;
    while (*text != '\0') {
        unsigned char character = (unsigned char)*text;
        int left;
        int right;
        int advance =
            kfui_glyph_bounds(character, &left, &right);
        int row;
        for (row = 0; row < KFUI_FONT_HEIGHT; ++row) {
            uint8_t bits = kfui_glyph_row(character, row);
            int column;
            for (column = left; column <= right; ++column) {
                float logical_x;
                float logical_y;
                if ((bits &
                     (uint8_t)(UINT8_C(0x80) >> column)) == 0u)
                    continue;
                logical_x =
                    pen_x + (float)(column - left) * (float)scale;
                logical_y = y + (float)row * (float)scale;
                sr_fill_rect(
                    canvas,
                    (float)ki_td_screen_x(view, logical_x),
                    (float)ki_td_screen_y(view, logical_y),
                    pixel_size, pixel_size, color, 1.0f);
            }
        }
        pen_x += (float)(advance * scale);
        ++text;
    }
}

static void text_at(sr_canvas *canvas, const ki_td_view *view,
                    float x, float y, const char *text,
                    uint32_t color, int scale)
{
    draw_canvas_kfui_text_pass(
        canvas, view, x + (float)scale, y + (float)scale,
        text, UINT32_C(0x080810), scale);
    draw_canvas_kfui_text_pass(
        canvas, view, x, y, text, color, scale);
}

static void draw_kfui_text_pass(ki_td_soft_renderer *renderer,
                                const ki_td_view *view, int x, int y,
                                const char *text, uint32_t color, int scale)
{
    int pen_x = x;
    if (!renderer || !view || !text) return;
    while (*text != '\0') {
        unsigned char character = (unsigned char)*text;
        int left;
        int right;
        int advance =
            kfui_glyph_bounds(character, &left, &right);
        int row;
        /* PRESENTATION.md: descenders sit below the baseline
         * like the reference font, so 'g' stops reading as '9' and 'p' as
         * 'P'. The glyph shapes already carry their tails; this drops them
         * out of the x-height box. */
        int drop =
            character == 'g' || character == 'j' || character == 'p' ||
            character == 'q' || character == 'y' ? 2 : 0;
        for (row = 0; row < KFUI_FONT_HEIGHT; ++row) {
            uint8_t bits = kfui_glyph_row(character, row);
            int column;
            for (column = left; column <= right; ++column) {
                if ((bits &
                     (uint8_t)(UINT8_C(0x80) >> column)) == 0u)
                    continue;
                ki_td_soft_fill_rect(
                    renderer, view,
                    (float)(pen_x + (column - left) * scale),
                    (float)(y + (row + drop) * scale),
                    (float)scale, (float)scale, color, 1.0f);
            }
        }
        pen_x += advance * scale;
        ++text;
    }
}

static void kfui_text_at(ki_td_soft_renderer *renderer,
                         const ki_td_view *view, int x, int y,
                         const char *text, uint32_t color)
{
    draw_kfui_text_pass(
        renderer, view, x + 1, y + 1, text, UINT32_C(0x080810), 1);
    draw_kfui_text_pass(renderer, view, x, y, text, color, 1);
}

static void kfui_text_right(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, int right, int y,
                            const char *text, uint32_t color)
{
    kfui_text_at(
        renderer, view, right - kfui_text_width(text), y, text, color);
}

/* Spec 10.1 window skin.
 *
 * Every role is a present_color(normal, contrast) pair: present_color keys
 * only on GAME_ACCESSIBILITY_HIGH_CONTRAST, so a bare literal anywhere in
 * the skin silently regresses the high-contrast mode.
 *
 * These values are CANDIDATES only. Spec 3.2 and the rules.json
 * evidence_policy forbid treating a passing render, a satisfied palette
 * budget, or a stable checksum as visual approval; only a deliberate
 * native-grid redraw reviewed by a human raises the state.
 */
typedef struct kfui_skin {
    uint32_t outer;         /* 1px darker outer shadow ring        */
    uint32_t border;        /* 2px pale gray-blue border           */
    uint32_t inner;         /* 1px pale inner edge                 */
    uint32_t body_top;      /* restrained three-band vertical ramp */
    uint32_t body_middle;
    uint32_t body_bottom;
    uint32_t select_fill;   /* selected-row fill                   */
    uint32_t select_edge;
    uint32_t divider_dark;  /* divider: dark line over pale line   */
    uint32_t divider_light;
    uint32_t tab_face;      /* small tab                           */
    uint32_t tab_active;
    uint32_t track;         /* scrollbar track                     */
    uint32_t thumb;         /* scrollbar thumb                     */
    uint32_t disabled;      /* 2x2 disabled checker                */
    uint32_t dim_text;      /* de-emphasised label on the body     */
    uint32_t gauge_frame;   /* thin-gauge frame and trough         */
    uint32_t gauge_well;
} kfui_skin;

static kfui_skin kfui_window_skin(const game_state *game)
{
    kfui_skin skin;
    skin.outer = present_color(
        game, UINT32_C(0x0b0d0c), UINT32_C(0x000000));
    skin.border = present_color(
        game, UINT32_C(0xb08a4a), UINT32_C(0xb4b4b4));
    skin.inner = present_color(
        game, UINT32_C(0xe6cf98), UINT32_C(0xffffff));
    skin.body_top = present_color(
        game, UINT32_C(0x1b4044), UINT32_C(0x0a1a30));
    skin.body_middle = present_color(
        game, UINT32_C(0x143438), UINT32_C(0x07121f));
    skin.body_bottom = present_color(
        game, UINT32_C(0x0e282c), UINT32_C(0x04090f));
    skin.select_fill = present_color(
        game, UINT32_C(0x2c5f5c), UINT32_C(0x1d3c66));
    skin.select_edge = present_color(
        game, UINT32_C(0x5fa39b), UINT32_C(0x8fd6ff));
    skin.divider_dark = present_color(
        game, UINT32_C(0x071719), UINT32_C(0x000000));
    skin.divider_light = present_color(
        game, UINT32_C(0x3f716c), UINT32_C(0xb4b4b4));
    skin.tab_face = present_color(
        game, UINT32_C(0x15373a), UINT32_C(0x07121f));
    skin.tab_active = present_color(
        game, UINT32_C(0x2c5f5c), UINT32_C(0x1d3c66));
    skin.track = present_color(
        game, UINT32_C(0x0a1f21), UINT32_C(0x000000));
    skin.thumb = present_color(
        game, UINT32_C(0xb08a4a), UINT32_C(0xb4b4b4));
    skin.disabled = present_color(
        game, UINT32_C(0x0d2427), UINT32_C(0x000000));
    skin.dim_text = present_color(
        game, UINT32_C(0x8aa8a2), UINT32_C(0xb4b4b4));
    skin.gauge_frame = present_color(
        game, UINT32_C(0xa38457), UINT32_C(0xb4b4b4));
    skin.gauge_well = present_color(
        game, UINT32_C(0x06100f), UINT32_C(0x000000));
    return skin;
}

/* Spec 6.3 keeps the Battle-UI row on one family: a de-emphasised label is
 * a desaturated step of the window teal, never the warm masonry brown of
 * GAME_PROFILE.wall. Routed through the skin so high contrast overrides it. */
static uint32_t kfui_dim_text(const game_state *game)
{
    return kfui_window_skin(game).dim_text;
}

/* sr_fill_rect resolves coverage with antialiasing, so every skin rect is
 * snapped to an integer logical coordinate: a half-pixel ring would blend
 * its edges and violate spec 5.4. */
static int kfui_snap(float value)
{
    return value >= 0.0f ? (int)(value + 0.5f) : -(int)(0.5f - value);
}

static void kfui_fill(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      int x, int y, int width, int height, uint32_t color)
{
    if (width < 1 || height < 1) return;
    ki_td_soft_fill_rect(
        renderer, view, (float)x, (float)y,
        (float)width, (float)height, color, 1.0f);
}

static void draw_kfui_window(ki_td_soft_renderer *renderer,
                             const ki_td_view *view,
                             const game_state *game,
                             int x, int y, int width, int height)
{
    kfui_skin skin = kfui_window_skin(game);
    int body_height;
    int split_top;
    int split_bottom;
    /* The smallest live window is 16px tall; below the frame budget of
     * 1px ring + 2px border + 1px inner edge per side there is no body. */
    if (width < 12 || height < 12) return;
    body_height = height - 8;
    split_top = body_height / 3;
    split_bottom = body_height * 2 / 3;
    /* Darkest value outermost: a 1px outer shadow ring, no offset card. */
    kfui_fill(renderer, view, x, y, width, height, skin.outer);
    /* 2px pale gray-blue border (spec 6.3 Battle UI structure colour). */
    kfui_fill(
        renderer, view, x + 1, y + 1, width - 2, height - 2, skin.border);
    /* 1px pale inner edge: the brightest value sits inside the frame. */
    kfui_fill(
        renderer, view, x + 3, y + 3, width - 6, height - 6, skin.inner);
    /* Restrained three-band vertical body ramp, lit from above. */
    kfui_fill(
        renderer, view, x + 4, y + 4, width - 8, split_top, skin.body_top);
    kfui_fill(
        renderer, view, x + 4, y + 4 + split_top, width - 8,
        split_bottom - split_top, skin.body_middle);
    kfui_fill(
        renderer, view, x + 4, y + 4 + split_bottom, width - 8,
        body_height - split_bottom, skin.body_bottom);
    /* Restamp the ring corners so they read compact rather than as square
     * jewels (spec 10.1: corners do not resemble ornate jewelry). */
    kfui_fill(renderer, view, x + 1, y + 1, 1, 1, skin.outer);
    kfui_fill(renderer, view, x + width - 2, y + 1, 1, 1, skin.outer);
    kfui_fill(renderer, view, x + 1, y + height - 2, 1, 1, skin.outer);
    kfui_fill(
        renderer, view, x + width - 2, y + height - 2, 1, 1, skin.outer);
    kfui_fill(renderer, view, x + 3, y + 3, 1, 1, skin.border);
    kfui_fill(renderer, view, x + width - 4, y + 3, 1, 1, skin.border);
    kfui_fill(renderer, view, x + 3, y + height - 4, 1, 1, skin.border);
    kfui_fill(
        renderer, view, x + width - 4, y + height - 4, 1, 1, skin.border);
}

/* Spec 10.1 selected-row fill. Alpha 1.0: spec 5.4 reserves fractional
 * alpha for fades, weather, shadows, overlays, and accessibility dimming.
 * Takes float coordinates so the existing call sites stay mechanical; the
 * helper itself snaps them onto the integer logical grid. */
static void draw_kfui_select_row(ki_td_soft_renderer *renderer,
                                 const ki_td_view *view,
                                 const game_state *game,
                                 float x, float y,
                                 float width, float height)
{
    kfui_skin skin = kfui_window_skin(game);
    int ix = kfui_snap(x);
    int iy = kfui_snap(y);
    int iw = kfui_snap(width);
    int ih = kfui_snap(height);
    if (iw < 4 || ih < 3) return;
    kfui_fill(renderer, view, ix, iy, iw, ih, skin.select_fill);
    kfui_fill(renderer, view, ix, iy, iw, 1, skin.select_edge);
    kfui_fill(renderer, view, ix, iy + ih - 1, iw, 1, skin.divider_dark);
}

/* Spec 10.1 divider: a dark rule with a single pale lift beneath it. */
static void draw_kfui_divider(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              const game_state *game,
                              int x, int y, int width)
{
    kfui_skin skin = kfui_window_skin(game);
    if (width < 4) return;
    kfui_fill(renderer, view, x, y, width, 1, skin.divider_dark);
    kfui_fill(renderer, view, x, y + 1, width, 1, skin.divider_light);
}

/* Spec 10.1 small tab. Compact corners, never an ornate frame. */
static void draw_kfui_tab(ki_td_soft_renderer *renderer,
                          const ki_td_view *view,
                          const game_state *game,
                          int x, int y, int width, int height, bool active)
{
    kfui_skin skin = kfui_window_skin(game);
    if (width < 6 || height < 5) return;
    kfui_fill(renderer, view, x, y, width, height, skin.outer);
    kfui_fill(
        renderer, view, x + 1, y + 1, width - 2, height - 1,
        active ? skin.tab_active : skin.tab_face);
    kfui_fill(
        renderer, view, x + 1, y + 1, width - 2, 1,
        active ? skin.inner : skin.border);
    kfui_fill(renderer, view, x + 1, y + 1, 1, 1, skin.outer);
    kfui_fill(renderer, view, x + width - 2, y + 1, 1, 1, skin.outer);
}

/* Spec 10.1 scrollbar. Draws nothing when the list already fits. */
static void draw_kfui_scrollbar(ki_td_soft_renderer *renderer,
                                const ki_td_view *view,
                                const game_state *game,
                                int x, int y, int height,
                                int total, int visible, int first)
{
    kfui_skin skin = kfui_window_skin(game);
    int track = height - 2;
    int thumb;
    int offset;
    if (height < 8 || visible < 1 || total <= visible) return;
    if (first < 0) first = 0;
    if (first > total - visible) first = total - visible;
    thumb = track * visible / total;
    if (thumb < 4) thumb = 4;
    if (thumb > track) thumb = track;
    offset = (track - thumb) * first / (total - visible);
    kfui_fill(renderer, view, x, y, 4, height, skin.outer);
    kfui_fill(renderer, view, x + 1, y + 1, 2, track, skin.track);
    kfui_fill(renderer, view, x + 1, y + 1 + offset, 2, thumb, skin.thumb);
}

/* Spec 10.1 disabled pattern: a 2x2 checker at alpha 1.0, drawn under the
 * label so the row reads unavailable without becoming unreadable. */
static void draw_kfui_disabled_fill(ki_td_soft_renderer *renderer,
                                    const ki_td_view *view,
                                    const game_state *game,
                                    int x, int y, int width, int height)
{
    kfui_skin skin = kfui_window_skin(game);
    int row;
    int column;
    if (width < 2 || height < 2) return;
    for (row = 0; row < height; row += 2) {
        int cell_height = height - row < 2 ? height - row : 2;
        for (column = ((row / 2) & 1) * 2; column < width; column += 4) {
            int cell_width = width - column < 2 ? width - column : 2;
            kfui_fill(
                renderer, view, x + column, y + row,
                cell_width, cell_height, skin.disabled);
        }
    }
}

static bool draw_native_atlas_cell(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, game_graphics_atlas atlas,
    int column, int row, float x, float y,
    int width, int height, float alpha)
{
    ki_td_rgba8 image;
    if (width <= 0 || height <= 0 ||
        !game_graphics_cell(graphics, atlas, column, row, &image))
        return false;
    if (image.width == width && image.height == height)
        ki_td_soft_rgba(renderer, view, x, y, &image, alpha);
    else
        ki_td_soft_rgba_resized(
            renderer, view, x, y, &image, width, height, alpha);
    return true;
}

static bool draw_environment_tile(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, int column, int row,
    float x, float y, float alpha)
{
    ki_td_rgba8 image;
    if (!game_graphics_cell(
            graphics, GAME_ATLAS_ENVIRONMENT,
            column, row, &image) ||
        image.width != (int)TILE_W ||
        image.height != (int)TILE_H)
        return false;
    ki_td_soft_rgba(renderer, view, x, y, &image, alpha);
    return true;
}

static bool draw_image_fitted(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const ki_td_rgba8 *image, float x, float y,
    int width, int height, bool mirrored, float alpha)
{
    int destination_y;
    if (!renderer || !view || !ki_td_rgba8_is_valid(image) ||
        width <= 0 || height <= 0 || alpha <= 0.0f)
        return false;
    if (!mirrored) {
        ki_td_soft_rgba_resized(
            renderer, view, x, y, image, width, height, alpha);
        return true;
    }
    for (destination_y = 0; destination_y < height;
         ++destination_y) {
        int destination_x;
        int source_y = destination_y * image->height / height;
        for (destination_x = 0; destination_x < width;
             ++destination_x) {
            int source_x =
                image->width - 1 - destination_x * image->width / width;
            const uint8_t *pixel =
                image->pixels + (size_t)source_y * image->stride +
                (size_t)source_x * 4u;
            float pixel_alpha =
                alpha * (float)pixel[3] / 255.0f;
            uint32_t color;
            if (pixel_alpha <= 0.01f) continue;
            color =
                (uint32_t)pixel[0] << 16u |
                (uint32_t)pixel[1] << 8u |
                (uint32_t)pixel[2];
            ki_td_soft_fill_rect(
                renderer, view,
                x + (float)destination_x,
                y + (float)destination_y,
                1.0f, 1.0f, color, pixel_alpha);
        }
    }
    return true;
}

/*
 * PRESENTATION.md: painted plates sample the source once per
 * FRAMEBUFFER pixel across a logical rect, so a 1280-wide plate keeps its
 * full detail at any window scale -- the kilix-land backdrop rule. This SDK
 * checkout predates ki_td_soft_rgba_backdrop, so the mapping uses the
 * public view API and writes the opaque rows directly.
 */
static void draw_painted_plate(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const ki_td_rgba8 *image,
                               float logical_x0, float logical_y0,
                               float logical_x1, float logical_y1)
{
    sr_canvas *canvas;
    int sx0;
    int sy0;
    int sx1;
    int sy1;
    int cx0;
    int cy0;
    int cx1;
    int cy1;
    int x;
    int y;
    if (!renderer || !ki_td_rgba8_is_valid(image)) return;
    canvas = ki_td_soft_canvas(renderer);
    if (!canvas || !canvas->px) return;
    sx0 = ki_td_screen_x(view, logical_x0);
    sy0 = ki_td_screen_y(view, logical_y0);
    sx1 = ki_td_screen_x(view, logical_x1);
    sy1 = ki_td_screen_y(view, logical_y1);
    if (sx1 <= sx0 || sy1 <= sy0) return;
    cx0 = sx0 < canvas->clip_x0 ? canvas->clip_x0 : sx0;
    cy0 = sy0 < canvas->clip_y0 ? canvas->clip_y0 : sy0;
    cx1 = sx1 > canvas->clip_x1 ? canvas->clip_x1 : sx1;
    cy1 = sy1 > canvas->clip_y1 ? canvas->clip_y1 : sy1;
    for (y = cy0; y < cy1; ++y) {
        int v = (int)((int64_t)(y - sy0) * image->height / (sy1 - sy0));
        const uint8_t *source_row =
            image->pixels + (size_t)v * image->stride;
        uint32_t *destination = canvas->px + (size_t)y * (size_t)canvas->w;
        for (x = cx0; x < cx1; ++x) {
            int u = (int)((int64_t)(x - sx0) * image->width / (sx1 - sx0));
            const uint8_t *sample = source_row + (size_t)u * 4u;
            uint32_t color = UINT32_C(0xff000000) |
                             (uint32_t)sample[0] << 16u |
                             (uint32_t)sample[1] << 8u |
                             (uint32_t)sample[2];
            if (sample[3] == 255) destination[x] = color;
            else if (sample[3]) sr_blend(canvas, x, y, color, sample[3] / 255.0f);
        }
    }
}

/*
 * PRESENTATION.md battle materialize-in: the reference battle
 * transition is a pulsing MOSAIC, not a swirl -- two short ramps and one
 * long one over 32 frames, applied to the background layers while sprites
 * stay crisp. Ridden on the first 32 encounter_intro_ticks and played
 * big-to-small so the battlefield resolves clean; each block replicates its
 * top-left pixel exactly like the hardware register.
 */
#define BATTLE_MOSAIC_TICKS 32
static int battle_mosaic_block(int elapsed)
{
    if (elapsed < 0 || elapsed >= BATTLE_MOSAIC_TICKS) return 1;
    if (elapsed < 16) return 16 - elapsed;
    if (elapsed < 24) return 8 - (elapsed - 16);
    return 8 - (elapsed - 24);
}

static void mosaic_battlefield(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               float logical_width, float logical_height,
                               int logical_block)
{
    sr_canvas *canvas;
    int x0;
    int y0;
    int x1;
    int y1;
    int block;
    int x;
    int y;
    if (!renderer || logical_block <= 1) return;
    canvas = ki_td_soft_canvas(renderer);
    if (!canvas || !canvas->px) return;
    x0 = ki_td_screen_x(view, 0.0f);
    y0 = ki_td_screen_y(view, 0.0f);
    x1 = ki_td_screen_x(view, logical_width);
    y1 = ki_td_screen_y(view, logical_height);
    block = ki_td_screen_x(view, (float)logical_block) - x0;
    if (block <= 1) return;
    if (x0 < canvas->clip_x0) x0 = canvas->clip_x0;
    if (y0 < canvas->clip_y0) y0 = canvas->clip_y0;
    if (x1 > canvas->clip_x1) x1 = canvas->clip_x1;
    if (y1 > canvas->clip_y1) y1 = canvas->clip_y1;
    for (y = y0; y < y1; y += block) {
        int span_y = y + block > y1 ? y1 - y : block;
        int row;
        for (x = x0; x < x1; x += block) {
            uint32_t sample = canvas->px[(size_t)y * (size_t)canvas->w + (size_t)x];
            int span_x = x + block > x1 ? x1 - x : block;
            for (row = 0; row < span_y; ++row) {
                uint32_t *line =
                    canvas->px + (size_t)(y + row) * (size_t)canvas->w + x;
                int column;
                for (column = 0; column < span_x; ++column)
                    line[column] = sample;
            }
        }
    }
}

/* Sample the actor at framebuffer resolution. Each screen pixel averages
 * its source footprint in premultiplied alpha, including at small menu sizes. */
static bool draw_painted_actor(ki_td_soft_renderer *renderer, const ki_td_view *view,
                              const ki_td_rgba8 *image, float x, float y,
                              int size, bool mirrored, float opacity)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    int left = ki_td_screen_x(view, x), top = ki_td_screen_y(view, y);
    int width = ki_td_screen_x(view, x + (float)size) - left;
    int height = ki_td_screen_y(view, y + (float)size) - top;
    if (!canvas || width < 1 || height < 1) return false;
    for (int py = top < canvas->clip_y0 ? canvas->clip_y0 : top;
         py < top + height && py < canvas->clip_y1; ++py) {
        int sy = (py - top) * image->height / height;
        int end_y = (py + 1 - top) * image->height / height;
        if (end_y <= sy) end_y = sy + 1;
        for (int px = left < canvas->clip_x0 ? canvas->clip_x0 : left;
             px < left + width && px < canvas->clip_x1; ++px) {
            int dx = mirrored ? left + width - 1 - px : px - left;
            int sx = dx * image->width / width;
            int end_x = (dx + 1) * image->width / width;
            unsigned r = 0, g = 0, b = 0, a = 0;
            if (end_x <= sx) end_x = sx + 1;
            for (int v = sy; v < end_y; ++v) {
                const uint8_t *p = image->pixels + (size_t)v * image->stride + sx * 4;
                for (int u = sx; u < end_x; ++u, p += 4) {
                    a += p[3];
                    r += p[0] * p[3];
                    g += p[1] * p[3];
                    b += p[2] * p[3];
                }
            }
            if (a) {
                float samples = (float)((end_x - sx) * (end_y - sy));
                sr_blend(canvas, px, py, (r / a << 16) | (g / a << 8) | b / a,
                         opacity * (float)a / (255.0f * samples));
            }
        }
    }
    return true;
}

/* The complete cast and NPC bank uses authored 92x92 painted cells.
 * Field actors draw at 24 logical pixels on the unchanged 16px tile lattice;
 * cinematic stages choose their own size and share the same foot anchor. */
#define PAINTED_FIELD_DRAW_SIZE 24
static bool draw_painted_character_at_size(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, int pose, int row,
    float foot_x, float foot_y, int size, bool mirrored, float alpha)
{
    ki_td_rgba8 image;
    float x;
    float y;
    if (!game_graphics_cell(graphics, GAME_ATLAS_PAINTED_CHARACTERS,
                            pose, row, &image) ||
        image.width != GAME_PAINTED_FIELD_CELL_SIZE ||
        image.height != GAME_PAINTED_FIELD_CELL_SIZE)
        return false;
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y,
        7.0f * (float)size / 24.0f, 2.2f * (float)size / 24.0f,
        UINT32_C(0x02040a), 0.52f * alpha);
    x = foot_x - (float)size * 0.5f;
    y = foot_y + 1.0f - (float)size *
        ((float)GAME_PAINTED_FIELD_FOOT_ANCHOR_Y /
         (float)GAME_PAINTED_FIELD_CELL_SIZE);
    return draw_painted_actor(renderer, view, &image, x, y, size, mirrored, alpha);
}

static bool draw_painted_character_foot(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, int pose, int row,
    float foot_x, float foot_y, bool mirrored, float alpha)
{
    return draw_painted_character_at_size(renderer, view, graphics, pose, row,
        foot_x, foot_y, PAINTED_FIELD_DRAW_SIZE, mirrored, alpha);
}

/* Field pose columns, in painted-characters.png column_labels order. Every
 * field draw names its pose so no call site re-derives the sheet layout. */
typedef enum field_pose {
    FIELD_POSE_IDLE_DOWN = 0,
    FIELD_POSE_IDLE_LEFT = 1,
    FIELD_POSE_IDLE_RIGHT = 2,
    FIELD_POSE_IDLE_UP = 3,
    FIELD_POSE_WALK_DOWN_A = 4,
    FIELD_POSE_WALK_DOWN_B = 5,
    FIELD_POSE_WALK_DOWN_C = 6,
    FIELD_POSE_WALK_LEFT_A = 7,
    FIELD_POSE_WALK_LEFT_B = 8,
    FIELD_POSE_WALK_LEFT_C = 9,
    FIELD_POSE_WALK_RIGHT_A = 10,
    FIELD_POSE_WALK_RIGHT_B = 11,
    FIELD_POSE_WALK_RIGHT_C = 12,
    FIELD_POSE_WALK_UP_A = 13,
    FIELD_POSE_WALK_UP_B = 14,
    FIELD_POSE_WALK_UP_C = 15,
    FIELD_POSE_TURN_ATTENTION = 16,
    FIELD_POSE_TALK_GESTURE = 17,
    FIELD_POSE_SURPRISE = 18,
    FIELD_POSE_KNEEL_HURT = 19,
    FIELD_POSE_CELEBRATE = 20,
    FIELD_POSE_SIGNATURE_WORK = 21,
    FIELD_POSE_SIT_REST = 22,
    FIELD_POSE_CARRY_HAUL = 23
} field_pose;

/* Spec 9.4 battle pose columns, in party-battle.png column_labels order. */
typedef enum battle_pose {
    BATTLE_POSE_IDLE_A = 0,
    BATTLE_POSE_IDLE_B_READY = 1,
    BATTLE_POSE_STEP_LUNGE = 2,
    BATTLE_POSE_ATTACK_CONTACT = 3,
    BATTLE_POSE_CAST_ANTICIPATION = 4,
    BATTLE_POSE_CAST_RELEASE = 5,
    BATTLE_POSE_HIT_RECOIL = 6,
    BATTLE_POSE_CRITICAL_LOW_HP = 7,
    BATTLE_POSE_DEFEND_BRACE = 8,
    BATTLE_POSE_KO = 9,
    BATTLE_POSE_VICTORY = 10,
    BATTLE_POSE_SIGNATURE_COMMAND = 11
} battle_pose;

/* Spec 8.6: a three-frame walk is played A-B-C-B across the four phases of
 * the twelve-tick step, so every direction gets a real cycle. */
#define FIELD_WALK_PHASE_TICKS 3u
#define FIELD_WALK_PHASE_COUNT 4u
/* game.c seeds standard_attack_ticks at its maximum and counts down, so the
 * larger values are the earlier frames: the opening third is the lunge. */
#define BATTLE_ATTACK_LUNGE_TICKS 8
/* Mirrors FANTASY_STANDARD_ATTACK_TICKS in game.c for the bounce window. */
#define BATTLE_STANDARD_ATTACK_TICKS 12
/* Spec 9.4: below a quarter HP the battler holds the critical stance. */
#define BATTLE_CRITICAL_HP_DIVISOR 4
/* Spec 9.4 idle breathing: A and B alternate on a slow tick. */
#define BATTLE_IDLE_ALTERNATE_TICKS UINT32_C(24)
/* The active-battler cursor clears the head of the drawn battle cell without
 * reaching the feet of the battler standing behind it. */
#define BATTLE_CURSOR_HEAD_GAP 10
/* Four painted actors recede diagonally. The band reserves a complete
 * back-row offset as well as all four silhouettes; assigning every actor
 * the same X coordinate hid their faces and signature props. Coordinates
 * are authored on the 480x180 battlefield and fit the access canvas together.
 */
#define PARTY_BAND_WIDTH 214.0f
#define PARTY_BAND_INSET_RIGHT 4.0f
#define PARTY_FRONT_INSET 160.0f
#define PARTY_DIAGONAL_STEP 34.0f
/* A smaller rank offset leaves faces visible when adjacent members occupy
 * different combat rows. Rank still changes position without collapsing the
 * diagonal into pairs of nearly coincident sprites. */
#define PARTY_ROW_DELTA 8.0f
#define PARTY_LUNGE_X 8.0f
#define PARTY_REAR_GROUND_Y 134
#define PARTY_DEPTH_STEP 14
#define PARTY_SIDE_DEPTH_STEP 12
#define ENEMY_BAND_LEFT 14.0f
#define ENEMY_STAGE_BASE 80.0f
#define ENEMY_ROW_DELTA 18.0f
#define ENEMY_STAGE_STEP 68.0f
#define ENEMY_DEPTH_STEP 14.0f
#define ENEMY_ATTACK_NUDGE 9.0f
/* 384/480: the accessibility canvas is 0.8x of the base one. */
#define BATTLE_WIDE_STAGE_SCALE 0.8f
/* Spec 9.7: four short base commands at the root of the command window. */
#define BATTLE_ROOT_COMMAND_ROWS 4

static field_pose field_walk_pose(game_player_facing facing, int phase)
{
    static const int cycle[FIELD_WALK_PHASE_COUNT] = {0, 1, 2, 1};
    int step = cycle[(unsigned int)phase % FIELD_WALK_PHASE_COUNT];
    switch (facing) {
    case GAME_PLAYER_UP: return (field_pose)(FIELD_POSE_WALK_UP_A + step);
    case GAME_PLAYER_LEFT: return (field_pose)(FIELD_POSE_WALK_LEFT_A + step);
    case GAME_PLAYER_RIGHT:
        return (field_pose)(FIELD_POSE_WALK_RIGHT_A + step);
    case GAME_PLAYER_DOWN:
    default: return (field_pose)(FIELD_POSE_WALK_DOWN_A + step);
    }
}

static field_pose field_idle_pose(game_player_facing facing)
{
    switch (facing) {
    case GAME_PLAYER_UP: return FIELD_POSE_IDLE_UP;
    case GAME_PLAYER_LEFT: return FIELD_POSE_IDLE_LEFT;
    case GAME_PLAYER_RIGHT: return FIELD_POSE_IDLE_RIGHT;
    case GAME_PLAYER_DOWN:
    default: return FIELD_POSE_IDLE_DOWN;
    }
}

/* Spec 8.6: a scripted actor pose (game.c validates 0..15) addresses the
 * field sheet by name instead of indexing raw columns. */
static field_pose event_actor_pose(int pose)
{
    static const field_pose poses[16] = {
        FIELD_POSE_IDLE_DOWN,
        FIELD_POSE_WALK_DOWN_A,
        FIELD_POSE_WALK_DOWN_B,
        FIELD_POSE_WALK_DOWN_C,
        FIELD_POSE_IDLE_UP,
        FIELD_POSE_IDLE_LEFT,
        FIELD_POSE_IDLE_RIGHT,
        FIELD_POSE_TURN_ATTENTION,
        FIELD_POSE_TALK_GESTURE,
        FIELD_POSE_SURPRISE,
        FIELD_POSE_KNEEL_HURT,
        FIELD_POSE_CELEBRATE,
        FIELD_POSE_SIGNATURE_WORK,
        FIELD_POSE_SIT_REST,
        FIELD_POSE_CARRY_HAUL,
        FIELD_POSE_IDLE_DOWN
    };
    if (pose < 0 ||
        pose >= (int)(sizeof poses / sizeof poses[0]))
        return FIELD_POSE_IDLE_DOWN;
    return poses[pose];
}

/* Spec 8.6: the non-locomotion reads are requested from live state rather
 * than hard-coded to one roster member, so any party leader can play them.
 * Returns -1 when the leader is simply standing or walking. */
static int field_pose_request(const game_state *game, int party_index)
{
    if (!game || party_index < 0 || party_index >= FANTASY_PARTY_COUNT)
        return -1;
    if (game->party[party_index].hp <= 0) return FIELD_POSE_KNEEL_HURT;
    if (game->standard_attack_ticks > 0 &&
        game->standard_attack_actor == party_index)
        return FIELD_POSE_SIGNATURE_WORK;
    if (game->mode == GAME_MODE_DIALOGUE) {
        /*
         * Spec 10.5 sprite acting. game_dialogue_expression had zero
         * callers, so every line of every conversation played the same
         * gesture. The expression only belongs to the drawn actor when the
         * drawn actor is the one speaking; otherwise the leader listens.
         */
        static const field_pose speaking[GAME_PORTRAIT_EXPRESSION_COUNT] = {
            FIELD_POSE_TALK_GESTURE,
            FIELD_POSE_TURN_ATTENTION,
            FIELD_POSE_SURPRISE,
            FIELD_POSE_CELEBRATE
        };
        int roster = game_dialogue_speaker_roster(game);
        int expression;
        if (roster < 0 ||
            game->party[party_index].roster_id != roster)
            return FIELD_POSE_TURN_ATTENTION;
        expression = game_dialogue_expression(game);
        if (expression < 0 ||
            expression >= GAME_PORTRAIT_EXPRESSION_COUNT)
            expression = 0;
        return (int)speaking[expression];
    }
    if (game->mode == GAME_MODE_CHOICE) return FIELD_POSE_TURN_ATTENTION;
    return -1;
}

static void player_motion_pose(const game_state *game,
                               int party_index,
                               int *pose_out, int *row_out)
{
    bool moving = game->walk_ticks > 0u;
    int phase =
        (int)((game->walk_phase / FIELD_WALK_PHASE_TICKS) %
              FIELD_WALK_PHASE_COUNT);
    int requested = field_pose_request(game, party_index);
    field_pose pose;
    if (requested >= 0)
        pose = (field_pose)requested;
    else if (moving)
        pose = field_walk_pose(game->player_facing, phase);
    else
        pose = field_idle_pose(game->player_facing);
    if (pose_out) *pose_out = (int)pose;
    if (row_out) *row_out = game_active_sprite(game, party_index);
}

/*
 * A roster thumbnail. The menu and formation lists show a battler at a size
 * the list row owns, not at whatever size the atlas cell happens to be, so
 * those screens survive the atlas growing from the abandoned 24x32 import to
 * the authored 92x92 painted cell without their rows changing height.
 */
static bool draw_battle_pose_boxed(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, int column, int row,
    float x, float y, int box, float alpha)
{
    ki_td_rgba8 image;
    if (box < 4) return false;
    if (game_graphics_cell(
            graphics, GAME_ATLAS_PAINTED_BATTLE, column, row, &image) &&
        image.width == GAME_PAINTED_BATTLE_CELL_SIZE &&
        image.height == GAME_PAINTED_BATTLE_CELL_SIZE) {
        return draw_painted_actor(renderer, view, &image, x, y, box, false, alpha);
    }
    return false;
}

/*
 * PRESENTATION.md: the damage-numeral bounce is the reference
 * curve exactly -- a 16px arc then an 8px rebound over 41 frames -- sampled
 * across whatever display window the action grants, so short windows play
 * the same shape faster. Positive values lift the numeral.
 */
static const int BATTLE_DAMAGE_BOUNCE[41] = {
    3, 6, 8, 10, 11, 13, 14, 15, 15, 16, 16, 16, 16, 16, 15, 15, 14,
    13, 11, 10, 8, 6, 3, 0, 3, 4, 5, 6, 7, 7, 8, 8, 7, 7, 6, 5, 4,
    3, 0, 0, 0
};

static float battle_damage_lift(const game_state *game, int ticks_left,
                                int ticks_total)
{
    int elapsed;
    int frame;
    if (game->accessibility_mode == GAME_ACCESSIBILITY_REDUCED_MOTION)
        return 8.0f;
    if (ticks_total <= 0) return 0.0f;
    elapsed = ticks_total - ticks_left;
    if (elapsed < 0) elapsed = 0;
    frame = elapsed * 41 / ticks_total;
    if (frame > 40) frame = 40;
    return (float)BATTLE_DAMAGE_BOUNCE[frame];
}

/* Spec 9.4: the battle sheet shares the field foot line, so a battler is
 * placed by its feet and the cell hangs off the sheet's own anchor. */
static bool draw_battle_pose_foot(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, int column, int row,
    float foot_x, float foot_y, int size, bool mirrored, float alpha)
{
    /* PRESENTATION.md: painted 92x92 battlers draw at the
     * staging the canvas was already sized for. The sheets are AUTHORED
     * facing left (toward the enemy side), so the "mirrored/faces-left"
     * flag draws them as-is and the unflagged case mirrors them. */
    ki_td_rgba8 painted;
    if (game_graphics_cell(graphics, GAME_ATLAS_PAINTED_BATTLE,
                           column, row, &painted) &&
        painted.width == GAME_PAINTED_BATTLE_CELL_SIZE &&
        painted.height == GAME_PAINTED_BATTLE_CELL_SIZE) {
        float painted_x = foot_x - (float)(size / 2);
        float painted_y = foot_y - (float)(size - 1);
        return draw_painted_actor(renderer, view, &painted, painted_x, painted_y,
                                  size, !mirrored, alpha);
    }
    return false;
}

/* Spec 6.3: the ATB gauge lives inside the blue Battle-UI window, so its
 * frame takes the skin structure colour rather than GAME_PROFILE.wall. */
static void draw_thin_bar(ki_td_soft_renderer *renderer,
                          const ki_td_view *view,
                          const game_state *game, float x, float y,
                          float width, int value, int maximum,
                          uint32_t color)
{
    kfui_skin skin = kfui_window_skin(game);
    float fill = maximum > 0 ?
        width * (float)value / (float)maximum : 0.0f;
    if (fill < 0.0f) fill = 0.0f;
    if (fill > width) fill = width;
    ki_td_soft_fill_rect(renderer, view, x, y, width, 3.0f,
                         skin.gauge_frame, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                         width - 2.0f, 1.0f,
                         skin.gauge_well, 1.0f);
    if (fill > 2.0f)
        ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                             fill - 2.0f, 1.0f, color, 1.0f);
}

/*
 * Spec 8.4 field composition. Ground and decals draw first; every structure,
 * prop, actor and authored overhead tile then shares one ground-contact-Y
 * queue, followed only by weather and fade. This lets scenery occlude an actor
 * behind it and yield to one whose feet stand in front.
 */
#define FIELD_ACTOR_CAPACITY 512
/*
 * Spec 5.4: terrain is opaque, and the only fractional alpha the field spends
 * on accessibility is one whole-screen dim laid over the finished terrain.
 * 0.48 black reproduces the value of the retired 0.52 per-tile alpha without
 * washing every tile through the flat colour underneath it.
 */
#define FIELD_ACCESSIBILITY_DIM 0.48f
/*
 * Spec 8.1/8.3: a 16x14 view over a 20x12 board guarantees padding is on
 * screen (the camera row clamps to [-4, 2]), so the ring outside the board is
 * the kit's fully enclosed structure piece -- an out-of-bounds mass -- rather
 * than the border cell smeared outwards.
 */
#define FIELD_OUT_OF_BOUNDS_TILE (GAME_ENVIRONMENT_STRUCTURE_START + 15)
/* Spec 8.1: the location transient is allowed 45-90 frames after entry. */
#define FIELD_LOCATION_TOAST_FRAMES UINT32_C(90)
/*
 * Spec 10.5: "Dialogue never competes with a permanent footer, objective
 * panel, or control legend." set_message writes instructional text on nearly
 * every field action, and the field panel that printed it had no tick gate
 * at all, so it parked in y=186..219 -- the dialogue window's own band --
 * for the rest of the session. Gate it like the location transient.
 */
#define FIELD_MESSAGE_TOAST_FRAMES UINT32_C(150)

typedef enum field_actor_kind {
    FIELD_ACTOR_STRUCTURE = 0,
    FIELD_ACTOR_PROP = 1,
    FIELD_ACTOR_NPC = 2,
    FIELD_ACTOR_EVENT = 3,
    FIELD_ACTOR_VEHICLE = 4,
    FIELD_ACTOR_PLAYER = 5,
    FIELD_ACTOR_OVERHEAD = 6
} field_actor_kind;

/*
 * foot_x/foot_y are logical pixels; index is the board cell for tile-derived
 * entries and the array slot for everything else. The four fields form a
 * TOTAL, value-based order: no comparison can fall through to collection
 * order, addresses or iteration order, so the drawn list is a pure function of
 * game state and repeated captures stay byte identical (spec 5.3).
 */
typedef struct field_actor {
    int foot_y;
    int foot_x;
    int kind;
    int index;
} field_actor;

static bool field_actor_before(const field_actor *a, const field_actor *b)
{
    if (a->foot_y != b->foot_y) return a->foot_y < b->foot_y;
    if (a->foot_x != b->foot_x) return a->foot_x < b->foot_x;
    if (a->kind != b->kind) return a->kind < b->kind;
    return a->index < b->index;
}

static void field_sort_actors(field_actor *actors, int count)
{
    int index;
    for (index = 1; index < count; ++index) {
        field_actor key = actors[index];
        int slot = index - 1;
        while (slot >= 0 && field_actor_before(&key, &actors[slot])) {
            actors[slot + 1] = actors[slot];
            --slot;
        }
        actors[slot + 1] = key;
    }
}

static void field_push_actor(field_actor *actors, int *count, int kind,
                             int index, float foot_x, float foot_y)
{
    if (!actors || !count || *count >= FIELD_ACTOR_CAPACITY) return;
    actors[*count].foot_y = (int)foot_y;
    actors[*count].foot_x = (int)foot_x;
    actors[*count].kind = kind;
    actors[*count].index = index;
    ++*count;
}

/* Rounds toward negative infinity without pulling in math.h. */
static int field_floor(double value)
{
    int truncated = (int)value;
    return (double)truncated > value ? truncated - 1 : truncated;
}

/*
 * Spec 5.1/5.3/8.1: the field draws exactly the cells the fitted logical
 * canvas can show, padding ring included. draw_world used to walk the whole
 * board plus its ring regardless of the camera, which on a 640x480 window put
 * real terrain outside the 256x224 canvas -- the "wide-screen displays must
 * not reveal extra map area" failure. ki_td_view_visible_cells clamps to the
 * board and so cannot describe the ring; this is the same inverse transform
 * with the clamp replaced by the padding bound.
 */
static void field_view_cells(const ki_td_view *view,
                             int *first_column, int *last_column,
                             int *first_row, int *last_row)
{
    double scale = view && view->scale > 0.0f ? (double)view->scale : 1.0;
    double left = view ? -(double)view->offset_x / scale : 0.0;
    double top = view ? -(double)view->offset_y / scale : 0.0;
    double width = view ? (double)view->logical_width : (double)TILE_W;
    double height = view ? (double)view->logical_height : (double)TILE_H;
    int column_low = field_floor((left - (double)MAP_X) / (double)TILE_W);
    int row_low = field_floor((top - (double)MAP_Y) / (double)TILE_H);
    int column_high =
        field_floor(
            (left + width - 1.0 - (double)MAP_X) / (double)TILE_W) + 1;
    int row_high =
        field_floor(
            (top + height - 1.0 - (double)MAP_Y) / (double)TILE_H) + 1;
    if (column_low < -FIELD_PAD_X) column_low = -FIELD_PAD_X;
    if (row_low < -FIELD_PAD_Y) row_low = -FIELD_PAD_Y;
    if (column_high > GAME_WORLD_COLUMNS + FIELD_PAD_X)
        column_high = GAME_WORLD_COLUMNS + FIELD_PAD_X;
    if (row_high > GAME_WORLD_ROWS + FIELD_PAD_Y)
        row_high = GAME_WORLD_ROWS + FIELD_PAD_Y;
    if (column_high < column_low) column_high = column_low;
    if (row_high < row_low) row_high = row_low;
    *first_column = column_low;
    *last_column = column_high;
    *first_row = row_low;
    *last_row = row_high;
}

/*
 * Spec 8.3: a completed chest, sign, encounter or door falls back to quiet
 * ground. Every pass asks this one function, so the terrain, the prop layer
 * and the actor sort can never disagree about what a cell is.
 */
static char field_visual_tile(const game_state *game, int x, int y)
{
    char tile = game_zone_tile(game, x, y);
    bool completed =
        (
            game_world_event_completed(game, x, y) ||
            game_world_interaction_completed(game, x, y)
        ) &&
        (tile == '!' || tile == 'B' || tile == 'N' || tile == '+');
    return completed ? '.' : tile;
}

static bool field_is_prop_tile(char tile)
{
    return tile == 'C' || tile == '!' || tile == '>' || tile == 'S' ||
           tile == 'A' || tile == 'P' || tile == 'B';
}

static void draw_cave_fixture(ki_td_soft_renderer *renderer, const ki_td_view *view,
                              const ki_td_rgba8 *sheet, int column, int x, int y, int size)
{
    ki_td_rgba8 fixture = *sheet;
    fixture.width = fixture.height = 120;
    fixture.pixels += 832 * sheet->stride + (size_t)column * 120 * 4;
    float foot_x = MAP_X + ((float)x + 0.5f) * TILE_W;
    float foot_y = MAP_Y + (float)(y + 1) * TILE_H;
    float extent = (float)size;
    draw_painted_plate(renderer, view, &fixture,
                       foot_x - extent * 0.5f, foot_y - extent,
                       foot_x + extent * 0.5f, foot_y);
}

static int cave_prop_column(char tile)
{
    switch (tile) {
    case 'C': return 4;
    case '!': return 0;
    case '+': return 2;
    case '>': return 3;
    case 'P': return 1;
    case 'B': return 5;
    case '%': return 6;
    default: return -1;
    }
}

/* The floor fills the board. Contiguous blocking cells share a ledge,
 * including its painted end caps, so floor cracks never mark a grid. */
static void draw_cave_board(ki_td_soft_renderer *renderer, const ki_td_view *view,
                            const game_state *game, const ki_td_rgba8 *sheet)
{
    ki_td_rgba8 floor = *sheet;
    floor.height = 576;
    draw_painted_plate(renderer, view, &floor, MAP_X, MAP_Y,
                       MAP_X + GAME_WORLD_COLUMNS * TILE_W,
                       MAP_Y + GAME_WORLD_ROWS * TILE_H);
    for (int y = 0; y < GAME_WORLD_ROWS; ++y) {
        for (int x = 0; x < GAME_WORLD_COLUMNS;) {
            if (game_zone_tile(game, x, y) != '#') {
                ++x;
                continue;
            }
            int start = x++;
            while (x < GAME_WORLD_COLUMNS && x - start < 6 &&
                   game_zone_tile(game, x, y) == '#') ++x;
            if (x - start == 1) {
                draw_cave_fixture(renderer, view, sheet, 6 + (start + y) % 2, start, y, 18);
                continue;
            }
            ki_td_rgba8 ridge = *sheet;
            ridge.height = 256;
            int stratum = (start / 3 + y * 3 + game->zone) % 7;
            int source_y = stratum == 0 ? 576 : stratum < 5 ? 952 : 1208;
            ridge.pixels += (size_t)source_y * ridge.stride;
            if (x - start < 4) {
                ridge.width = (x - start) * 192;
                ridge.pixels += 4 * ((start + y) % 3) * (sheet->width - ridge.width) / 2;
            }
            draw_painted_plate(renderer, view, &ridge,
                               MAP_X + (float)start * TILE_W,
                               MAP_Y + (float)y * TILE_H - 2,
                               MAP_X + (float)x * TILE_W,
                               MAP_Y + (float)(y + 1) * TILE_H);
        }
    }
}

/*
 * Spec 5.4: the base pass is opaque. The flat tile_color wash survives only
 * where it is still the picture: with no authored field map it underlies the
 * shared variant tiles, and either way it is the last resort when the kit has
 * no cell to draw. An authored ground cell is opaque, so washing 6% olive
 * under it would only contaminate the palette.
 */
static void draw_field_base_cell(ki_td_soft_renderer *renderer,
                                 const ki_td_view *view,
                                 const game_state *game,
                                 const game_graphics *graphics,
                                 const fantasy_field_map *map,
                                 char tile, int x, int y)
{
    float px = MAP_X + (float)x * TILE_W;
    float py = MAP_Y + (float)y * TILE_H;
    uint32_t wash = tile_color(game, tile);
    if (!map)
        ki_td_soft_fill_rect(
            renderer, view, px, py, TILE_W, TILE_H, wash, 1.0f);
    if (!draw_environment_tile(
            renderer, view, graphics,
            game_environment_base_tile(game, tile, x, y),
            game_environment_kit(game), px, py, 1.0f) && map)
        ki_td_soft_fill_rect(
            renderer, view, px, py, TILE_W, TILE_H, wash, 1.0f);
}

static void draw_field_decoration_cell(ki_td_soft_renderer *renderer,
                                       const ki_td_view *view,
                                       const game_state *game,
                                       const game_graphics *graphics,
                                       char tile, int x, int y)
{
    int decoration = game_environment_decoration_tile(game, tile, x, y);
    if (decoration < 0) return;
    (void)draw_environment_tile(
        renderer, view, graphics, decoration,
        game_environment_kit(game),
        MAP_X + (float)x * TILE_W, MAP_Y + (float)y * TILE_H, 1.0f);
}

static void draw_field_out_of_bounds_cell(ki_td_soft_renderer *renderer,
                                          const ki_td_view *view,
                                          const game_state *game,
                                          const game_graphics *graphics,
                                          int x, int y)
{
    float px = MAP_X + (float)x * TILE_W;
    float py = MAP_Y + (float)y * TILE_H;
    ki_td_soft_fill_rect(
        renderer, view, px, py, TILE_W, TILE_H,
        present_color(game, UINT32_C(0x0b0f16), UINT32_C(0x000000)),
        1.0f);
    (void)draw_environment_tile(
        renderer, view, graphics, FIELD_OUT_OF_BOUNDS_TILE,
        game_environment_kit(game), px, py, 1.0f);
}

static void draw_field_prop(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const game_state *game,
                            const game_graphics *graphics,
                            char tile, int x, int y)
{
    float px = MAP_X + (float)x * TILE_W;
    float py = MAP_Y + (float)y * TILE_H;
    float lift = -4.0f;
    float opacity = 1.0f;
    int size = 24;
    int column;
    int row;
    switch (tile) {
    /* These are event markers, not font glyphs. A C is a checkpoint,
     * an exclamation mark is a cache, and A marks an airship approach. */
    case 'C': column = 4; row = 3; break;
    case '!': column = 7; row = 3; break;
    case '>': column = 5; row = 3; break;
    case 'S': column = 0; row = 3; break;
    case 'A': column = 2; row = 3; break;
    case 'P': column = 3; row = 3; break;
    case 'B': column = 1; row = 2; break;
    default: return;
    }
    if (tile == '>') {
        bool nearby = abs(game->player_x - x) + abs(game->player_y - y) <= 2;
        /* Route cues support the painted doors and paths. Reserve the larger
         * cue for the approach, keeping distant exits below actor emphasis. */
        bool contrast = game->accessibility_mode == GAME_ACCESSIBILITY_HIGH_CONTRAST;
        size = nearby || contrast ? 15 : 11;
        lift = (TILE_H - (float)size) * 0.5f;
        if (!nearby && !contrast)
            opacity = 0.80f;
    }
    (void)draw_native_atlas_cell(
        renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
        column, row, px + (TILE_W - (float)size) * 0.5f, py + lift,
        size, size, opacity);
}

static void draw_field_npc(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics,
                           int x, int y)
{
    float foot_x = MAP_X + (float)x * TILE_W + 8.0f;
    float foot_y = MAP_Y + (float)y * TILE_H + TILE_H;
    int style = game_field_actor_sprite(game, x, y);
    int pose = FIELD_POSE_IDLE_DOWN;
    if (game_dialogue_field_speaker_at(game, x, y)) {
        pose = FIELD_POSE_TALK_GESTURE;
        if (game->player_x == x)
            foot_x += 3.0f;
    }
    (void)draw_painted_character_foot(
        renderer, view, graphics, pose, style,
        foot_x, foot_y, false, 1.0f);
}

static void draw_field_vehicle(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const game_state *game,
                               const game_graphics *graphics,
                               int vehicle)
{
    float px =
        MAP_X + (float)game->vehicle_x[vehicle] * TILE_W + TILE_W * 0.5f;
    float py =
        MAP_Y + (float)game->vehicle_y[vehicle] * TILE_H + TILE_H;
    int animation_row =
        game->accessibility_mode == GAME_ACCESSIBILITY_REDUCED_MOTION ? 0 :
        (int)((game->tick / UINT32_C(18)) & UINT32_C(1));
    ki_td_soft_fill_ellipse(
        renderer, view, px, py - 1.0f, 10.0f, 1.5f,
        UINT32_C(0x05070c), 0.58f);
    if (!draw_native_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_VEHICLES,
            vehicle, animation_row, px - 24.0f, py - 37.0f,
            48, 40, 1.0f))
        ki_td_soft_fill_ellipse(
            renderer, view, px, py - 4.0f,
            vehicle == 3 ? 7.0f : 5.0f, vehicle == 2 ? 4.0f : 2.5f,
            vehicle_color(vehicle), 0.95f);
}

static void draw_field_event_actor(ki_td_soft_renderer *renderer,
                                   const ki_td_view *view,
                                   const game_state *game,
                                   const game_graphics *graphics,
                                   int slot)
{
    static const int event_actor_rows[FANTASY_EVENT_ACTOR_COUNT] = {
        12, 14, 13, 11
    };
    const fantasy_event_actor *actor = &game->event_actors[slot];
    float px = MAP_X + (float)actor->x * TILE_W + TILE_W * 0.5f;
    float py = MAP_Y + (float)actor->y * TILE_H + TILE_H;
    (void)draw_painted_character_foot(
        renderer, view, graphics, (int)event_actor_pose(actor->pose),
        event_actor_rows[slot], px, py, false, 1.0f);
}

static void draw_field_player(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              const game_state *game,
                              const game_graphics *graphics,
                              float px, float py)
{
    if (game->vehicle_mode != 0) {
        int vehicle = game->vehicle_mode - 1;
        int animation_row =
            game->accessibility_mode ==
            GAME_ACCESSIBILITY_REDUCED_MOTION ? 0 :
            (int)((game->tick / UINT32_C(10)) & UINT32_C(1));
        ki_td_soft_fill_ellipse(
            renderer, view, px, py + 7.0f, 10.0f, 1.5f,
            UINT32_C(0x05070c), 0.58f);
        if (!draw_native_atlas_cell(
                renderer, view, graphics, GAME_ATLAS_VEHICLES,
                vehicle, animation_row, px - 24.0f, py - 29.0f,
                48, 40, 1.0f))
            ki_td_soft_line(
                renderer, view, px - 7.0f, py + 6.0f,
                px + 7.0f, py + 6.0f,
                vehicle == 2 ? 3.0f : 2.0f,
                vehicle_color(vehicle), 1.0f);
        return;
    }
    {
        int pose;
        int row;
        player_motion_pose(game, game->active_member, &pose, &row);
        if (game_dialogue_field_speaker_at(
                game, game->player_x, game->player_y + 1) ||
            game_dialogue_field_speaker_at(
                game, game->player_x, game->player_y - 1))
            px -= 3.0f;
        (void)draw_painted_character_foot(
            renderer, view, graphics, pose, row,
            px, py + 8.0f, false, 1.0f);
    }
}

static bool draw_world(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, const game_state *game,
                       const game_graphics *graphics)
{
    const fantasy_field_map *map = game_field_map(game);
    field_actor actors[FIELD_ACTOR_CAPACITY];
    int actor_count = 0;
    kilix_world_grid grid;
    kilix_world_td_layout layout;
    kilix_world_td_rect player_rect;
    bool have_player_rect;
    int first_column;
    int last_column;
    int first_row;
    int last_row;
    int board_first_column;
    int board_last_column;
    int board_first_row;
    int board_last_row;
    float player_x;
    float player_y;
    int index;
    int x;
    int y;
    ki_td_rgba8 field_plate;
    /* PRESENTATION.md: a painted zone plate repaints the whole
     * authored board; the tile passes stay as the deterministic fallback.
     * Props, NPCs, actors, and markers keep drawing above the plate. */
    game_cave_layout cave = game_field_cave_layout(game);
    ki_td_rgba8 cave_materials;
    bool have_plate = cave != GAME_CAVE_PAINTED_TILES && game_graphics_painted_field(
        graphics, game->zone, (int)game->world_state, &field_plate);
    if ((cave == GAME_CAVE_PAINTED_BOARD && !have_plate) ||
        (cave != GAME_CAVE_NONE && !game_graphics_cave_materials(graphics, &cave_materials)))
        return false;
    field_view_cells(
        view, &first_column, &last_column, &first_row, &last_row);
    board_first_column = first_column < 0 ? 0 : first_column;
    board_first_row = first_row < 0 ? 0 : first_row;
    board_last_column = last_column > GAME_WORLD_COLUMNS ?
        GAME_WORLD_COLUMNS : last_column;
    board_last_row = last_row > GAME_WORLD_ROWS ?
        GAME_WORLD_ROWS : last_row;

    /* 1. ground: the out-of-bounds ring, then every walkable base cell. */
    for (y = first_row; y < last_row; ++y)
        for (x = first_column; x < last_column; ++x) {
            if (x >= 0 && x < GAME_WORLD_COLUMNS &&
                y >= 0 && y < GAME_WORLD_ROWS)
                continue;
            draw_field_out_of_bounds_cell(
                renderer, view, game, graphics, x, y);
        }
    if (cave == GAME_CAVE_PAINTED_TILES) {
        draw_cave_board(renderer, view, game, &cave_materials);
    } else if (game_uses_crossings(game)) {
        if (!have_plate || !game_draw_crossings(renderer, view, game, graphics, &field_plate))
            return false;
    } else if (have_plate) {
        draw_painted_plate(
            renderer, view, &field_plate, MAP_X, MAP_Y,
            MAP_X + (float)GAME_WORLD_COLUMNS * TILE_W,
            MAP_Y + (float)GAME_WORLD_ROWS * TILE_H);
    } else {
        for (y = board_first_row; y < board_last_row; ++y)
            for (x = board_first_column; x < board_last_column; ++x) {
                char tile = field_visual_tile(game, x, y);
                if (tile == '#') continue;
                draw_field_base_cell(
                    renderer, view, game, graphics, map, tile, x, y);
            }
        /* 2. ground decals and low props. */
        for (y = board_first_row; y < board_last_row; ++y)
            for (x = board_first_column; x < board_last_column; ++x) {
                char tile = field_visual_tile(game, x, y);
                if (tile == '#') continue;
                draw_field_decoration_cell(
                    renderer, view, game, graphics, tile, x, y);
            }
    }
    /*
     * Spec 5.4: one whole-screen accessibility dim over the finished terrain,
     * replacing the per-tile 0.52/0.62 alphas. Sorted structure cells receive
     * the same dim when they draw; actors and overhead stay at full strength.
     */
    if (game->accessibility_mode != GAME_ACCESSIBILITY_STANDARD)
        ki_td_soft_fill_rect_px(
            renderer, 0.0f, 0.0f,
            (float)ki_td_soft_width(renderer),
            (float)ki_td_soft_height(renderer),
            UINT32_C(0x000000), FIELD_ACCESSIBILITY_DIM);

    /* 3. scenery, actors and dynamic props, sorted by ground-contact Y. */
    have_player_rect =
        kilix_world_grid_init(
            &grid, GAME_WORLD_COLUMNS, GAME_WORLD_ROWS, NULL,
            NULL, NULL, NULL) == KILIX_WORLD_OK &&
        kilix_world_td_layout_init(
            &layout, MAP_X, MAP_Y, TILE_W, TILE_H) &&
        kilix_world_td_cell_rect(
            &grid, &layout,
            (kilix_world_cell){
                (int32_t)game->player_x, (int32_t)game->player_y
            },
            0.0f, &player_rect) == KILIX_WORLD_OK;
    player_x = have_player_rect ?
        player_rect.x + player_rect.width * 0.5f :
        MAP_X + (float)game->player_x * TILE_W + TILE_W * 0.5f;
    player_y = have_player_rect ?
        player_rect.y + player_rect.height * 0.5f :
        MAP_Y + (float)game->player_y * TILE_H + TILE_H * 0.5f;
    for (y = board_first_row; y < board_last_row; ++y)
        for (x = board_first_column; x < board_last_column; ++x) {
            char tile = field_visual_tile(game, x, y);
            int cell = y * GAME_WORLD_COLUMNS + x;
            float foot_x = MAP_X + (float)x * TILE_W + 8.0f;
            float foot_y = MAP_Y + (float)y * TILE_H + TILE_H;
            int overhead =
                game_environment_overhead_tile(game, tile, x, y);
            if (tile == '#') {
                /* Painted plates carry their own walls and canopies. */
                if (!have_plate && !cave)
                    field_push_actor(
                        actors, &actor_count, FIELD_ACTOR_STRUCTURE, cell,
                        foot_x, foot_y);
            } else if ((tile == 'N' || tile == 'S') &&
                       game_field_npc_present(game, x, y))
                field_push_actor(
                    actors, &actor_count, FIELD_ACTOR_NPC, cell,
                    foot_x, foot_y);
            else if (field_is_prop_tile(tile) || (cave && cave_prop_column(tile) >= 0))
                field_push_actor(
                    actors, &actor_count, FIELD_ACTOR_PROP, cell,
                    foot_x, foot_y);
            if (overhead >= 0 && !have_plate && !cave)
                field_push_actor(
                    actors, &actor_count, FIELD_ACTOR_OVERHEAD, cell,
                    foot_x, foot_y);
        }
    for (index = 0; index < FANTASY_VEHICLE_COUNT; ++index) {
        if (!game_vehicle_parked_here(game, index)) continue;
        field_push_actor(
            actors, &actor_count, FIELD_ACTOR_VEHICLE, index,
            MAP_X + (float)game->vehicle_x[index] * TILE_W + TILE_W * 0.5f,
            MAP_Y + (float)game->vehicle_y[index] * TILE_H + TILE_H);
    }
    for (index = 0; index < FANTASY_EVENT_ACTOR_COUNT; ++index) {
        const fantasy_event_actor *actor = &game->event_actors[index];
        if (actor->visible == 0) continue;
        field_push_actor(
            actors, &actor_count, FIELD_ACTOR_EVENT, index,
            MAP_X + (float)actor->x * TILE_W + TILE_W * 0.5f,
            MAP_Y + (float)actor->y * TILE_H + TILE_H);
    }
    field_push_actor(
        actors, &actor_count, FIELD_ACTOR_PLAYER, 0,
        player_x, player_y + 8.0f);
    field_sort_actors(actors, actor_count);
    for (index = 0; index < actor_count; ++index) {
        const field_actor *actor = &actors[index];
        int cell_x = actor->index % GAME_WORLD_COLUMNS;
        int cell_y = actor->index / GAME_WORLD_COLUMNS;
        switch (actor->kind) {
        case FIELD_ACTOR_STRUCTURE:
            draw_field_base_cell(
                renderer, view, game, graphics, map,
                field_visual_tile(game, cell_x, cell_y), cell_x, cell_y);
            draw_field_decoration_cell(
                renderer, view, game, graphics,
                field_visual_tile(game, cell_x, cell_y), cell_x, cell_y);
            if (game->accessibility_mode != GAME_ACCESSIBILITY_STANDARD)
                ki_td_soft_fill_rect(
                    renderer, view,
                    MAP_X + (float)cell_x * TILE_W,
                    MAP_Y + (float)cell_y * TILE_H,
                    TILE_W, TILE_H, UINT32_C(0x000000),
                    FIELD_ACCESSIBILITY_DIM);
            break;
        case FIELD_ACTOR_PROP:
            if (cave) {
                char tile = field_visual_tile(game, cell_x, cell_y);
                int column = cave_prop_column(tile);
                if (column >= 0) {
                    draw_cave_fixture(renderer, view, &cave_materials, column, cell_x, cell_y,
                                      tile == '>' ? 13 : 17);
                    break;
                }
            }
            draw_field_prop(
                renderer, view, game, graphics,
                field_visual_tile(game, cell_x, cell_y), cell_x, cell_y);
            break;
        case FIELD_ACTOR_NPC:
            draw_field_npc(
                renderer, view, game, graphics, cell_x, cell_y);
            break;
        case FIELD_ACTOR_EVENT:
            draw_field_event_actor(
                renderer, view, game, graphics, actor->index);
            break;
        case FIELD_ACTOR_VEHICLE:
            draw_field_vehicle(
                renderer, view, game, graphics, actor->index);
            break;
        case FIELD_ACTOR_OVERHEAD: {
            int overhead = game_environment_overhead_tile(
                game, field_visual_tile(game, cell_x, cell_y),
                cell_x, cell_y);
            if (overhead >= 0)
                (void)draw_environment_tile(
                    renderer, view, graphics, overhead,
                    game_environment_kit(game),
                    MAP_X + (float)cell_x * TILE_W,
                    MAP_Y + (float)cell_y * TILE_H, 1.0f);
            break;
        }
        case FIELD_ACTOR_PLAYER:
        default:
            draw_field_player(
                renderer, view, game, graphics, player_x, player_y);
            break;
        }
    }
    if (cave) return true;
    /* 4. weather and light. Spec 5.4 keeps bounded weather fractional. */
    for (y = board_first_row; y < board_last_row; ++y)
        for (x = board_first_column; x < board_last_column; ++x) {
            int weather = game_environment_weather_tile(game, x, y);
            if (weather < 0) continue;
            (void)draw_environment_tile(
                renderer, view, graphics, weather,
                game_environment_kit(game),
                MAP_X + (float)x * TILE_W,
                MAP_Y + (float)y * TILE_H, 0.82f);
        }
    return true;
}

/* The cursor outline is derived from the passed colour rather than a bare
 * literal: draw_kfui_cursor has no game_state and eighteen call sites that
 * must not change, and every one of those colours already arrives through
 * present_color, so the outline follows the accessibility mode for free. */
static uint32_t kfui_outline_color(uint32_t color)
{
    uint32_t r = (color >> 16) & 0xffu;
    uint32_t g = (color >> 8) & 0xffu;
    uint32_t b = color & 0xffu;
    r = r / 6u;
    g = g / 6u;
    b = b / 6u + 8u;
    if (b > 0xffu) b = 0xffu;
    return (r << 16) | (g << 8) | b;
}

/*
 * An 8x8 one-bit mark with the same 1px Chebyshev outline the cursor and the
 * dialogue chevron use, so every sparse interface symbol reads against both
 * the window fill and a sprite.
 */
static void draw_kfui_mask8(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const uint8_t mask[8], int x, int y, uint32_t color)
{
    uint32_t outline = kfui_outline_color(color);
    int pass;
    for (pass = 0; pass < 2; ++pass) {
        int row;
        for (row = -1; row < 9; ++row) {
            int column;
            for (column = -1; column < 9; ++column) {
                bool lit =
                    row >= 0 && row < 8 && column >= 0 && column < 8 &&
                    (mask[row] &
                     (uint8_t)(UINT8_C(0x80) >> column)) != 0u;
                bool adjacent = false;
                int dy;
                if (pass == 0) {
                    if (lit) continue;
                    for (dy = -1; dy <= 1 && !adjacent; ++dy) {
                        int dx;
                        for (dx = -1; dx <= 1; ++dx) {
                            int ry = row + dy;
                            int rx = column + dx;
                            if (ry < 0 || ry > 7 || rx < 0 || rx > 7)
                                continue;
                            if ((mask[ry] &
                                 (uint8_t)(UINT8_C(0x80) >> rx)) != 0u) {
                                adjacent = true;
                                break;
                            }
                        }
                    }
                    if (!adjacent) continue;
                } else if (!lit) {
                    continue;
                }
                kfui_fill(
                    renderer, view, x + column, y + row, 1, 1,
                    pass == 0 ? outline : color);
            }
        }
    }
}

/*
 * Spec 15.4 requires a "Cursors/prompts: keyboard and controller semantic
 * set", and prompts follow the last active device. Spec 8.1, 9.2, 10.3 and
 * 10.5 forbid a persistent control legend or footer, so the device signal is
 * not a line of text: it is one 8x8 confirm mark that travels with the
 * selection cursor and only ever appears on the focused row.
 *
 * Keyboard: a key cap with a return hook. Controller: a round face button.
 * The two silhouettes differ at every scale, so the pair stays legible in
 * high contrast and in the large-text profile.
 */
static const uint8_t KFUI_CONFIRM_MARK_KEYBOARD[8] = {
    UINT8_C(0x7e), UINT8_C(0x85), UINT8_C(0x85), UINT8_C(0xa5),
    UINT8_C(0xfd), UINT8_C(0xa1), UINT8_C(0x81), UINT8_C(0x7e)
};
static const uint8_t KFUI_CONFIRM_MARK_CONTROLLER[8] = {
    UINT8_C(0x3c), UINT8_C(0x7e), UINT8_C(0xe7), UINT8_C(0xc3),
    UINT8_C(0xc3), UINT8_C(0xe7), UINT8_C(0x7e), UINT8_C(0x3c)
};

static void draw_device_confirm_mark(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, int x, int y, uint32_t color)
{
    draw_kfui_mask8(
        renderer, view,
        game != NULL && game->prompt_device == GAME_PROMPT_CONTROLLER ?
        KFUI_CONFIRM_MARK_CONTROLLER : KFUI_CONFIRM_MARK_KEYBOARD,
        x, y, color);
}

static void draw_kfui_cursor(ki_td_soft_renderer *renderer,
                             const ki_td_view *view,
                             float x, float y, uint32_t color)
{
    uint32_t outline = kfui_outline_color(color);
    /* 1px dark outline: the Chebyshev dilation of the arrow, drawn as the
     * union of each body rect grown by one logical pixel. */
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y - 1.0f, 5.0f, 3.0f,
                         outline, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x, y, 7.0f, 4.0f,
                         outline, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x - 1.0f, y + 2.0f, 9.0f, 4.0f,
                         outline, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 4.0f, 5.0f, 3.0f,
                         outline, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 2.0f, y + 5.0f, 3.0f, 4.0f,
                         outline, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 2.0f, y, 3.0f, 1.0f,
                         color, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f, 5.0f, 2.0f,
                         color, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x, y + 3.0f, 7.0f, 2.0f,
                         color, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 2.0f, y + 5.0f, 3.0f, 1.0f,
                         color, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 3.0f, y + 6.0f, 1.0f, 2.0f,
                         color, 1.0f);
}

/* A diagonal separates faces while feet stay on the backdrop's contact
 * plane. The accessibility canvas scales the complete formation together. */
static float party_screen_y(const game_state *game, int index)
{
    int y = PARTY_REAR_GROUND_Y + index * PARTY_DEPTH_STEP;
    if (game && game->formation == FANTASY_FORMATION_SIDE)
        y = PARTY_REAR_GROUND_Y + index * PARTY_SIDE_DEPTH_STEP;
    return (float)(y * battlefield_height(game) / GAME_BATTLEFIELD_HEIGHT);
}

static bool party_faces_left(const game_state *game, int index)
{
    if (game->formation == FANTASY_FORMATION_BACK) return false;
    if (game->formation == FANTASY_FORMATION_PINCER)
        return index >= FANTASY_PARTY_COUNT / 2;
    return true;
}

/* Spec 9.3: a back attack reverses placement, and a pincer splits the two
 * halves of the party across both edges, so the staging band mirrors. */
static bool party_stages_left(const game_state *game, int index)
{
    if (game->formation == FANTASY_FORMATION_BACK) return true;
    if (game->formation == FANTASY_FORMATION_PINCER)
        return index < FANTASY_PARTY_COUNT / 2;
    return false;
}

/* Keep space for each member's back-row offset and action movement. Back
 * attacks mirror the formation; pincers put two members on each edge. */
static float party_screen_x(const game_state *game, int index)
{
    float width = (float)presentation_width(game);
    float scale = width / (float)GAME_LOGICAL_WIDTH;
    float back = game->party[index].row == 0 ? 0.0f : PARTY_ROW_DELTA;
    float diagonal = (float)index * PARTY_DIAGONAL_STEP;
    float x;
    if (game->formation == FANTASY_FORMATION_PINCER) {
        float edge = (82.0f - (float)(index % 2) * 32.0f - back) * scale;
        return party_stages_left(game, index) ? edge : width - edge;
    }
    if (game->formation == FANTASY_FORMATION_SIDE)
        diagonal = (float)index * 30.0f;
    x = width - (PARTY_FRONT_INSET - diagonal - back) * scale;
    if (game->formation == FANTASY_FORMATION_PREEMPTIVE)
        x -= 8.0f * scale;
    return party_stages_left(game, index) ? width - x : x;
}

static float party_draw_x(const game_state *game, int index)
{
    float width = (float)presentation_width(game);
    float scale = width / (float)GAME_LOGICAL_WIDTH;
    float right = width - PARTY_BAND_INSET_RIGHT * scale;
    float left = right - PARTY_BAND_WIDTH * scale;
    float half = (float)(battle_actor_size(game) / 2);
    float x = party_screen_x(game, index);
    if (game->standard_attack_ticks > 0 && game->standard_attack_actor == index)
        x += (party_faces_left(game, index) ? -PARTY_LUNGE_X : PARTY_LUNGE_X) * scale;
    if (game->enemy_attack_ticks > 0 && game->enemy_attack_damage > 0 &&
        (game->enemy_attack_target == -2 || game->enemy_attack_target == index))
        x += ((game->enemy_attack_ticks & 1) != 0 ? -2.0f : 2.0f) * scale;
    if (party_stages_left(game, index)) {
        float edge = width - right;
        right = width - left;
        left = edge;
    }
    if (x < left + half) x = left + half;
    if (x > right - half) x = right - half;
    return x;
}

static bool battle_target_cursor(const game_state *game, bool party, int index)
{
    fantasy_target_mode mode;
    if (game->active_member < 0 || game->active_member >= FANTASY_PARTY_COUNT ||
        game->party_atb[game->active_member].phase != FANTASY_ATB_SELECTING ||
        game->atb_context < FANTASY_ATB_CONTEXT_COMMAND_ROOT ||
        game->atb_context > FANTASY_ATB_CONTEXT_TARGET_SELECT)
        return false;
    mode = game_battle_target_mode(game);
    if (party) {
        if (game->atb_context == FANTASY_ATB_CONTEXT_COMMAND_ROOT)
            return index == game->active_member;
        if (mode == FANTASY_TARGET_SELF) return index == game->active_member;
        if (mode == FANTASY_TARGET_ALL_ALLIES || mode == FANTASY_TARGET_EVERYONE)
            return game->party[index].hp > 0;
        if (mode == FANTASY_TARGET_SINGLE_ALLY || mode == FANTASY_TARGET_DEAD_ALLY)
            return index == game->selected_party;
        return false;
    }
    if (game->enemies[index].hp <= 0) return false;
    if (mode == FANTASY_TARGET_ALL_ENEMIES || mode == FANTASY_TARGET_EVERYONE ||
        mode == FANTASY_TARGET_SIDE) return true;
    if (mode == FANTASY_TARGET_ROW)
        return game->selected_enemy >= 0 && game->selected_enemy < game->enemy_count &&
            game->enemies[index].row == game->enemies[game->selected_enemy].row;
    return mode == FANTASY_TARGET_SINGLE_ENEMY && index == game->selected_enemy;
}

/* Spec 9.4: the battle pose is read out of live action state, so a cast
 * anticipates and releases, a brace holds, and a struck battler recoils,
 * instead of the old hp/hit/attacking tri-state. */
static battle_pose party_battle_pose(const game_state *game, int index)
{
    const fantasy_party_member *member = &game->party[index];
    const fantasy_battle_action *action = &game->battle_action;
    bool acting =
        action->active && action->side == FANTASY_ACTOR_PARTY &&
        action->actor == index;
    bool hit =
        game->enemy_attack_ticks > 0 &&
        (game->enemy_attack_target == -2 ||
         game->enemy_attack_target == index) &&
        game->enemy_attack_damage > 0;
    int enemy;
    bool enemies_standing = false;
    if (member->hp <= 0) return BATTLE_POSE_KO;
    if (hit) return BATTLE_POSE_HIT_RECOIL;
    if (game->standard_attack_ticks > 0 &&
        game->standard_attack_actor == index)
        return game->standard_attack_ticks > BATTLE_ATTACK_LUNGE_TICKS ?
               BATTLE_POSE_STEP_LUNGE : BATTLE_POSE_ATTACK_CONTACT;
    if (acting) {
        if (action->command == FANTASY_COMMAND_UNIQUE ||
            action->command == FANTASY_COMMAND_SUMMON)
            return BATTLE_POSE_SIGNATURE_COMMAND;
        if (action->command == FANTASY_COMMAND_DEFEND)
            return BATTLE_POSE_DEFEND_BRACE;
        if (action->command == FANTASY_COMMAND_MAGIC ||
            action->command == FANTASY_COMMAND_ITEM) {
            if (action->phase == FANTASY_ACTION_PREPARING)
                return BATTLE_POSE_CAST_ANTICIPATION;
            if (action->phase == FANTASY_ACTION_EXECUTING)
                return BATTLE_POSE_CAST_RELEASE;
        }
    }
    if ((game->defend_mask & (UINT32_C(1) << (unsigned int)index)) != 0u)
        return BATTLE_POSE_DEFEND_BRACE;
    for (enemy = 0; enemy < game->enemy_count; ++enemy)
        if (game->enemies[enemy].hp > 0) enemies_standing = true;
    if (!enemies_standing && game->enemy_count > 0)
        return BATTLE_POSE_VICTORY;
    if (member->max_hp > 0 &&
        member->hp * BATTLE_CRITICAL_HP_DIVISOR <= member->max_hp)
        return BATTLE_POSE_CRITICAL_LOW_HP;
    if (game->party_atb[index].phase == FANTASY_ATB_READY ||
        game->party_atb[index].phase == FANTASY_ATB_SELECTING)
        return BATTLE_POSE_IDLE_B_READY;
    if (game->accessibility_mode == GAME_ACCESSIBILITY_REDUCED_MOTION)
        return BATTLE_POSE_IDLE_A;
    return (game->tick / BATTLE_IDLE_ALTERNATE_TICKS) % UINT32_C(2) == 0u ?
           BATTLE_POSE_IDLE_A : BATTLE_POSE_IDLE_B_READY;
}

static void draw_party_battler(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const game_state *game,
                               const game_graphics *graphics,
                               int index)
{
    const fantasy_party_member *member = &game->party[index];
    bool participating =
        game_party_member_participates(game, index);
    bool faces_left = party_faces_left(game, index);
    float x = party_draw_x(game, index);
    float y = party_screen_y(game, index);
    float screen_width = (float)presentation_width(game);
    float stage_scale = screen_width / (float)GAME_LOGICAL_WIDTH;
    int actor_size = battle_actor_size(game);
    int column = (int)party_battle_pose(game, index);
    int row = game_active_sprite(game, index);
    float alpha = member->hp > 0 && participating ? 1.0f : 0.48f;
    ki_td_soft_fill_ellipse(
        renderer, view, x, y + 2.0f,
        22.0f * stage_scale, 5.0f * stage_scale,
        UINT32_C(0x05070c), 0.58f);
    (void)draw_battle_pose_foot(
        renderer, view, graphics, column, row, x, y, actor_size,
        faces_left, alpha);
    if (battle_target_cursor(game, true, index))
        draw_kfui_cursor(
            renderer, view, x - 3.0f,
            y - (float)(actor_size - 1) -
                (float)BATTLE_CURSOR_HEAD_GAP,
            present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
}

/*
 * Spec 9.3 enemy staging. The retired formula was
 * `58 + enemies[index].row * 28`, which offered exactly two anchors across
 * the whole 8-156 band and stacked same-row enemies on the same pixel.
 * Anchors are spread by index first and then offset by rank.
 */
static float enemy_stage_base_x(const game_state *game, int index)
{
    float scale =
        uses_large_text_canvas(game) ? BATTLE_WIDE_STAGE_SCALE : 1.0f;
    float front =
        game->enemies[index].row == 0 ? ENEMY_ROW_DELTA : 0.0f;
    float spread = (float)index * ENEMY_STAGE_STEP;
    bool mirrored = game->formation == FANTASY_FORMATION_BACK;
    if (game->formation == FANTASY_FORMATION_PINCER)
        return (float)presentation_width(game) * 0.5f +
               ((float)index - (float)(game->enemy_count - 1) * 0.5f) *
               ENEMY_STAGE_STEP * scale;
    if (mirrored)
        return (float)presentation_width(game) -
               (ENEMY_STAGE_BASE + spread + front) * scale;
    if (game->formation == FANTASY_FORMATION_PREEMPTIVE)
        return (ENEMY_STAGE_BASE - 15.0f + spread + front) * scale;
    /* Side attack: the enemy line arrives across the field instead of
     * facing it, so the anchors compress and stagger. */
    if (game->formation == FANTASY_FORMATION_SIDE)
        return (ENEMY_STAGE_BASE - 5.0f + (float)index * 45.0f) * scale;
    return (ENEMY_STAGE_BASE + spread + front) * scale;
}

/* Spec 9.3: the enemy field is the left five-eighths of whatever canvas is
 * fitted, leaving the right eighth-and-a-half to the party column. */
static float enemy_band_right(const game_state *game)
{
    return (float)(presentation_width(game) * 5 / 8);
}

/*
 * The resting extents of every pose of one identity. Measuring the live
 * pose would make the clamp jitter with the idle animation, so the widest
 * and tallest pose fixes the anchor for the whole encounter.
 */
static bool enemy_stage_extent(const game_graphics *graphics,
                               const game_state *game, int index,
                               float *left, float *right, float *top)
{
    int pose;
    bool found = false;
    if (left) *left = 0.0f;
    if (right) *right = 0.0f;
    if (top) *top = 0.0f;
    if (!graphics) return false;
    for (pose = 0; pose < GAME_ENEMY_POSE_COUNT; ++pose) {
        ki_td_rgba8 sprite;
        int anchor_x;
        int anchor_y;
        if (!game_graphics_enemy_cell(
                graphics, pose, game_enemy_battle_visual(game, index),
                &sprite, &anchor_x, &anchor_y))
            continue;
        if (left && (float)anchor_x > *left) *left = (float)anchor_x;
        if (right &&
            (float)(sprite.width - 1 - anchor_x) > *right)
            *right = (float)(sprite.width - 1 - anchor_x);
        if (top && (float)anchor_y > *top) *top = (float)anchor_y;
        found = true;
    }
    if (uses_large_text_canvas(game)) {
        if (left) *left *= BATTLE_WIDE_STAGE_SCALE;
        if (right) *right *= BATTLE_WIDE_STAGE_SCALE;
        if (top) *top *= BATTLE_WIDE_STAGE_SCALE;
    }
    return found;
}

static float enemy_screen_x(const game_state *game,
                            const game_graphics *graphics,
                            int index)
{
    float x = enemy_stage_base_x(game, index);
    float scale =
        uses_large_text_canvas(game) ? BATTLE_WIDE_STAGE_SCALE : 1.0f;
    float left_bound = (ENEMY_BAND_LEFT + ENEMY_ATTACK_NUDGE) * scale;
    float right_bound = enemy_band_right(game) - ENEMY_ATTACK_NUDGE * scale;
    bool pincer = game->formation == FANTASY_FORMATION_PINCER;
    bool stages_right = game->formation == FANTASY_FORMATION_BACK;
    bool faces_right = pincer ? index % 2 != 0 : !stages_right;
    float left;
    float right;
    if (index < 0 || index >= game->enemy_count) return x;
    if (pincer) {
        /* The party flanks the enemy group. Reserve both outer columns for
         * the heroes instead of putting an enemy on each occupied edge. */
        left_bound = 134.0f * scale;
        right_bound = (float)presentation_width(game) - left_bound;
    }
    /* Distribute the resting silhouettes inside their formation band. An
     * index-only pitch put the moth's wings over the wolf's entire face. */
    if (graphics) {
        float widths[FANTASY_ENEMY_COUNT] = {0};
        float anchors[FANTASY_ENEMY_COUNT] = {0};
        float total = 0.0f;
        float gap;
        float cursor;
        int count = 0;
        int member;
        for (member = 0; member < game->enemy_count; ++member) {
            ki_td_rgba8 sprite;
            int anchor_x;
            int anchor_y;
            if (!game_graphics_enemy_cell(graphics, 0,
                    game_enemy_battle_visual(game, member),
                    &sprite, &anchor_x, &anchor_y)) break;
            widths[member] = (float)sprite.width * scale;
            anchors[member] = (float)(pincer && member % 2 == 0 ?
                anchor_x : sprite.width - 1 - anchor_x) * scale;
            total += widths[member];
            ++count;
        }
        if (widths[index] > 0.0f && count > 0) {
            gap = count > 1 ? (right_bound - left_bound - total) / (float)(count - 1) : 0.0f;
            if (gap > 12.0f * scale) gap = 12.0f * scale;
            cursor = left_bound + (right_bound - left_bound - total -
                                  gap * (float)(count - 1)) * 0.5f;
            for (member = 0; member < index; ++member)
                if (widths[member] > 0.0f) cursor += widths[member] + gap;
            x = cursor + anchors[index];
            if (stages_right) x = (float)presentation_width(game) - x;
        }
    }
    if (pincer) {
        /* Attack effects may reach toward either party flank. Their complete
         * extents stay on screen without recentering the resting bodies. */
        left_bound = (ENEMY_BAND_LEFT + ENEMY_ATTACK_NUDGE) * scale;
        right_bound = (float)presentation_width(game) - left_bound;
    }
    if (stages_right) {
        float bound = (float)presentation_width(game) - right_bound;
        right_bound = (float)presentation_width(game) - left_bound;
        left_bound = bound;
    }
    if (enemy_stage_extent(graphics, game, index, &left, &right, NULL)) {
        if (faces_right) {
            float extent = left;
            left = right;
            right = extent;
        }
        if (x + right > right_bound) x = right_bound - right;
        if (x - left < left_bound) x = left_bound + left;
    }
    /* Wide resting silhouettes may reach across the center, but their feet
     * stay on their formation's side of the opposing party line. */
    if (game->formation == FANTASY_FORMATION_NORMAL ||
        game->formation == FANTASY_FORMATION_BACK) {
        float center = (float)presentation_width(game) * 0.5f;
        if (!stages_right && x >= center) x = center - scale;
        if (stages_right && x <= center) x = center + scale;
    }
    return x;
}

/*
 * Spec 9.3: actors must not float, and the backdrop declares the ground
 * line (game_backdrop_ground_y, landed with V1-032). The retired
 * `104 / 62+64i / 48+44i` table hung enemies anywhere but the ground.
 */
static float enemy_screen_y(const game_state *game,
                            const game_graphics *graphics,
                            int index)
{
    int backdrop = game_backdrop_ground_y(game_encounter_backdrop(game));
    int declared =
        backdrop > 0 ? backdrop : GAME_BACKDROP_DEFAULT_GROUND_Y;
    /* The contact plane is declared in rows of the base 480x180 battlefield,
     * so it is carried proportionally onto whatever battlefield is fitted. */
    float ground =
        (float)(declared * battlefield_height(game) /
                GAME_BATTLEFIELD_HEIGHT);
    int count = game ? game->enemy_count : 0;
    float top;
    float y;
    if (!game || index < 0 || index >= count) return ground;
    /* A shallow depth stagger about the ground line separates contact
     * points without lifting anyone off the plane. */
    y = ground +
        ((float)index - (float)(count - 1) * 0.5f) * ENEMY_DEPTH_STEP *
        (float)presentation_width(game) / (float)GAME_LOGICAL_WIDTH;
    if (game->enemies[index].row != 0)
        y -= 6.0f * (float)presentation_width(game) / (float)GAME_LOGICAL_WIDTH;
    if (enemy_stage_extent(graphics, game, index, NULL, NULL, &top) &&
        y < top + 12.0f)
        /* A set piece taller than its share of the field steps forward
         * rather than being clipped through the top edge. */
        y = top + 12.0f;
    return y;
}

static bool enemy_faces_right(const game_state *game, int index)
{
    if (game->formation == FANTASY_FORMATION_BACK) return false;
    if (game->formation == FANTASY_FORMATION_PINCER)
        return index % 2 != 0;
    return true;
}

static void draw_enemy(ki_td_soft_renderer *renderer,
                       const ki_td_view *view,
                       const game_state *game,
                       const game_graphics *graphics,
                       int index)
{
    const fantasy_enemy *enemy = &game->enemies[index];
    float x = enemy_screen_x(game, graphics, index);
    float y = enemy_screen_y(game, graphics, index);
    float scale = (float)presentation_width(game) / (float)GAME_LOGICAL_WIDTH;
    int sprite_row = game_enemy_battle_visual(game, index);
    ki_td_rgba8 sprite;
    int anchor_x;
    int anchor_y;
    bool have_sprite;
    bool attacking =
        (game->enemy_attack_ticks > 0 &&
         game->enemy_attack_actor == index) ||
        (game->battle_action.active &&
         game->battle_action.side == FANTASY_ACTOR_ENEMY &&
         game->battle_action.actor == index &&
         game->battle_action.phase >= FANTASY_ACTION_PREPARING);
    int sprite_column = enemy->hp <= 0 ? 2 :
        (attacking || enemy->phase != 0 ? 1 :
         (((game->tick / UINT32_C(18)) + (uint32_t)index) % UINT32_C(3) == 1u ?
          1 : 0));
    if (attacking)
        x += (enemy_faces_right(game, index) ?
              ENEMY_ATTACK_NUDGE : -ENEMY_ATTACK_NUDGE) * scale;
    have_sprite = game_graphics_enemy_cell(
        graphics, sprite_column, sprite_row,
        &sprite, &anchor_x, &anchor_y);
    if (!have_sprite) return;
    ki_td_soft_fill_ellipse(
        renderer, view, x, y + 2.0f,
        (float)sprite.width * 0.34f * scale,
        4.0f * scale,
        UINT32_C(0x05070c), enemy->hp > 0 ? 0.62f : 0.22f);
    if (battle_target_cursor(game, false, index))
        draw_kfui_cursor(
            renderer, view, x - 3.0f,
            y - (float)anchor_y * scale - 9.0f,
            present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
    {
        bool mirrored = enemy_faces_right(game, index);
        (void)draw_image_fitted(
            renderer, view, &sprite,
            x - (float)(mirrored ? sprite.width - 1 - anchor_x : anchor_x) * scale,
            y - (float)anchor_y * scale,
            (int)((float)sprite.width * scale + 0.5f),
            (int)((float)sprite.height * scale + 0.5f), mirrored,
            enemy->hp > 0 ? 1.0f : 0.28f);
    }
    /*
     * Spec 9.2 lists "enemy HP bars before Scan" and "phases" among the
     * things that are never persistent. The retired 24x2 phase bar was
     * painted every frame under every enemy whose phase was non-zero.
     * Phase now reads out of the pose selected above; the numeric detail
     * is gated twice -- the bestiary entry has to be scanned AND the
     * player has to be pointing at that enemy.
     */
    if (index == game->selected_enemy && enemy->hp > 0 &&
        game_enemy_scanned(game, enemy->kind)) {
        draw_thin_bar(
            renderer, view, game, x - 12.0f, y + 5.0f, 24.0f,
            enemy->hp, enemy->max_hp > 0 ? enemy->max_hp : enemy->hp,
            present_color(game, UINT32_C(0xff8a6b), UINT32_C(0xffffff)));
        if (enemy->phase > 0) {
            int pip;
            uint32_t phase_color =
                present_color(game, enemy->phase == 1 ?
                              UINT32_C(0xffd166) : UINT32_C(0xc49bff),
                              UINT32_C(0xffffff));
            for (pip = 0; pip < enemy->phase && pip < 3; ++pip)
                ki_td_soft_fill_rect(
                    renderer, view,
                    x + 14.0f + (float)pip * 3.0f, y + 5.0f,
                    2.0f, 3.0f, phase_color, 1.0f);
        }
    }
}

/* At impact a small glyph over an equally bright sprite is unreadable.
 * Use the same two-pixel letter strokes for either side. Keep the complete
 * label inside the battlefield even on the reduced-width layout. */
static void draw_battle_result(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, float centre, float bottom,
    const char *label, uint32_t color)
{
    int width = kfui_text_width(label) * 2 + 8;
    int height = KFUI_FONT_HEIGHT * 2 + 4;
    int x = (int)centre - width / 2;
    int y = (int)bottom - height;
    if (x + width > presentation_width(game) - 2)
        x = presentation_width(game) - width - 2;
    if (x < 2) x = 2;
    if (y + height > battlefield_height(game) - 2)
        y = battlefield_height(game) - height - 2;
    if (y < 2) y = 2;
    ki_td_soft_fill_rect(
        renderer, view, (float)x, (float)y + 1.0f,
        (float)width, (float)height - 2.0f, UINT32_C(0x09121d), 0.97f);
    ki_td_soft_fill_rect(
        renderer, view, (float)x + 2.0f, (float)y,
        (float)width - 4.0f, (float)height, UINT32_C(0x09121d), 0.97f);
    draw_kfui_text_pass(renderer, view, x + 4, y + 2, label, color, 2);
}

static void draw_enemy_attack(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              const game_state *game,
                              const game_graphics *graphics)
{
    int actor = game->enemy_attack_ticks > 0 ?
                game->enemy_attack_actor :
                (game->battle_action.active &&
                 game->battle_action.side == FANTASY_ACTOR_ENEMY ?
                 game->battle_action.actor : -1);
    float source_x;
    float source_y;
    uint32_t warning =
        present_color(game, UINT32_C(0xff6078), UINT32_C(0xff6078));
    int first_target;
    int last_target;
    int target;

    if (actor < 0 || actor >= game->enemy_count) return;
    source_x = enemy_screen_x(game, graphics, actor);
    source_y = enemy_screen_y(game, graphics, actor) - 18.0f;
    if (game->enemy_attack_ticks <= 0) {
        float pulse =
            (float)((game->battle_action.phase_ticks / 2u) & 1u);
        ki_td_soft_fill_circle(renderer, view, source_x, source_y,
                               16.0f + pulse * 2.0f,
                               warning, 0.18f);
        ki_td_soft_line(renderer, view, source_x - 13.0f,
                        source_y - 13.0f, source_x + 13.0f,
                        source_y + 13.0f, 1.5f, warning, 0.92f);
        ki_td_soft_line(renderer, view, source_x - 13.0f,
                        source_y + 13.0f, source_x + 13.0f,
                        source_y - 13.0f, 1.5f, warning, 0.92f);
        return;
    }

    first_target = game->enemy_attack_target == -2 ?
                   0 : game->enemy_attack_target;
    last_target = game->enemy_attack_target == -2 ?
                  FANTASY_PARTY_COUNT - 1 :
                  game->enemy_attack_target;
    for (target = first_target; target <= last_target; ++target) {
        float target_x;
        float target_y;
        float progress;
        float bolt_x;
        float bolt_y;
        char damage[16];
        if (target < 0 || target >= FANTASY_PARTY_COUNT) continue;
        target_x = party_screen_x(game, target);
        target_y = party_screen_y(game, target) - 17.0f;
        progress =
            (float)(FANTASY_ENEMY_ATTACK_TICKS -
                    game->enemy_attack_ticks + 3) / 9.0f;
        if (progress > 1.0f) progress = 1.0f;
        bolt_x = source_x + (target_x - source_x) * progress;
        bolt_y = source_y + (target_y - source_y) * progress;
        ki_td_soft_line(renderer, view, source_x, source_y,
                        target_x, target_y, 3.0f,
                        UINT32_C(0x130912), 0.76f);
        ki_td_soft_line(renderer, view, source_x, source_y,
                        target_x, target_y, 1.25f,
                        warning, 0.94f);
        ki_td_soft_fill_circle(renderer, view, bolt_x, bolt_y,
                               3.0f, UINT32_C(0xffe5a0), 1.0f);
        ki_td_soft_fill_circle(
            renderer, view, target_x, target_y,
            7.0f + (float)(game->enemy_attack_ticks % 3),
            warning, 0.22f);
        if (game->enemy_attack_target != -2) {
            if (game->enemy_attack_damage == 0)
                (void)snprintf(damage, sizeof damage, "IMMUNE");
            else
                (void)snprintf(damage, sizeof damage, "-%d",
                               game->enemy_attack_damage);
            draw_battle_result(
                renderer, view, game, target_x,
                target_y - 26.0f - battle_damage_lift(
                    game, game->enemy_attack_ticks, FANTASY_ENEMY_ATTACK_TICKS),
                damage, present_color(
                    game, UINT32_C(0xffe5a0), UINT32_C(0xffffff)));
        }
    }
}

static uint32_t spell_effect_color(
    const game_state *game, fantasy_element element)
{
    switch (element) {
    case FANTASY_ELEMENT_FIRE: return UINT32_C(0xff704f);
    case FANTASY_ELEMENT_ICE: return UINT32_C(0x8fdcff);
    case FANTASY_ELEMENT_LIGHTNING: return UINT32_C(0xffe46b);
    case FANTASY_ELEMENT_WATER: return UINT32_C(0x4fb4ff);
    case FANTASY_ELEMENT_EARTH: return UINT32_C(0xc49a64);
    case FANTASY_ELEMENT_WIND: return UINT32_C(0x77e6b1);
    case FANTASY_ELEMENT_HOLY: return UINT32_C(0xffefb0);
    case FANTASY_ELEMENT_SHADOW: return UINT32_C(0xc49bff);
    default:
        return present_color(
            game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    }
}

static int painted_effect_row(fantasy_element element)
{
    switch (element) {
    case FANTASY_ELEMENT_FIRE: return 0;
    case FANTASY_ELEMENT_ICE: return 1;
    case FANTASY_ELEMENT_LIGHTNING: return 2;
    case FANTASY_ELEMENT_WIND: return 3;
    case FANTASY_ELEMENT_WATER: return 4;
    case FANTASY_ELEMENT_EARTH: return 5;
    case FANTASY_ELEMENT_HOLY: return 6;
    case FANTASY_ELEMENT_SHADOW: return 7;
    default: return 6;
    }
}

static void draw_spell_action(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              const game_state *game,
                              const game_graphics *graphics)
{
    const fantasy_battle_action *action = &game->battle_action;
    fantasy_element element;
    uint32_t color;
    float source_x;
    float source_y;
    float target_x = (float)(presentation_width(game) / 5);
    float target_y = (float)(battlefield_height(game) / 2);
    float progress;
    float x;
    float y;
    float pulse;
    int animation;
    int index;
    fantasy_target_mode target_mode;
    if (!action->active ||
        action->side != FANTASY_ACTOR_PARTY ||
        action->command != FANTASY_COMMAND_SKILL ||
        action->actor < 0 ||
        action->actor >= FANTASY_PARTY_COUNT ||
        action->spell < 0 ||
        action->spell >= FANTASY_SPELL_COUNT ||
        action->phase < FANTASY_ACTION_PREPARING)
        return;
    animation = game_spell_animation(action->spell);
    if (animation < 0) return;
    element = game_spell_element(action->spell);
    target_mode = game_spell_target_mode(action->spell);
    color = spell_effect_color(game, element);
    source_x = party_screen_x(game, action->actor);
    source_y = party_screen_y(game, action->actor) - 18.0f;
    if (target_mode == FANTASY_TARGET_SELF) {
        target_x = source_x;
        target_y = source_y;
    } else if (
        target_mode == FANTASY_TARGET_SINGLE_ALLY ||
        target_mode == FANTASY_TARGET_ALL_ALLIES ||
        target_mode == FANTASY_TARGET_DEAD_ALLY
    ) {
        if (game->selected_party >= 0 &&
            game->selected_party < FANTASY_PARTY_COUNT) {
            target_x = party_screen_x(game, game->selected_party);
            target_y =
                party_screen_y(game, game->selected_party) - 18.0f;
        }
        for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
            if (game->party[index].actor_id ==
                action->target_party_id) {
                target_x = party_screen_x(game, index);
                target_y = party_screen_y(game, index) - 18.0f;
                break;
            }
    } else {
        if (game->selected_enemy >= 0 &&
            game->selected_enemy < game->enemy_count) {
            target_x =
                enemy_screen_x(game, graphics, game->selected_enemy);
            target_y =
                enemy_screen_y(game, graphics, game->selected_enemy) - 18.0f;
        }
        for (index = 0; index < game->enemy_count; ++index)
            if (game->enemies[index].actor_id ==
                action->target_enemy_id) {
                target_x = enemy_screen_x(game, graphics, index);
                target_y = enemy_screen_y(game, graphics, index) - 18.0f;
                break;
            }
    }
    if (action->phase == FANTASY_ACTION_PREPARING)
        progress = 0.18f;
    else if (action->phase == FANTASY_ACTION_EXECUTING) {
        int phase_tick = (int)action->phase_ticks + 1;
        if (phase_tick > 4) phase_tick = 4;
        progress = (float)phase_tick / 4.0f;
    }
    else
        progress = 1.0f;
    if (game->accessibility_mode == 2)
        progress = action->phase == FANTASY_ACTION_PREPARING ?
                   0.0f : 1.0f;
    x = source_x + (target_x - source_x) * progress;
    y = source_y + (target_y - source_y) * progress;
    pulse = game->accessibility_mode == 2 ?
            0.0f :
            (float)((game->tick + (uint32_t)animation) %
                    UINT32_C(4));
    {
        ki_td_rgba8 effect;
        int frame;
        int size = uses_large_text_canvas(game) ? 51 : 64;
        if (action->phase == FANTASY_ACTION_PREPARING)
            frame = (int)(action->phase_ticks / 4u) % 2;
        else if (action->phase == FANTASY_ACTION_EXECUTING)
            frame = action->phase_ticks < 2u ? 2 : 3;
        else
            frame = action->phase_ticks < 4u ? 4 : 5;
        if (game->accessibility_mode == GAME_ACCESSIBILITY_REDUCED_MOTION)
            frame = action->phase == FANTASY_ACTION_PREPARING ? 1 : 3;
        if (game_graphics_cell(
                graphics, GAME_ATLAS_PAINTED_EFFECTS,
                frame, painted_effect_row(element), &effect) &&
            draw_image_fitted(
                renderer, view, &effect,
                x - (float)size * 0.5f, y - (float)size * 0.5f,
                size, size, false, 1.0f))
            return;
    }
    /* Keep a deterministic missing-asset fallback. Authored effects carry
     * their own anticipation and impact; no primitive overlays or top name
     * plate cover the painted battlefield. The action log names the spell. */
    if (!draw_native_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
            animation % 8, 2, x - 12.0f, y - 12.0f,
            24, 24, 0.96f))
        ki_td_soft_fill_circle(
            renderer, view, x, y, 5.0f + pulse, color, 0.92f);
}

/*
 * Spec 9.10 outcome feedback, party side. The enemy side has always
 * printed a numeral at its target; a resolved party attack printed
 * nothing, so MISS, BLOCK, ABSORB, IMMUNE and REFLECT were invisible.
 * Reads the V1-034 state (game_standard_attack_outcome /
 * game_standard_attack_result) instead of recomputing it here.
 */
static void draw_party_attack_callout(ki_td_soft_renderer *renderer,
                                      const ki_td_view *view,
                                      const game_state *game,
                                      const game_graphics *graphics)
{
    fantasy_attack_outcome outcome = game_standard_attack_outcome(game);
    int index = game->standard_attack_target;
    char callout[16];
    uint32_t color;
    float x;
    float y;
    float rise;
    if (outcome == FANTASY_ATTACK_OUTCOME_NONE ||
        index < 0 || index >= game->enemy_count)
        return;
    if (outcome == FANTASY_ATTACK_OUTCOME_HIT) {
        (void)snprintf(callout, sizeof callout, "%d",
                       game_standard_attack_result(game));
        color =
            present_color(game, UINT32_C(0xffe5a0), UINT32_C(0xffffff));
    } else {
        (void)snprintf(callout, sizeof callout, "%s",
                       game_attack_outcome_label(outcome));
        /* Spec 9.10: a result that heals the target differs by colour. */
        color = outcome == FANTASY_ATTACK_OUTCOME_ABSORB ?
            present_color(game, UINT32_C(0x77e6b1), UINT32_C(0xffffff)) :
            present_color(game, UINT32_C(0xbfd4e4), UINT32_C(0xffffff));
    }
    if (callout[0] == '\0') return;
    x = enemy_screen_x(game, graphics, index);
    {
        float top;
        if (!enemy_stage_extent(graphics, game, index, NULL, NULL, &top))
            top = 22.0f;
        y = enemy_screen_y(game, graphics, index) - top - 3.0f;
    }
    /* The callout rides the reference bounce; reduced motion holds a
     * fixed legible lift instead of animating. */
    rise = battle_damage_lift(
        game, game->standard_attack_ticks, BATTLE_STANDARD_ATTACK_TICKS);
    draw_battle_result(renderer, view, game, x, y - rise, callout, color);
}

/*
 * Spec 9.7 command window. Three eighths of the canvas: 180px on the base
 * 480x270 canvas, which is the same share of the width the retired 96-of-256
 * window held, so the four short base commands keep their compact column.
 */
static int battle_command_width(const game_state *game)
{
    return presentation_width(game) * 3 / 8;
}

/* Battle-UI text pitch, derived from the band it has to fill so the four
 * command rows and the four party status rows both stay inside the frame on
 * either canvas: 17px on the base 90-row band, 13px on the accessibility
 * 72-row one. A literal pitch overflowed the shorter band into the
 * letterbox, which spec 5.3 forbids. */
#define BATTLE_LIST_ROW_TOP 10

static int battle_list_row_pitch(const game_state *game)
{
    return (battle_ui_height(game) - 20) / BATTLE_ROOT_COMMAND_ROWS;
}

static int battle_status_row_pitch(const game_state *game)
{
    return (battle_ui_height(game) - 18) / FANTASY_PARTY_COUNT;
}

static void draw_battle_list_row(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, int row,
    const char *name, const char *value, bool selected)
{
    int command_width = battle_command_width(game);
    int y =
        battlefield_height(game) + BATTLE_LIST_ROW_TOP +
        row * battle_list_row_pitch(game);
    int selection_width = command_width - 24;
    int value_right = command_width - 16;
    uint32_t selected_color =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    if (selected) {
        draw_kfui_select_row(
            renderer, view, game, 12.0f, (float)(y - 3),
            (float)selection_width, 14.0f);
        draw_kfui_cursor(renderer, view, 8.0f, (float)y, selected_color);
    }
    kfui_text_at(
        renderer, view, 21, y, name,
        selected ? UINT32_C(0xffffff) : UINT32_C(0xd8e8f0));
    if (value && value[0] != '\0')
        kfui_text_right(
            renderer, view, value_right, y, value,
            selected ? selected_color : UINT32_C(0xb8cce0));
}

static void draw_battle_command_window(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game)
{
    int index;
    if (game->atb_context == FANTASY_ATB_CONTEXT_ABILITY_LIST &&
        game->input_command_cursor == FANTASY_COMMAND_MAGIC &&
        game->active_member >= 0 &&
        game->active_member < FANTASY_PARTY_COUNT) {
        const fantasy_party_member *member =
            &game->party[game->active_member];
        int available[FANTASY_SPELL_COUNT];
        int count = 0;
        int selected = 0;
        int start;
        for (index = 0; index < FANTASY_SPELL_COUNT; ++index)
            if (game_spell_sources(member, index) != 0u) {
                if (index == game->selected_spell) selected = count;
                available[count++] = index;
            }
        start = selected / 4 * 4;
        for (index = 0; index < 4; ++index) {
            int position = start + index;
            char value[12];
            if (position >= count) break;
            (void)snprintf(
                value, sizeof value, "%d",
                game_spell_cost(member, available[position]));
            draw_battle_list_row(
                renderer, view, game, index,
                game_spell_name(available[position]), value,
                position == selected);
        }
        if (count == 0)
            draw_battle_list_row(
                renderer, view, game, 0, "NO MAGIC", "", false);
        return;
    }
    if (game->atb_context == FANTASY_ATB_CONTEXT_ITEM_LIST) {
        int carried[FANTASY_INVENTORY_COUNT];
        int count = 0;
        int selected = 0;
        int start;
        for (index = 0; index < FANTASY_INVENTORY_COUNT; ++index)
            if (game->inventory[index] > 0) {
                if (index == game->selected_item) selected = count;
                carried[count++] = index;
            }
        start = selected / 4 * 4;
        for (index = 0; index < 4; ++index) {
            int position = start + index;
            char value[12];
            if (position >= count) break;
            (void)snprintf(
                value, sizeof value, "x%d",
                game->inventory[carried[position]]);
            draw_battle_list_row(
                renderer, view, game, index,
                game_item_name(carried[position]), value,
                position == selected);
        }
        if (count == 0)
            draw_battle_list_row(
                renderer, view, game, 0, "NO ITEMS", "", false);
        return;
    }
    if (game->atb_context == FANTASY_ATB_CONTEXT_ABILITY_LIST) {
        const char *name =
            game->input_command_cursor == FANTASY_COMMAND_SUMMON ?
            game_summon_name(game->selected_summon) :
            game_unique_command_name(game, game->active_member);
        draw_battle_list_row(
            renderer, view, game, 0,
            game_command_name(
                (fantasy_command)game->input_command_cursor),
            "", false);
        draw_battle_list_row(
            renderer, view, game, 1, name, "", true);
        return;
    }
    if (game->atb_context == FANTASY_ATB_CONTEXT_TARGET_SELECT) {
        /*
         * Spec 9.7 step 6: target selection moves the cursor into the
         * battlefield. draw_enemy and draw_party_battler already carry
         * that cursor, so the window keeps one short line naming the
         * pending command rather than reprinting both candidate targets
         * as a three-row text picker that duplicates the cursor.
         */
        draw_battle_list_row(
            renderer, view, game, 0,
            game_command_name(
                (fantasy_command)game->input_command_cursor),
            "", true);
        return;
    }
    /*
     * Spec 9.7: "Four short base commands fit in one or two compact
     * columns", and everything past them belongs in a nested list. The
     * retired 2x4 grid printed all eight commands at the root, filling
     * the 96px command region edge to edge. Attack/Magic/Item/Defend are
     * the root; Row/Scan/Kit/Summon are one level in, and the scrollbar
     * is what says the second level exists.
     */
    {
        int command_width = battle_command_width(game);
        int first =
            game->input_command_cursor >= BATTLE_ROOT_COMMAND_ROWS ?
            BATTLE_ROOT_COMMAND_ROWS : 0;
        for (index = 0; index < BATTLE_ROOT_COMMAND_ROWS; ++index) {
            int command = first + index;
            if (command >= FANTASY_COMMAND_COUNT) break;
            draw_battle_list_row(
                renderer, view, game, index,
                game_command_name((fantasy_command)command), "",
                command == game->input_command_cursor);
        }
        draw_kfui_scrollbar(
            renderer, view, game, command_width - 12,
            battlefield_height(game) + BATTLE_LIST_ROW_TOP - 4,
            BATTLE_ROOT_COMMAND_ROWS * battle_list_row_pitch(game),
            FANTASY_COMMAND_COUNT, BATTLE_ROOT_COMMAND_ROWS, first);
    }
}

/*
 * Spec 9.10 "status icons are tiny and sparse", and spec 9.2 forbids full
 * status words repeated beside every actor. Each condition is a 5x5 pip:
 * a one-pixel dark outline, a 3x3 body in the condition's own hue, and a
 * family mark -- a dark bite for harm, a pale core for a ward, a pale bar
 * for a timing change -- so the three families separate without colour.
 * Priority order runs worst-first and only three pips are ever drawn.
 */
typedef struct battle_status_pip {
    int status;
    uint32_t color;
    int family;
} battle_status_pip;

enum {
    BATTLE_PIP_HARM = 0,
    BATTLE_PIP_WARD = 1,
    BATTLE_PIP_TIMING = 2,
    BATTLE_PIP_PITCH = 6,
    BATTLE_PIP_LIMIT = 3
};

static const battle_status_pip BATTLE_STATUS_PIPS[] = {
    {FANTASY_STATUS_KO, UINT32_C(0x9aa0b4), BATTLE_PIP_HARM},
    {FANTASY_STATUS_DOOM, UINT32_C(0xc49bff), BATTLE_PIP_HARM},
    {FANTASY_STATUS_STOP, UINT32_C(0x8fa6ff), BATTLE_PIP_TIMING},
    {FANTASY_STATUS_SLEEP, UINT32_C(0x8fdcff), BATTLE_PIP_HARM},
    {FANTASY_STATUS_CONFUSION, UINT32_C(0xff8fd0), BATTLE_PIP_HARM},
    {FANTASY_STATUS_CHARM, UINT32_C(0xff9ec2), BATTLE_PIP_HARM},
    {FANTASY_STATUS_SILENCE, UINT32_C(0xb0a0d0), BATTLE_PIP_HARM},
    {FANTASY_STATUS_BLIND, UINT32_C(0x7f8fb0), BATTLE_PIP_HARM},
    {FANTASY_STATUS_BERSERK, UINT32_C(0xff704f), BATTLE_PIP_HARM},
    {FANTASY_STATUS_POISON, UINT32_C(0x8fd06b), BATTLE_PIP_HARM},
    {FANTASY_STATUS_SAP, UINT32_C(0xa8c06b), BATTLE_PIP_HARM},
    {FANTASY_STATUS_SLOW, UINT32_C(0x6fa0d0), BATTLE_PIP_TIMING},
    {FANTASY_STATUS_HASTE, UINT32_C(0xffe46b), BATTLE_PIP_TIMING},
    {FANTASY_STATUS_REFLECT, UINT32_C(0xc0d8ff), BATTLE_PIP_WARD},
    {FANTASY_STATUS_REGEN, UINT32_C(0x77e6b1), BATTLE_PIP_WARD},
    {FANTASY_STATUS_FLOAT, UINT32_C(0xbfe0ff), BATTLE_PIP_WARD},
    {FANTASY_STATUS_VANISH, UINT32_C(0xd8d8f0), BATTLE_PIP_WARD}
};

static void draw_status_pip(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const game_state *game,
                            int x, int y,
                            const battle_status_pip *pip)
{
    uint32_t outline = UINT32_C(0x080810);
    uint32_t body = present_color(game, pip->color, UINT32_C(0xffffff));
    uint32_t mark = present_color(game, UINT32_C(0xf4f8ff),
                                  UINT32_C(0x000000));
    kfui_fill(renderer, view, x, y, 5, 5, outline);
    kfui_fill(renderer, view, x + 1, y + 1, 3, 3, body);
    switch (pip->family) {
    case BATTLE_PIP_WARD:
        kfui_fill(renderer, view, x + 2, y + 2, 1, 1, mark);
        break;
    case BATTLE_PIP_TIMING:
        kfui_fill(renderer, view, x + 2, y + 1, 1, 3, mark);
        break;
    default:
        kfui_fill(renderer, view, x + 1, y + 3, 1, 1, outline);
        kfui_fill(renderer, view, x + 3, y + 1, 1, 1, outline);
        break;
    }
}

static void draw_status_pips(ki_td_soft_renderer *renderer,
                             const ki_td_view *view,
                             const game_state *game,
                             int x, int y, uint32_t statuses)
{
    size_t entry;
    int drawn = 0;
    for (entry = 0;
         entry < sizeof BATTLE_STATUS_PIPS / sizeof BATTLE_STATUS_PIPS[0];
         ++entry) {
        const battle_status_pip *pip = &BATTLE_STATUS_PIPS[entry];
        if ((statuses & FANTASY_STATUS_BIT(pip->status)) == 0u) continue;
        if (drawn >= BATTLE_PIP_LIMIT) {
            /* "and more" is one pale column, never a fourth glyph. */
            kfui_fill(
                renderer, view, x + drawn * BATTLE_PIP_PITCH, y + 1,
                1, 3,
                present_color(game, UINT32_C(0xb8cce0),
                              UINT32_C(0xffffff)));
            return;
        }
        draw_status_pip(
            renderer, view, game,
            x + drawn * BATTLE_PIP_PITCH, y, pip);
        ++drawn;
    }
}

static bool draw_encounter(ki_td_soft_renderer *renderer,
                           const ki_td_view *world_view,
                           const ki_td_view *ui_view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    ki_td_rgba8 painted_plate;
    char label[40];
    int screen_width = presentation_width(game);
    int stage_height = battlefield_height(game);
    int ui_height = battle_ui_height(game);
    int command_width = battle_command_width(game);
    int status_x = command_width;
    int status_width = screen_width - command_width;
    /* Spec 9.2 party status columns, right-anchored inside the status
     * window so the same offsets describe both canvases. */
    int hp_right = screen_width - 138;
    int pips_x = screen_width - 123;
    float atb_x = (float)(screen_width - 53);
    int status_pitch = battle_status_row_pitch(game);
    int index;
    int backdrop_index = game_encounter_backdrop(game);
    /*
     * Spec 5.4: fractional alpha is reserved for fades, weather, shadows,
     * magical overlays and accessibility dimming -- an 0.10 panel wash
     * across every battlefield pixel is none of those, and spec 9.6 also
     * forbids a wash strong enough to erase local materials. The backdrop
     * now reaches the screen at alpha 1.0, and the only surviving wash is
     * the accessibility dim.
     */
    /* Sample the authored painting at framebuffer resolution. */
    if (game_graphics_painted_backdrop(graphics, backdrop_index,
                                       &painted_plate)) {
        draw_painted_plate(
            renderer, world_view, &painted_plate, 0.0f, 0.0f,
            (float)screen_width, (float)stage_height);
        if (game->accessibility_mode != GAME_ACCESSIBILITY_STANDARD)
            ki_td_soft_fill_rect(
                renderer, world_view, 0.0f, 0.0f,
                (float)screen_width, (float)stage_height,
                GAME_PROFILE.panel, 0.34f);
    } else {
        if (graphics) return false;
        /* Asset-free renderer tests use an explicit NULL graphics context. */
        ki_td_soft_fill_rect(
            renderer, world_view, 0.0f, 0.0f,
            (float)screen_width, (float)stage_height,
            GAME_PROFILE.panel, 1.0f);
    }
    if (game->encounter_intro_ticks >
        FANTASY_ENCOUNTER_INTRO_TICKS - BATTLE_MOSAIC_TICKS &&
        game->accessibility_mode != GAME_ACCESSIBILITY_REDUCED_MOTION)
        mosaic_battlefield(
            renderer, world_view, (float)screen_width,
            (float)stage_height,
            battle_mosaic_block(
                FANTASY_ENCOUNTER_INTRO_TICKS -
                game->encounter_intro_ticks));
    for (index = 0; index < game->enemy_count; ++index)
        draw_enemy(renderer, world_view, game, graphics, index);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        draw_party_battler(renderer, world_view, game, graphics, index);
    draw_enemy_attack(renderer, world_view, game, graphics);
    draw_party_attack_callout(renderer, world_view, game, graphics);
    draw_spell_action(renderer, world_view, game, graphics);

    draw_kfui_window(
        renderer, ui_view, game, 0, stage_height,
        command_width, ui_height);
    draw_kfui_window(
        renderer, ui_view, game, status_x, stage_height,
        status_width, ui_height);
    draw_battle_command_window(renderer, ui_view, game);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        int y = stage_height + 8 + index * status_pitch;
        uint32_t atb = game->party_atb[index].gauge;
        uint32_t row_color =
            member->hp <= 0 ? UINT32_C(0x9997a3) :
            (member->statuses != 0u ? UINT32_C(0xffd166) :
             UINT32_C(0xffffff));
        if (index == game->active_member &&
            game->party_atb[index].phase == FANTASY_ATB_SELECTING)
            draw_kfui_select_row(
                renderer, ui_view, game, (float)(status_x + 5),
                (float)(y - 3), (float)(status_width - 10),
                (float)(status_pitch - 3));
        (void)snprintf(
            label, sizeof label, "%.7s",
            game_active_party_name(game, index));
        kfui_text_at(
            renderer, ui_view, status_x + 11, y, label, row_color);
        (void)snprintf(
            label, sizeof label, "%d/%d", member->hp, member->max_hp);
        kfui_text_right(
            renderer, ui_view, hp_right, y, label, row_color);
        /*
         * Spec 9.2 bans full status words repeated beside every actor and
         * spec 9.10 asks for tiny sparse icons instead, so the compact
         * column is now pips. The retired code printed the localized
         * condition word (and an "MP n" reading in its place), which is
         * exactly the persistent text the spec rejects.
         */
        draw_status_pips(
            renderer, ui_view, game, pips_x, y + 1,
            member->statuses);
        draw_thin_bar(
            renderer, ui_view, game, atb_x,
            (float)(y + 3), 45.0f,
            (int)atb, (int)FANTASY_ATB_GAUGE_MAX,
            game->party_atb[index].phase >= FANTASY_ATB_READY ?
            UINT32_C(0xffe46b) : UINT32_C(0x61d49b));
    }
    /*
     * Spec 9.2: "Battle objectives appear in a compact opening message and
     * then resolve through the battlefield" -- never a persistent banner.
     * encounter_intro_ticks (V1-034) is that window; the presentation
     * reuses the field location-toast shape so the two transients read as
     * one language.
     */
    if (game->encounter_intro_ticks > 0) {
        char intro[40];
        int intro_width;
        int intro_x;
        (void)snprintf(intro, sizeof intro, "%.24s",
                       game_objective_name(game->objective));
        intro_width = kfui_text_width(intro) + 20;
        if (intro_width < 96) intro_width = 96;
        if (intro_width > screen_width - 40)
            intro_width = screen_width - 40;
        intro_x = (screen_width - intro_width) / 2;
        draw_kfui_window(
            renderer, ui_view, game, intro_x, 10, intro_width, 20);
        kfui_text_at(
            renderer, ui_view, intro_x + 10, 16, intro,
            present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
    }
    if (game->manual_pause != 0 || game->focused == 0) {
        int pause_width = 72;
        int pause_x = (screen_width - pause_width) / 2;
        draw_kfui_window(
            renderer, ui_view, game, pause_x,
            stage_height - 26, pause_width, 18);
        kfui_text_at(renderer, ui_view, pause_x + 20,
                     stage_height - 21, "PAUSE",
                     UINT32_C(0xffe46b));
    }
    return true;
}

static size_t wrap_text(
    const char *text,
    char lines[][GAME_LOCALIZATION_LINE_BYTES],
    size_t capacity, size_t width);

static bool item_role_icon_cell(int item, int *column, int *row);

static int gear_icon_column(int gear)
{
    switch (game_gear_slot(gear)) {
    case FANTASY_GEAR_SLOT_WEAPON:  return 0;
    case FANTASY_GEAR_SLOT_OFFHAND: return 3;
    case FANTASY_GEAR_SLOT_HEAD:    return 1;
    case FANTASY_GEAR_SLOT_BODY:    return 7;
    case FANTASY_GEAR_SLOT_RELIC:   return 4;
    default: return -1;
    }
}

static void draw_shop(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      sr_canvas *canvas, const game_state *game,
                      const game_graphics *graphics)
{
    fantasy_gear_preview preview;
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: the window band is laid out from the logical canvas, never
     * from a fixed grid. On the 480x270 painted canvas the owned column and
     * the detail band grow with the frame instead of spilling out of it. */
    int panel_width = wide ? 106 : 120;
    int list_width = screen_width - 16 - panel_width;
    int panel_x = 8 + list_width;
    int detail_height = wide ? 68 : 78;
    int detail_y = screen_height - 8 - detail_height;
    int list_height = detail_y - 12;
    int first_row_y = wide ? 40 : 44;
    int row_pitch = (list_height - first_row_y + 8) / 8;
    int roster_id = -1;
    int loadout_slot = -1;
    int count = game_shop_listing_count(game);
    int start = count > 0 ? game->menu_index / 8 * 8 : 0;
    int icon_column, icon_row;
    int selected_item =
        count > 0 ? game_shop_listing_item(game, game->menu_index) : -1;
    int selected_gear =
        count > 0 ? game_shop_listing_gear(game, game->menu_index) : -1;
    int index;
    char line[80];
    char detail[96];
    char detail_lines[3][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t detail_count;
    size_t detail_index;
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    (void)canvas;

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(renderer, view, game, 8, 8, list_width, list_height);
    draw_kfui_window(
        renderer, view, game, panel_x, 8, panel_width, list_height);
    draw_kfui_window(
        renderer, view, game, 8, detail_y,
        screen_width - 16, detail_height);
    kfui_text_at(
        renderer, view, 18, 18,
        game_shop_is_selling(game) ? "Sell" : "Buy", accent);
    (void)snprintf(line, sizeof line, "%d Marks", game->marks);
    kfui_text_right(
        renderer, view, 8 + list_width - 12, 18, line, accent);
    kfui_text_at(renderer, view, panel_x + 14, 18, "Owned", accent);
    draw_kfui_divider(
        renderer, view, game, 13, first_row_y - 12, list_width - 10);
    draw_kfui_divider(
        renderer, view, game, panel_x + 5, first_row_y - 12,
        panel_width - 10);

    for (index = 0; index < 8 && start + index < count; ++index) {
        int slot = start + index;
        int y = first_row_y + index * row_pitch;
        bool active = slot == game->menu_index;
        bool available = game_shop_listing_available(game, slot);
        if (active) {
            draw_kfui_select_row(
                renderer, view, game, 13.0f, (float)(y - 3),
                (float)(list_width - 10), 14.0f);
            draw_kfui_cursor(renderer, view, 14.0f, (float)y, accent);
        }
        kfui_text_at(
            renderer, view, 26, y,
            game_shop_listing_name(game, slot),
            available || game_shop_is_selling(game) ?
            text : UINT32_C(0x8aa8a2));
        (void)snprintf(
            line, sizeof line, "%d", game_shop_listing_price(game, slot));
        kfui_text_right(
            renderer, view, 8 + list_width - 12, y, line,
            available || game_shop_is_selling(game) ?
            text : UINT32_C(0x8aa8a2));
        (void)snprintf(
            line, sizeof line, "%d", game_shop_listing_owned(game, slot));
        kfui_text_right(
            renderer, view, panel_x + panel_width - 15, y, line, text);
    }
    if (count < 1)
        kfui_text_at(
            renderer, view, 26, first_row_y + 16,
            "No goods available.", text);
    /* Spec 10.1: a paged list states its position. Drawn after the rows so
     * the bar stays chrome above the highlight; the helper draws nothing
     * while the whole listing already fits. */
    draw_kfui_scrollbar(
        renderer, view, game, 8 + list_width - 10, first_row_y - 4,
        row_pitch * 8, count, 8, start);

    if (selected_item >= 0 &&
        item_role_icon_cell(selected_item, &icon_column, &icon_row))
        (void)draw_native_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
            icon_column, icon_row, 16.0f, (float)(detail_y + 8),
            24, 24, 1.0f);
    else if (selected_gear >= 0)
        (void)draw_native_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
            gear_icon_column(selected_gear), 1, 16.0f, (float)(detail_y + 8),
            24, 24, 1.0f);

    if (
        count > 0 &&
        game_shop_listing_preview(
            game, game->menu_index, &roster_id, &loadout_slot, &preview
        )
    ) {
        (void)snprintf(
            detail, sizeof detail,
            "%.10s slot %d  ATK %+d  DEF %+d  MAG %+d  MDF %+d  SPD %+d",
            game_party_name(roster_id), loadout_slot + 1,
            preview.attack_delta, preview.defense_delta,
            preview.magic_delta, preview.magic_defense_delta,
            preview.speed_delta);
    } else if (game_shop_is_selling(game)) {
        (void)snprintf(
            detail, sizeof detail,
            "Only unequipped ordinary goods can be sold.");
    } else if (selected_item >= 0) {
        (void)snprintf(
            detail, sizeof detail, "%.88s",
            game_item_description(selected_item));
    } else {
        (void)snprintf(
            detail, sizeof detail,
            "Compare equipment before buying.");
    }
    /* 60 columns is the widest run that stays inside the detail frame at
     * 480 wide; the accessibility canvas takes 46 for the same reason. */
    detail_count = wrap_text(
        detail, detail_lines, wide ? 2u : 3u, wide ? 46u : 60u);
    for (detail_index = 0u;
         detail_index < detail_count; ++detail_index)
        kfui_text_at(
            renderer, view, 50,
            detail_y + 16 + (int)detail_index * 14,
            detail_lines[detail_index], accent);
    if (game_shop_is_selling(game))
        kfui_text_at(
            renderer, view, 50, detail_y + detail_height - 20,
            "Key goods remain safe in the Ledger.", text);
    else
        kfui_text_at(
            renderer, view, 50, detail_y + detail_height - 20,
            "Regional prices apply.", text);
}

static void draw_ability_browser(
    const ki_td_view *view, sr_canvas *canvas, const game_state *game)
{
    char line[112];
    char clipped[48];
    int count = game_ability_browser_count(game);
    int selected = game_ability_browser_selected_index(game);
    int start;
    int row;
    int detail;
    if (game_party_information_line(
            game, 0, line, sizeof line)) {
        (void)snprintf(clipped, sizeof clipped, "%.47s", line);
        text_at(
            canvas, view, 24.0f, 56.0f, clipped,
            GAME_PROFILE.accent, 1);
    }
    if (count < 1) {
        for (detail = 1; detail <= 2; ++detail) {
            if (!game_party_information_line(
                    game, detail, line, sizeof line))
                continue;
            (void)snprintf(clipped, sizeof clipped, "%.47s", line);
            text_at(
                canvas, view, 24.0f,
                72.0f + (float)(detail - 1) * 14.0f,
                clipped,
                detail == 1 ? GAME_PROFILE.accent :
                GAME_PROFILE.text, 1);
        }
        return;
    }
    if (selected < 0) selected = 0;
    start = (selected / 4) * 4;
    for (row = 0; row < 4; ++row) {
        int visible = start + row;
        if (!game_ability_browser_row(
                game, visible, line, sizeof line))
            continue;
        text_at(
            canvas, view, 24.0f,
            70.0f + (float)row * 14.0f,
            line,
            visible == selected ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    for (detail = 1;
         detail < FANTASY_PARTY_INFORMATION_LINE_COUNT; ++detail) {
        if (!game_party_information_line(
                game, detail, line, sizeof line))
            continue;
        (void)snprintf(clipped, sizeof clipped, "%.47s", line);
        text_at(
            canvas, view, 24.0f,
            130.0f + (float)(detail - 1) * 12.0f,
            clipped,
            detail == 1 ? GAME_PROFILE.accent :
            GAME_PROFILE.text, 1);
    }
}

/*
 * One 256x224 loadout row. The focused row carries the spec 15.4 device
 * confirm mark, placed just past its own text so the prompt tracks the
 * cursor instead of collecting into the persistent control legend that
 * spec 8.1/9.2/10.5 forbid. `limit` is the right edge of the column, so a
 * long gear name pushes the mark back rather than into the next column.
 */
static void draw_loadout_row(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, sr_canvas *canvas,
                             const game_state *game, bool focused,
                             float x, float y, float limit,
                             const char *line)
{
    int mark_x;
    text_at(
        canvas, view, x, y, line,
        focused ? GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    if (!focused) return;
    mark_x = (int)x + kfui_text_width(line) + 4;
    if ((float)(mark_x + 8) > limit) mark_x = (int)limit - 8;
    draw_device_confirm_mark(
        renderer, view, game, mark_x, (int)y - 1, GAME_PROFILE.accent);
}

static void draw_menu(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      sr_canvas *canvas, const game_state *game,
                      const game_graphics *graphics)
{
    const fantasy_party_member *member = &game->party[game->menu_index];
    fantasy_party_information_page page =
        game_party_information_page(game);
    fantasy_loadout_strategy strategy =
        game_loadout_strategy(game);
    const fantasy_party_member *swap_target =
        game_roster_member(game, game->formation_cursor);
    int spell = game_menu_spell_index(game);
    static const char *const slot_labels[FANTASY_LOADOUT_SLOT_COUNT] = {
        "WPN", "OFF", "HEAD", "BODY", "R1", "R2"
    };
    const int gear[FANTASY_LOADOUT_SLOT_COUNT] = {
        member->weapon, member->offhand, member->head,
        member->armor, member->accessory, member->relic2
    };
    char sources[16];
    char line[112];
    size_t source_offset = 0u;
    uint32_t source_mask =
        game_spell_sources(member, spell);
    fantasy_gear_preview preview;
    int preview_gear = FANTASY_GEAR_NONE;
    bool has_preview =
        game->menu_slot < FANTASY_LOADOUT_SLOT_COUNT &&
        game_next_eligible_gear(
            game, member->roster_id, game->menu_slot,
            &preview_gear) &&
        game_gear_preview(
            game, member->roster_id, game->menu_slot,
            preview_gear, &preview);
    int index;
    (void)graphics;
    sources[0] = '\0';
    if ((source_mask & FANTASY_SPELL_SOURCE_INNATE) != 0u)
        source_offset += (size_t)snprintf(
            sources + source_offset, sizeof sources - source_offset,
            "%sI", source_offset > 0u ? "+" : "");
    if ((source_mask & FANTASY_SPELL_SOURCE_EQUIPMENT) != 0u)
        source_offset += (size_t)snprintf(
            sources + source_offset, sizeof sources - source_offset,
            "%sE", source_offset > 0u ? "+" : "");
    if ((source_mask & FANTASY_SPELL_SOURCE_COMMAND) != 0u)
        source_offset += (size_t)snprintf(
            sources + source_offset, sizeof sources - source_offset,
            "%sC", source_offset > 0u ? "+" : "");
    if ((source_mask & FANTASY_SPELL_SOURCE_SUMMON) != 0u)
        source_offset += (size_t)snprintf(
            sources + source_offset, sizeof sources - source_offset,
            "%sS", source_offset > 0u ? "+" : "");
    if ((source_mask & FANTASY_SPELL_SOURCE_LEARNING) != 0u)
        source_offset += (size_t)snprintf(
            sources + source_offset, sizeof sources - source_offset,
            "%sL", source_offset > 0u ? "+" : "");
    if ((source_mask & FANTASY_SPELL_SOURCE_PERMANENT) != 0u)
        (void)snprintf(
            sources + source_offset, sizeof sources - source_offset,
            "%sP", source_offset > 0u ? "+" : "");
    if (sources[0] == '\0')
        (void)snprintf(sources, sizeof sources, "-");
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    if (!uses_large_text_canvas(game)) {
        /* 480x270 party information. The Phase V1 composition is unchanged
         * in kind -- header, identity line, a two-column loadout grid, the
         * derived stats and the spell footer -- it simply has room now, so
         * the 43-character clip that truncated every derived line on the
         * 256-wide grid opens up to 74 characters. */
        char clipped[80];
        draw_kfui_window(
            renderer, view, game, 4, 4,
            GAME_LOGICAL_WIDTH - 8, GAME_LOGICAL_HEIGHT - 8);
        (void)snprintf(
            line, sizeof line, "%d/%d  %.16s",
            (int)page + 1, FANTASY_PARTY_INFORMATION_PAGE_COUNT,
            game_party_information_page_name(page));
        text_at(canvas, view, 14.0f, 13.0f,
                line, GAME_PROFILE.accent, 1);
        (void)snprintf(
            line, sizeof line, "%.12s  %.12s  Lv %d",
            game_active_party_name(game, game->menu_index),
            game_active_job_name(game, game->menu_index),
            member->level);
        text_at(canvas, view, 14.0f, 30.0f,
                line, GAME_PROFILE.text, 1);
        if (page == FANTASY_PARTY_INFORMATION_MAGIC) {
            draw_ability_browser(view, canvas, game);
            return;
        }
        if (page != FANTASY_PARTY_INFORMATION_LOADOUT) {
            for (index = 0;
                 index < FANTASY_PARTY_INFORMATION_LINE_COUNT;
                 ++index) {
                if (!game_party_information_line(
                        game, index, line, sizeof line))
                    continue;
                (void)snprintf(clipped, sizeof clipped, "%.74s", line);
                text_at(
                    canvas, view, 14.0f,
                    52.0f + (float)index * 20.0f,
                    clipped, index == 0 ?
                    GAME_PROFILE.accent : GAME_PROFILE.text, 1);
            }
            return;
        }
        for (index = 0; index < FANTASY_LOADOUT_SLOT_COUNT; ++index) {
            float x = index < 3 ? 16.0f : 250.0f;
            float y = 54.0f + (float)(index % 3) * 17.0f;
            const char *name =
                gear[index] >= 0 ? game_gear_name(gear[index]) : "None";
            (void)snprintf(
                line, sizeof line, "%c%s %.16s",
                game->menu_slot == index ? '>' : ' ',
                slot_labels[index], name);
            draw_loadout_row(
                renderer, view, canvas, game,
                game->menu_slot == index, x, y,
                index < 3 ? 244.0f : 466.0f, line);
        }
        (void)snprintf(
            line, sizeof line, "%cSummon %.15s",
            game->menu_slot == FANTASY_LOADOUT_FOCUS_SUMMON ? '>' : ' ',
            game_summon_name(member->equipped_summon));
        draw_loadout_row(
            renderer, view, canvas, game,
            game->menu_slot == FANTASY_LOADOUT_FOCUS_SUMMON,
            16.0f, 106.0f, 244.0f, line);
        (void)snprintf(
            line, sizeof line, "%cOptimize",
            game->menu_slot == FANTASY_LOADOUT_FOCUS_OPTIMIZE ? '>' : ' ');
        draw_loadout_row(
            renderer, view, canvas, game,
            game->menu_slot == FANTASY_LOADOUT_FOCUS_OPTIMIZE,
            250.0f, 106.0f, 466.0f, line);
        (void)snprintf(
            line, sizeof line, "%cRemove all",
            game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL ? '>' : ' ');
        draw_loadout_row(
            renderer, view, canvas, game,
            game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL,
            16.0f, 123.0f, 244.0f, line);
        (void)snprintf(
            line, sizeof line, "%cPreset %.7s",
            game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET ? '>' : ' ',
            game_loadout_strategy_name(strategy));
        draw_loadout_row(
            renderer, view, canvas, game,
            game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET,
            250.0f, 123.0f, 466.0f, line);
        (void)snprintf(
            line, sizeof line, "%cSwap %.12s",
            game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP ? '>' : ' ',
            swap_target ? game_party_name(swap_target->roster_id) : "None");
        draw_loadout_row(
            renderer, view, canvas, game,
            game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP,
            16.0f, 140.0f, 244.0f, line);
        (void)snprintf(
            line, sizeof line, "%cSort %.7s",
            game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT ? '>' : ' ',
            game_loadout_strategy_name(strategy));
        draw_loadout_row(
            renderer, view, canvas, game,
            game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT,
            250.0f, 140.0f, 466.0f, line);
        draw_kfui_divider(renderer, view, game, 12, 158, 456);
        (void)snprintf(
            line, sizeof line, "HP %d/%d   MP %d/%d",
            member->hp, member->max_hp, member->mp, member->max_mp);
        text_at(canvas, view, 16.0f, 170.0f,
                line, GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "Atk %d  Def %d  Mag %d",
            game_member_attack(member), game_member_defense(member),
            game_member_magic(member));
        text_at(canvas, view, 16.0f, 190.0f,
                line, GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "Mdf %d  Spd %d",
            game_member_magic_defense(member), member->speed);
        text_at(canvas, view, 16.0f, 210.0f,
                line, GAME_PROFILE.text, 1);
        if (has_preview)
            (void)snprintf(
                line, sizeof line, "Next %.12s  A%+d D%+d M%+d S%+d",
                preview.gear >= 0 ?
                game_gear_name(preview.gear) : "None",
                preview.attack_delta, preview.defense_delta,
                preview.magic_delta, preview.speed_delta);
        else
            (void)snprintf(
                line, sizeof line, "No compatible owned replacement.");
        (void)snprintf(clipped, sizeof clipped, "%.74s", line);
        text_at(canvas, view, 16.0f, 230.0f,
                clipped, GAME_PROFILE.accent, 1);
        (void)snprintf(
            line, sizeof line, "Spell %.14s  src %s  cost %d  %u%%",
            game_spell_name(spell), sources,
            game_spell_cost(member, spell),
            (unsigned int)member->spell_progress[spell]);
        (void)snprintf(clipped, sizeof clipped, "%.74s", line);
        text_at(canvas, view, 16.0f, 250.0f,
                clipped, GAME_PROFILE.text, 1);
        return;
    }
    draw_kfui_window(renderer, view, game, 8, 26, 368, 168);
    (void)snprintf(line, sizeof line,
                   "%d/%d  %s   %s, %s   Lv %d",
                   (int)page + 1,
                   FANTASY_PARTY_INFORMATION_PAGE_COUNT,
                   game_party_information_page_name(page),
                   game_active_party_name(game, game->menu_index),
                   game_active_job_name(game, game->menu_index),
                   member->level);
    text_at(canvas, view, 22.0f, 36.0f, line, GAME_PROFILE.accent, 1);
    if (page == FANTASY_PARTY_INFORMATION_MAGIC) {
        draw_ability_browser(view, canvas, game);
        return;
    }
    if (page != FANTASY_PARTY_INFORMATION_LOADOUT) {
        for (index = 0;
             index < FANTASY_PARTY_INFORMATION_LINE_COUNT; ++index) {
            if (!game_party_information_line(
                    game, index, line, sizeof line))
                continue;
            text_at(
                canvas, view, 22.0f,
                52.0f + (float)index * 16.0f,
                line, index == 0 ?
                GAME_PROFILE.accent : GAME_PROFILE.text, 1);
        }
        return;
    }
    for (index = 0; index < FANTASY_LOADOUT_SLOT_COUNT; ++index) {
        float x = index < 3 ? 22.0f : 200.0f;
        float y = 52.0f + (float)(index % 3) * 14.0f;
        const char *name =
            gear[index] >= 0 ? game_gear_name(gear[index]) : "NONE";
        unsigned int quantity =
            gear[index] >= 0 ?
            (unsigned int)game->gear_inventory[gear[index]] : 0u;
        (void)snprintf(
            line, sizeof line, "%c%-4.4s %-14.14s x%u",
            game->menu_slot == index ? '>' : ' ',
            slot_labels[index], name, quantity);
        text_at(
            canvas, view, x, y, line,
            game->menu_slot == index ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    (void)snprintf(
        line, sizeof line, "%cSUM %-15.15s",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SUMMON ? '>' : ' ',
        game_summon_name(member->equipped_summon));
    text_at(
        canvas, view, 22.0f, 96.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SUMMON ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cOPTIMIZE",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_OPTIMIZE ? '>' : ' ');
    text_at(
        canvas, view, 200.0f, 96.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_OPTIMIZE ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cREMOVE ALL",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL ? '>' : ' ');
    text_at(
        canvas, view, 22.0f, 110.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cPRESET %-7.7s",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET ? '>' : ' ',
        game_loadout_strategy_name(strategy));
    text_at(
        canvas, view, 200.0f, 110.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cSWAP %-12.12s",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP ? '>' : ' ',
        swap_target ? game_party_name(swap_target->roster_id) : "NONE");
    text_at(
        canvas, view, 22.0f, 124.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cSORT %-7.7s",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT ? '>' : ' ',
        game_loadout_strategy_name(strategy));
    text_at(
        canvas, view, 200.0f, 124.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line,
        "HP %d/%d  MP %d/%d   ATK %d  DEF %d  MAG %d  MDF %d  SPD %d",
        member->hp, member->max_hp, member->mp, member->max_mp,
        game_member_attack(member), game_member_defense(member),
        game_member_magic(member), game_member_magic_defense(member),
        member->speed);
    text_at(canvas, view, 22.0f, 142.0f, line, GAME_PROFILE.text, 1);
    if (has_preview) {
        (void)snprintf(
            line, sizeof line,
            "Next %.12s   %s  ATK %+d  DEF %+d  MAG %+d  SPD %+d",
            preview.gear >= 0 ?
            game_gear_name(preview.gear) : "NONE",
            game_weapon_style_name(preview.weapon_style),
            preview.attack_delta, preview.defense_delta,
            preview.magic_delta, preview.speed_delta);
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_SUMMON) {
        (void)snprintf(
            line, sizeof line,
            "SUMMON GROWTH HP+%d MP+%d A+%d M+%d S+%d",
            member->bonus_hp, member->bonus_mp, member->bonus_attack,
            member->bonus_magic, member->bonus_speed);
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_OPTIMIZE) {
        (void)snprintf(
            line, sizeof line,
            "Equip the best balanced set from owned gear.");
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL) {
        (void)snprintf(
            line, sizeof line,
            "Remove all six pieces and return them to inventory.");
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET) {
        (void)snprintf(
            line, sizeof line,
            "%s preset equips all six slots together.",
            game_loadout_strategy_name(strategy));
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP) {
        (void)snprintf(
            line, sizeof line,
            "Swap the complete loadout with %s.",
            swap_target ? game_party_name(swap_target->roster_id) : "no one");
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT) {
        (void)snprintf(
            line, sizeof line,
            "Sort owned gear by %s.",
            game_loadout_strategy_name(strategy));
    } else {
        (void)snprintf(
            line, sizeof line,
            "No compatible owned replacement.");
    }
    text_at(canvas, view, 22.0f, 158.0f, line, GAME_PROFILE.accent, 1);
    (void)snprintf(
        line, sizeof line,
        "%s SPELL %.14s SRC %s COST %d PROG %u%%",
        game->prompt_device == GAME_PROMPT_CONTROLLER ? "X" : "R",
        game_spell_name(spell), sources,
        game_spell_cost(member, spell),
        (unsigned int)member->spell_progress[spell]);
    text_at(canvas, view, 22.0f, 174.0f, line, GAME_PROFILE.text, 1);
}

static void draw_formation(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, sr_canvas *canvas,
                           const game_state *game,
                           const game_graphics *graphics)
{
    char line[80];
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: both columns are derived from the logical canvas so the
     * roster panel ends on the 256-wide grid instead of the pillarbox. */
    int window_height = screen_height - 8;
    int party_width = wide ? 192 : 240;
    int roster_x = 4 + party_width;
    int roster_width = screen_width - roster_x - 4;
    int party_portrait = wide ? 44 : 56;
    int party_text_x = wide ? 66 : 82;
    int party_top = wide ? 32 : 38;
    int party_pitch = wide ? 46 : 58;
    int party_line = wide ? 14 : 18;
    int roster_top = wide ? 32 : 38;
    int roster_text_x = roster_x + (wide ? 16 : 20);
    int roster_step = wide ? 12 : 15;
    int index;
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    (void)canvas;
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, 4, 4, party_width, window_height);
    draw_kfui_window(
        renderer, view, game, roster_x, 4, roster_width, window_height);
    (void)snprintf(
        line, sizeof line, "Party %d", game->active_party_group + 1);
    kfui_text_at(renderer, view, 13, 12, line, accent);
    kfui_text_at(renderer, view, roster_x + 9, 12, "Roster", accent);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        int y = party_top + index * party_pitch;
        if (index == game->formation_slot) {
            draw_kfui_select_row(
                renderer, view, game, 9.0f, (float)(y - 4),
                (float)(party_width - 10),
                (float)(party_pitch - 6));
            draw_kfui_cursor(
                renderer, view, 10.0f,
                (float)(y + party_line), accent);
        }
        (void)draw_battle_pose_boxed(
            renderer, view, graphics,
            member->hp > 0 ? BATTLE_POSE_IDLE_A : BATTLE_POSE_KO,
            game_active_sprite(game, index),
            14.0f, (float)y, party_portrait,
            member->hp > 0 ? 1.0f : 0.48f);
        if (wide)
            (void)snprintf(
                line, sizeof line, "%d  %.10s  Lv %d", index + 1,
                game_active_party_name(game, index), member->level);
        else
            (void)snprintf(
                line, sizeof line, "%d %.8s L%d", index + 1,
                game_active_party_name(game, index), member->level);
        kfui_text_at(renderer, view, party_text_x, y, line, text);
        (void)snprintf(
            line, sizeof line, "HP %d/%d", member->hp, member->max_hp);
        kfui_text_at(
            renderer, view, party_text_x, y + party_line, line, text);
        kfui_text_at(
            renderer, view, party_text_x, y + party_line * 2,
            member->row == 0 ? "Front row" : "Back row",
            UINT32_C(0xd8e8f0));
    }
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        fantasy_roster_state state = game_roster_state(game, index);
        const char *state_label =
            state == FANTASY_ROSTER_STATE_ACTIVE ? "Active" :
            state == FANTASY_ROSTER_STATE_RESERVE ? "Reserve" :
            state == FANTASY_ROSTER_STATE_GUEST ? "Guest" :
            state == FANTASY_ROSTER_STATE_INJURED ? "Injured" :
            state == FANTASY_ROSTER_STATE_SEPARATED ? "Away" :
            state == FANTASY_ROSTER_STATE_DEPARTED ? "Departed" :
            state == FANTASY_ROSTER_STATE_UNAVAILABLE ? "Unavailable" :
            "Locked";
        int y = roster_top + index * roster_step;
        bool selected = index == game->formation_cursor;
        if (selected) {
            draw_kfui_select_row(
                renderer, view, game, (float)(roster_x + 5),
                (float)(y - 3), (float)(roster_width - 10),
                (float)(roster_step + 1));
            draw_kfui_cursor(
                renderer, view, (float)(roster_x + 6), (float)y, accent);
        }
        if (wide)
            (void)snprintf(
                line, sizeof line, "%-10.10s  %.10s",
                game_party_name(index), state_label);
        else
            (void)snprintf(
                line, sizeof line, "%-12.12s  %.11s",
                game_party_name(index), state_label);
        kfui_text_at(
            renderer, view, roster_text_x, y, line,
            selected ? text :
            (state == FANTASY_ROSTER_STATE_UNRECRUITED ?
             UINT32_C(0x8aa8a2) : UINT32_C(0xd8e8f0)));
    }
}

/* Spec 10.3: the main menu opens over 6-10 frames. Eight sits in the middle
 * of that band; reduced motion snaps straight to the settled composition. */
#define SYSTEM_MENU_OPEN_FRAMES 8

static float system_menu_open_progress(const game_state *game)
{
    uint32_t elapsed;
    if (game->accessibility_mode == GAME_ACCESSIBILITY_REDUCED_MOTION)
        return 1.0f;
    elapsed = game->tick - game->system_overlay_tick;
    if (elapsed >= (uint32_t)SYSTEM_MENU_OPEN_FRAMES) return 1.0f;
    return (float)(elapsed + 1u) / (float)SYSTEM_MENU_OPEN_FRAMES;
}

/* The transition is a vertical expand about each window's own centre, so the
 * settled frame is pixel-identical to the untransitioned composition. */
static void draw_kfui_window_opening(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, int x, int y, int width, int height,
    float progress)
{
    int drawn = (int)((float)height * progress + 0.5f);
    if (drawn > height) drawn = height;
    if (drawn < 12) drawn = 12;
    draw_kfui_window(
        renderer, view, game, x, y + (height - drawn) / 2, width, drawn);
}

/* Spec 10.2/10.3 play time. Derived from the simulation clock with the same
 * arithmetic the save preview uses, so no save-visible state is added. */
static void system_menu_play_time(
    const game_state *game, char *out, size_t size)
{
    uint32_t minutes = game->tick / UINT32_C(3600);
    (void)snprintf(
        out, size, "%u:%02u",
        (unsigned)(minutes / UINT32_C(60)),
        (unsigned)(minutes % UINT32_C(60)));
}

static void draw_system_menu(ki_td_soft_renderer *renderer,
                             const ki_td_view *view,
                             const game_state *game,
                             const game_graphics *graphics)
{
    char line[48];
    char marks_text[24];
    char time_text[16];
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    int left_width = wide ? 122 : 150;
    int right_x = left_width + 4;
    int right_width = screen_width - right_x - 4;
    /* Spec 10.3: a small bottom information window, so the two upper windows
     * stop short of the canvas floor instead of running the full height. */
    int info_height = 28;
    int info_y = screen_height - info_height - 4;
    int info_width = screen_width - 8;
    int info_row = info_y + 10;
    int window_height = info_y - 8;
    int command_top = wide ? 26 : 30;
    int command_pitch = wide ? 17 : 22;
    int roster_top = wide ? 14 : 18;
    int roster_pitch = wide ? 40 : 54;
    int roster_portrait = wide ? 34 : 46;
    int roster_text_x = right_x + (wide ? 52 : 68);
    int roster_line = wide ? 14 : 18;
    int cursor_x;
    int index;
    float open = system_menu_open_progress(game);
    uint32_t selected =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    uint32_t dim = present_color(
        game, UINT32_C(0xd8e8f0), UINT32_C(0xffffff));
    const char *world = game_world_state_name(game);
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    if (open < 1.0f) {
        draw_kfui_window_opening(
            renderer, view, game, 4, 4, left_width, window_height, open);
        draw_kfui_window_opening(
            renderer, view, game, right_x, 4, right_width, window_height,
            open);
        draw_kfui_window_opening(
            renderer, view, game, 4, info_y, info_width, info_height, open);
        return;
    }
    draw_kfui_window(
        renderer, view, game, 4, 4, left_width, window_height);
    draw_kfui_window(
        renderer, view, game, right_x, 4, right_width, window_height);
    draw_kfui_window(
        renderer, view, game, 4, info_y, info_width, info_height);
    kfui_text_at(renderer, view, 13, 12, "Menu", selected);
    draw_kfui_divider(renderer, view, game, 9, 22, left_width - 10);
    for (index = 0; index < GAME_SYSTEM_MENU_COUNT; ++index) {
        int y = command_top + index * command_pitch;
        bool active = index == game->input_system_cursor;
        if (active) {
            draw_kfui_select_row(
                renderer, view, game, 9.0f, (float)(y - 3),
                (float)(left_width - 10), 15.0f);
            draw_kfui_cursor(renderer, view, 10.0f, (float)y, selected);
            /* Spec 10.3 forbids a persistent control legend here, and the
             * "X Help" / "R Help" footer that used to be this screen's only
             * device-specific pixel is gone for that reason. The prompt that
             * still has to follow the last active device is the spec 15.4
             * confirm mark, anchored to the command row the cursor is on. */
            draw_device_confirm_mark(
                renderer, view, game, left_width - 15, y - 1, selected);
        }
        kfui_text_at(renderer, view, 20, y,
                     game_system_menu_name(index),
                     active ? text : dim);
    }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        int y = roster_top + index * roster_pitch;
        if (index > 0)
            draw_kfui_divider(
                renderer, view, game, right_x + 9, y - 8,
                right_width - 18);
        (void)draw_battle_pose_boxed(
            renderer, view, graphics,
            member->hp > 0 ? BATTLE_POSE_IDLE_A : BATTLE_POSE_KO,
            game_active_sprite(game, index),
            (float)(right_x + 12), (float)y, roster_portrait,
            member->hp > 0 ? 1.0f : 0.48f);
        (void)snprintf(
            line, sizeof line, "%.10s  L%d",
            game_active_party_name(game, index), member->level);
        kfui_text_at(
            renderer, view, roster_text_x, y + 1, line, text);
        (void)snprintf(
            line, sizeof line, "HP %d/%d", member->hp, member->max_hp);
        kfui_text_at(
            renderer, view, roster_text_x, y + 1 + roster_line, line, text);
        (void)snprintf(
            line, sizeof line, "MP %d/%d  %.7s",
            member->mp, member->max_mp,
            game_status_mask_name(member->statuses));
        kfui_text_at(
            renderer, view, roster_text_x, y + 1 + roster_line * 2, line,
            member->statuses == 0u ?
            dim : UINT32_C(0xffd166));
    }
    /* Spec 10.3 bottom information window: world state and play time anchor
     * the right edge, marks sits beside them, and the location takes whatever
     * width is left so a long zone name degrades by truncation, not overlap.
     * Spec 10.3 also forbids a persistent control legend here: Help is a
     * destination on the command list, not a permanent footer. */
    (void)snprintf(marks_text, sizeof marks_text, "Marks %d", game->marks);
    system_menu_play_time(game, time_text, sizeof time_text);
    cursor_x = screen_width - 12;
    kfui_text_right(renderer, view, cursor_x, info_row, world, dim);
    cursor_x -= kfui_text_width(world) + 6;
    kfui_text_right(renderer, view, cursor_x, info_row, time_text, text);
    cursor_x -= kfui_text_width(time_text) + 6;
    kfui_text_right(renderer, view, cursor_x, info_row, marks_text, selected);
    cursor_x -= kfui_text_width(marks_text) + 6;
    (void)snprintf(line, sizeof line, "%.30s", game_zone_name(game));
    {
        size_t length = strlen(line);
        while (length > 0u && kfui_text_width(line) > cursor_x - 12)
            line[--length] = '\0';
    }
    kfui_text_at(renderer, view, 12, info_row, line, text);
}

static void draw_help(ki_td_soft_renderer *renderer,
                      const ki_td_view *view,
                      const game_state *game)
{
    /* Spec 9.2 makes Help the home of the control instructions, so the page
     * has to survive the narrow canvas: every column and row is derived from
     * presentation_width/presentation_height instead of the retired 320x240
     * grid, and the prose is short enough to stay inside the frame at 256. */
    static const char *const pad_controls[HELP_CONTROL_ROWS] = {
        "D-pad / stick   Move",
        "A               Interact",
        "B               Back / system menu",
        "Menu            Party information",
        "Y               Formation / context",
        "View / R3       Chronicle / vehicle"
    };
    static const char *const key_controls[HELP_CONTROL_ROWS] = {
        "Arrows / WASD   Move",
        "Enter / Space   Interact",
        "Esc             Back / system menu",
        "I               Party information",
        "F / E           Formation / context",
        "C / V           Chronicle / vehicle"
    };
    const char *const battle_notes[HELP_BATTLE_ROWS] = {
        "Choose a command when a ready gauge fills.",
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
            "Menu: settings. B: withdraw." :
            "Esc: settings. Backspace: withdraw.",
        "Scan reveals foes. Status shows HP, readiness."
    };
    const bool controller =
        game->prompt_device == GAME_PROMPT_CONTROLLER;
    const char *const *controls = controller ? pad_controls : key_controls;
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    int body_x = wide ? 23 : 28;
    int heading_gap = wide ? 13 : 16;
    int step = wide ? 12 : 15;
    int explore_y = wide ? 26 : 34;
    int battle_y = wide ? 118 : 146;
    int access_y = wide ? 172 : 212;
    int footer_y = wide ? 198 : 246;
    int row;
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, 4, 4,
        screen_width - 8, screen_height - 8);
    kfui_text_at(renderer, view, 14, 13, "Help", accent);

    kfui_text_at(renderer, view, 14, explore_y, "Exploration", accent);
    for (row = 0; row < HELP_CONTROL_ROWS; ++row) {
        /* Rows are "keys   action": draw them as two real columns so the
         * proportional font cannot drift the action column. */
        char keys[32];
        const char *gap = strstr(controls[row], "  ");
        const char *action = gap;
        size_t length = gap ? (size_t)(gap - controls[row]) :
                        strlen(controls[row]);
        if (length >= sizeof keys) length = sizeof keys - 1u;
        memcpy(keys, controls[row], length);
        keys[length] = '\0';
        while (action && *action == ' ') ++action;
        kfui_text_at(renderer, view, body_x,
                     explore_y + heading_gap + row * step, keys, text);
        if (action)
            kfui_text_at(renderer, view, body_x + (wide ? 92 : 110),
                         explore_y + heading_gap + row * step, action,
                         text);
    }

    kfui_text_at(renderer, view, 14, battle_y, "Battle", accent);
    for (row = 0; row < HELP_BATTLE_ROWS; ++row)
        kfui_text_at(
            renderer, view, body_x,
            battle_y + heading_gap + row * step, battle_notes[row], text);

    kfui_text_at(renderer, view, 14, access_y, "Access", accent);
    kfui_text_at(renderer, view, body_x, access_y + heading_gap,
                 controller ? "Home" : "H", text);
    kfui_text_at(renderer, view, body_x + (wide ? 92 : 110),
                 access_y + heading_gap,
                 "Accessibility options", text);
    if (!controller)
        kfui_text_at(renderer, view, 14, footer_y,
                     "Mouse: wheel, click, right-click back",
                     UINT32_C(0xd8e8f0));
    kfui_text_right(
        renderer, view, screen_width - 14, footer_y,
        controller ? "X Close help" : "R Close help",
        UINT32_C(0xd8e8f0));
}

static void draw_save_browser(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    static const char *const world_names[FANTASY_WORLD_STATE_COUNT] = {
        "CROWNED", "OVERPRINT", "MANYROAD"
    };
    const game_save_preview *preview;
    char line[72];
    uint32_t minutes;
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: the card is centred on the logical canvas, so nothing lands
     * in the pillarbox on either profile. */
    int window_width = wide ? 320 : 400;
    int window_height = wide ? 190 : 230;
    int window_x = (screen_width - window_width) / 2;
    int window_y = (screen_height - window_height) / 2;
    int entry_top = wide ? 34 : 42;
    int entry_pitch = wide ? 17 : 22;
    int preview_top = wide ? 128 : 150;
    int preview_pitch = wide ? 15 : 18;
    int location_columns = wide ? 39 : 52;
    int entry_count;
    int index;

    entry_count = game->save_browser_load ?
        GAME_SAVE_ENTRY_COUNT : GAME_MANUAL_SAVE_SLOT_COUNT;
    preview = &game->save_previews[game->save_entry_cursor];
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, window_x, window_y,
        window_width, window_height);
    text_at(
        canvas, view, (float)(window_x + 13), (float)(window_y + 12),
        game->save_browser_load ? "Load game" : "Save game",
        GAME_PROFILE.accent, 1);
    for (index = 0; index < entry_count; ++index) {
        float y =
            (float)(window_y + entry_top) +
            (float)index * (float)entry_pitch;
        bool selected = index == game->save_entry_cursor;
        if (selected) {
            draw_kfui_select_row(
                renderer, view, game, (float)(window_x + 6), y - 3.0f,
                (float)(window_width - 12), 14.0f);
            draw_kfui_cursor(
                renderer, view, (float)(window_x + 9), y,
                present_color(
                    game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
        }
        (void)snprintf(
            line, sizeof line, "%-14s %s",
            game_save_entry_name(index),
            game_save_preview_status_name(
                game->save_previews[index].status));
        text_at(
            canvas, view, (float)(window_x + 23), y,
            line, selected ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    if (preview->status == GAME_SAVE_PREVIEW_VALID) {
        minutes = preview->tick / UINT32_C(3600);
        (void)snprintf(
            line, sizeof line, "LOCATION: %.*s",
            location_columns, preview->location);
        text_at(canvas, view, (float)(window_x + 13),
                (float)(window_y + preview_top), line,
                GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "ROUTE: %s  CHAPTER: %d",
            world_names[preview->world_state], preview->quest_stage);
        text_at(canvas, view, (float)(window_x + 13),
                (float)(window_y + preview_top + preview_pitch), line,
                GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "LEADER: %s  LEVEL: %d",
            game_party_name(preview->leader_roster_id),
            preview->leader_level);
        text_at(canvas, view, (float)(window_x + 13),
                (float)(window_y + preview_top + preview_pitch * 2), line,
                GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "PLAY: %u:%02u  STEPS: %u",
            minutes / UINT32_C(60), minutes % UINT32_C(60),
            preview->steps);
        text_at(canvas, view, (float)(window_x + 13),
                (float)(window_y + preview_top + preview_pitch * 3), line,
                GAME_PROFILE.text, 1);
    } else {
        (void)snprintf(
            line, sizeof line, "STATUS: %s",
            game_save_preview_status_name(preview->status));
        text_at(canvas, view, (float)(window_x + 13),
                (float)(window_y + preview_top + preview_pitch), line,
                preview->status == GAME_SAVE_PREVIEW_CORRUPT ?
                GAME_PROFILE.hazard : GAME_PROFILE.text, 1);
    }
}

static void draw_battle_settings(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    char label[48];
    char line[52];
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: derived from the logical canvas, not a fixed grid. */
    int window_width = wide ? 260 : 340;
    int window_height = wide ? 150 : 190;
    int window_x = (screen_width - window_width) / 2;
    int window_y = (screen_height - window_height) / 2;
    int row_top = wide ? 30 : 38;
    int row_pitch = wide ? 18 : 22;
    int index;

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, window_x, window_y,
        window_width, window_height);
    text_at(canvas, view, (float)(window_x + 13),
            (float)(window_y + 12), "Battle settings",
            GAME_PROFILE.accent, 1);
    for (index = 0; index < GAME_BATTLE_SETTING_COUNT; ++index) {
        float y =
            (float)(window_y + row_top) + (float)index * (float)row_pitch;
        bool selected = index == game->input_system_cursor;
        game_battle_setting_label(
            game, index, label, sizeof label);
        if (selected) {
            draw_kfui_select_row(
                renderer, view, game, (float)(window_x + 7), y - 3.0f,
                (float)(window_width - 14), 14.0f);
            draw_kfui_cursor(
                renderer, view, (float)(window_x + 9), y,
                present_color(
                    game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
        }
        (void)snprintf(line, sizeof line, "%s", label);
        text_at(
            canvas, view, (float)(window_x + 22), y,
            line, selected ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    text_at(
        canvas, view, (float)(window_x + 13),
        (float)(window_y + window_height - 26),
        "Auto battle is not offered.",
        kfui_dim_text(game), 1);
}

static void draw_settings(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    char label[48];
    char line[52];
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: derived from the logical canvas, not a fixed grid. */
    int window_width = wide ? 320 : 400;
    int window_height = wide ? 200 : 250;
    int window_x = (screen_width - window_width) / 2;
    int window_y = (screen_height - window_height) / 2;
    int row_top = wide ? 30 : 36;
    int row_pitch = wide ? 15 : 19;
    int index;

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, window_x, window_y,
        window_width, window_height);
    text_at(canvas, view, (float)(window_x + 13),
            (float)(window_y + 12), "Game settings",
            GAME_PROFILE.accent, 1);
    for (index = 0; index < GAME_SETTING_COUNT; ++index) {
        float y =
            (float)(window_y + row_top) + (float)index * (float)row_pitch;
        bool selected = index == game->input_system_cursor;
        game_setting_label(game, index, label, sizeof label);
        if (selected) {
            draw_kfui_select_row(
                renderer, view, game, (float)(window_x + 7), y - 3.0f,
                (float)(window_width - 14), 14.0f);
            draw_kfui_cursor(
                renderer, view, (float)(window_x + 9), y,
                present_color(
                    game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
        }
        (void)snprintf(line, sizeof line, "%s", label);
        text_at(
            canvas, view, (float)(window_x + 22), y,
            line, selected ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
}

static void draw_air_destinations(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    char line[48];
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: derived from the logical canvas, not a fixed grid. */
    int window_width = wide ? 320 : 400;
    int window_height = wide ? 176 : 220;
    int window_x = (screen_width - window_width) / 2;
    int window_y = (screen_height - window_height) / 2;
    int row_top = wide ? 30 : 38;
    int row_pitch = wide ? 18 : 22;
    int summary_columns = wide ? 46 : 60;
    int count = game_air_destination_menu_count(game);
    int index;

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, window_x, window_y,
        window_width, window_height);
    text_at(
        canvas, view, (float)(window_x + 13), (float)(window_y + 12),
        "Starling Kite routes",
        GAME_PROFILE.accent, 1);
    for (index = 0; index < count; ++index) {
        bool available = game_air_destination_available(game, index);
        float y =
            (float)(window_y + row_top) + (float)index * (float)row_pitch;
        bool selected = index == game->input_system_cursor;
        if (selected) {
            draw_kfui_select_row(
                renderer, view, game, (float)(window_x + 6), y - 3.0f,
                (float)(window_width - 12), 14.0f);
            draw_kfui_cursor(
                renderer, view, (float)(window_x + 8), y,
                present_color(
                    game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
        }
        (void)snprintf(
            line, sizeof line, "%-19.19s %s",
            game_air_destination_name(index),
            available ? "READY" : "LOCKED");
        text_at(
            canvas, view, (float)(window_x + 21), y,
            line, selected ?
            GAME_PROFILE.accent :
            (available ? GAME_PROFILE.text : kfui_dim_text(game)), 1);
    }
    (void)snprintf(
        line, sizeof line, "%.*s", summary_columns,
        game_air_destination_text(game, game->input_system_cursor));
    text_at(
        canvas, view, (float)(window_x + 13),
        (float)(window_y + window_height - 26),
        line, GAME_PROFILE.text, 1);
}

/*
 * Spec 10.5 dialogue plumbing.
 *
 * Four defects are addressed together because they share one clock:
 *   - no text reveal at all (game->message_speed was never read here);
 *   - silent text loss (a 3-line cap with a 40-character truncation
 *     fallback that threw the `complete` flag away);
 *   - a continuation prompt that was the menu selection cursor, drawn
 *     unconditionally and never blinking;
 *   - character-counted wrapping against a proportional font.
 */
#define DIALOGUE_BODY_LINES 4u
#define DIALOGUE_MAX_LINES 12u
#define DIALOGUE_PAGE_HOLD_TICKS 96
#define DIALOGUE_SENTENCE_PAUSE 10
#define DIALOGUE_CLAUSE_PAUSE 5
#define DIALOGUE_BLINK_TICKS UINT32_C(20)

/*
 * Pixel-aware wrapping. game_localization_wrap counts characters, but the
 * face is proportional -- kfui_glyph_bounds gives 'W'/'M' a 6px advance and
 * 'i'/'l' 2-3px -- so a 40-column line of wide glyphs measures about 240px
 * against roughly 238px of inner window width and overruns the frame. This
 * measures each candidate line with the same advance table the blitter uses.
 *
 * `consumed` reports how many bytes were laid out so a caller can page the
 * remainder instead of discarding it.
 */
static size_t kfui_wrap_pixels(
    const char *text, int pixel_width,
    char lines[][GAME_LOCALIZATION_LINE_BYTES], size_t line_capacity,
    size_t *consumed)
{
    size_t count = 0u;
    size_t cursor = 0u;
    size_t length;
    if (consumed) *consumed = 0u;
    if (!text || !lines || line_capacity == 0u || pixel_width < 8)
        return 0u;
    length = strlen(text);
    while (cursor < length && count < line_capacity) {
        size_t take = 0u;
        size_t wrap_point = 0u;
        size_t emit;
        int width = 0;
        while (cursor < length && text[cursor] == ' ') ++cursor;
        if (cursor >= length) break;
        while (cursor + take < length &&
               take + 1u < GAME_LOCALIZATION_LINE_BYTES) {
            unsigned char glyph = (unsigned char)text[cursor + take];
            int advance = kfui_glyph_bounds(glyph, NULL, NULL);
            /* kfui_text_width drops the trailing inter-glyph gap. */
            if (width + advance - 1 > pixel_width) break;
            width += advance;
            ++take;
            if (glyph == (unsigned char)' ') wrap_point = take;
        }
        if (cursor + take < length && wrap_point > 0u) take = wrap_point;
        if (take == 0u) take = 1u;
        emit = take;
        while (emit > 0u && text[cursor + emit - 1u] == ' ') --emit;
        (void)memcpy(lines[count], text + cursor, emit);
        lines[count][emit] = '\0';
        cursor += take;
        ++count;
    }
    while (cursor < length && text[cursor] == ' ') ++cursor;
    if (consumed) *consumed = cursor;
    return count;
}

/* Spec 10.5 punctuation pauses, expressed as extra reveal budget spent
 * after the glyph has already appeared. */
static int dialogue_glyph_cost(unsigned char glyph)
{
    if (glyph == (unsigned char)'.' || glyph == (unsigned char)'!' ||
        glyph == (unsigned char)'?')
        return 1 + DIALOGUE_SENTENCE_PAUSE;
    if (glyph == (unsigned char)',' || glyph == (unsigned char)':' ||
        glyph == (unsigned char)';')
        return 1 + DIALOGUE_CLAUSE_PAUSE;
    return 1;
}

/* message_speed is 0..4 and saved; 4 is the instant setting, reported as a
 * zero numerator so callers can branch once. */
static void dialogue_reveal_rate(const game_state *game,
                                 int *numerator, int *denominator)
{
    static const int numerators[5] = {1, 1, 1, 2, 0};
    static const int denominators[5] = {3, 2, 1, 1, 1};
    int speed = game ? game->message_speed : 2;
    if (speed < 0) speed = 0;
    if (speed > 4) speed = 4;
    *numerator = numerators[speed];
    *denominator = denominators[speed];
}

static int dialogue_span_cost(
    char lines[][GAME_LOCALIZATION_LINE_BYTES],
    size_t first, size_t count)
{
    int cost = 0;
    size_t line;
    for (line = first; line < first + count; ++line) {
        const char *cursor = lines[line];
        while (*cursor != '\0')
            cost += dialogue_glyph_cost((unsigned char)*cursor++);
    }
    return cost;
}

typedef struct dialogue_layout {
    char lines[DIALOGUE_MAX_LINES][GAME_LOCALIZATION_LINE_BYTES];
    size_t line_count;
    size_t first_line;   /* first line of the visible page          */
    size_t page_lines;   /* lines on the visible page               */
    int page;
    int page_count;
    int revealed;        /* glyphs of the page currently drawn      */
    int page_glyphs;     /* glyphs the page holds in total          */
    bool page_complete;
} dialogue_layout;

static void dialogue_build_layout(
    const game_state *game, const char *body, int pixel_width,
    dialogue_layout *out)
{
    size_t consumed = 0u;
    size_t line;
    int numerator;
    int denominator;
    int elapsed;
    int budget;
    int used = 0;
    (void)memset(out, 0, sizeof *out);
    out->line_count = kfui_wrap_pixels(
        body, pixel_width, out->lines, DIALOGUE_MAX_LINES, &consumed);
    if (out->line_count == 0u) {
        out->line_count = 1u;
        out->lines[0][0] = '\0';
    }
    out->page_count = (int)(
        (out->line_count + DIALOGUE_BODY_LINES - 1u) /
        DIALOGUE_BODY_LINES);
    dialogue_reveal_rate(game, &numerator, &denominator);
    elapsed = (int)(game->tick - game->message_tick);
    if (elapsed < 0) elapsed = 0;
    /*
     * Pages advance on the same clock that reveals them: a page holds for
     * DIALOGUE_PAGE_HOLD_TICKS once it is fully revealed and the last page
     * then waits for the player. No save-visible page cursor is needed.
     */
    out->page = 0;
    while (out->page + 1 < out->page_count) {
        size_t first = (size_t)out->page * DIALOGUE_BODY_LINES;
        size_t count = out->line_count - first;
        int cost;
        int ticks;
        if (count > DIALOGUE_BODY_LINES) count = DIALOGUE_BODY_LINES;
        cost = dialogue_span_cost(out->lines, first, count);
        ticks =
            numerator == 0 ? 0 : cost * denominator / numerator;
        ticks += DIALOGUE_PAGE_HOLD_TICKS;
        if (elapsed < ticks) break;
        elapsed -= ticks;
        out->page++;
    }
    out->first_line = (size_t)out->page * DIALOGUE_BODY_LINES;
    out->page_lines = out->line_count - out->first_line;
    if (out->page_lines > DIALOGUE_BODY_LINES)
        out->page_lines = DIALOGUE_BODY_LINES;
    out->page_glyphs = 0;
    for (line = out->first_line;
         line < out->first_line + out->page_lines; ++line)
        out->page_glyphs += (int)strlen(out->lines[line]);
    budget =
        numerator == 0 ? INT_MAX : elapsed * numerator / denominator;
    out->revealed = 0;
    for (line = out->first_line;
         line < out->first_line + out->page_lines; ++line) {
        const char *cursor = out->lines[line];
        while (*cursor != '\0') {
            if (used >= budget) break;
            used += dialogue_glyph_cost((unsigned char)*cursor++);
            out->revealed++;
        }
        if (used >= budget) break;
    }
    out->page_complete = out->revealed >= out->page_glyphs;
}

/*
 * Spec 10.5 continuation prompt: a distinct 8x8 double chevron, not the 7x8
 * draw_kfui_cursor selection glyph. Shown only once the page is fully
 * revealed so "still printing" and "waiting for you" read differently.
 */
static void draw_kfui_continue_chevron(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    int x, int y, uint32_t color)
{
    static const uint8_t chevron[8] = {
        UINT8_C(0xc3), UINT8_C(0x66), UINT8_C(0x3c), UINT8_C(0x18),
        UINT8_C(0xc3), UINT8_C(0x66), UINT8_C(0x3c), UINT8_C(0x18)
    };
    draw_kfui_mask8(renderer, view, chevron, x, y, color);
}

static void draw_dialogue(ki_td_soft_renderer *renderer,
                          const ki_td_view *view,
                          const game_state *game,
                          const game_graphics *graphics)
{
    char header[40];
    dialogue_layout layout;
    const char *body = game->message;
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /*
     * Spec 10.5: the default window occupies the lower quarter of the canvas
     * (the retired contract said 56-64 rows of 224; 76 of 270 is the same
     * share), and the four body lines sit on a pitch that fills it.
     */
    int window_height = wide ? 62 : 76;
    int line_step = wide ? 12 : 15;
    int window_x = wide ? 4 : 6;
    int window_width = screen_width - window_x * 2;
    int window_y = screen_height - window_height - (wide ? 4 : 6);
    int text_x = window_x + (wide ? 8 : 12);
    /* The right gutter carries the page scrollbar and the prompt. */
    int pixel_width = window_width - (wide ? 25 : 36);
    int drawn = 0;
    size_t line;
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    const char *speaker_name = game_dialogue_speaker_name(game);
    int tab_width;
    int tab_y;
    if (speaker_name) {
        size_t name_length = strlen(speaker_name);
        (void)snprintf(header, sizeof header, "%s", speaker_name);
        if (strncmp(body, speaker_name, name_length) == 0 &&
            body[name_length] == ':') {
            body += name_length + 1u;
            while (*body == ' ') ++body;
        }
    } else {
        (void)snprintf(header, sizeof header, "Narrator");
    }
    dialogue_build_layout(game, body, pixel_width, &layout);
    draw_kfui_window(
        renderer, view, game, window_x, window_y, window_width,
        window_height);
    /*
     * Spec 10.5 allows the speaker on the first body line or in a compact
     * integrated tab. The tab is what buys the fourth body line back.
     */
    tab_width = kfui_text_width(header) + 16;
    if (tab_width < 48) tab_width = 48;
    if (tab_width > window_width - 16) tab_width = window_width - 16;
    tab_y = window_y - 10;
    draw_kfui_tab(
        renderer, view, game, window_x + 10, tab_y, tab_width, 13, true);
    kfui_text_at(
        renderer, view, window_x + 17, tab_y + 4, header, accent);
    for (line = 0u; line < layout.page_lines; ++line) {
        char visible[GAME_LOCALIZATION_LINE_BYTES];
        const char *source = layout.lines[layout.first_line + line];
        int length = (int)strlen(source);
        int show = layout.revealed - drawn;
        if (show < 0) show = 0;
        if (show > length) show = length;
        drawn += length;
        if (show == 0) break;
        (void)snprintf(visible, sizeof visible, "%.*s", show, source);
        kfui_text_at(
            renderer, view, text_x,
            window_y + 10 + (int)line * line_step,
            visible, text);
    }
    if (layout.page_count > 1)
        draw_kfui_scrollbar(
            renderer, view, game, window_x + window_width - 12,
            window_y + 8, window_height - 16,
            (int)layout.line_count, (int)DIALOGUE_BODY_LINES,
            (int)layout.first_line);
    /*
     * Blink so a fully revealed page is distinguishable from one still
     * printing; reduced motion freezes the prompt on rather than losing it.
     */
    if (layout.page_complete &&
        (game->accessibility_mode == GAME_ACCESSIBILITY_REDUCED_MOTION ||
         ((game->tick / DIALOGUE_BLINK_TICKS) & UINT32_C(1)) == 0u))
    {
        int x = window_x + window_width - 26;
        int y = window_y + window_height - 16;
        bool more = layout.first_line + layout.page_lines < layout.line_count;
        if (game->accessibility_mode == GAME_ACCESSIBILITY_HIGH_CONTRAST ||
            !draw_native_atlas_cell(
                renderer, view, graphics, GAME_ATLAS_INTERFACE,
                more ? 1 : 0, 3, (float)x, (float)y, 8, 8, 1.0f))
            draw_kfui_continue_chevron(renderer, view, x, y, accent);
    }
}

static void draw_event_choice(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              const game_state *game)
{
    const char *separator = strchr(game->message, '|');
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    int window_width = wide ? 260 : 320;
    int window_height = wide ? 80 : 92;
    int window_x = (screen_width - window_width) / 2;
    int window_y = (screen_height - window_height) / 2;
    int first_row = wide ? 26 : 32;
    int row_gap = wide ? 24 : 30;
    char first[48];
    char second[48];
    size_t first_length =
        separator ? (size_t)(separator - game->message) :
        strlen(game->message);
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    if (first_length >= sizeof first) first_length = sizeof first - 1u;
    (void)snprintf(first, sizeof first, "%.*s",
                   (int)first_length, game->message);
    (void)snprintf(second, sizeof second, "%.45s",
                   separator ? separator + 1 : "Continue");
    draw_kfui_window(
        renderer, view, game, window_x, window_y,
        window_width, window_height);
    kfui_text_at(
        renderer, view, window_x + 11, window_y + 11, "Choose", accent);
    draw_kfui_select_row(
        renderer, view, game, (float)(window_x + 7),
        (float)(window_y + first_row - 3 +
                (game->event_choice == 0 ? 0 : row_gap)),
        (float)(window_width - 14), 16.0f);
    draw_kfui_cursor(
        renderer, view, (float)(window_x + 9),
        (float)(window_y + first_row +
                (game->event_choice == 0 ? 0 : row_gap)), accent);
    kfui_text_at(
        renderer, view, window_x + 21, window_y + first_row, first, text);
    kfui_text_at(
        renderer, view, window_x + 21, window_y + first_row + row_gap,
        second, text);
}

static void draw_event_wait(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const game_state *game)
{
    int window_width = 150;
    int window_height = 34;
    int window_x = (presentation_width(game) - window_width) / 2;
    int window_y = (presentation_height(game) - window_height) / 2;
    draw_kfui_window(
        renderer, view, game, window_x, window_y,
        window_width, window_height);
    kfui_text_at(
        renderer, view, window_x + 32, window_y + 13, "Please wait...",
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
}

static size_t wrap_text(
                        const char *text,
                        char lines[][GAME_LOCALIZATION_LINE_BYTES],
                        size_t capacity, size_t width)
{
    bool complete = false;
    return game_localization_wrap(
        text, width, capacity, lines, &complete);
}

static void append_large_text(
    char *text, size_t text_size, const char *value)
{
    size_t used;
    if (!text || text_size == 0u || !value || value[0] == '\0')
        return;
    used = strlen(text);
    if (used >= text_size - 1u) return;
    (void)snprintf(
        text + used, text_size - used, "%s%s",
        used > 0u ? "  " : "", value);
}

static size_t large_text_wrap(
    const char *body,
    char lines[][GAME_LOCALIZATION_LINE_BYTES],
    size_t capacity)
{
    bool complete = false;
    size_t count = game_localization_wrap(
        body, LARGE_TEXT_COLUMNS, capacity, lines, &complete);
    if (complete && count > 0u) return count;
    if (count == 0u && capacity > 0u) {
        (void)snprintf(lines[0], GAME_LOCALIZATION_LINE_BYTES, "NO DETAILS");
        return 1u;
    }
    if (capacity > 0u)
        (void)snprintf(
            lines[capacity - 1u], GAME_LOCALIZATION_LINE_BYTES,
            "MORE TEXT UNAVAILABLE");
    return capacity;
}

static void draw_large_text_card(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const char *title, const char *body,
    int page, int page_count, int lines_per_page)
{
    char lines[16][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    char footer[32];
    size_t line_count;
    size_t start = 0u;
    size_t visible = LARGE_TEXT_CARD_LINES;
    size_t line;
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    if (!renderer || !view || !game || !title || !body) return;
    line_count = large_text_wrap(body, lines, 16u);
    if (lines_per_page > 0) {
        visible = (size_t)lines_per_page;
        if (page < 0) page = 0;
        if (page_count < 1) page_count = 1;
        if (page >= page_count) page = page_count - 1;
        start = (size_t)page * visible;
    } else {
        if (page_count < 1) page_count = 1;
        if (page < 0) page = 0;
        if (page >= page_count) page = page_count - 1;
    }
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, 6, 6,
        GAME_ACCESSIBILITY_LOGICAL_WIDTH - 12,
        GAME_ACCESSIBILITY_LOGICAL_HEIGHT - 12);
    text_at(
        ki_td_soft_canvas(renderer), view, 16.0f, 15.0f,
        title, accent, 2);
    for (line = 0u;
         line < visible && start + line < line_count;
         ++line)
        text_at(
            ki_td_soft_canvas(renderer), view,
            16.0f, 40.0f + (float)line * 18.0f,
            lines[start + line], text, 2);
    (void)snprintf(
        footer, sizeof footer, "PAGE %d / %d",
        page + 1, page_count);
    text_at(
        ki_td_soft_canvas(renderer), view, 16.0f, 188.0f,
        footer, accent, 2);
}

static bool large_text_content(
    const game_state *game, char *title, size_t title_size,
    char *body, size_t body_size, int *page, int *page_count,
    int *lines_per_page)
{
    static const char *const system_details[GAME_SYSTEM_MENU_COUNT] = {
        "Return to the field.",
        "Write the current state to a manual slot.",
        "Restore a manual, autosave, or recovery entry.",
        "Use ordinary goods and choose their recipient.",
        "Review permanent key goods and covenant leaves.",
        "Review discovered leads, history, enemies, and tutorials.",
        "Adjust presentation, timing, encounters, and audio.",
        "Adjust Active or Wait timing and command memory.",
        "Leave Kilix Fantasy."
    };
    static const char *const setting_details[GAME_SETTING_COUNT] = {
        "Choose standard, high contrast, reduced motion, or large text.",
        "Choose standard, reduced, or disabled flashes.",
        "Choose standard, reduced, or disabled random encounters.",
        "Choose automatic, one, two, or three times display scale.",
        "Add shapes to color and text cues.",
        "Adjust deterministic battle readiness speed.",
        "Adjust dialogue and message reveal speed.",
        "Adjust the independent music bus.",
        "Adjust the independent effects and interface bus.",
        "Adjust the independent ambience bus.",
        "Story softens foes; Veteran sharpens them. Rewards never change."
    };
    static const char *const battle_setting_details[
        GAME_BATTLE_SETTING_COUNT] = {
        "Choose Active pressure or Wait during detailed selection.",
        "Pause when an ally becomes ready.",
        "Remember each roster member's last command.",
        "Remember targets, abilities, and signature input.",
        "Require a second confirmation before committing a turn."
    };
    char line[160];
    if (!game || !title || title_size == 0u ||
        !body || body_size == 0u || !page || !page_count ||
        !lines_per_page)
        return false;
    title[0] = '\0';
    body[0] = '\0';
    *page = 0;
    *page_count = 1;
    *lines_per_page = 0;

    if (game->input_system_open == GAME_INPUT_OVERLAY_SYSTEM) {
        int selected = game->input_system_cursor;
        (void)snprintf(title, title_size, "SYSTEM MENU");
        (void)snprintf(
            body, body_size, "%s. %s",
            game_system_menu_name(selected), system_details[selected]);
        *page = selected;
        *page_count = GAME_SYSTEM_MENU_COUNT;
        return true;
    }
    if (game->input_system_open == GAME_INPUT_OVERLAY_HELP) {
        static const char *const help_pages[2] = {
            "EXPLORATION. Directions move. Confirm interacts. Cancel opens "
            "System. Menu opens party information. Directions change these "
            "Help pages.",
            "BATTLE. Choose a command when a ready gauge fills. Wait pauses "
            "during detailed lists. System contains save, recovery, display, "
            "timing, encounter, and audio options."
        };
        int selected = game->accessibility_page & 1;
        (void)snprintf(title, title_size, "HELP");
        (void)snprintf(body, body_size, "%s", help_pages[selected]);
        *page = selected;
        *page_count = 2;
        return true;
    }
    if (game->input_system_open ==
            GAME_INPUT_OVERLAY_SAVE_BROWSER) {
        const game_save_preview *preview =
            &game->save_previews[game->save_entry_cursor];
        int entries = game->save_browser_load ?
            GAME_SAVE_ENTRY_COUNT : GAME_MANUAL_SAVE_SLOT_COUNT;
        (void)snprintf(
            title, title_size, "%s GAME",
            game->save_browser_load ? "LOAD" : "SAVE");
        (void)snprintf(
            body, body_size, "%s. Status %s.",
            game_save_entry_name(game->save_entry_cursor),
            game_save_preview_status_name(preview->status));
        if (preview->status == GAME_SAVE_PREVIEW_VALID) {
            (void)snprintf(
                line, sizeof line,
                "Location %s. Chapter %d. Leader %s, level %d. "
                "Steps %u.",
                preview->location, preview->quest_stage,
                game_party_name(preview->leader_roster_id),
                preview->leader_level, preview->steps);
            append_large_text(body, body_size, line);
        }
        *page = game->save_entry_cursor;
        *page_count = entries;
        return true;
    }
    if (game->input_system_open ==
            GAME_INPUT_OVERLAY_FIELD_GUIDE) {
        game_field_guide_page guide_page =
            (game_field_guide_page)game->field_guide_page;
        game_field_guide_view entry;
        int count = game_field_guide_entry_count(game, guide_page);
        (void)snprintf(
            title, title_size, "%s",
            game_field_guide_page_name((int)guide_page));
        if (count > 0 && game_field_guide_entry_at(
                game, guide_page, game->field_guide_cursor, &entry)) {
            (void)snprintf(
                body, body_size, "%s. %s. %s. %s",
                entry.title, entry.status,
                entry.location[0] != '\0' ? entry.location :
                "No location", entry.detail);
            *page = game->field_guide_cursor;
            *page_count = count;
        } else {
            (void)snprintf(body, body_size, "No discovered records.");
        }
        return true;
    }
    if (game->input_system_open ==
            GAME_INPUT_OVERLAY_BATTLE_SETTINGS) {
        int selected = game->input_system_cursor;
        game_battle_setting_label(
            game, selected, line, sizeof line);
        (void)snprintf(title, title_size, "BATTLE SETTINGS");
        (void)snprintf(
            body, body_size, "%s. %s",
            line, battle_setting_details[selected]);
        *page = selected;
        *page_count = GAME_BATTLE_SETTING_COUNT;
        return true;
    }
    if (game->input_system_open == GAME_INPUT_OVERLAY_SETTINGS) {
        int selected = game->input_system_cursor;
        game_setting_label(game, selected, line, sizeof line);
        (void)snprintf(title, title_size, "GAME SETTINGS");
        (void)snprintf(
            body, body_size, "%s. %s",
            line, setting_details[selected]);
        *page = selected;
        *page_count = GAME_SETTING_COUNT;
        return true;
    }
    if (game->input_system_open ==
            GAME_INPUT_OVERLAY_AIR_DESTINATIONS) {
        int selected = game->input_system_cursor;
        int count = game_air_destination_menu_count(game);
        (void)snprintf(title, title_size, "STARLING ROUTES");
        (void)snprintf(
            body, body_size, "%s. %s. %s",
            game_air_destination_name(selected),
            game_air_destination_available(game, selected) ?
            "Ready" : "Locked",
            game_air_destination_text(game, selected));
        *page = selected;
        *page_count = count > 0 ? count : 1;
        return true;
    }

    if (game->mode == GAME_MODE_DIALOGUE) {
        const char *dialogue = game->message;
        const char *speaker_name =
            game_dialogue_speaker_name(game);
        char wrapped[8][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
        size_t line_count;
        if (speaker_name) {
            size_t name_length = strlen(speaker_name);
            (void)snprintf(title, title_size, "%s", speaker_name);
            if (strncmp(dialogue, speaker_name, name_length) == 0 &&
                dialogue[name_length] == ':') {
                dialogue += name_length + 1u;
                while (*dialogue == ' ') ++dialogue;
            }
        } else {
            (void)snprintf(title, title_size, "NARRATOR");
        }
        (void)snprintf(body, body_size, "%s", dialogue);
        line_count = large_text_wrap(dialogue, wrapped, 8u);
        *page_count = (int)(
            (line_count + LARGE_TEXT_DIALOGUE_LINES - 1u) /
            LARGE_TEXT_DIALOGUE_LINES);
        *page = game->accessibility_page;
        *lines_per_page = (int)LARGE_TEXT_DIALOGUE_LINES;
        return true;
    }
    if (game->mode == GAME_MODE_CHOICE) {
        const char *separator = strchr(game->message, '|');
        const char *choice =
            game->event_choice == 0 ? game->message :
            (separator ? separator + 1 : "Continue");
        size_t length =
            game->event_choice == 0 && separator ?
            (size_t)(separator - game->message) : strlen(choice);
        (void)snprintf(title, title_size, "CHOOSE");
        (void)snprintf(
            body, body_size, "%.*s. Confirm this choice.",
            (int)length, choice);
        *page = game->event_choice;
        *page_count = 2;
        return true;
    }
    if (game->mode == GAME_MODE_EVENT) {
        (void)snprintf(title, title_size, "STORY EVENT");
        (void)snprintf(body, body_size, "Please wait.");
        return true;
    }
    if (game->mode == GAME_MODE_INVENTORY) {
        int count = game_inventory_carried_count(game);
        int selected =
            count > 0 ? game_inventory_item_at(game, game->menu_index) : -1;
        (void)snprintf(title, title_size, "ITEMS");
        if (selected >= 0) {
            /* Same spec 10.4 correction as draw_inventory: state the
             * item's target family and whether it is available now, not
             * the ally the cursor happens to hold. */
            (void)snprintf(
                body, body_size, "%s. Quantity %d. Target %s. %s%s",
                game_item_name(selected), game->inventory[selected],
                game_item_target_name(selected),
                game_item_can_use(
                    game, selected, false, game->menu_slot) ?
                    "" : "Unavailable here. ",
                game_item_description(selected));
            *page = game->menu_index;
            *page_count = count;
        } else {
            (void)snprintf(body, body_size, "No ordinary goods carried.");
        }
        return true;
    }
    if (game->mode == GAME_MODE_PROTECTED_LEDGER) {
        fantasy_protected_record_kind kind =
            (fantasy_protected_record_kind)game->menu_index;
        int count = game_protected_record_count(kind);
        bool owned =
            game_protected_record_owned(game, kind, game->menu_slot);
        (void)snprintf(
            title, title_size, "%s",
            kind == FANTASY_PROTECTED_KEY_GOOD ?
            "KEY GOODS" : "COVENANTS");
        (void)snprintf(
            body, body_size, "%s. %s",
            owned ? game_protected_record_name(kind, game->menu_slot) :
            "Undiscovered record",
            owned ? game_protected_record_description(
                kind, game->menu_slot) :
            "This protected record has not been discovered.");
        *page = game->menu_slot;
        *page_count = count > 0 ? count : 1;
        return true;
    }
    if (game->mode == GAME_MODE_SHOP) {
        int count = game_shop_listing_count(game);
        (void)snprintf(
            title, title_size, "%s",
            game_shop_is_selling(game) ? "SELL" : "BUY");
        if (count > 0) {
            int selected = game->menu_index;
            int item = game_shop_listing_item(game, selected);
            (void)snprintf(
                body, body_size,
                "%s. Price %d marks. Owned %d. %s. %s",
                game_shop_listing_name(game, selected),
                game_shop_listing_price(game, selected),
                game_shop_listing_owned(game, selected),
                game_shop_listing_available(game, selected) ?
                "Available" : "Unavailable",
                item >= 0 ? game_item_description(item) :
                "Compare this equipment with the active loadout.");
            *page = selected;
            *page_count = count;
        } else {
            (void)snprintf(body, body_size, "No goods available.");
        }
        return true;
    }
    if (game->mode == GAME_MODE_MENU) {
        fantasy_party_information_page information_page =
            game_party_information_page(game);
        int detail_page = game->accessibility_page & 3;
        int information_line;
        (void)snprintf(
            title, title_size, "%s",
            game_party_information_page_name(information_page));
        (void)snprintf(
            body, body_size, "%s.",
            game_active_party_name(game, game->menu_index));
        for (information_line = detail_page * 2;
             information_line < detail_page * 2 + 2;
             ++information_line)
            if (game_party_information_line(
                    game, information_line, line, sizeof line))
                append_large_text(body, body_size, line);
        *page = detail_page;
        *page_count = 4;
        return true;
    }
    if (game->mode == GAME_MODE_FORMATION) {
        const fantasy_party_member *member =
            &game->party[game->formation_slot];
        (void)snprintf(title, title_size, "FORMATION");
        (void)snprintf(
            body, body_size,
            "Slot %d holds %s in the %s row. Candidate %s. "
            "Confirm assigns. Detail changes row.",
            game->formation_slot + 1,
            game_active_party_name(game, game->formation_slot),
            member->row == 0 ? "front" : "back",
            game_party_name(game->formation_cursor));
        *page = game->formation_slot;
        *page_count = FANTASY_PARTY_COUNT;
        return true;
    }
    if (game->mode == GAME_MODE_CHRONICLE) {
        const fantasy_cinematic_data *cinematic =
            game_cinematic_at(game->chronicle_cursor);
        if (!cinematic) return false;
        (void)snprintf(title, title_size, "CHRONICLE");
        (void)snprintf(
            body, body_size, "%s. %s. %s says: %s",
            cinematic->title, cinematic->location,
            cinematic->pages[game->chronicle_page].speaker,
            cinematic->pages[game->chronicle_page].body);
        *page = game->chronicle_page;
        *page_count = cinematic->page_count;
        return true;
    }
    return false;
}

static void draw_large_text_focus(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game)
{
    char title[40];
    char body[512];
    int page;
    int page_count;
    int lines_per_page;
    if (!game ||
        game->accessibility_mode != GAME_ACCESSIBILITY_LARGE_TEXT ||
        !large_text_content(
            game, title, sizeof title, body, sizeof body,
            &page, &page_count, &lines_per_page))
        return;
    draw_large_text_card(
        renderer, view, game, title, body,
        page, page_count, lines_per_page);
}

static void draw_large_text_battle_focus(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game)
{
    char heading[40];
    char actor[48];
    char target[48];
    const char *selection;
    int party_index;
    int page = 0;
    int pages = 1;
    uint32_t accent;
    uint32_t text;
    if (!renderer || !view || !game ||
        game->accessibility_mode != GAME_ACCESSIBILITY_LARGE_TEXT ||
        game->mode != GAME_MODE_ENCOUNTER)
        return;
    selection = game_command_name(
        (fantasy_command)game->input_command_cursor);
    if (game->atb_context == FANTASY_ATB_CONTEXT_ABILITY_LIST) {
        if (game->input_command_cursor == FANTASY_COMMAND_MAGIC)
            selection = game_spell_name(game->selected_spell);
        else if (game->input_command_cursor == FANTASY_COMMAND_ITEM)
            selection = game_item_name(game->selected_item);
        else if (game->input_command_cursor == FANTASY_COMMAND_SUMMON)
            selection = game_summon_name(game->selected_summon);
        else
            selection = game_unique_command_name(
                game, game->active_member);
    } else if (game->atb_context ==
               FANTASY_ATB_CONTEXT_TARGET_SELECT) {
        selection = "CHOOSE TARGET";
    } else {
        page = game->input_command_cursor;
        pages = FANTASY_COMMAND_COUNT;
    }
    party_index =
        game->active_member >= 0 &&
        game->active_member < FANTASY_PARTY_COUNT ?
        game->active_member : 0;
    (void)snprintf(
        heading, sizeof heading, "%.18s %d/%d",
        selection, page + 1, pages);
    (void)snprintf(
        actor, sizeof actor, "%.10s HP %d/%d",
        game_active_party_name(game, party_index),
        game->party[party_index].hp,
        game->party[party_index].max_hp);
    if (game->selected_enemy >= 0 &&
        game->selected_enemy < game->enemy_count)
        (void)snprintf(
            target, sizeof target, "TARGET %.14s",
            game_enemy_name(
                game->enemies[game->selected_enemy].kind));
    else if (game->selected_party >= 0 &&
             game->selected_party < FANTASY_PARTY_COUNT)
        (void)snprintf(
            target, sizeof target, "TARGET %.14s",
            game_active_party_name(game, game->selected_party));
    else
        (void)snprintf(target, sizeof target, "TARGET NONE");
    accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    text =
        present_color(game, UINT32_C(0xffffff), UINT32_C(0xffffff));
    ki_td_soft_fill_rect(
        renderer, view, 0.0f, 140.0f,
        (float)GAME_ACCESSIBILITY_LOGICAL_WIDTH, 76.0f,
        GAME_PROFILE.background, 1.0f);
    draw_kfui_window(
        renderer, view, game, 4, 142,
        GAME_ACCESSIBILITY_LOGICAL_WIDTH - 8, 70);
    text_at(
        ki_td_soft_canvas(renderer), view, 12.0f, 149.0f,
        heading, accent, 2);
    text_at(
        ki_td_soft_canvas(renderer), view, 12.0f, 171.0f,
        actor, text, 2);
    text_at(
        ki_td_soft_canvas(renderer), view, 12.0f, 193.0f,
        target, text, 2);
}

static void draw_field_guide(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    /* Spec 5.2: two tab rulers, one per logical canvas, so no tab lands in
     * the pillarbox on either profile. */
    static const float wide_tab_x[GAME_FIELD_GUIDE_PAGE_COUNT] = {
        24.0f, 110.0f, 196.0f, 288.0f
    };
    static const float compact_tab_x[GAME_FIELD_GUIDE_PAGE_COUNT] = {
        22.0f, 132.0f, 242.0f, 362.0f
    };
    game_field_guide_page page =
        (game_field_guide_page)game->field_guide_page;
    game_field_guide_view entry;
    char line[56];
    char lines[5][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    bool wide = uses_large_text_canvas(game);
    const float *tab_x = wide ? wide_tab_x : compact_tab_x;
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    int window_x = wide ? 12 : 8;
    int window_width = screen_width - window_x * 2;
    int window_height = screen_height - 16;
    int tab_y = wide ? 30 : 36;
    int summary_y = wide ? 44 : 54;
    int first_row_y = wide ? 58 : 70;
    int row_pitch = wide ? 11 : 14;
    int detail_y = wide ? 142 : 178;
    int detail_lines = wide ? 3 : 5;
    int title_columns = wide ? 47 : 70;
    int status_columns = wide ? 16 : 20;
    int location_columns = wide ? 32 : 44;
    int entry_columns = wide ? 31 : 52;
    int count = game_field_guide_entry_count(game, page);
    int start = game->field_guide_cursor - 3;
    int page_index;
    int row;

    if (start < 0) start = 0;
    if (start + 7 > count) start = count > 7 ? count - 7 : 0;
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, window_x, 8, window_width, window_height);
    text_at(
        canvas, view, (float)(window_x + 12), 17.0f, "FIELD GUIDE",
        GAME_PROFILE.accent, 1);
    for (page_index = 0;
         page_index < GAME_FIELD_GUIDE_PAGE_COUNT; ++page_index)
        text_at(
            canvas, view, tab_x[page_index], (float)tab_y,
            game_field_guide_page_name(page_index),
            page_index == game->field_guide_page ?
            GAME_PROFILE.accent : kfui_dim_text(game), 1);
    (void)snprintf(
        line, sizeof line, "%s   %d discovered",
        game_field_guide_page_name((int)page), count);
    text_at(
        canvas, view, (float)(window_x + 12), (float)summary_y, line,
        kfui_dim_text(game), 1);
    if (count == 0) {
        text_at(
            canvas, view, (float)(window_x + 18),
            (float)(first_row_y + row_pitch),
            "NO DISCOVERED RECORDS ON THIS PAGE.",
            GAME_PROFILE.text, 1);
    } else {
        for (row = 0; row < 7 && start + row < count; ++row) {
            int visible = start + row;
            uint32_t color;
            if (!game_field_guide_entry_at(
                    game, page, visible, &entry))
                continue;
            color = visible == game->field_guide_cursor ?
                GAME_PROFILE.accent : GAME_PROFILE.text;
            if (visible == game->field_guide_cursor) {
                draw_kfui_select_row(
                    renderer, view, game, (float)(window_x + 5),
                    (float)(first_row_y - 3 + row * row_pitch),
                    (float)(window_width - 10),
                    (float)(row_pitch - 1));
                draw_kfui_cursor(
                    renderer, view, (float)(window_x + 8),
                    (float)(first_row_y + row * row_pitch),
                    present_color(
                        game, UINT32_C(0xffe46b),
                        UINT32_C(0xffffff)));
            }
            (void)snprintf(
                line, sizeof line, "%-9.9s %.*s",
                entry.status, entry_columns, entry.title);
            text_at(
                canvas, view, (float)(window_x + 20),
                (float)(first_row_y + row * row_pitch),
                line, color, 1);
        }
        /* Spec 10.1: a paged list states its position. Drawn after the
         * rows so the bar stays chrome above the highlight; the helper
         * draws nothing while the whole page already fits. */
        draw_kfui_scrollbar(
            renderer, view, game, window_x + window_width - 10,
            first_row_y - 4, row_pitch * 7, count, 7, start);
        if (game_field_guide_entry_at(
                game, page, game->field_guide_cursor, &entry)) {
            (void)snprintf(
                line, sizeof line, "%.*s", title_columns, entry.title);
            text_at(
                canvas, view, (float)(window_x + 12), (float)detail_y,
                line, GAME_PROFILE.accent, 1);
            if (entry.location[0] != '\0') {
                (void)snprintf(
                    line, sizeof line, "%.*s   %.*s",
                    status_columns, entry.status,
                    location_columns, entry.location);
            } else {
                (void)snprintf(
                    line, sizeof line, "%s", entry.status);
            }
            if (entry.progress_total > 1) {
                size_t used = strlen(line);
                if (used < sizeof line)
                    (void)snprintf(
                        line + used, sizeof line - used,
                        "   %d/%d", entry.progress,
                        entry.progress_total);
            }
            text_at(
                canvas, view, (float)(window_x + 12),
                (float)(detail_y + (wide ? 13 : 17)), line,
                strcmp(entry.status, "CRITICAL") == 0 ?
                GAME_PROFILE.hazard : GAME_PROFILE.text, 1);
            line_count = wrap_text(
                entry.detail, lines, (size_t)detail_lines,
                wide ? 38u : 62u);
            for (row = 0; row < (int)line_count; ++row)
                text_at(
                    canvas, view, (float)(window_x + 12),
                    (float)(detail_y + (wide ? 25 : 38)) +
                    (float)row * (wide ? 10.0f : 14.0f),
                    lines[row], GAME_PROFILE.text, 1);
        }
    }
}

static int native_cinematic_track_value(
    const fantasy_native_cinematic_track *track,
    int frame, int fallback)
{
    int index;
    if (!track || track->count <= 0) return fallback;
    if (frame <= track->keys[0].frame) return track->keys[0].value;
    for (index = 1; index < track->count; ++index) {
        const fantasy_native_cinematic_keyframe *previous =
            &track->keys[index - 1];
        const fantasy_native_cinematic_keyframe *next =
            &track->keys[index];
        int span;
        int elapsed;
        int delta;
        if (frame > next->frame) continue;
        span = next->frame - previous->frame;
        elapsed = frame - previous->frame;
        delta = next->value - previous->value;
        return span > 0 ?
            previous->value + delta * elapsed / span :
            next->value;
    }
    return track->keys[track->count - 1].value;
}

static const fantasy_native_cinematic_scene *
native_cinematic_scene_at(int index)
{
    const fantasy_cinematic_data *cinematic = game_cinematic_at(index);
    const fantasy_native_cinematic_scene *scene;
    if (index < 0 || index >= FANTASY_NATIVE_CINEMATIC_SCENE_COUNT ||
        !cinematic)
        return NULL;
    scene = &FANTASY_NATIVE_CINEMATIC_SCENES[index];
    return scene->id && strcmp(scene->id, cinematic->id) == 0 ?
           scene : NULL;
}

/* Six large-text lines (speaker plus five dialogue lines) leave this much
 * canvas for the complete scene. Fit its aspect ratio inside that space. */
#define CINEMATIC_LARGE_TEXT_STAGE_HEIGHT 112

static int cinematic_stage_height(const game_state *game)
{
    return uses_large_text_canvas(game) && game->mode == GAME_MODE_CINEMATIC ?
        CINEMATIC_LARGE_TEXT_STAGE_HEIGHT : battlefield_height(game);
}

static int cinematic_stage_width(const game_state *game)
{
    int width = cinematic_stage_height(game) *
        GAME_LOGICAL_WIDTH / GAME_BATTLEFIELD_HEIGHT;
    return width < presentation_width(game) ? width : presentation_width(game);
}

static int cinematic_stage_left(const game_state *game)
{
    return (presentation_width(game) - cinematic_stage_width(game)) / 2;
}

static void draw_native_cinematic_fallback(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, int backdrop)
{
    static const uint32_t backgrounds[GAME_GRAPHICS_BACKDROP_COUNT] = {
        UINT32_C(0x315337), UINT32_C(0x171633),
        UINT32_C(0x555a86), UINT32_C(0x261426)
    };
    static const uint32_t grounds[GAME_GRAPHICS_BACKDROP_COUNT] = {
        UINT32_C(0x617443), UINT32_C(0x292241),
        UINT32_C(0x766f96), UINT32_C(0x3d202d)
    };
    int row;
    int column;
    int width = cinematic_stage_width(game);
    int stage = cinematic_stage_height(game);
    int left = cinematic_stage_left(game);
    int columns = width / 16;
    int rows = 6;
    int first_row_y = stage - rows * 16;
    int safe_backdrop =
        backdrop >= 0 && backdrop < GAME_GRAPHICS_BACKDROP_COUNT ?
        backdrop : 0;
    if (first_row_y < 0) first_row_y = 0;
    ki_td_soft_fill_rect(
        renderer, view, (float)left, 0.0f,
        (float)width, (float)stage,
        backgrounds[safe_backdrop], 1.0f);
    for (row = 0; row < rows; ++row) {
        for (column = 0; column < columns; ++column) {
            uint32_t color =
                ((row + column) & 1) == 0 ?
                grounds[safe_backdrop] :
                present_color(
                    game, GAME_PROFILE.ground, UINT32_C(0x2a9061));
            ki_td_soft_fill_rect(
                renderer, view, (float)(left + column * 16),
                (float)(first_row_y + row * 16), 16.0f, 16.0f,
                color, 1.0f);
        }
    }
}

/*
 * Cinematic layers are authored against the retired 256x152 battle scene, and
 * that authoring is data (generated_native_cinematics.h) rather than code, so
 * the stage maps those coordinates proportionally onto whatever battlefield is
 * fitted. Actor size is an independent scene choice, scaled with the canvas;
 * positions always name the painted sprite's foot contact. Vehicle extents
 * can be authored explicitly against the same stage coordinates.
 */
#define CINEMATIC_AUTHORED_WIDTH 256
#define CINEMATIC_AUTHORED_HEIGHT 152

static int cinematic_stage_x(const game_state *game, int x)
{
    return x * cinematic_stage_width(game) / CINEMATIC_AUTHORED_WIDTH;
}

static int cinematic_stage_y(const game_state *game, int y)
{
    return y * cinematic_stage_height(game) / CINEMATIC_AUTHORED_HEIGHT;
}

static void draw_native_cinematic_layer(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const fantasy_native_cinematic_layer *layer,
    int page, int frame, int camera_x, int camera_y, int actor_size)
{
    int tracked_x;
    int tracked_y;
    int offset_x;
    int offset_y;
    int x;
    int y;
    int x2;
    int y2;
    int alpha;
    float opacity;
    bool drawn = false;
    float sprite_scale = (float)cinematic_stage_width(game) / GAME_LOGICAL_WIDTH;
    if (!layer || page < 0 || page >= 32 ||
        (layer->page_mask &
         (UINT32_C(1) << (unsigned int)page)) == 0u)
        return;
    tracked_x = native_cinematic_track_value(
        &layer->x_track, frame, layer->x);
    tracked_y = native_cinematic_track_value(
        &layer->y_track, frame, layer->y);
    offset_x =
        tracked_x - layer->x -
        camera_x * layer->parallax / 3;
    offset_y =
        tracked_y - layer->y -
        camera_y * layer->parallax / 3;
    x = cinematic_stage_left(game) + cinematic_stage_x(game, layer->x + offset_x);
    y = cinematic_stage_y(game, layer->y + offset_y);
    x2 = cinematic_stage_left(game) + cinematic_stage_x(game, layer->x2 + offset_x);
    y2 = cinematic_stage_y(game, layer->y2 + offset_y);
    alpha = native_cinematic_track_value(
        &layer->alpha_track, frame, layer->alpha);
    if (alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    opacity = (float)alpha / 255.0f;
    switch (layer->kind) {
    case FANTASY_NATIVE_LAYER_RECT:
        ki_td_soft_fill_rect(
            renderer, view, (float)x, (float)y,
            (float)cinematic_stage_x(game, layer->width),
            (float)cinematic_stage_y(game, layer->height),
            layer->color, opacity);
        return;
    case FANTASY_NATIVE_LAYER_LINE:
        ki_td_soft_line(
            renderer, view, (float)x, (float)y,
            (float)x2, (float)y2, (float)layer->width,
            layer->color, opacity);
        return;
    case FANTASY_NATIVE_LAYER_ELLIPSE:
        ki_td_soft_fill_ellipse(
            renderer, view, (float)x, (float)y,
            (float)cinematic_stage_x(game, layer->width),
            (float)cinematic_stage_y(game, layer->height),
            layer->color, opacity);
        return;
    case FANTASY_NATIVE_LAYER_CHARACTER:
        drawn = draw_painted_character_at_size(
            renderer, view, graphics, layer->column, layer->row,
            (float)x, (float)y, actor_size, layer->mirror != 0, opacity);
        break;
    case FANTASY_NATIVE_LAYER_ITEM_EFFECT:
        {
        int size = (int)(24.0f * sprite_scale);
        drawn = draw_native_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
            layer->column, layer->row,
            (float)(x - size / 2), (float)(y - size / 2), size, size, opacity);
        }
        break;
    case FANTASY_NATIVE_LAYER_VEHICLE:
        {
        int width = layer->width > 0 ?
            cinematic_stage_x(game, layer->width) : (int)(48.0f * sprite_scale);
        int height = layer->height > 0 ?
            cinematic_stage_y(game, layer->height) : (int)(40.0f * sprite_scale);
        ki_td_soft_fill_ellipse(
            renderer, view, (float)x, (float)(y + 1),
            (float)width / 3.0f, (float)height * 0.075f, UINT32_C(0x05070c),
            0.58f * opacity);
        drawn = draw_native_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_VEHICLES,
            layer->column, layer->row,
            (float)(x - width / 2), (float)(y - height + 1),
            width, height, opacity);
        }
        break;
    case FANTASY_NATIVE_LAYER_ENEMY:
        {
            ki_td_rgba8 image;
            int anchor_x;
            int anchor_y;
            if (game_graphics_enemy_cell(
                    graphics, layer->column, layer->row,
                    &image, &anchor_x, &anchor_y)) {
                ki_td_soft_fill_ellipse(
                    renderer, view, (float)x, (float)(y + 2),
                    (float)image.width * 0.34f * sprite_scale, 4.0f * sprite_scale,
                    UINT32_C(0x05070c), 0.58f * opacity);
                drawn = draw_image_fitted(
                    renderer, view, &image,
                    (float)x - (float)(layer->mirror != 0 ?
                        image.width - 1 - anchor_x : anchor_x) * sprite_scale,
                    (float)y - (float)anchor_y * sprite_scale,
                    (int)((float)image.width * sprite_scale),
                    (int)((float)image.height * sprite_scale),
                    layer->mirror != 0, opacity);
            }
        }
        break;
    case FANTASY_NATIVE_LAYER_PARTY_BATTLE:
        drawn = draw_battle_pose_foot(
            renderer, view, graphics,
            layer->column, layer->row,
            (float)x, (float)y, (int)((float)GAME_BATTLE_ACTOR_SIZE * sprite_scale),
            layer->mirror != 0, opacity);
        break;
    case FANTASY_NATIVE_LAYER_ENVIRONMENT:
        drawn = draw_environment_tile(
            renderer, view, graphics,
            layer->column, layer->row,
            (float)x, (float)y, opacity);
        break;
    case FANTASY_NATIVE_LAYER_INTERFACE:
        drawn = draw_native_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_INTERFACE,
            layer->column, layer->row,
            (float)(x - 4), (float)(y - 4), 8, 8, opacity);
        break;
    case FANTASY_NATIVE_LAYER_LABEL:
        if (alpha >= 128 && layer->text)
            kfui_text_at(
                renderer, view, x, y, layer->text, layer->color);
        return;
    default:
        return;
    }
    if (!drawn && layer->kind != FANTASY_NATIVE_LAYER_CHARACTER &&
        layer->kind != FANTASY_NATIVE_LAYER_ENEMY &&
        layer->kind != FANTASY_NATIVE_LAYER_PARTY_BATTLE) {
        float radius =
            layer->kind == FANTASY_NATIVE_LAYER_VEHICLE ? 9.0f :
            (layer->kind == FANTASY_NATIVE_LAYER_ENEMY ? 12.0f : 4.0f);
        ki_td_soft_fill_circle(
            renderer, view, (float)x,
            (float)y - radius, radius,
            layer->color, opacity);
    }
}

static bool draw_native_cinematic_stage(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    int cinematic_index, int page)
{
    const fantasy_native_cinematic_scene *scene =
        native_cinematic_scene_at(cinematic_index);
    ki_td_rgba8 backdrop;
    bool have_backdrop;
    int frame;
    int camera_x;
    int camera_y;
    int tint_alpha;
    int layer_index;
    int stage_width;
    int stage_height;
    int stage_left;
    int actor_size;
    const ki_td_view *stage;
    if (!renderer || !view || !game || !scene ||
        scene->loop_frames <= 0 || scene->page_count <= 0)
        return false;
    stage = view;
    stage_width = cinematic_stage_width(game);
    stage_height = cinematic_stage_height(game);
    stage_left = cinematic_stage_left(game);
    if (page < 0) page = 0;
    if (page >= scene->page_count) page = scene->page_count - 1;
    frame = game->accessibility_mode == 2 ?
        scene->reduced_motion_frame :
        (int)(game->tick % (uint32_t)scene->loop_frames);
    camera_x = native_cinematic_track_value(
        &scene->camera_x, frame, 0);
    camera_y = native_cinematic_track_value(
        &scene->camera_y, frame, 0);
    have_backdrop = game_graphics_painted_cinematic(
        graphics, cinematic_index, scene->backdrop, &backdrop);
    if (graphics && !have_backdrop) return false;
    if (have_backdrop)
        draw_painted_plate(renderer, stage, &backdrop, (float)stage_left, 0.0f,
                           (float)(stage_left + stage_width), (float)stage_height);
    else
        draw_native_cinematic_fallback(
            renderer, stage, game, scene->backdrop);
    actor_size = (scene->actor_size > 0 ? scene->actor_size :
                  (cinematic_index == 0 ? 64 : PAINTED_FIELD_DRAW_SIZE)) *
                 stage_width / GAME_LOGICAL_WIDTH;
    for (layer_index = 0; layer_index < scene->layer_count;
         ++layer_index)
        draw_native_cinematic_layer(
            renderer, stage, game, graphics,
            &scene->layers[layer_index], page, frame,
            camera_x, camera_y, actor_size);
    tint_alpha = native_cinematic_track_value(
        &scene->tint_alpha, frame, 0);
    if (tint_alpha > 0)
        ki_td_soft_fill_rect(
            renderer, stage, (float)stage_left, 0.0f,
            (float)stage_width, (float)stage_height,
            scene->tint_color, (float)tint_alpha / 255.0f);
    if (game->accessibility_mode == GAME_ACCESSIBILITY_HIGH_CONTRAST)
        ki_td_soft_fill_rect(
            renderer, stage, (float)stage_left, 0.0f,
            (float)stage_width, (float)stage_height,
            UINT32_C(0x02040a), 0.12f);
    return true;
}

static bool draw_cinematic(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    const fantasy_cinematic_data *cinematic =
        game_cinematic_at(game->cinematic_id);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char header[48];
    char lines[8][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    size_t index;
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    if (!cinematic) {
        text_at(canvas, view, 18.0f,
                (float)(presentation_height(game) / 2 - 4),
                "INVALID CINEMATIC CHECKPOINT", GAME_PROFILE.enemy, 1);
        return false;
    }
    if (!draw_native_cinematic_stage(
            renderer, view, game, graphics,
            game->cinematic_id, game->cinematic_page))
        return false;
    if (game->accessibility_mode == GAME_ACCESSIBILITY_LARGE_TEXT) {
        ki_td_soft_fill_rect(
            renderer, view, 0.0f, (float)CINEMATIC_LARGE_TEXT_STAGE_HEIGHT,
            (float)GAME_ACCESSIBILITY_LOGICAL_WIDTH,
            (float)(GAME_ACCESSIBILITY_LOGICAL_HEIGHT - CINEMATIC_LARGE_TEXT_STAGE_HEIGHT),
            GAME_PROFILE.background, 0.96f);
        draw_kfui_window(
            renderer, view, game, 4, CINEMATIC_LARGE_TEXT_STAGE_HEIGHT + 2,
            GAME_ACCESSIBILITY_LOGICAL_WIDTH - 8,
            GAME_ACCESSIBILITY_LOGICAL_HEIGHT - CINEMATIC_LARGE_TEXT_STAGE_HEIGHT - 4);
        (void)snprintf(
            header, sizeof header, "%s %d/%d",
            cinematic->pages[game->cinematic_page].speaker,
            game->cinematic_page + 1, cinematic->page_count);
        text_at(canvas, view, 12.0f,
                (float)(CINEMATIC_LARGE_TEXT_STAGE_HEIGHT + 6), header, accent, 2);
        (void)memset(lines, 0, sizeof lines);
        line_count = wrap_text(
            cinematic->pages[game->cinematic_page].body,
            lines, 5u, LARGE_TEXT_COLUMNS);
        for (index = 0u; index < line_count; ++index)
            text_at(
                canvas, view, 12.0f,
                (float)(CINEMATIC_LARGE_TEXT_STAGE_HEIGHT + 22) + (float)index * 16.0f,
                lines[index], text_color, 2);
        return true;
    }
    draw_kfui_window(
        renderer, view, game, 4, GAME_BATTLEFIELD_HEIGHT,
        GAME_LOGICAL_WIDTH - 8, GAME_BATTLE_UI_HEIGHT - 4);
    (void)snprintf(header, sizeof header, "%s   %d/%d%s",
                   cinematic->pages[game->cinematic_page].speaker,
                   game->cinematic_page + 1, cinematic->page_count,
                   game->cinematic_replay != 0 ? "  Replay" : "");
    text_at(
        canvas, view, 14.0f,
        (float)(GAME_BATTLEFIELD_HEIGHT + 9), header, accent, 1);
    (void)memset(lines, 0, sizeof lines);
    line_count = wrap_text(
        cinematic->pages[game->cinematic_page].body, lines, 3u, 62u);
    for (index = 0u; index < line_count; ++index)
        text_at(
            canvas, view, 14.0f,
            (float)(GAME_BATTLEFIELD_HEIGHT + 28) +
            (float)index * 16.0f,
                lines[index], text_color, 1);
    draw_kfui_cursor(
        renderer, view, (float)(GAME_LOGICAL_WIDTH - 26),
        (float)(GAME_LOGICAL_HEIGHT - 20), accent);
    return true;
}

static bool draw_chronicle(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    const fantasy_cinematic_data *cinematic =
        game_cinematic_at(game->chronicle_cursor);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[64];
    char lines[4][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    size_t index;
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: the dimming wash and both bands follow the logical canvas.
     * The 320x240 wash used to bleed straight across the pillarbox. */
    int window_width = screen_width - 16;
    int summary_height = wide ? 128 : 160;
    int transcript_y = wide ? 140 : 172;
    int transcript_height = screen_height - 8 - transcript_y;
    int summary_line = wide ? 14 : 18;
    int chapter_columns = wide ? 34 : 56;
    int location_columns = wide ? 20 : 32;
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    if (!cinematic) {
        text_at(canvas, view, 18.0f,
                (float)(screen_height / 2 - 10),
                "INVALID CHRONICLE SELECTION", GAME_PROFILE.enemy, 1);
        return false;
    }
    if (!draw_native_cinematic_stage(
            renderer, view, game, graphics,
            game->chronicle_cursor, game->chronicle_page))
        return false;
    ki_td_soft_fill_rect(renderer, view, 0.0f, 0.0f,
                         (float)screen_width, (float)screen_height,
                         GAME_PROFILE.background,
                         game->accessibility_mode == 0 ? 0.52f : 0.76f);
    draw_kfui_window(
        renderer, view, game, 8, 7, window_width, summary_height);
    (void)snprintf(label, sizeof label, "Chronicle   %d/%d",
                   game->chronicle_cursor + 1, game_cinematic_count());
    text_at(canvas, view, 17.0f, 15.0f, label, accent, 1);
    (void)snprintf(label, sizeof label, "%.34s", cinematic->title);
    text_at(canvas, view, 17.0f, 38.0f, label, text_color, 1);
    (void)snprintf(label, sizeof label, "%.*s - %.*s",
                   chapter_columns, cinematic->chapter,
                   location_columns, cinematic->location);
    text_at(canvas, view, 17.0f, 58.0f, label, kfui_dim_text(game), 1);
    line_count = wrap_text(
        cinematic->alt_text, lines, 4u, wide ? 37u : 62u);
    for (index = 0u; index < line_count; ++index)
        text_at(canvas, view, 17.0f,
                82.0f + (float)index * (float)summary_line,
                lines[index], text_color, 1);
    draw_kfui_window(
        renderer, view, game, 8, transcript_y,
        window_width, transcript_height);
    (void)snprintf(label, sizeof label, "Transcript %d/%d   %s",
                   game->chronicle_page + 1, cinematic->page_count,
                   cinematic->pages[game->chronicle_page].speaker);
    text_at(canvas, view, 17.0f, (float)(transcript_y + 8),
            label, accent, 1);
    (void)memset(lines, 0, sizeof lines);
    line_count = wrap_text(
        cinematic->pages[game->chronicle_page].body, lines, 3u,
        wide ? 37u : 62u);
    for (index = 0u; index < line_count; ++index)
        text_at(canvas, view, 17.0f,
                (float)(transcript_y + 26) +
                (float)index * (float)summary_line,
                lines[index], text_color, 1);
    return true;
}

/*
 * Spec 10.4: "Kilix Fantasy should not require a unique decorative icon for
 * every item [...] Icons are sparse semantic aids." So the Items detail card
 * carries one symbol per item ROLE, resolved into the semantically named
 * items-effects rows, instead of indexing the atlas by inventory slot (which
 * collided every eight items and handed attack goods a consumable bottle).
 */
static bool item_role_icon_cell(int item, int *column, int *row)
{
    int cell_column;
    int cell_row;
    if (!column || !row) return false;
    switch (game_item_role(item)) {
    case FANTASY_ITEM_ROLE_RECOVERY:  /* consumables: tonic flask   */
        cell_column = 0; cell_row = 0; break;
    case FANTASY_ITEM_ROLE_CURE:      /* consumables: remedy herbs  */
        cell_column = 2; cell_row = 0; break;
    case FANTASY_ITEM_ROLE_ATTACK:    /* spells-and-combat: burst   */
        cell_column = 1; cell_row = 2; break;
    case FANTASY_ITEM_ROLE_SUPPORT:   /* spells-and-combat: ward    */
        cell_column = 7; cell_row = 2; break;
    case FANTASY_ITEM_ROLE_TEACHING:  /* spells-and-combat: arcana  */
        cell_column = 0; cell_row = 2; break;
    case FANTASY_ITEM_ROLE_ESCAPE:    /* interaction: vanishing     */
        cell_column = 5; cell_row = 3; break;
    case FANTASY_ITEM_ROLE_SCRIPTED:  /* interaction: stored good   */
        cell_column = 6; cell_row = 3; break;
    case FANTASY_ITEM_ROLE_KEY:       /* world: sealed token        */
        cell_column = 4; cell_row = 1; break;
    case FANTASY_ITEM_ROLE_COUNT:
    default:
        return false;
    }
    *column = cell_column;
    *row = cell_row;
    return true;
}

/* Spec 10.4 Items row: quantity is a fixed-width numeral column, so the
 * count is right-aligned on its own and the multiplier sits at a fixed
 * offset. "x%02d" read as debug zero padding (spec 10.2). */
static void draw_inventory_quantity(ki_td_soft_renderer *renderer,
                                    const ki_td_view *view,
                                    int right, int y, int quantity,
                                    uint32_t color)
{
    char digits[8];
    (void)snprintf(digits, sizeof digits, "%d", quantity);
    kfui_text_at(renderer, view, right - 20, y, "x", color);
    kfui_text_right(renderer, view, right, y, digits, color);
}

static void draw_inventory(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    /* Spec 10.4 "dense text list": ten rows on a 12px pitch fill the list
     * window instead of leaving a dozen dead pixels under eight 14px rows.
     * INVENTORY_PAGE_ROWS is both the paging stride and the scrollbar's
     * visible count, so game_move_inventory (which steps menu_index by one
     * and wraps) can never park the cursor outside the drawn page. */
    enum { INVENTORY_PAGE_ROWS = 10 };
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    int row_pitch = wide ? 11 : 14;
    int list_height = wide ? 140 : 176;
    int detail_y = wide ? 152 : 188;
    int detail_height = screen_height - detail_y - (wide ? 7 : 6);
    int window_x = wide ? 8 : 6;
    int window_width = screen_width - window_x * 2;
    int count = game_inventory_carried_count(game);
    int start =
        count > 0 ?
        game->menu_index / INVENTORY_PAGE_ROWS * INVENTORY_PAGE_ROWS : 0;
    int first_row_y = wide ? 34 : 42;
    /* Clear of the scrollbar gutter at window_x + window_width - 12. */
    int quantity_right = screen_width - window_x - 16;
    int selected =
        count > 0 ? game_inventory_item_at(game, game->menu_index) : -1;
    int icon_column = 0;
    int icon_row = 0;
    char label[80];
    char lines[3][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    bool complete = false;
    size_t line_count;
    size_t line;
    int row;
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, window_x, wide ? 7 : 6,
        window_width, list_height);
    (void)snprintf(
        label, sizeof label, "Items   %d of %d carried",
        count, FANTASY_INVENTORY_COUNT);
    text_at(
        canvas, view, (float)(window_x + 9),
        wide ? 13.0f : 15.0f, label, accent, 1);
    draw_kfui_divider(
        renderer, view, game, window_x + 5, wide ? 24 : 30,
        window_width - 10);
    draw_kfui_scrollbar(
        renderer, view, game, window_x + window_width - 12,
        first_row_y - 5, INVENTORY_PAGE_ROWS * row_pitch,
        count, INVENTORY_PAGE_ROWS, start);
    for (row = 0;
         row < INVENTORY_PAGE_ROWS && start + row < count; ++row) {
        int slot = start + row;
        int item = game_inventory_item_at(game, slot);
        int row_y = first_row_y + row * row_pitch;
        /* Spec 10.4: an item the party cannot act on right now reads as
         * unavailable rather than vanishing. game_item_can_use already
         * rejects the key and scripted goods outright and, for the rest,
         * answers against the recipient the cursor is holding. */
        bool usable =
            game_item_can_use(game, item, false, game->menu_slot);
        /* Selection colour still wins on the highlighted row (matching
         * draw_protected_ledger): the disabled hatch already carries the
         * unavailable reading, and dim-on-highlight is hard to read. */
        uint32_t row_color =
            slot == game->menu_index ? accent :
            (usable ? text_color : kfui_dim_text(game));
        if (slot == game->menu_index) {
            draw_kfui_select_row(
                renderer, view, game, (float)(window_x + 5),
                (float)(row_y - 3),
                (float)(window_width - 20),
                (float)(row_pitch - 1));
            draw_kfui_cursor(
                renderer, view, (float)(window_x + 8),
                (float)row_y, accent);
        }
        if (!usable)
            draw_kfui_disabled_fill(
                renderer, view, game, window_x + 5, row_y - 3,
                window_width - 20, row_pitch - 1);
        (void)snprintf(
            label, sizeof label, "%.30s", game_item_name(item));
        text_at(
            canvas, view, (float)(window_x + 20), (float)row_y,
            label, row_color, 1);
        draw_inventory_quantity(
            renderer, view, quantity_right, row_y,
            game->inventory[item], row_color);
    }
    if (count < 1)
        text_at(
            canvas, view, (float)(window_x + 20),
            (float)(first_row_y + row_pitch),
            "No ordinary goods carried", kfui_dim_text(game), 1);
    draw_kfui_window(
        renderer, view, game, window_x, detail_y,
        window_width, detail_height);
    if (selected >= 0) {
        if (item_role_icon_cell(selected, &icon_column, &icon_row))
            (void)draw_native_atlas_cell(
                renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
                icon_column, icon_row,
                (float)(window_x + 8), (float)(detail_y + 8),
                24, 24, 1.0f);
        (void)snprintf(
            label, sizeof label, "%.30s", game_item_name(selected));
        text_at(
            canvas, view, (float)(window_x + 40),
            (float)(detail_y + 10), label, accent, 1);
        kfui_text_right(
            renderer, view, screen_width - window_x - 10, detail_y + 10,
            game_item_target_name(selected), text_color);
        /* Three lines: the longest authored description is 69 characters
         * against a 34-column budget, so two lines silently truncated it.
         * If a future string still overruns, honour the wrap's completeness
         * flag with a visible ellipsis instead of dropping words. */
        line_count = game_localization_wrap(
            game_item_description(selected), wide ? 44u : 58u, 3u,
            lines, &complete);
        if (!complete && line_count > 0u) {
            char *tail = lines[line_count - 1u];
            size_t used = strlen(tail);
            if (used > 31u) used = 31u;
            (void)snprintf(
                tail + used, GAME_LOCALIZATION_LINE_BYTES - used, "...");
        }
        for (line = 0u; line < line_count; ++line)
            text_at(
                canvas, view, (float)(window_x + 40),
                (float)(detail_y + 30) +
                (float)line * (wide ? 11.0f : 14.0f),
                lines[line], text_color, 1);
    }
}

static void draw_protected_ledger(ki_td_soft_renderer *renderer,
                                  const ki_td_view *view,
                                  const game_state *game)
{
    fantasy_protected_record_kind kind =
        (fantasy_protected_record_kind)game->menu_index;
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    const int count = game_protected_record_count(kind);
    const int owned = game_protected_record_owned_count(game, kind);
    const bool selected_owned =
        game_protected_record_owned(game, kind, game->menu_slot);
    const char *description =
        selected_owned ?
        game_protected_record_description(kind, game->menu_slot) :
        "This protected record has not been discovered.";
    char label[72];
    char lines[3][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    size_t line_index;
    bool wide = uses_large_text_canvas(game);
    int screen_width = presentation_width(game);
    int screen_height = presentation_height(game);
    /* Spec 5.2: both bands and the tab ruler follow the logical canvas. */
    int window_width = screen_width - 16;
    int record_height = wide ? 148 : 190;
    int detail_y = wide ? 164 : 206;
    int detail_height = screen_height - 7 - detail_y;
    int first_tab_width = wide ? 96 : 110;
    int second_tab_x = 13 + first_tab_width + 4;
    int second_tab_width = wide ? 120 : 150;
    int record_top = wide ? 50 : 58;
    int record_pitch = wide ? 11 : 13;
    int index;
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    draw_kfui_window(
        renderer, view, game, 8, 7, window_width, record_height);
    (void)snprintf(
        label, sizeof label, "Protected Ledger   %d of %d recorded",
        owned, count);
    text_at(canvas, view, 16.0f, 15.0f, label, accent, 1);
    draw_kfui_divider(
        renderer, view, game, 13, 26, window_width - 10);
    draw_kfui_tab(
        renderer, view, game, 13, 32, first_tab_width, 15,
        kind == FANTASY_PROTECTED_KEY_GOOD);
    draw_kfui_tab(
        renderer, view, game, second_tab_x, 32, second_tab_width, 15,
        kind != FANTASY_PROTECTED_KEY_GOOD);
    text_at(
        canvas, view, 20.0f, 37.0f, "Key Goods",
        kind == FANTASY_PROTECTED_KEY_GOOD ? accent : kfui_dim_text(game), 1);
    text_at(
        canvas, view, (float)(second_tab_x + 8), 37.0f, "Covenant Leaves",
        kind == FANTASY_PROTECTED_KEY_GOOD ? kfui_dim_text(game) : accent, 1);
    for (index = 0; index < count; ++index) {
        bool record_owned =
            game_protected_record_owned(game, kind, index);
        const char *name =
            record_owned ?
            game_protected_record_name(kind, index) :
            (kind == FANTASY_PROTECTED_KEY_GOOD ?
             "Undiscovered key good" : "Undiscovered covenant");
        if (index == game->menu_slot) {
            draw_kfui_select_row(
                renderer, view, game, 13.0f,
                (float)(record_top - 3 + index * record_pitch),
                (float)(window_width - 10),
                (float)(record_pitch - 1));
            draw_kfui_cursor(
                renderer, view, 16.0f,
                (float)(record_top + index * record_pitch), accent);
        }
        if (!record_owned)
            draw_kfui_disabled_fill(
                renderer, view, game, 13,
                record_top - 3 + index * record_pitch,
                window_width - 10, record_pitch - 1);
        (void)snprintf(
            label, sizeof label, "%s %s",
            record_owned ? "[Held]" : "[ -- ]", name);
        text_at(
            canvas, view, 29.0f,
            (float)(record_top + index * record_pitch),
            label, index == game->menu_slot ? accent : text_color, 1);
    }
    draw_kfui_window(
        renderer, view, game, 8, detail_y, window_width, detail_height);
    (void)snprintf(
        label, sizeof label, "%s   Permanent",
        selected_owned ?
        game_protected_record_name(kind, game->menu_slot) :
        "UNDISCOVERED");
    text_at(canvas, view, 16.0f, (float)(detail_y + 8), label, accent, 1);
    line_count = wrap_text(description, lines, 2u, wide ? 38u : 62u);
    for (line_index = 0u; line_index < line_count; ++line_index)
        text_at(
            canvas, view, 16.0f,
            (float)(detail_y + 26) + (float)line_index * 14.0f,
            lines[line_index], text_color, 1);
}

/*
 * Spec 5.3: the presented image is the logical canvas and nothing else, so the
 * margin a wider framebuffer leaves around it is a real pillarbox/letterbox.
 * The field is composed of whole 16x16 cells and sprites that legitimately
 * overhang their cell, so the guarantee is enforced here rather than by
 * clipping every primitive: whatever an edge actor spills past the canvas is
 * painted out before any UI is drawn over the top.
 */
static void draw_view_letterbox(ki_td_soft_renderer *renderer,
                                const ki_td_view *view)
{
    const uint32_t overscan = UINT32_C(0x000000);
    float left;
    float top;
    float right;
    float bottom;
    float width;
    float height;
    if (!renderer || !view || view->scale <= 0.0f) return;
    left = (float)view->origin_x;
    top = (float)view->origin_y;
    right = left + (float)view->logical_width * view->scale;
    bottom = top + (float)view->logical_height * view->scale;
    width = (float)ki_td_soft_width(renderer);
    height = (float)ki_td_soft_height(renderer);
    if (top > 0.0f)
        ki_td_soft_fill_rect_px(
            renderer, 0.0f, 0.0f, width, top, overscan, 1.0f);
    if (bottom < height)
        ki_td_soft_fill_rect_px(
            renderer, 0.0f, bottom, width, height - bottom, overscan, 1.0f);
    if (left > 0.0f)
        ki_td_soft_fill_rect_px(
            renderer, 0.0f, top, left, bottom - top, overscan, 1.0f);
    if (right < width)
        ki_td_soft_fill_rect_px(
            renderer, right, top, width - right, bottom - top,
            overscan, 1.0f);
}

bool game_fit_view(const game_state *game, int framebuffer_width,
                   int framebuffer_height, ki_td_view *view)
{
    ki_td_fit_spec spec;
    int logical_width = presentation_width(game);
    int logical_height = presentation_height(game);
    int requested_scale;
    int constrained_width;
    int constrained_height;
    if (!view ||
        !ki_td_fit_spec_init(
            &spec, logical_width, logical_height,
            framebuffer_width, framebuffer_height))
        return false;
    spec.scale_policy = KI_TD_SCALE_PIXEL_ART;
    spec.integer_scale_threshold = 2.0f;
    spec.minimum_scale = 0.5f;
    requested_scale =
        game ? game_setting_value(
            game, GAME_SETTING_DISPLAY_SCALE) : GAME_DISPLAY_SCALE_AUTO;
    if (requested_scale > GAME_DISPLAY_SCALE_AUTO) {
        constrained_width = logical_width * requested_scale;
        constrained_height = logical_height * requested_scale;
        if (spec.fit_bounds.width > constrained_width)
            spec.fit_bounds.width = constrained_width;
        if (spec.fit_bounds.height > constrained_height)
            spec.fit_bounds.height = constrained_height;
    }
    return ki_td_view_fit(view, &spec);
}

bool game_render_localization_stress(
    ki_td_soft_renderer *renderer, game_localization_domain domain)
{
    static const char *const domain_names[
        GAME_LOCALIZATION_DOMAIN_COUNT] = {
        "DIALOGUE", "BATTLE", "EQUIPMENT", "ABILITY"
    };
    game_state game;
    ki_td_view view;
    sr_canvas *canvas;
    char id[128];
    char pseudo[256];
    char label[96];
    char wrapped[GAME_LOCALIZATION_MAX_LINES]
                [GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    char id_lines[3][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t columns;
    size_t lines;
    size_t line_count;
    size_t id_line_count;
    size_t index;
    bool complete = false;
    bool id_complete = false;
    if (
        !renderer ||
        !game_localization_layout(domain, &columns, &lines) ||
        !game_localization_stress_sample(
            domain, id, sizeof id, pseudo, sizeof pseudo)
    )
        return false;
    game_init(&game);
    game.accessibility_mode = 1;
    if (!game_fit_view(
            &game, ki_td_soft_width(renderer),
            ki_td_soft_height(renderer), &view))
        return false;
    line_count = game_localization_wrap(
        pseudo, columns, lines, wrapped, &complete);
    id_line_count = game_localization_wrap(
        id, 47u, 3u, id_lines, &id_complete);
    if (
        !complete || line_count == 0u ||
        !id_complete || id_line_count == 0u
    )
        return false;
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    /* Spec 5.2: game.accessibility_mode is high contrast, so the canvas is
     * the base 480x270 one. The sheet is derived from the canvas so the
     * 47-column pseudostrings are given the full inner width. */
    draw_kfui_window(
        renderer, &view, &game, 4, 4,
        presentation_width(&game) - 8,
        presentation_height(&game) - 8);
    canvas = ki_td_soft_canvas(renderer);
    (void)snprintf(
        label, sizeof label, "Pseudo layout   %s",
        domain_names[domain]);
    text_at(
        canvas, &view, 14.0f, 14.0f, label,
        GAME_PROFILE.accent, 1);
    (void)snprintf(
        label, sizeof label, "%zu columns x %zu lines   Complete",
        columns, lines);
    text_at(
        canvas, &view, 14.0f, 32.0f, label,
        kfui_dim_text(&game), 1);
    for (index = 0u; index < line_count; ++index)
        text_at(
            canvas, &view, 14.0f,
            56.0f + (float)index * 18.0f,
            wrapped[index], GAME_PROFILE.text, 1);
    text_at(
        canvas, &view, 14.0f, 160.0f,
        "STABLE STRING ID", GAME_PROFILE.accent, 1);
    for (index = 0u; index < id_line_count; ++index)
        text_at(
            canvas, &view, 14.0f,
            180.0f + (float)index * 16.0f,
            id_lines[index], GAME_PROFILE.text, 1);
    (void)snprintf(
        label, sizeof label, "Glyphs ASCII 32-126   %zu bytes",
        strlen(pseudo));
    text_at(
        canvas, &view, 14.0f, 240.0f, label,
        kfui_dim_text(&game), 1);
    return ki_td_soft_pack_rgba(renderer) != NULL;
}

static void field_tag_position(
    const ki_td_view *world_view, const ki_td_view *ui_view,
    const game_state *game, int cell_x, int cell_y,
    int width, int height, int *tag_x, int *tag_y)
{
    float target_x = (float)presentation_width(game) * 0.5f;
    float target_top = (float)presentation_height(game) * 0.5f;
    float target_bottom = target_top + TILE_H;
    /* Nearby prompts may point at a tile below the leader. Clear
     * both silhouettes, including the leader's full painted head. */
    int first = cell_y < game->player_y ? cell_y : game->player_y;
    int last = cell_y > game->player_y ? cell_y : game->player_y;
    int screen_x = ki_td_screen_x(
        world_view, MAP_X + ((float)cell_x + 0.5f) * TILE_W);
    int screen_top = ki_td_screen_y(
        world_view,
        MAP_Y + ((float)first + 1.0f) * TILE_H -
            (float)PAINTED_FIELD_DRAW_SIZE);
    int screen_bottom = ki_td_screen_y(
        world_view, MAP_Y + ((float)last + 1.0f) * TILE_H);
    float ignored;
    int x;
    int y;
    if (!ki_td_screen_to_logical(
            ui_view, (float)screen_x, (float)screen_top,
            &target_x, &target_top) ||
        !ki_td_screen_to_logical(
            ui_view, (float)screen_x, (float)screen_bottom,
            &ignored, &target_bottom)) {
        target_x = (float)presentation_width(game) * 0.5f;
        target_top = (float)presentation_height(game) * 0.5f;
        target_bottom = target_top + TILE_H;
    }
    x = (int)target_x - width / 2;
    y = (int)target_top - height - 4;
    if (y < 6) y = (int)target_bottom + 4;
    if (x < 6) x = 6;
    if (x + width > presentation_width(game) - 6)
        x = presentation_width(game) - 6 - width;
    if (y + height > presentation_height(game) - 6)
        y = presentation_height(game) - 6 - height;
    if (y < 6) y = 6;
    *tag_x = x;
    *tag_y = y;
}

static void draw_field_target_tag(
    ki_td_soft_renderer *renderer, const ki_td_view *world_view,
    const ki_td_view *ui_view, sr_canvas *canvas, const game_state *game,
    const char *label, int target_x, int target_y, uint32_t color)
{
    char lines[4][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    bool large =
        game->accessibility_mode == GAME_ACCESSIBILITY_LARGE_TEXT;
    size_t capacity = large ? 4u : 2u;
    size_t count = wrap_text(label, lines, capacity, large ? 18u : 30u);
    size_t line;
    int scale = large ? 2 : 1;
    int stride = large ? 19 : 11;
    int width = 48;
    int height;
    int x;
    int y;
    if (count == 0u) return;
    for (line = 0u; line < count; ++line) {
        int line_width = kfui_text_width(lines[line]) * scale + 16;
        if (line_width > width) width = line_width;
    }
    if (width > presentation_width(game) - 12)
        width = presentation_width(game) - 12;
    height = 10 + (int)count * stride;
    field_tag_position(
        world_view, ui_view, game, target_x, target_y,
        width, height, &x, &y);
    draw_kfui_window(renderer, ui_view, game, x, y, width, height);
    for (line = 0u; line < count; ++line)
        text_at(
            canvas, ui_view, (float)(x + 8),
            (float)(y + 6 + (int)line * stride),
            lines[line], color, scale);
}

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics)
{
    ki_td_view ui_view;
    ki_td_view world_view;
    sr_canvas *canvas;
    if (!renderer || !game ||
        !game_fit_view(
            game, ki_td_soft_width(renderer),
            ki_td_soft_height(renderer), &ui_view))
        return false;
    if (game->mode == GAME_MODE_CINEMATIC) {
        if (!draw_cinematic(renderer, &ui_view, game, graphics)) return false;
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (game->mode == GAME_MODE_CHRONICLE) {
        if (!draw_chronicle(renderer, &ui_view, game, graphics)) return false;
        draw_large_text_focus(renderer, &ui_view, game);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (game->mode == GAME_MODE_INVENTORY) {
        draw_inventory(renderer, &ui_view, game, graphics);
        draw_large_text_focus(renderer, &ui_view, game);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (game->mode == GAME_MODE_PROTECTED_LEDGER) {
        draw_protected_ledger(renderer, &ui_view, game);
        draw_large_text_focus(renderer, &ui_view, game);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    world_view = ui_view;
    {
        int zoom = game->mode == GAME_MODE_ENCOUNTER ?
                   1 : FIELD_CAMERA_ZOOM;
        int x;
        int y;
        /* Painted rooms end at the authored map edge. Include the partial
         * bottom tile when clamping; tile-rounded padding exposed the old
         * checker fallback below rooms and beside edge dialogues. */
        field_camera_offset(game, zoom, &x, &y);
        if (game->mode == GAME_MODE_ENCOUNTER) {
            x = 0;
            y = 0;
        }
        if (game->flash_ticks > 0 &&
            game->accessibility_mode != 2 &&
            game_setting_value(game, GAME_SETTING_FLASH) ==
                GAME_FLASH_STANDARD) {
            x += ki_td_shake_axis(game->tick, 4.0f, UINT32_C(0x51));
            y += ki_td_shake_axis(game->tick, 3.0f, UINT32_C(0xb9));
        }
        /*
         * ki_td_view_set_offset takes SCREEN pixels, but the camera above is
         * counted in logical tile pixels. Passing it unscaled made the camera
         * track at 1/scale of the world at every integer scale above 1, so a
         * 640x480 window framed a different region than the 1x capture it is
         * supposed to magnify (spec 5.3). Scaling here keeps 1x byte identical
         * and leaves the offset an integer number of screen pixels, so nothing
         * ever lands on a fractional position.
         */
        /*
         * Magnify the world before the offset is converted, so the framed
         * region shrinks while the drawn rectangle stays the whole canvas.
         * Culling and screen mapping both read logical_* , so they have to
         * shrink with it.
         */
        if (zoom > 1) {
            world_view.scale = ui_view.scale * (float)zoom;
            world_view.logical_width = ui_view.logical_width / zoom;
            world_view.logical_height = ui_view.logical_height / zoom;
        }
        ki_td_view_set_offset(
            &world_view,
            (int)((float)x * world_view.scale),
            (int)((float)y * world_view.scale));
    }
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    canvas = ki_td_soft_canvas(renderer);
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (!draw_encounter(renderer, &world_view, &ui_view, game, graphics))
            return false;
        draw_large_text_battle_focus(renderer, &ui_view, game);
    } else {
        if (!draw_world(renderer, &world_view, game, graphics)) return false;
        draw_view_letterbox(renderer, &ui_view);
        if (game->mode == GAME_MODE_SHOP)
            draw_shop(renderer, &ui_view, canvas, game, graphics);
        else if (game->mode == GAME_MODE_MENU)
            draw_menu(renderer, &ui_view, canvas, game, graphics);
        else if (game->mode == GAME_MODE_FORMATION)
            draw_formation(renderer, &ui_view, canvas, game, graphics);
        else if (game->mode == GAME_MODE_DIALOGUE)
            draw_dialogue(renderer, &ui_view, game, graphics);
        else if (game->mode == GAME_MODE_CHOICE)
            draw_event_choice(renderer, &ui_view, game);
        else if (game->mode == GAME_MODE_EVENT)
            draw_event_wait(renderer, &ui_view, game);
    }

    if (game->flash_ticks > 0 &&
        game->accessibility_mode != 2 &&
        game_setting_value(game, GAME_SETTING_FLASH) !=
            GAME_FLASH_OFF) {
        float alpha =
            game_setting_value(game, GAME_SETTING_FLASH) ==
                GAME_FLASH_REDUCED ?
            0.035f :
            0.065f +
            (float)(game->flash_ticks > 8 ? 8 : game->flash_ticks) *
            0.012f;
        ki_td_soft_fill_rect(
            renderer, &ui_view, 0.0f, 0.0f,
            (float)presentation_width(game),
            game->mode == GAME_MODE_ENCOUNTER ?
            (float)battlefield_height(game) :
            (float)presentation_height(game),
            UINT32_C(0xfff4d6), alpha);
    }

    if (game->mode == GAME_MODE_WORLD &&
        game->input_system_open == GAME_INPUT_OVERLAY_NONE) {
        bool show_message =
            game->message[0] != '\0' &&
            game->tick - game->message_tick <
                FIELD_MESSAGE_TOAST_FRAMES &&
            strcmp(game->message, GAME_PROFILE.objective) != 0;
        if (show_message) {
            int target_x;
            int target_y;
            (void)game_field_prompt_target(game, &target_x, &target_y);
            draw_field_target_tag(
                renderer, &world_view, &ui_view, canvas, game,
                game->message, target_x, target_y,
                present_color(
                    game, UINT32_C(0xffffff), UINT32_C(0xffffff)));
        } else if (game->tick - game->zone_entry_tick <
                       FIELD_LOCATION_TOAST_FRAMES) {
            char location[40];
            if (game->accessibility_mode ==
                    GAME_ACCESSIBILITY_LARGE_TEXT)
                (void)snprintf(
                    location, sizeof location, "%.22s",
                    game_zone_name(game));
            else
                (void)snprintf(
                    location, sizeof location, "%.31s",
                    game_zone_name(game));
            draw_field_target_tag(
                renderer, &world_view, &ui_view, canvas, game,
                location, game->player_x, game->player_y,
                present_color(
                    game, UINT32_C(0xffe46b), UINT32_C(0xffffff)));
        }
    }
    if (game->input_system_open == GAME_INPUT_OVERLAY_SYSTEM)
        draw_system_menu(renderer, &ui_view, game, graphics);
    else if (game->input_system_open == GAME_INPUT_OVERLAY_HELP)
        draw_help(renderer, &ui_view, game);
    else if (game->input_system_open ==
             GAME_INPUT_OVERLAY_SAVE_BROWSER)
        draw_save_browser(renderer, &ui_view, canvas, game);
    else if (game->input_system_open ==
             GAME_INPUT_OVERLAY_FIELD_GUIDE)
        draw_field_guide(renderer, &ui_view, canvas, game);
    else if (game->input_system_open ==
             GAME_INPUT_OVERLAY_BATTLE_SETTINGS)
        draw_battle_settings(renderer, &ui_view, canvas, game);
    else if (game->input_system_open ==
             GAME_INPUT_OVERLAY_SETTINGS)
        draw_settings(renderer, &ui_view, canvas, game);
    else if (game->input_system_open ==
             GAME_INPUT_OVERLAY_AIR_DESTINATIONS)
        draw_air_destinations(renderer, &ui_view, canvas, game);
    draw_large_text_focus(renderer, &ui_view, game);
    return ki_td_soft_pack_rgba(renderer) != NULL;
}


/* ---- Title front end -----------------------------------------------------
 * Painted key art with a slow drift, rising motes, the player's own party on
 * the foreground rise, a crest and a drawn logo. The menu, difficulty picker
 * and attract banner share the in-game window skin, so the front end reads as
 * the same game rather than a separate launcher. */

#define TITLE_LOGO_TEXT "KILIX FANTASY"
#define TITLE_SUBTITLE "Roads of the Last Atlas"
#define TITLE_MENU_WIDTH 132
#define TITLE_ROW_HEIGHT 13
#define TITLE_DIFFICULTY_WIDTH 252

static float title_ease_out(float t)
{
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

static bool title_reduced_motion(const game_state *game)
{
    return game &&
           game->accessibility_mode == GAME_ACCESSIBILITY_REDUCED_MOTION;
}

static int title_logo_scale(const game_state *game)
{
    return presentation_width(game) >= GAME_LOGICAL_WIDTH ? 4 : 3;
}

static int title_logo_width(const char *text, int scale)
{
    return kfui_text_width(text) * scale;
}

static int title_logo_top(const game_state *game)
{
    int crest = presentation_height(game) * 21 / 100;
    return presentation_height(game) * 3 / 100 + crest + 2;
}

void game_title_layout(const game_state *game, game_title *title)
{
    int width;
    int height;
    if (!title) return;
    width = presentation_width(game);
    height = presentation_height(game);
    if (title->phase == GAME_TITLE_PHASE_DIFFICULTY) {
        int box_height = 3 * TITLE_ROW_HEIGHT + 56;
        title->row_x = (width - TITLE_DIFFICULTY_WIDTH) / 2 + 8;
        title->row_y = height - box_height - 16 + 22;
        title->row_width = 96;
        title->row_height = TITLE_ROW_HEIGHT;
        title->row_count = 3;
        return;
    }
    title->row_x = (width - TITLE_MENU_WIDTH) / 2 + 6;
    title->row_y = height - (GAME_TITLE_ITEM_COUNT * TITLE_ROW_HEIGHT + 12) -
                   16 + 6;
    title->row_width = TITLE_MENU_WIDTH - 12;
    title->row_height = TITLE_ROW_HEIGHT;
    title->row_count = GAME_TITLE_ITEM_COUNT;
}

/* Gold-leaf lettering: a dark rim, a soft drop shadow, a vertical metal ramp
 * and a slow specular sweep. Glyphs come from the game's own UI face. */
static void draw_title_logo(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, const game_state *game,
                            float x, float y, const char *text, int scale,
                            uint32_t tick, float alpha)
{
    static const uint32_t ramp[7] = {
        UINT32_C(0xfff6c8), UINT32_C(0xffe792), UINT32_C(0xf9cf5c),
        UINT32_C(0xeeb440), UINT32_C(0xd99231), UINT32_C(0xbd7428),
        UINT32_C(0x9a5a22)
    };
    bool contrast =
        game && game->accessibility_mode == GAME_ACCESSIBILITY_HIGH_CONTRAST;
    float sweep = -1000.0f;
    int pass;
    if (alpha <= 0.0f) return;
    if (!title_reduced_motion(game) && !contrast) {
        uint32_t period = 7u * 60u;
        uint32_t phase = tick % period;
        if (phase < 90u)
            sweep = x - 30.0f +
                    (float)phase / 90.0f *
                    (float)(title_logo_width(text, scale) + 60);
    }
    for (pass = 0; pass < 3; ++pass) {
        const char *cursor = text;
        float pen_x = x;
        while (*cursor != '\0') {
            unsigned char character = (unsigned char)*cursor;
            int left;
            int right;
            int advance = kfui_glyph_bounds(character, &left, &right);
            int row;
            for (row = 0; row < 7; ++row) {
                uint8_t bits = kfui_glyph_row(character, row);
                int column;
                for (column = left; column <= right; ++column) {
                    float px;
                    float py;
                    if ((bits & (uint8_t)(UINT8_C(0x80) >> column)) == 0u)
                        continue;
                    px = pen_x + (float)((column - left) * scale);
                    py = y + (float)(row * scale);
                    if (pass == 0) {
                        ki_td_soft_fill_rect(
                            renderer, view, px + 2.0f, py + 3.0f,
                            (float)scale, (float)scale,
                            UINT32_C(0x0b0604), 0.45f * alpha);
                    } else if (pass == 1) {
                        ki_td_soft_fill_rect(
                            renderer, view, px - 1.0f, py - 1.0f,
                            (float)scale + 2.0f, (float)scale + 2.0f,
                            contrast ? UINT32_C(0x000000) :
                            UINT32_C(0x2a1406), alpha);
                    } else {
                        int sub;
                        for (sub = 0; sub < scale; ++sub) {
                            int band = (row * scale + sub) * 7 / (7 * scale);
                            uint32_t color = contrast ?
                                UINT32_C(0xffffff) : ramp[band];
                            float glint = px + (float)sub * 0.5f - sweep;
                            ki_td_soft_fill_rect(
                                renderer, view, px, py + (float)sub,
                                (float)scale, 1.0f, color, alpha);
                            if (glint > -6.0f && glint < 6.0f)
                                ki_td_soft_fill_rect(
                                    renderer, view, px, py + (float)sub,
                                    (float)scale, 1.0f, UINT32_C(0xffffff),
                                    alpha * (0.75f - (glint < 0.0f ?
                                        -glint : glint) * 0.12f));
                        }
                    }
                }
            }
            pen_x += (float)(advance * scale);
            ++cursor;
        }
    }
}

static void draw_title_motes(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, const game_state *game,
                             uint32_t tick)
{
    int width = presentation_width(game);
    int height = presentation_height(game);
    int index;
    if (title_reduced_motion(game)) return;
    for (index = 0; index < 28; ++index) {
        uint32_t seed = (uint32_t)index * UINT32_C(2654435761);
        float speed = 0.10f + (float)(seed % 7u) * 0.035f;
        float base_x = (float)(seed % (uint32_t)width);
        float travel = (float)(height + 20);
        float y = (float)height + 10.0f -
                  fmodf((float)tick * speed + (float)(seed >> 8u) * 0.01f,
                        travel);
        float sway = sinf((float)tick * 0.02f + (float)index) * 6.0f;
        float twinkle =
            0.35f + 0.35f * sinf((float)tick * 0.07f + (float)index * 1.7f);
        float size = (seed & 1u) != 0u ? 1.0f : 2.0f;
        ki_td_soft_fill_rect(
            renderer, view, base_x + sway, y, size, size,
            (seed & 2u) != 0u ? UINT32_C(0xffe08a) : UINT32_C(0xbff6ff),
            twinkle);
    }
}

static void draw_title_backdrop(ki_td_soft_renderer *renderer,
                                const ki_td_view *view,
                                const game_state *game,
                                const game_graphics *graphics,
                                uint32_t tick)
{
    ki_td_rgba8 plate;
    float width = (float)presentation_width(game);
    float height = (float)presentation_height(game);
    int band;
    ki_td_soft_clear(renderer, UINT32_C(0x05070c));
    if (game_graphics_title_plate(graphics, &plate)) {
        float zoom = 1.0f;
        float pan = 0.0f;
        if (!title_reduced_motion(game)) {
            float phase = (float)(tick % 2400u) / 2400.0f * 6.2831853f;
            zoom = 1.035f + 0.025f * sinf(phase);
            pan = 5.0f * sinf(phase * 0.5f);
        }
        draw_painted_plate(
            renderer, view, &plate,
            -(zoom - 1.0f) * width * 0.5f + pan,
            -(zoom - 1.0f) * height * 0.35f,
            width * zoom - (zoom - 1.0f) * width * 0.5f + pan,
            height * zoom - (zoom - 1.0f) * height * 0.35f);
    } else {
        ki_td_soft_fill_rect(renderer, view, 0.0f, 0.0f, width, height,
                             UINT32_C(0x16305a), 1.0f);
    }
    /* A soft floor of shade keeps the menu legible on the bright meadow. */
    for (band = 0; band < 12; ++band) {
        float top = height * 0.56f + (float)band * height * 0.04f;
        ki_td_soft_fill_rect(renderer, view, 0.0f, top, width,
                             height * 0.04f + 1.0f, UINT32_C(0x040a12),
                             0.035f * (float)(band + 1));
    }
    if (game && game->accessibility_mode != GAME_ACCESSIBILITY_STANDARD &&
        game->accessibility_mode != GAME_ACCESSIBILITY_REDUCED_MOTION)
        ki_td_soft_fill_rect(renderer, view, 0.0f, 0.0f, width, height,
                             GAME_PROFILE.panel, 0.30f);
    draw_title_motes(renderer, view, game, tick);
}

static void draw_title_party(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, const game_state *game,
                             const game_graphics *graphics, uint32_t tick)
{
    float width = (float)presentation_width(game);
    float height = (float)presentation_height(game);
    int size = presentation_width(game) >= GAME_LOGICAL_WIDTH ? 60 : 48;
    int index;
    for (index = FANTASY_PARTY_COUNT - 1; index >= 0; --index) {
        float foot_x = width * (0.725f + 0.062f * (float)index);
        float foot_y = height * (0.805f + 0.030f * (float)index);
        int pose = BATTLE_POSE_IDLE_A;
        int row = game_active_sprite(game, index);
        if (row < 0) continue;
        if (!title_reduced_motion(game) &&
            ((tick / 50u) + (uint32_t)index * 3u) % 7u == 0u)
            pose = BATTLE_POSE_IDLE_B_READY;
        ki_td_soft_fill_ellipse(renderer, view, foot_x, foot_y + 1.0f,
                                (float)size * 0.22f, 3.0f,
                                UINT32_C(0x05070c), 0.45f);
        (void)draw_battle_pose_foot(renderer, view, graphics, pose, row,
                                    foot_x, foot_y, size, true, 1.0f);
    }
}

static void draw_title_header(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, const game_state *game,
                              const game_graphics *graphics,
                              const game_title *title)
{
    float width = (float)presentation_width(game);
    float height = (float)presentation_height(game);
    int crest = presentation_height(game) * 21 / 100;
    int scale = title_logo_scale(game);
    float reveal = title->phase == GAME_TITLE_PHASE_INTRO ?
        title_ease_out((float)title->phase_tick / 90.0f) : 1.0f;
    float drop = title_reduced_motion(game) ? 0.0f : (1.0f - reveal) * -18.0f;
    float crest_y = height * 0.03f + drop;
    int logo_y = title_logo_top(game) + (int)drop;
    int logo_width = title_logo_width(TITLE_LOGO_TEXT, scale);
    ki_td_rgba8 image;
    if (game_graphics_title_crest(graphics, &image)) {
        float glow = title_reduced_motion(game) ? 0.05f :
            0.045f + 0.025f * sinf((float)title->tick * 0.035f);
        int ring;
        /* Stacked faint discs read as a warm radial bloom, not a plate. */
        for (ring = 0; ring < 6; ++ring)
            ki_td_soft_fill_circle(
                renderer, view, width * 0.5f,
                crest_y + (float)crest * 0.5f,
                (float)crest * (0.50f - 0.06f * (float)ring),
                UINT32_C(0xffd884), glow * reveal);
        (void)draw_image_fitted(renderer, view, &image,
                                width * 0.5f - (float)crest * 0.5f, crest_y,
                                crest, crest, false, reveal);
    }
    draw_title_logo(renderer, view, game,
                    (float)((int)width - logo_width) * 0.5f, (float)logo_y,
                    TITLE_LOGO_TEXT, scale, title->tick, reveal);
    if (reveal > 0.5f) {
        sr_canvas *canvas = ki_td_soft_canvas(renderer);
        int sub_width = kfui_text_width(TITLE_SUBTITLE);
        float sub_y = (float)(logo_y + 7 * scale + 6);
        float rule = (float)(logo_width - sub_width) * 0.5f - 14.0f;
        uint32_t cream =
            present_color(game, UINT32_C(0xf3e6c4), UINT32_C(0xffffff));
        if (rule > 8.0f) {
            ki_td_soft_fill_rect(renderer, view,
                                 (width - (float)logo_width) * 0.5f + 4.0f,
                                 sub_y + 3.0f, rule - 4.0f, 1.0f,
                                 UINT32_C(0xe9c46a), 0.85f);
            ki_td_soft_fill_rect(renderer, view,
                                 (width + (float)sub_width) * 0.5f + 14.0f,
                                 sub_y + 3.0f, rule - 4.0f, 1.0f,
                                 UINT32_C(0xe9c46a), 0.85f);
        }
        text_at(canvas, view, (width - (float)sub_width) * 0.5f, sub_y,
                TITLE_SUBTITLE, cream, 1);
    }
}

static void draw_title_footer(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, const game_state *game,
                              const char *hint)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    int width = presentation_width(game);
    int height = presentation_height(game);
    uint32_t dim = present_color(game, UINT32_C(0xb9c6d6), UINT32_C(0xffffff));
    text_at(canvas, view, 6.0f, (float)(height - 11), "v" GAME_VERSION_STRING,
            dim, 1);
    if (hint)
        text_at(canvas, view,
                (float)(width - 6 - kfui_text_width(hint)),
                (float)(height - 11), hint, dim, 1);
}

static void draw_title_menu(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, const game_state *game,
                            const game_title *title)
{
    game_title layout = *title;
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    uint32_t text = UINT32_C(0xffffff);
    uint32_t disabled = kfui_dim_text(game);
    int item;
    layout.phase = GAME_TITLE_PHASE_MENU;
    game_title_layout(game, &layout);
    draw_kfui_window(renderer, view, game, layout.row_x - 6,
                     layout.row_y - 6, TITLE_MENU_WIDTH,
                     GAME_TITLE_ITEM_COUNT * TITLE_ROW_HEIGHT + 12);
    for (item = 0; item < GAME_TITLE_ITEM_COUNT; ++item) {
        int y = layout.row_y + item * TITLE_ROW_HEIGHT;
        const char *name = game_title_item_name(item);
        bool enabled = game_title_item_enabled(title, item);
        bool selected = item == title->cursor;
        if (selected)
            draw_kfui_select_row(renderer, view, game,
                                 (float)layout.row_x, (float)y,
                                 (float)layout.row_width,
                                 (float)TITLE_ROW_HEIGHT);
        kfui_text_at(renderer, view,
                     layout.row_x + (layout.row_width -
                                     kfui_text_width(name)) / 2,
                     y + 3, name,
                     !enabled ? disabled : (selected ? accent : text));
        if (selected) {
            float bob = title_reduced_motion(game) ? 0.0f :
                (float)((title->tick / 12u) % 2u);
            draw_kfui_cursor(renderer, view,
                             (float)layout.row_x + 4.0f + bob,
                             (float)y + 2.0f, accent);
        }
    }
}

static void draw_title_difficulty(ki_td_soft_renderer *renderer,
                                  const ki_td_view *view,
                                  const game_state *game,
                                  const game_title *title)
{
    game_title layout = *title;
    uint32_t accent =
        present_color(game, UINT32_C(0xffe46b), UINT32_C(0xffffff));
    int box_x;
    int box_y;
    int box_height = 3 * TITLE_ROW_HEIGHT + 56;
    int row;
    char lines[3][GAME_LOCALIZATION_LINE_BYTES];
    size_t count;
    size_t line;
    layout.phase = GAME_TITLE_PHASE_DIFFICULTY;
    game_title_layout(game, &layout);
    box_x = layout.row_x - 8;
    box_y = layout.row_y - 22;
    draw_kfui_window(renderer, view, game, box_x, box_y,
                     TITLE_DIFFICULTY_WIDTH, box_height);
    kfui_text_at(renderer, view, box_x + 10, box_y + 8,
                 "Choose the road ahead", accent);
    for (row = 0; row < 3; ++row) {
        int y = layout.row_y + row * TITLE_ROW_HEIGHT;
        bool selected = row == title->difficulty_cursor;
        if (selected) {
            draw_kfui_select_row(renderer, view, game,
                                 (float)layout.row_x, (float)y,
                                 (float)layout.row_width,
                                 (float)TITLE_ROW_HEIGHT);
            draw_kfui_cursor(renderer, view, (float)layout.row_x + 3.0f,
                             (float)y + 2.0f, accent);
        }
        kfui_text_at(renderer, view, layout.row_x + 16, y + 3,
                     game_difficulty_name(game_title_difficulty_at(row)),
                     selected ? accent : UINT32_C(0xffffff));
    }
    count = wrap_text(
        game_difficulty_summary(
            game_title_difficulty_at(title->difficulty_cursor)),
        lines, 3u, 22u);
    for (line = 0u; line < count; ++line)
        kfui_text_at(renderer, view, layout.row_x + layout.row_width + 8,
                     layout.row_y + 3 + (int)line * 11, lines[line],
                     UINT32_C(0xe8eef5));
    kfui_text_at(renderer, view, box_x + 10,
                 box_y + box_height - 14,
                 "Change it any time in Settings.", kfui_dim_text(game));
}

bool game_render_title(ki_td_soft_renderer *renderer, const game_state *game,
                       const game_graphics *graphics,
                       const game_title *title, const game_state *demo)
{
    ki_td_view view;
    bool controller;
    if (!renderer || !game || !title) return false;
    if (title->phase == GAME_TITLE_PHASE_ATTRACT && demo) {
        sr_canvas *canvas;
        int width;
        if (!game_render(renderer, demo, graphics) ||
            !game_fit_view(demo, ki_td_soft_width(renderer),
                           ki_td_soft_height(renderer), &view))
            return false;
        canvas = ki_td_soft_canvas(renderer);
        width = presentation_width(demo);
        draw_kfui_window(renderer, &view, demo, width - 122, 4, 118, 20);
        kfui_text_at(renderer, &view, width - 114, 10, "DEMO",
                     UINT32_C(0xffe46b));
        text_at(canvas, &view, (float)(width - 82), 10.0f, "Press any key",
                UINT32_C(0xffffff), 1);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (!game_fit_view(game, ki_td_soft_width(renderer),
                       ki_td_soft_height(renderer), &view))
        return false;
    controller = game->prompt_device == GAME_PROMPT_CONTROLLER;
    draw_title_backdrop(renderer, &view, game, graphics, title->tick);
    if (title->phase == GAME_TITLE_PHASE_OVERLAY) {
        ki_td_soft_fill_rect(renderer, &view, 0.0f, 0.0f,
                             (float)presentation_width(game),
                             (float)presentation_height(game),
                             UINT32_C(0x02040a), 0.55f);
        if (game->input_system_open == GAME_INPUT_OVERLAY_HELP)
            draw_help(renderer, &view, game);
        else if (game->input_system_open == GAME_INPUT_OVERLAY_SAVE_BROWSER)
            draw_save_browser(renderer, &view, ki_td_soft_canvas(renderer),
                              game);
        else if (game->input_system_open == GAME_INPUT_OVERLAY_SETTINGS)
            draw_settings(renderer, &view, ki_td_soft_canvas(renderer), game);
        draw_large_text_focus(renderer, &view, game);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (title->phase != GAME_TITLE_PHASE_DIFFICULTY)
        draw_title_party(renderer, &view, game, graphics, title->tick);
    draw_title_header(renderer, &view, game, graphics, title);
    if (title->phase == GAME_TITLE_PHASE_INTRO) {
        float fade = 1.0f - title_ease_out((float)title->phase_tick / 60.0f);
        if (title->phase_tick > 70u && (title->tick / 24u) % 2u == 0u) {
            const char *prompt =
                controller ? "Press A" : "Press Enter";
            int pw = kfui_text_width(prompt);
            kfui_text_at(renderer, &view,
                         (presentation_width(game) - pw) / 2,
                         presentation_height(game) * 3 / 4, prompt,
                         UINT32_C(0xffffff));
        }
        if (fade > 0.0f && !title_reduced_motion(game))
            ki_td_soft_fill_rect(renderer, &view, 0.0f, 0.0f,
                                 (float)presentation_width(game),
                                 (float)presentation_height(game),
                                 UINT32_C(0x000000), fade);
        draw_title_footer(renderer, &view, game, NULL);
    } else if (title->phase == GAME_TITLE_PHASE_DIFFICULTY) {
        draw_title_difficulty(renderer, &view, game, title);
        draw_title_footer(renderer, &view, game,
                          controller ? "A Begin  B Back" :
                          "Enter Begin  Esc Back");
    } else {
        draw_title_menu(renderer, &view, game, title);
        draw_title_footer(renderer, &view, game,
                          controller ? "A Select  B Back" :
                          "Enter Select  Esc Back  Mouse");
    }
    return ki_td_soft_pack_rgba(renderer) != NULL;
}
