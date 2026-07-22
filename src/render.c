#include "game.h"

#include <stdio.h>

#define MAP_X 20.0f
#define MAP_Y 38.0f
#define TILE_W 14.0f
#define TILE_H 10.0f

static uint32_t tile_color(char tile)
{
    switch (tile) {
    case '#': return GAME_PROFILE.wall;
    case '~': return GAME_PROFILE.hazard;
    case 'N': return GAME_PROFILE.accent;
    default: return GAME_PROFILE.ground;
    }
}

static int title_scale(const ki_td_view *view)
{
    return view->scale >= 2.0f ? 2 : 1;
}

static void text_at(sr_canvas *canvas, const ki_td_view *view,
                    float x, float y, const char *text,
                    uint32_t color, int scale)
{
    sr_text_shadow(canvas, (float)ki_td_screen_x(view, x),
                   (float)ki_td_screen_y(view, y), text, color, 1.0f, scale);
}

static void draw_bar(ki_td_soft_renderer *renderer, const ki_td_view *view,
                     float x, float y, float width, int value, int maximum,
                     uint32_t color)
{
    float fill = 0.0f;
    if (maximum > 0) fill = width * (float)value / (float)maximum;
    if (fill < 0.0f) fill = 0.0f;
    if (fill > width) fill = width;
    ki_td_soft_fill_rect(renderer, view, x, y, width, 5.0f,
                         UINT32_C(0x081018), 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                         fill > 2.0f ? fill - 2.0f : 0.0f, 3.0f,
                         color, 1.0f);
}

static void draw_world(ki_td_soft_renderer *renderer,
                       const ki_td_view *world_view,
                       const game_state *game)
{
    int x;
    int y;
    for (y = 0; y < GAME_WORLD_ROWS; ++y) {
        for (x = 0; x < GAME_WORLD_COLUMNS; ++x) {
            char tile = GAME_PROFILE.world[y][x];
            float px = MAP_X + (float)x * TILE_W;
            float py = MAP_Y + (float)y * TILE_H;
            ki_td_soft_fill_rect(renderer, world_view, px, py,
                                 TILE_W - 1.0f, TILE_H - 1.0f,
                                 tile_color(tile), 1.0f);
            if (tile == 'N')
                ki_td_soft_fill_circle(renderer, world_view,
                                       px + TILE_W * 0.5f,
                                       py + TILE_H * 0.5f, 2.3f,
                                       GAME_PROFILE.background, 1.0f);
        }
    }
    {
        float player_x = MAP_X + (float)game->player_x * TILE_W +
                         TILE_W * 0.5f;
        float player_y = MAP_Y + (float)game->player_y * TILE_H +
                         TILE_H * 0.5f;
        ki_td_soft_fill_circle(renderer, world_view, player_x, player_y,
                               4.2f, GAME_PROFILE.player, 1.0f);
        ki_td_soft_fill_circle(renderer, world_view, player_x + 1.0f,
                               player_y - 1.0f, 1.2f,
                               GAME_PROFILE.background, 1.0f);
    }
}

static void draw_encounter(ki_td_soft_renderer *renderer,
                           const ki_td_view *world_view,
                           const ki_td_view *ui_view,
                           const game_state *game)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[96];
    ki_td_soft_fill_rect(renderer, world_view, 28.0f, 44.0f,
                         264.0f, 116.0f, GAME_PROFILE.panel, 0.98f);
    ki_td_soft_fill_rect(renderer, world_view, 34.0f, 50.0f,
                         252.0f, 12.0f, GAME_PROFILE.background, 1.0f);
    text_at(canvas, ui_view, 42.0f, 49.0f, GAME_PROFILE.enemy_name,
            GAME_PROFILE.text, 1);

    ki_td_soft_fill_circle(renderer, world_view, 88.0f, 108.0f, 16.0f,
                           GAME_PROFILE.player, 1.0f);
    ki_td_soft_fill_rect(renderer, world_view, 76.0f, 120.0f,
                         24.0f, 22.0f, GAME_PROFILE.player, 1.0f);
    ki_td_soft_fill_circle(renderer, world_view, 228.0f, 104.0f, 23.0f,
                           GAME_PROFILE.enemy, 1.0f);
    ki_td_soft_fill_rect(renderer, world_view, 207.0f, 120.0f,
                         42.0f, 20.0f, GAME_PROFILE.enemy, 1.0f);
    ki_td_soft_line(renderer, world_view, 109.0f, 110.0f,
                    196.0f, 106.0f, 2.0f, GAME_PROFILE.accent, 0.8f);

    draw_bar(renderer, world_view, 48.0f, 148.0f, 92.0f,
             game->hp, game->max_hp, GAME_PROFILE.player);
    draw_bar(renderer, world_view, 180.0f, 148.0f, 92.0f,
             game->enemy_hp, game->enemy_max_hp, GAME_PROFILE.enemy);
    (void)snprintf(label, sizeof label, "HP %d/%d", game->hp, game->max_hp);
    text_at(canvas, ui_view, 48.0f, 132.0f, label, GAME_PROFILE.text, 1);
}

bool game_render(ki_td_soft_renderer *renderer, const game_state *game)
{
    ki_td_fit_spec spec;
    ki_td_view ui_view;
    ki_td_view world_view;
    sr_canvas *canvas;
    char status[128];
    char message[64];
    if (!renderer || !game ||
        !ki_td_fit_spec_init(&spec, GAME_LOGICAL_WIDTH,
                             GAME_LOGICAL_HEIGHT,
                             ki_td_soft_width(renderer),
                             ki_td_soft_height(renderer)))
        return false;
    spec.scale_policy = KI_TD_SCALE_PIXEL_ART;
    spec.integer_scale_threshold = 2.0f;
    spec.minimum_scale = 0.5f;
    if (!ki_td_view_fit(&ui_view, &spec)) return false;
    world_view = ui_view;
    if (game->flash_ticks > 0) {
        int x = ki_td_shake_axis(game->tick, 5.0f, UINT32_C(0x43));
        int y = ki_td_shake_axis(game->tick, 4.0f, UINT32_C(0xa7));
        ki_td_view_set_offset(&world_view, x, y);
    }

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    ki_td_soft_fill_rect(renderer, &ui_view, 8.0f, 6.0f, 304.0f, 226.0f,
                         GAME_PROFILE.panel, 1.0f);
    ki_td_soft_fill_rect(renderer, &ui_view, 12.0f, 10.0f, 296.0f, 20.0f,
                         GAME_PROFILE.background, 1.0f);
    draw_world(renderer, &world_view, game);
    if (game->mode == GAME_MODE_ENCOUNTER)
        draw_encounter(renderer, &world_view, &ui_view, game);

    ki_td_soft_fill_rect(renderer, &ui_view, 16.0f, 166.0f,
                         288.0f, 60.0f, GAME_PROFILE.background, 0.96f);
    draw_bar(renderer, &ui_view, 22.0f, 191.0f, 82.0f,
             game->hp, game->max_hp, GAME_PROFILE.player);
    draw_bar(renderer, &ui_view, 112.0f, 191.0f, 82.0f,
             game->resource, game->max_resource, GAME_PROFILE.accent);

    canvas = ki_td_soft_canvas(renderer);
    text_at(canvas, &ui_view, 18.0f, 10.0f, GAME_PROFILE.title,
            GAME_PROFILE.accent, title_scale(&ui_view));
    text_at(canvas, &ui_view, 142.0f, 14.0f, GAME_PROFILE.tagline,
            GAME_PROFILE.text, 1);
    (void)snprintf(message, sizeof message, "%.52s", game->message);
    text_at(canvas, &ui_view, 22.0f, 169.0f, message,
            GAME_PROFILE.text, 1);
    (void)snprintf(status, sizeof status,
                   "HP %d  %s %d  %s %d  RANK %d",
                   game->hp, GAME_PROFILE.resource_label, game->resource,
                   GAME_PROFILE.currency_label, game->currency,
                   game->progress);
    text_at(canvas, &ui_view, 22.0f, 197.0f, status,
            GAME_PROFILE.text, 1);
    text_at(canvas, &ui_view, 22.0f, 211.0f,
            "WASD/ARROWS MOVE  ENTER ACT  B BATTLE  F5 SAVE  F9 LOAD  Q QUIT",
            GAME_PROFILE.accent, 1);
    return ki_td_soft_pack_rgba(renderer) != NULL;
}
