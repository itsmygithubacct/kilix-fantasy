#include "game.h"
#include "localization.h"

#include "kilix_ui.h"

#include <stdio.h>
#include <string.h>

#define MAP_X 20.0f
#define MAP_Y 37.0f
#define TILE_W 14.0f
#define TILE_H 10.0f
#define CHARACTER_CELL 222
#define ARDEN_ACTION_EXTENSION 44

static uint32_t present_color(const game_state *game, uint32_t normal,
                              uint32_t contrast)
{
    return game->accessibility_mode == 0 ? normal : contrast;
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

static kilix_ui_style game_ui_style(const game_state *game,
                                    uint32_t panel, uint32_t border)
{
    kilix_ui_style style;
    kilix_ui_style_init(&style);
    style.panel_color = panel;
    style.border_color = border;
    style.text_color = present_color(game, GAME_PROFILE.text,
                                     UINT32_C(0xffffff));
    style.muted_color = GAME_PROFILE.wall;
    style.accent_color = present_color(game, GAME_PROFILE.accent,
                                       UINT32_C(0x00ffff));
    style.meter_color = GAME_PROFILE.player;
    style.panel_alpha = 0.99f;
    return style;
}

static bool draw_atlas_cell(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const game_graphics *graphics,
                            game_graphics_atlas atlas, int column, int row,
                            float x, float y, int width, int height,
                            float alpha)
{
    ki_td_rgba8 image;
    if (!game_graphics_cell(graphics, atlas, column, row, &image))
        return false;
    ki_td_soft_rgba_resized(renderer, view, x, y, &image, width, height, alpha);
    return true;
}

static bool sprite_anchor(const ki_td_rgba8 *image, float *anchor_x,
                          float *anchor_y)
{
    uint64_t head_x_total = 0u;
    uint64_t head_pixels = 0u;
    int top;
    int bottom;
    int y;
    if (!ki_td_rgba8_is_valid(image) || !anchor_x || !anchor_y)
        return false;
    top = image->height;
    bottom = -1;
    for (y = 0; y < image->height; ++y) {
        const uint8_t *row =
            image->pixels + (size_t)y * image->stride;
        int x;
        for (x = 0; x < image->width; ++x) {
            if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
    }
    if (bottom < top) return false;
    {
        int head_bottom = top + (bottom - top + 1) * 2 / 5;
        for (y = top; y <= head_bottom; ++y) {
            const uint8_t *row =
                image->pixels + (size_t)y * image->stride;
            int x;
            for (x = 0; x < image->width; ++x) {
                if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
                head_x_total += (uint64_t)(unsigned int)x;
                ++head_pixels;
            }
        }
    }
    *anchor_x = head_pixels > 0u ?
        (float)((double)head_x_total / (double)head_pixels) :
        (float)image->width * 0.5f;
    *anchor_y = (float)bottom;
    return true;
}

static bool draw_foot_anchored(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const ki_td_rgba8 *image,
                               float foot_x, float foot_y,
                               int width, int height, float alpha)
{
    float anchor_x;
    float anchor_y;
    if (!sprite_anchor(image, &anchor_x, &anchor_y)) return false;
    ki_td_soft_rgba_resized(
        renderer, view,
        foot_x - anchor_x * (float)width / (float)image->width,
        foot_y - anchor_y * (float)height / (float)image->height,
        image, width, height, alpha);
    return true;
}

static bool arden_action_extension(const game_graphics *graphics,
                                   ki_td_rgba8 *image)
{
    const kilix_asset_image *atlas;
    if (image) *image = (ki_td_rgba8){0};
    if (!graphics || !image) return false;
    atlas = graphics->atlas_images[GAME_ATLAS_CHARACTERS];
    if (!kilix_asset_image_is_valid(atlas) ||
        atlas->width < (uint32_t)(CHARACTER_CELL * 7 +
                                  ARDEN_ACTION_EXTENSION) ||
        atlas->height < (uint32_t)CHARACTER_CELL)
        return false;
    *image = ki_td_rgba8_make(
        atlas->pixels + (size_t)(CHARACTER_CELL * 7) * 4u,
        ARDEN_ACTION_EXTENSION, CHARACTER_CELL);
    image->stride = atlas->stride;
    return ki_td_rgba8_is_valid(image);
}

static void draw_arden_extension_at(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, float base_x, float base_y,
    int base_width, int height)
{
    ki_td_rgba8 extension;
    int extension_width;
    if (!arden_action_extension(graphics, &extension)) return;
    extension_width =
        (ARDEN_ACTION_EXTENSION * base_width + CHARACTER_CELL / 2) /
        CHARACTER_CELL;
    ki_td_soft_rgba_resized(renderer, view,
                            base_x + (float)base_width, base_y,
                            &extension, extension_width, height, 1.0f);
}

static void draw_arden_extension_foot_anchored(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, float foot_x, float foot_y,
    int width, int height)
{
    ki_td_rgba8 base;
    float anchor_x;
    float anchor_y;
    if (!game_graphics_cell(graphics, GAME_ATLAS_CHARACTERS,
                            6, FANTASY_JOB_KNIGHT, &base) ||
        !sprite_anchor(&base, &anchor_x, &anchor_y))
        return;
    draw_arden_extension_at(
        renderer, view, graphics,
        foot_x - anchor_x * (float)width / (float)CHARACTER_CELL,
        foot_y - anchor_y * (float)height / (float)CHARACTER_CELL,
        width, height);
}

static bool player_motion_cell(const game_state *game,
                               const game_graphics *graphics,
                               int party_index,
                               ki_td_rgba8 *image)
{
    static const int side_columns[] = {4, 5, 4, 5};
    bool moving = game->walk_ticks > 0u;
    int phase = (int)((game->walk_phase / 3u) % 4u);
    int column;
    int row = game_active_sprite(game, party_index);
    bool mirrored = false;
    game_hero_motion_variant variant = GAME_HERO_MOTION_DOWN_A;
    if (game->party[party_index].roster_id == FANTASY_ROSTER_ARDEN &&
        game->standard_attack_ticks > 0 &&
        game->standard_attack_actor == party_index)
        return game_graphics_cell(graphics, GAME_ATLAS_CHARACTERS,
                                  6, row, image);
    if (game->player_facing == GAME_PLAYER_DOWN) {
        if (!moving || (phase & 1) == 0)
            column = 0;
        else
            return game_graphics_hero_motion_cell(
                graphics, row,
                phase == 1 ? GAME_HERO_MOTION_DOWN_A :
                             GAME_HERO_MOTION_DOWN_B,
                image);
    }
    else if (game->player_facing == GAME_PLAYER_UP) {
        column = 3;
        if (moving && (phase & 1) != 0)
            return game_graphics_hero_motion_cell(
                graphics, row, GAME_HERO_MOTION_UP_STEP, image);
    } else {
        column = moving ? side_columns[phase] : 4;
        mirrored = game->player_facing == GAME_PLAYER_LEFT;
    }
    if (mirrored) {
        variant = column == 4 ? GAME_HERO_MOTION_MIRRORED_SIDE :
                                GAME_HERO_MOTION_MIRRORED_WALK;
        return game_graphics_hero_motion_cell(
            graphics, row, variant, image);
    }
    return game_graphics_cell(graphics, GAME_ATLAS_CHARACTERS,
                              column, row, image);
}

static void draw_bar(ki_td_soft_renderer *renderer, const ki_td_view *view,
                     float x, float y, float width, int value, int maximum,
                     uint32_t color)
{
    kilix_ui_style style;
    kilix_ui_style_init(&style);
    style.panel_color = UINT32_C(0x080d18);
    style.border_color = GAME_PROFILE.wall;
    style.meter_color = color;
    kilix_ui_draw_meter(renderer, view,
                        (ki_td_rect){(int)x, (int)y, (int)width, 5},
                        &style, (float)value, (float)maximum, NULL);
}

static void draw_thin_bar(ki_td_soft_renderer *renderer,
                          const ki_td_view *view, float x, float y,
                          float width, int value, int maximum,
                          uint32_t color)
{
    float fill = maximum > 0 ?
        width * (float)value / (float)maximum : 0.0f;
    if (fill < 0.0f) fill = 0.0f;
    if (fill > width) fill = width;
    ki_td_soft_fill_rect(renderer, view, x, y, width, 3.0f,
                         GAME_PROFILE.wall, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                         width - 2.0f, 1.0f,
                         UINT32_C(0x080d18), 1.0f);
    if (fill > 2.0f)
        ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                             fill - 2.0f, 1.0f, color, 1.0f);
}

static void draw_tile_detail(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, const game_state *game,
                             char tile, float px, float py)
{
    uint32_t ink = present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));
    if (tile == '~' || tile == '=') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 3.0f,
                        px + 11.0f, py + 3.0f, 1.0f, ink, 0.65f);
        ki_td_soft_line(renderer, view, px + 4.0f, py + 7.0f,
                        px + 12.0f, py + 7.0f, 1.0f, ink, 0.45f);
        if (tile == '=')
            ki_td_soft_line(renderer, view, px + 1.0f, py + 5.0f,
                            px + 9.0f, py + 5.0f, 1.0f, ink, 0.8f);
    } else if (tile == '^') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 8.0f,
                        px + 7.0f, py + 1.0f, 1.5f, ink, 0.9f);
        ki_td_soft_line(renderer, view, px + 7.0f, py + 1.0f,
                        px + 12.0f, py + 8.0f, 1.5f, ink, 0.9f);
    } else if (tile == '%') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 2.0f,
                        px + 12.0f, py + 8.0f, 1.0f, ink, 0.9f);
        ki_td_soft_line(renderer, view, px + 12.0f, py + 2.0f,
                        px + 2.0f, py + 8.0f, 1.0f, ink, 0.9f);
    } else if (tile == '+') {
        ki_td_soft_fill_rect(renderer, view, px + 4.0f, py + 1.0f,
                             6.0f, 8.0f, GAME_PROFILE.background, 0.8f);
        ki_td_soft_fill_circle(renderer, view, px + 8.0f, py + 5.0f,
                               1.0f, ink, 1.0f);
    } else if (tile == 'A') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 8.0f,
                        px + 7.0f, py + 1.0f, 1.0f, ink, 1.0f);
        ki_td_soft_line(renderer, view, px + 7.0f, py + 1.0f,
                        px + 12.0f, py + 8.0f, 1.0f, ink, 1.0f);
        ki_td_soft_line(renderer, view, px + 4.0f, py + 6.0f,
                        px + 10.0f, py + 6.0f, 1.0f, ink, 1.0f);
    } else if (tile == 'P') {
        ki_td_soft_fill_circle(renderer, view, px + 7.0f, py + 5.0f,
                               3.0f, GAME_PROFILE.background, 0.8f);
        ki_td_soft_fill_circle(renderer, view, px + 7.0f, py + 5.0f,
                               1.0f, ink, 1.0f);
    } else if (tile == 'N' || tile == 'C') {
        ki_td_soft_fill_rect(renderer, view, px + 5.0f, py + 2.0f,
                             4.0f, 6.0f, GAME_PROFILE.background, 1.0f);
        ki_td_soft_line(renderer, view, px + 7.0f, py + 1.0f,
                        px + 7.0f, py + 9.0f, 1.0f, ink, 1.0f);
    } else if (tile == 'S') {
        ki_td_soft_fill_rect(renderer, view, px + 3.0f, py + 3.0f,
                             8.0f, 5.0f, UINT32_C(0x5b301f), 1.0f);
    } else if (tile == 'V') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 7.0f,
                        px + 12.0f, py + 7.0f, 2.0f, ink, 1.0f);
    } else if (tile == '!' || tile == 'B') {
        ki_td_soft_fill_circle(renderer, view, px + 7.0f, py + 5.0f,
                               tile == 'B' ? 3.5f : 2.0f,
                               GAME_PROFILE.background, 1.0f);
    } else if (tile == '>') {
        ki_td_soft_line(renderer, view, px + 4.0f, py + 2.0f,
                        px + 10.0f, py + 5.0f, 1.5f, ink, 1.0f);
        ki_td_soft_line(renderer, view, px + 10.0f, py + 5.0f,
                        px + 4.0f, py + 8.0f, 1.5f, ink, 1.0f);
    }
}

static int environment_row(const game_state *game)
{
    if (game->zone <= 0) return 0;
    if (game->zone == 1) return 1;
    if (game->zone == 2) return 2;
    return 3;
}

static int environment_column(const game_state *game, char tile, int x, int y)
{
    if (game->zone == 0) {
        if (tile == '#') return 7;
        if (tile == '~' || tile == '=') return 3;
        if (tile == '^') return 7;
        if (tile == '>') return 2;
        if (tile == 'V') return 4;
        return (x + y) & 1;
    }
    if (game->zone == 1) {
        if (tile == '#') return ((x + y) & 1) != 0 ? 1 : 2;
        if (tile == 'S') return 4;
        if (tile == 'C') return 6;
        if (tile == '>') return 3;
        return 0;
    }
    if (game->zone == 2) {
        if (tile == '#') return 3;
        if (tile == '~' || tile == '=') return 6;
        if (tile == '!' || tile == 'B' || tile == 'C') return 4;
        if (tile == '>') return 7;
        return (x + y) % 3;
    }
    if (game->zone == 3) {
        if (tile == '#') return 2;
        if (tile == 'S') return 2;
        if (tile == 'C' || tile == 'B') return 3;
        if (tile == '>') return 0;
        return 1;
    }
    if (tile == '~' || tile == '=') return 6;
    if (tile == '^') return 2;
    if (tile == 'C' || tile == 'B' || tile == '!') return 7;
    if (tile == '>') return 0;
    return 5;
}

static void draw_world(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, const game_state *game,
                       const game_graphics *graphics)
{
    ki_td_cell_bounds visible = {
        0, 0, GAME_WORLD_COLUMNS, GAME_WORLD_ROWS
    };
    kilix_world_grid grid;
    kilix_world_td_layout layout;
    kilix_world_td_rect player_rect;
    bool have_player_rect;
    int x;
    int y;
    (void)ki_td_view_visible_cells(
        view, (ki_td_rect){0, 0, renderer->width, renderer->height},
        MAP_X, MAP_Y, (int)TILE_W, (int)TILE_H,
        GAME_WORLD_COLUMNS, GAME_WORLD_ROWS, 1, &visible);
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
    for (y = visible.first_row;
         y < visible.first_row + visible.row_count; ++y) {
        for (x = visible.first_column;
             x < visible.first_column + visible.column_count; ++x) {
            char tile = game_zone_tile(game, x, y);
            bool completed =
                (
                    game_world_event_completed(game, x, y) ||
                    game_world_interaction_completed(game, x, y)
                ) &&
                (
                    tile == '!' || tile == 'B' || tile == 'N' ||
                    tile == '+'
                );
            char visual_tile = completed ? '.' : tile;
            uint32_t color = tile_color(game, tile);
            float px = MAP_X + (float)x * TILE_W;
            float py = MAP_Y + (float)y * TILE_H;
            if (completed) color = tile_color(game, '.');
            ki_td_soft_fill_rect(renderer, view, px, py,
                                 TILE_W - 1.0f, TILE_H - 1.0f,
                                 color, 1.0f);
            (void)draw_atlas_cell(renderer, view, graphics,
                                  GAME_ATLAS_ENVIRONMENT,
                                  environment_column(game, visual_tile, x, y),
                                  environment_row(game), px, py,
                                  (int)TILE_W - 1, (int)TILE_H - 1,
                                  game->accessibility_mode == 0 ? 0.94f : 0.52f);
            draw_tile_detail(renderer, view, game, visual_tile, px, py);
            if (visual_tile == 'C')
                (void)draw_atlas_cell(renderer, view, graphics,
                                      GAME_ATLAS_ITEMS_EFFECTS, 7, 3,
                                      px + 2.0f, py + 1.0f, 10, 8, 1.0f);
            else if (visual_tile == '!')
                (void)draw_atlas_cell(renderer, view, graphics,
                                      GAME_ATLAS_ITEMS_EFFECTS, 6, 3,
                                      px + 2.0f, py + 1.0f, 10, 8, 1.0f);
        }
    }
    for (x = 0; x < FANTASY_VEHICLE_COUNT; ++x) {
        uint32_t bit = UINT32_C(1) << (unsigned int)x;
        float px;
        float py;
        if ((game->vehicle_unlocked & bit) == 0u ||
            game->vehicle_zone[x] != game->zone ||
            game->vehicle_mode == x + 1)
            continue;
        px = MAP_X + (float)game->vehicle_x[x] * TILE_W + TILE_W * 0.5f;
        py = MAP_Y + (float)game->vehicle_y[x] * TILE_H + TILE_H * 0.5f;
        ki_td_soft_fill_ellipse(
            renderer, view, px, py + 2.0f,
            x == 3 ? 7.0f : 5.0f, x == 2 ? 4.0f : 2.5f,
            vehicle_color(x), 0.95f);
        if (x == 3)
            ki_td_soft_line(renderer, view, px, py - 5.0f,
                            px, py + 3.0f, 1.0f,
                            GAME_PROFILE.text, 0.9f);
    }
    for (x = 0; x < FANTASY_EVENT_ACTOR_COUNT; ++x) {
        const fantasy_event_actor *actor = &game->event_actors[x];
        float px;
        float py;
        if (actor->visible == 0) continue;
        px = MAP_X + (float)actor->x * TILE_W + TILE_W * 0.5f;
        py = MAP_Y + (float)actor->y * TILE_H + TILE_H * 0.5f;
        ki_td_soft_fill_circle(
            renderer, view, px, py,
            3.0f + (float)(actor->pose & 1),
            present_color(
                game, UINT32_C(0xd8b76a), UINT32_C(0xffffff)),
            1.0f);
        ki_td_soft_line(renderer, view, px - 4.0f, py + 4.0f,
                        px + 4.0f, py + 4.0f, 1.0f,
                        GAME_PROFILE.background, 1.0f);
    }
    {
        float px = have_player_rect ?
            player_rect.x + player_rect.width * 0.5f :
            MAP_X + (float)game->player_x * TILE_W + TILE_W * 0.5f;
        float py = have_player_rect ?
            player_rect.y + player_rect.height * 0.5f :
            MAP_Y + (float)game->player_y * TILE_H + TILE_H * 0.5f;
        uint32_t body = present_color(game, GAME_PROFILE.player,
                                      UINT32_C(0xffffff));
        ki_td_rgba8 player;
        ki_td_soft_fill_ellipse(renderer, view, px, py + 5.0f, 7.0f, 2.5f,
                                UINT32_C(0x05070c), 0.65f);
        if (!player_motion_cell(game, graphics, game->active_member,
                                &player) ||
            !draw_foot_anchored(renderer, view, &player, px, py + 5.0f,
                                22, 22, 1.0f)) {
            ki_td_soft_fill_circle(renderer, view, px, py - 1.0f, 4.0f,
                                   body, 1.0f);
            ki_td_soft_fill_circle(renderer, view, px - 4.0f, py + 3.0f, 2.5f,
                                   GAME_PROFILE.accent, 1.0f);
            ki_td_soft_fill_circle(renderer, view, px + 4.0f, py + 3.0f, 2.5f,
                                   GAME_PROFILE.enemy, 1.0f);
        }
        if (game->standard_attack_ticks > 0 &&
            game->standard_attack_actor == game->active_member &&
            game->party[game->active_member].roster_id ==
                FANTASY_ROSTER_ARDEN)
            draw_arden_extension_foot_anchored(
                renderer, view, graphics, px, py + 5.0f, 22, 22);
        if (game->vehicle_mode != 0) {
            int vehicle = game->vehicle_mode - 1;
            ki_td_soft_line(renderer, view, px - 7.0f, py + 6.0f,
                            px + 7.0f, py + 6.0f,
                            vehicle == 2 ? 3.0f : 2.0f,
                            vehicle_color(vehicle), 1.0f);
            if (vehicle == 3)
                ki_td_soft_line(renderer, view, px, py - 8.0f,
                                px, py + 6.0f, 1.0f,
                                vehicle_color(vehicle), 1.0f);
        }
    }
}

static void draw_party_card(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, sr_canvas *canvas,
                            const game_state *game,
                            const game_graphics *graphics,
                            int index, float y)
{
    const fantasy_party_member *member = &game->party[index];
    bool participating =
        game_party_member_participates(game, index);
    bool attacking = game->standard_attack_ticks > 0 &&
                     game->standard_attack_actor == index;
    bool hit = game->enemy_attack_ticks > 0 &&
               (game->enemy_attack_target == -2 ||
                game->enemy_attack_damage > 0) &&
               (game->enemy_attack_target == index ||
                game->enemy_attack_target == -2);
    uint32_t border =
        index == game->active_member &&
        game->party_atb[index].phase == FANTASY_ATB_SELECTING ?
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff)) :
        GAME_PROFILE.wall;
    char label[96];
    ki_td_soft_fill_rect(renderer, view, 22.0f, y, 165.0f, 24.0f,
                         border, 1.0f);
    ki_td_soft_fill_rect(renderer, view, 24.0f, y + 2.0f, 161.0f, 20.0f,
                         GAME_PROFILE.background, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_CHARACTERS,
                          member->hp > 0 ?
                          (hit ? 7 : (attacking ? 6 : 0)) :
                          7, game_active_sprite(game, index),
                          22.0f +
                          (hit ?
                           (float)((game->enemy_attack_ticks & 1) * 2 - 1) :
                           0.0f),
                          y + 1.0f, 20, 22,
                          member->hp > 0 && participating ?
                          1.0f : 0.45f);
    if (attacking &&
        member->roster_id == FANTASY_ROSTER_ARDEN)
        draw_arden_extension_at(
            renderer, view, graphics, 22.0f, y + 1.0f, 20, 22);
    if (game_setting_value(
            game, GAME_SETTING_COLOR_CUES) ==
            GAME_COLOR_CUES_SHAPES_AND_TEXT)
        (void)snprintf(
            label, sizeof label, "%c%s L%d %c [%c]%.5s",
            index == game->selected_party ? '>' : ' ',
            game_active_party_name(game, index), member->level,
            member->row == 0 ? 'F' : 'B',
            !participating ? '~' :
            (member->hp <= 0 ? 'X' :
             (member->statuses != 0u ? '!' : '=')),
            participating ?
            game_status_mask_name(member->statuses) : "WATCH");
    else
        (void)snprintf(
            label, sizeof label, "%c%s L%d %c %.5s",
            index == game->selected_party ? '>' : ' ',
            game_active_party_name(game, index), member->level,
            member->row == 0 ? 'F' : 'B',
            participating ?
            game_status_mask_name(member->statuses) : "WATCH");
    text_at(canvas, view,
            attacking && member->roster_id == FANTASY_ROSTER_ARDEN ?
            51.0f : 45.0f,
            y + 2.0f, label, GAME_PROFILE.text, 1);
    draw_bar(renderer, view, 45.0f, y + 11.0f, 58.0f,
             member->hp, member->max_hp, GAME_PROFILE.player);
    draw_bar(renderer, view, 106.0f, y + 11.0f, 37.0f,
             member->mp, member->max_mp, GAME_PROFILE.accent);
    draw_bar(renderer, view, 45.0f, y + 17.0f, 98.0f,
             (int)game->party_atb[index].gauge,
             (int)FANTASY_ATB_GAUGE_MAX,
             game->party_atb[index].phase == FANTASY_ATB_SELECTING ||
             game->party_atb[index].phase == FANTASY_ATB_READY ?
             GAME_PROFILE.accent : UINT32_C(0xe8d157));
    (void)snprintf(label, sizeof label, "%d/%d", member->hp, member->mp);
    text_at(canvas, view, 147.0f, y + 11.0f, label,
            member->hp > 0 ? GAME_PROFILE.text : GAME_PROFILE.enemy, 1);
}

static const char *affinity_name(fantasy_element_outcome outcome)
{
    switch (outcome) {
    case FANTASY_ELEMENT_WEAK: return "WEAK";
    case FANTASY_ELEMENT_RESIST: return "RESIST";
    case FANTASY_ELEMENT_IMMUNE: return "IMMUNE";
    case FANTASY_ELEMENT_ABSORB: return "ABSORB";
    default: return "NORMAL";
    }
}

static const char *affinity_shape(fantasy_element_outcome outcome)
{
    switch (outcome) {
    case FANTASY_ELEMENT_WEAK: return "+";
    case FANTASY_ELEMENT_RESIST: return "-";
    case FANTASY_ELEMENT_IMMUNE: return "X";
    case FANTASY_ELEMENT_ABSORB: return "O";
    default: return "=";
    }
}

static float enemy_screen_x(const game_state *game, int index)
{
    if (game->formation == FANTASY_FORMATION_PREEMPTIVE) return 266.0f;
    if (game->formation == FANTASY_FORMATION_BACK) return 224.0f;
    if (game->formation == FANTASY_FORMATION_PINCER)
        return index % 2 == 0 ? 216.0f : 276.0f;
    if (game->formation == FANTASY_FORMATION_SIDE)
        return game->enemies[index].row == 0 ? 236.0f : 268.0f;
    return 246.0f;
}

static void draw_enemy(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, sr_canvas *canvas,
                       const game_state *game,
                       const game_graphics *graphics,
                       int index, float y)
{
    const fantasy_enemy *enemy = &game->enemies[index];
    uint32_t body = present_color(game, GAME_PROFILE.enemy,
                                  UINT32_C(0xff4f8b));
    const char *state = enemy->phase == 2 ? " PHASE2" :
                        (enemy->phase == 1 ? " CHARGE" : "");
    char label[80];
    float x = enemy_screen_x(game, index);
    float radius = enemy->part != 0 ? 10.0f : 12.0f;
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
    if (index == game->selected_enemy)
        (void)draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_INTERFACE,
                              4, 3, x - 21.0f, y - 4.0f, 42, 35, 0.9f);
    if (!draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_ENEMIES,
                         sprite_column, game_enemy_sprite(enemy->kind),
                         x - 29.0f, y - 1.0f, 58, 29,
                         enemy->hp > 0 ? 1.0f : 0.3f)) {
        if (index == game->selected_enemy)
            ki_td_soft_fill_circle(renderer, view, x, y + 12.0f, radius + 3.0f,
                                   GAME_PROFILE.accent, 1.0f);
        ki_td_soft_fill_circle(renderer, view, x, y + 12.0f, radius,
                               body, enemy->hp > 0 ? 1.0f : 0.2f);
        ki_td_soft_fill_circle(renderer, view, x - 3.0f, y + 9.0f, 1.5f,
                               GAME_PROFILE.background, 1.0f);
        ki_td_soft_fill_circle(renderer, view, x + 3.0f, y + 9.0f, 1.5f,
                               GAME_PROFILE.background, 1.0f);
    }
    if (game_enemy_scanned(game, enemy->kind)) {
        fantasy_element_outcome affinity =
            game_enemy_affinity(
                enemy->kind, game_spell_element(game->selected_spell));
        if (game_setting_value(
                game, GAME_SETTING_COLOR_CUES) ==
                GAME_COLOR_CUES_SHAPES_AND_TEXT)
            (void)snprintf(
                label, sizeof label, "%c%.10s L%d %d/%d [%s]%s",
                index == game->selected_enemy ? '>' : ' ',
                game_enemy_name(enemy->kind),
                game_enemy_level(enemy->kind),
                enemy->hp, enemy->max_hp,
                affinity_shape(affinity), affinity_name(affinity));
        else
            (void)snprintf(
                label, sizeof label, "%c%.10s L%d %d/%d %s",
                index == game->selected_enemy ? '>' : ' ',
                game_enemy_name(enemy->kind),
                game_enemy_level(enemy->kind),
                enemy->hp, enemy->max_hp,
                affinity_name(affinity));
    }
    else
        (void)snprintf(label, sizeof label, "%c%.15s%s",
                       index == game->selected_enemy ? '>' : ' ',
                       game_enemy_name(enemy->kind), state);
    text_at(canvas, view, 194.0f, y + 25.0f, label, GAME_PROFILE.text, 1);
    draw_thin_bar(renderer, view, 198.0f, y + 32.0f, 91.0f,
                  enemy->hp, enemy->max_hp, body);
    draw_thin_bar(renderer, view, 198.0f, y + 36.0f, 91.0f,
                  (int)game->enemy_atb[index].gauge,
                  (int)FANTASY_ATB_GAUGE_MAX, UINT32_C(0xe8d157));
}

static void draw_enemy_attack(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              sr_canvas *canvas,
                              const game_state *game)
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
    source_x = enemy_screen_x(game, actor);
    source_y = 49.0f + (float)actor * 36.0f;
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
        text_at(canvas, view, 202.0f, source_y - 21.0f,
                "ENEMY ACTION", warning, 1);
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
        target_x = 32.0f;
        target_y = 48.0f + (float)target * 27.0f;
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
            text_at(canvas, view, target_x + 12.0f,
                    target_y - 11.0f, damage,
                    UINT32_C(0xffe5a0), 1);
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

static void draw_spell_action(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              sr_canvas *canvas,
                              const game_state *game,
                              const game_graphics *graphics)
{
    const fantasy_battle_action *action = &game->battle_action;
    fantasy_element element;
    uint32_t color;
    float source_x;
    float source_y;
    float target_x = 246.0f;
    float target_y = 85.0f;
    float progress;
    float x;
    float y;
    float pulse;
    int animation;
    int motif;
    int index;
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
    color = spell_effect_color(game, element);
    source_x = 34.0f;
    source_y = 48.0f + (float)action->actor * 27.0f;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].actor_id ==
            action->target_enemy_id) {
            target_x = enemy_screen_x(game, index);
            target_y = 49.0f + (float)index * 36.0f;
            break;
        }
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        if (game->party[index].actor_id ==
            action->target_party_id) {
            target_x = 34.0f;
            target_y = 48.0f + (float)index * 27.0f;
            break;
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
    ki_td_soft_line(renderer, view, source_x, source_y,
                    target_x, target_y, 1.25f, color, 0.62f);
    if (!draw_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
            animation % 8, 2, x - 11.0f, y - 11.0f,
            22, 22, 0.96f))
        ki_td_soft_fill_circle(
            renderer, view, x, y, 5.0f + pulse, color, 0.92f);
    motif = animation / 8;
    for (index = 0; index <= motif; ++index)
        ki_td_soft_fill_circle(
            renderer, view, target_x, target_y,
            10.0f + (float)index * 5.0f + pulse,
            color, 0.12f + (float)index * 0.04f);
    text_at(
        canvas, view, 190.0f, 126.0f,
        game_spell_name(action->spell), color, 1);
}

static void draw_encounter(ki_td_soft_renderer *renderer,
                           const ki_td_view *world_view,
                           const ki_td_view *ui_view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    ki_td_rgba8 backdrop;
    char label[112];
    int index;
    int backdrop_index = game_encounter_backdrop(game);
    bool has_backdrop = game_graphics_backdrop(graphics, backdrop_index,
                                               &backdrop);
    if (has_backdrop)
        ki_td_soft_rgba_resized(renderer, world_view, 15.0f, 34.0f,
                                &backdrop, 290, 129, 1.0f);
    ki_td_soft_fill_rect(renderer, world_view, 15.0f, 34.0f,
                         290.0f, 129.0f, GAME_PROFILE.panel,
                         has_backdrop ?
                         (game->accessibility_mode == 0 ? 0.42f : 0.66f) :
                         0.995f);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index)
        draw_party_card(renderer, world_view, canvas, game, graphics, index,
                        36.0f + (float)index * 27.0f);
    for (index = 0; index < game->enemy_count; ++index)
        draw_enemy(renderer, world_view, canvas, game, graphics, index,
                   37.0f + (float)index * 36.0f);
    draw_enemy_attack(renderer, world_view, canvas, game);
    draw_spell_action(
        renderer, world_view, canvas, game, graphics);
    {
        fantasy_element element =
            game_spell_element(game->selected_spell);
        int spell_icon =
            element == FANTASY_ELEMENT_NONE ?
            game->selected_spell % 8 :
            ((int)element - 1) % 8;
        (void)draw_atlas_cell(renderer, ui_view, graphics,
                              GAME_ATLAS_ITEMS_EFFECTS,
                              spell_icon, 2,
                              278.0f, 140.0f, 20, 20, 0.95f);
    }
    {
        static const char *const speed_names[FANTASY_BATTLE_SPEED_COUNT] = {
            "RELAXED", "SLOW", "STANDARD", "FAST", "URGENT"
        };
        (void)snprintf(
            label, sizeof label,
            "A%u %s/%s%s // %.10s/%.10s // Q%d %s",
            game->atb_tick,
            game->atb_mode == FANTASY_ATB_ACTIVE ? "ACTIVE" : "WAIT",
            speed_names[game->battle_speed],
            game->manual_pause != 0 || game->focused == 0 ? "/PAUSED" : "",
            game_formation_name(game->formation),
            game_objective_name(game->objective),
            game->ready_count,
            game->ready_count > 0 ?
            game_active_party_name(game, game->active_member) : "FILLING");
    }
    text_at(canvas, ui_view, 22.0f, 145.0f, label,
            present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff)), 1);
    if (game->prompt_device == GAME_PROMPT_CONTROLLER)
        (void)snprintf(
            label, sizeof label,
            "CMD %d/8 %-7.7s // LB/RB CHOOSE A USE X DETAIL %s",
            game->input_command_cursor + 1,
            game_command_name(
                (fantasy_command)game->input_command_cursor),
            game->input_command_cursor == FANTASY_COMMAND_UNIQUE ?
            "DPAD INPUT" : "Y TARGET");
    else
        (void)snprintf(
            label, sizeof label,
            "1 HIT 2 %.7s 3 %.7s 4 DEF 5 ROW 6 SCN 7 KIT 8 SUM",
            game_spell_name(game->selected_spell),
            game_item_name(game->selected_item));
    text_at(canvas, ui_view, 14.0f, 155.0f, label,
            GAME_PROFILE.text, 1);
}

static void draw_shop(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      sr_canvas *canvas, const game_state *game,
                      const game_graphics *graphics)
{
    kilix_ui_focus focus;
    kilix_ui_shop_item
        items[FANTASY_INVENTORY_COUNT + FANTASY_GEAR_COUNT];
    fantasy_gear_preview preview;
    int roster_id = -1;
    int loadout_slot = -1;
    int count = game_shop_listing_count(game);
    int index;
    char detail[128];
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    (void)graphics;
    for (index = 0; index < count; ++index) {
        items[index] = (kilix_ui_shop_item){
            game_shop_listing_name(game, index),
            game_shop_listing_price(game, index),
            game_shop_listing_owned(game, index),
            game_shop_listing_available(game, index)
        };
    }
    style.row_height = 14;
    style.padding = 4;
    kilix_ui_focus_init(&focus, (size_t)count, 5u);
    focus.selected = (size_t)game->menu_index;
    kilix_ui_draw_shop(renderer, view, (ki_td_rect){44, 45, 232, 112},
                       &style, NULL, &focus, items, (size_t)count,
                       game_shop_is_selling(game) ? "SELL / GIL" :
                       "BUY / GIL", game->gil);
    if (
        count > 0 &&
        game_shop_listing_preview(
            game, game->menu_index, &roster_id, &loadout_slot, &preview
        )
    ) {
        (void)snprintf(
            detail, sizeof detail,
            "%.10s S%d ATK%+d DEF%+d MAG%+d MDF%+d SPD%+d",
            game_party_name(roster_id), loadout_slot + 1,
            preview.attack_delta, preview.defense_delta,
            preview.magic_delta, preview.magic_defense_delta,
            preview.speed_delta);
    } else if (game_shop_is_selling(game)) {
        (void)snprintf(
            detail, sizeof detail,
            "SELL: UNEQUIPPED GOODS ONLY // KEY GOODS STAY PROTECTED");
    } else {
        (void)snprintf(
            detail, sizeof detail,
            "X/R: BUY-SELL // PRICES FOLLOW THIS REGION");
    }
    text_at(
        canvas, view, 49.0f, 146.0f, detail,
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff)), 1);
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
            canvas, view, 22.0f, 52.0f, clipped,
            GAME_PROFILE.accent, 1);
    }
    if (count < 1) {
        for (detail = 1; detail <= 2; ++detail) {
            if (!game_party_information_line(
                    game, detail, line, sizeof line))
                continue;
            (void)snprintf(clipped, sizeof clipped, "%.47s", line);
            text_at(
                canvas, view, 22.0f,
                64.0f + (float)(detail - 1) * 12.0f,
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
            canvas, view, 22.0f,
            62.0f + (float)row * 10.0f,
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
            canvas, view, 22.0f,
            102.0f + (float)(detail - 1) * 10.0f,
            clipped,
            detail == 1 ? GAME_PROFILE.accent :
            GAME_PROFILE.text, 1);
    }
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
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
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
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){14, 34, 292, 140},
                        &style, NULL);
    (void)snprintf(line, sizeof line,
                   "[%d/%d] %s // <%s> %s // L%d",
                   (int)page + 1,
                   FANTASY_PARTY_INFORMATION_PAGE_COUNT,
                   game_party_information_page_name(page),
                   game_active_party_name(game, game->menu_index),
                   game_active_job_name(game, game->menu_index),
                   member->level);
    text_at(canvas, view, 22.0f, 41.0f, line, GAME_PROFILE.accent, 1);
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
                55.0f + (float)index * 13.0f,
                line, index == 0 ?
                GAME_PROFILE.accent : GAME_PROFILE.text, 1);
        }
        return;
    }
    for (index = 0; index < FANTASY_LOADOUT_SLOT_COUNT; ++index) {
        float x = index < 3 ? 22.0f : 162.0f;
        float y = 56.0f + (float)(index % 3) * 13.0f;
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
        canvas, view, 176.0f, 96.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_OPTIMIZE ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cREMOVE ALL",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL ? '>' : ' ');
    text_at(
        canvas, view, 22.0f, 109.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cPRESET %-7.7s",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET ? '>' : ' ',
        game_loadout_strategy_name(strategy));
    text_at(
        canvas, view, 120.0f, 109.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cSWAP %-12.12s",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP ? '>' : ' ',
        swap_target ? game_party_name(swap_target->roster_id) : "NONE");
    text_at(
        canvas, view, 22.0f, 122.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line, "%cSORT %-7.7s",
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT ? '>' : ' ',
        game_loadout_strategy_name(strategy));
    text_at(
        canvas, view, 176.0f, 122.0f, line,
        game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT ?
        GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    (void)snprintf(
        line, sizeof line,
        "HP %d/%d MP %d/%d // A%d D%d M%d MD%d S%d",
        member->hp, member->max_hp, member->mp, member->max_mp,
        game_member_attack(member), game_member_defense(member),
        game_member_magic(member), game_member_magic_defense(member),
        member->speed);
    text_at(canvas, view, 22.0f, 135.0f, line, GAME_PROFILE.text, 1);
    if (has_preview) {
        (void)snprintf(
            line, sizeof line,
            "NEXT %.12s // %s A%+d D%+d M%+d S%+d",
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
            "APPLY BEST BALANCED OWNED BUILD // TRANSACTIONAL");
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_REMOVE_ALL) {
        (void)snprintf(
            line, sizeof line,
            "CLEAR SIX GEAR SLOTS // OWNED COUNTS STAY UNCHANGED");
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_PRESET) {
        (void)snprintf(
            line, sizeof line,
            "%s PRESET // ALL SIX SLOTS COMMIT TOGETHER",
            game_loadout_strategy_name(strategy));
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_SWAP) {
        (void)snprintf(
            line, sizeof line,
            "%s TARGET // %s CHANGE // A SWAP ALL GEAR",
            swap_target ? game_party_name(swap_target->roster_id) : "NO",
            game->prompt_device == GAME_PROMPT_CONTROLLER ? "X" : "R");
    } else if (game->menu_slot == FANTASY_LOADOUT_FOCUS_SORT) {
        (void)snprintf(
            line, sizeof line,
            "%s OWNED-GEAR ORDER // A CHANGE",
            game_loadout_strategy_name(strategy));
    } else {
        (void)snprintf(
            line, sizeof line,
            "NEXT // NO COMPATIBLE OWNED OPTION");
    }
    text_at(canvas, view, 22.0f, 148.0f, line, GAME_PROFILE.accent, 1);
    (void)snprintf(
        line, sizeof line,
        "%s SPELL %.14s SRC %s COST %d PROG %u%%",
        game->prompt_device == GAME_PROMPT_CONTROLLER ? "X" : "R",
        game_spell_name(spell), sources,
        game_spell_cost(member, spell),
        (unsigned int)member->spell_progress[spell]);
    text_at(canvas, view, 22.0f, 161.0f, line, GAME_PROFILE.text, 1);
}

static void draw_formation(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, sr_canvas *canvas,
                           const game_state *game)
{
    char line[80];
    int index;
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){20, 35, 280, 128},
                        &style, NULL);
    (void)snprintf(line, sizeof line,
                   "FORMATION // PARTY %d // SLOT %d",
                   game->active_party_group + 1, game->formation_slot + 1);
    text_at(canvas, view, 29.0f, 42.0f, line, GAME_PROFILE.accent, 1);
    for (index = 0; index < FANTASY_PARTY_COUNT; ++index) {
        const fantasy_party_member *member = &game->party[index];
        (void)snprintf(line, sizeof line, "%c%d %-9.9s %c HP %d/%d",
                       index == game->formation_slot ? '>' : ' ',
                       index + 1, game_active_party_name(game, index),
                       member->row == 0 ? 'F' : 'B',
                       member->hp, member->max_hp);
        text_at(canvas, view, 29.0f, 58.0f + (float)index * 15.0f,
                line, index == game->formation_slot ?
                GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    for (index = 0; index < FANTASY_ROSTER_COUNT; ++index) {
        const fantasy_party_member *member = game_roster_member(game, index);
        fantasy_roster_state state = game_roster_state(game, index);
        float x = 165.0f + (float)(index / 5) * 43.0f;
        float y = 58.0f + (float)(index % 5) * 15.0f;
        char state_letter =
            state == FANTASY_ROSTER_STATE_ACTIVE ? 'A' :
            (state == FANTASY_ROSTER_STATE_RESERVE ? 'R' :
             (state == FANTASY_ROSTER_STATE_GUEST ? 'G' :
              (state == FANTASY_ROSTER_STATE_SEPARATED ? 'S' : '-')));
        (void)member;
        (void)snprintf(line, sizeof line, "%c%.7s",
                       state_letter, game_party_name(index));
        text_at(canvas, view, x, y, line,
                index == game->formation_cursor ?
                GAME_PROFILE.accent : GAME_PROFILE.wall, 1);
    }
    text_at(
        canvas, view, 29.0f, 124.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD MEMBER/SLOT  A ASSIGN  X ROW  B CLOSE" :
        "UP/DOWN MEMBER  LEFT/RIGHT SLOT  ENTER ASSIGN  R ROW",
        GAME_PROFILE.text, 1);
}

static void draw_system_menu(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, sr_canvas *canvas,
                             const game_state *game)
{
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    char line[40];
    int index;

    style.panel_alpha = 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){58, 14, 204, 198},
        &style, NULL);
    text_at(canvas, view, 69.0f, 22.0f, "SYSTEM",
            GAME_PROFILE.accent, 1);
    for (index = 0; index < GAME_SYSTEM_MENU_COUNT; ++index) {
        (void)snprintf(
            line, sizeof line, "%c %s",
            index == game->input_system_cursor ? '>' : ' ',
            game_system_menu_name(index));
        text_at(
            canvas, view, 73.0f, 39.0f + (float)index * 16.0f,
            line, index == game->input_system_cursor ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    text_at(
        canvas, view, 69.0f, 194.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD CHOOSE  A SELECT  B CLOSE" :
        "ARROWS CHOOSE  ENTER SELECT  ESC CLOSE",
        GAME_PROFILE.wall, 1);
}

static void draw_save_browser(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    static const char *const world_names[FANTASY_WORLD_STATE_COUNT] = {
        "CROWNED", "OVERPRINT", "MANYROAD"
    };
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    const game_save_preview *preview;
    char line[72];
    uint32_t minutes;
    int entry_count;
    int index;

    entry_count = game->save_browser_load ?
        GAME_SAVE_ENTRY_COUNT : GAME_MANUAL_SAVE_SLOT_COUNT;
    preview = &game->save_previews[game->save_entry_cursor];
    style.panel_alpha = 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){30, 14, 260, 212},
        &style, NULL);
    text_at(
        canvas, view, 41.0f, 23.0f,
        game->save_browser_load ? "LOAD CAMPAIGN" : "SAVE CAMPAIGN",
        GAME_PROFILE.accent, 1);
    for (index = 0; index < entry_count; ++index) {
        (void)snprintf(
            line, sizeof line, "%c %-14s %s",
            index == game->save_entry_cursor ? '>' : ' ',
            game_save_entry_name(index),
            game_save_preview_status_name(
                game->save_previews[index].status));
        text_at(
            canvas, view, 45.0f, 42.0f + (float)index * 17.0f,
            line, index == game->save_entry_cursor ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    if (preview->status == GAME_SAVE_PREVIEW_VALID) {
        minutes = preview->tick / UINT32_C(3600);
        (void)snprintf(
            line, sizeof line, "LOCATION: %.39s", preview->location);
        text_at(canvas, view, 41.0f, 137.0f, line,
                GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "ROUTE: %s  CHAPTER: %d",
            world_names[preview->world_state], preview->quest_stage);
        text_at(canvas, view, 41.0f, 151.0f, line,
                GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "LEADER: %s  LEVEL: %d",
            game_party_name(preview->leader_roster_id),
            preview->leader_level);
        text_at(canvas, view, 41.0f, 165.0f, line,
                GAME_PROFILE.text, 1);
        (void)snprintf(
            line, sizeof line, "PLAY: %u:%02u  STEPS: %u",
            minutes / UINT32_C(60), minutes % UINT32_C(60),
            preview->steps);
        text_at(canvas, view, 41.0f, 179.0f, line,
                GAME_PROFILE.text, 1);
    } else {
        (void)snprintf(
            line, sizeof line, "STATUS: %s",
            game_save_preview_status_name(preview->status));
        text_at(canvas, view, 41.0f, 151.0f, line,
                preview->status == GAME_SAVE_PREVIEW_CORRUPT ?
                GAME_PROFILE.hazard : GAME_PROFILE.text, 1);
    }
    text_at(
        canvas, view, 41.0f, 207.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD CHOOSE  A CONFIRM  B BACK" :
        "ARROWS CHOOSE  ENTER CONFIRM  ESC BACK",
        GAME_PROFILE.wall, 1);
}

static void draw_battle_settings(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    char label[48];
    char line[52];
    int index;

    style.panel_alpha = 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){48, 25, 224, 170},
        &style, NULL);
    text_at(canvas, view, 59.0f, 34.0f, "BATTLE SETTINGS",
            GAME_PROFILE.accent, 1);
    for (index = 0; index < GAME_BATTLE_SETTING_COUNT; ++index) {
        game_battle_setting_label(
            game, index, label, sizeof label);
        (void)snprintf(
            line, sizeof line, "%c %s",
            index == game->input_system_cursor ? '>' : ' ', label);
        text_at(
            canvas, view, 63.0f, 53.0f + (float)index * 17.0f,
            line, index == game->input_system_cursor ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    text_at(
        canvas, view, 59.0f, 143.0f,
        "AUTO BATTLE: NOT OFFERED",
        GAME_PROFILE.wall, 1);
    text_at(
        canvas, view, 59.0f, 177.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD CHOOSE/CHANGE  A TOGGLE  B CLOSE" :
        "ARROWS CHOOSE/CHANGE  ENTER TOGGLE  ESC CLOSE",
        GAME_PROFILE.wall, 1);
}

static void draw_settings(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    char label[48];
    char line[52];
    int index;

    style.panel_alpha = 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){42, 15, 236, 210},
        &style, NULL);
    text_at(canvas, view, 53.0f, 23.0f, "GAME SETTINGS",
            GAME_PROFILE.accent, 1);
    for (index = 0; index < GAME_SETTING_COUNT; ++index) {
        game_setting_label(game, index, label, sizeof label);
        (void)snprintf(
            line, sizeof line, "%c %s",
            index == game->input_system_cursor ? '>' : ' ', label);
        text_at(
            canvas, view, 57.0f, 39.0f + (float)index * 14.0f,
            line, index == game->input_system_cursor ?
            GAME_PROFILE.accent : GAME_PROFILE.text, 1);
    }
    text_at(
        canvas, view, 53.0f, 184.0f,
        "BATTLE SETTINGS: TIME MODE / MEMORY / READY PAUSE",
        GAME_PROFILE.wall, 1);
    text_at(
        canvas, view, 53.0f, 207.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD CHOOSE/CHANGE  A APPLY  B CLOSE" :
        "ARROWS CHOOSE/CHANGE  ENTER APPLY  ESC CLOSE",
        GAME_PROFILE.wall, 1);
}

static void draw_air_destinations(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    char line[48];
    int count = game_air_destination_menu_count(game);
    int index;

    style.panel_alpha = 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){36, 22, 248, 176},
        &style, NULL);
    text_at(
        canvas, view, 47.0f, 30.0f,
        "STARLING KITE // AIR ROUTES",
        GAME_PROFILE.accent, 1);
    for (index = 0; index < count; ++index) {
        bool available = game_air_destination_available(game, index);
        (void)snprintf(
            line, sizeof line, "%c %-19.19s %s",
            index == game->input_system_cursor ? '>' : ' ',
            game_air_destination_name(index),
            available ? "READY" : "LOCKED");
        text_at(
            canvas, view, 49.0f, 49.0f + (float)index * 18.0f,
            line, index == game->input_system_cursor ?
            GAME_PROFILE.accent :
            (available ? GAME_PROFILE.text : GAME_PROFILE.wall), 1);
    }
    (void)snprintf(
        line, sizeof line, "%.42s",
        game_air_destination_text(game, game->input_system_cursor));
    text_at(
        canvas, view, 47.0f, 145.0f,
        line, GAME_PROFILE.text, 1);
    text_at(
        canvas, view, 47.0f, 178.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD CHOOSE  A LAND  B/R3 CLOSE" :
        "ARROWS CHOOSE  ENTER LAND  ESC/V CLOSE",
        GAME_PROFILE.wall, 1);
}

static void draw_dialogue(ki_td_soft_renderer *renderer,
                          const ki_td_view *view,
                          const game_state *game,
                          const game_graphics *graphics)
{
    static const int party_portraits[FANTASY_PARTY_COUNT] = {0, 2, 1, 3};
    char header[40];
    char wrapped[GAME_LOCALIZATION_MAX_LINES]
                [GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    const char *lines[GAME_LOCALIZATION_MAX_LINES] = {0};
    size_t line_count;
    size_t line;
    bool complete = false;
    ki_td_rgba8 portrait_image = {0};
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    int portrait = game->dialogue_event == 0 ? 3 :
                   party_portraits[(game->dialogue_event > 0 ?
                                    game->dialogue_event - 1 : 0) %
                                   FANTASY_PARTY_COUNT];
    if (game->event_script >= 0) {
        if (!game_localization_format(
                "dialogue.scene-step", game->event_pc,
                NULL, 0u, header, sizeof header))
            (void)snprintf(
                header, sizeof header,
                "AUTHORED SCENE // STEP %d", game->event_pc);
    } else {
        (void)snprintf(header, sizeof header, "CHRONICLE %d/3",
                       game->dialogue_line + 1);
    }
    line_count = game_localization_wrap(
        game->message, 38u, GAME_LOCALIZATION_MAX_LINES,
        wrapped, &complete);
    if (!complete || line_count == 0u) {
        (void)snprintf(
            wrapped[0], sizeof wrapped[0], "%.38s", game->message);
        line_count = 1u;
    }
    for (line = 0u; line < line_count; ++line)
        lines[line] = wrapped[line];
    (void)game_graphics_cell(graphics, GAME_ATLAS_PORTRAITS, portrait,
                             game->dialogue_line > 0 ? 1 : 0,
                             &portrait_image);
    style.panel_color = present_color(game, GAME_PROFILE.panel,
                                      UINT32_C(0x142d4f));
    style.padding = 4;
    style.row_height = 12;
    kilix_ui_draw_dialogue(
        renderer, view, (ki_td_rect){8, 54, 304, 110}, &style, NULL,
        ki_td_rgba8_is_valid(&portrait_image) ? &portrait_image : NULL,
        header, lines, line_count,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "A CONTINUE  B SKIP" : "ENTER CONTINUE  ESC SKIP");
}

static void draw_event_choice(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              const game_state *game)
{
    const char *separator = strchr(game->message, '|');
    char first[48];
    char second[48];
    char line[56];
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    size_t first_length =
        separator ? (size_t)(separator - game->message) :
        strlen(game->message);
    if (first_length >= sizeof first) first_length = sizeof first - 1u;
    (void)snprintf(first, sizeof first, "%.*s",
                   (int)first_length, game->message);
    (void)snprintf(second, sizeof second, "%.45s",
                   separator ? separator + 1 : "Continue");
    style.panel_color = present_color(
        game, GAME_PROFILE.panel, UINT32_C(0x142d4f));
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){42, 86, 236, 78},
                        &style, NULL);
    text_at(
        canvas, view, 51.0f, 93.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "WORLD CHOICE // DPAD SELECT" :
        "WORLD CHOICE // ARROWS SELECT",
        GAME_PROFILE.accent, 1);
    (void)snprintf(line, sizeof line, "%c %.43s",
                   game->event_choice == 0 ? '>' : ' ', first);
    text_at(canvas, view, 55.0f, 112.0f, line,
            game->event_choice == 0 ?
            GAME_PROFILE.text : GAME_PROFILE.wall, 1);
    (void)snprintf(line, sizeof line, "%c %.43s",
                   game->event_choice == 1 ? '>' : ' ', second);
    text_at(canvas, view, 55.0f, 130.0f, line,
            game->event_choice == 1 ?
            GAME_PROFILE.text : GAME_PROFILE.wall, 1);
    text_at(
        canvas, view, 55.0f, 149.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "A CONFIRM  B APPLY DEFAULT SKIP" :
        "ENTER CONFIRM  ESC APPLY DEFAULT SKIP",
        GAME_PROFILE.wall, 1);
}

static void draw_event_wait(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const game_state *game)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    char label[64];
    style.panel_alpha = 0.92f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){71, 111, 178, 36},
                        &style, NULL);
    (void)snprintf(label, sizeof label,
                   "SCENE CONTINUATION // %d", game->event_wait);
    text_at(canvas, view, 80.0f, 118.0f, label,
            GAME_PROFILE.accent, 1);
    text_at(
        canvas, view, 80.0f, 133.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "B SKIP TO POSTCONDITION" : "ESC SKIP TO POSTCONDITION",
        GAME_PROFILE.wall, 1);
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

static void draw_field_guide(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    sr_canvas *canvas, const game_state *game)
{
    static const float tab_x[GAME_FIELD_GUIDE_PAGE_COUNT] = {
        22.0f, 82.0f, 154.0f, 228.0f
    };
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    game_field_guide_page page =
        (game_field_guide_page)game->field_guide_page;
    game_field_guide_view entry;
    char line[56];
    char lines[5][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    int count = game_field_guide_entry_count(game, page);
    int start = game->field_guide_cursor - 3;
    int page_index;
    int row;

    if (start < 0) start = 0;
    if (start + 7 > count) start = count > 7 ? count - 7 : 0;
    style.panel_alpha = 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){12, 8, 296, 220},
        &style, NULL);
    text_at(
        canvas, view, 22.0f, 16.0f, "FIELD GUIDE",
        GAME_PROFILE.accent, 1);
    for (page_index = 0;
         page_index < GAME_FIELD_GUIDE_PAGE_COUNT; ++page_index)
        text_at(
            canvas, view, tab_x[page_index], 30.0f,
            game_field_guide_page_name(page_index),
            page_index == game->field_guide_page ?
            GAME_PROFILE.accent : GAME_PROFILE.wall, 1);
    (void)snprintf(
        line, sizeof line, "%s // %d DISCOVERED",
        game_field_guide_page_name((int)page), count);
    text_at(canvas, view, 22.0f, 43.0f, line, GAME_PROFILE.wall, 1);
    if (count == 0) {
        text_at(
            canvas, view, 28.0f, 65.0f,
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
            (void)snprintf(
                line, sizeof line, "%c %-9.9s %.31s",
                visible == game->field_guide_cursor ? '>' : ' ',
                entry.status, entry.title);
            text_at(
                canvas, view, 26.0f, 57.0f + (float)row * 11.0f,
                line, color, 1);
        }
        if (game_field_guide_entry_at(
                game, page, game->field_guide_cursor, &entry)) {
            (void)snprintf(
                line, sizeof line, "%.47s", entry.title);
            text_at(
                canvas, view, 22.0f, 139.0f, line,
                GAME_PROFILE.accent, 1);
            if (entry.location[0] != '\0') {
                (void)snprintf(
                    line, sizeof line, "%.16s // %.32s",
                    entry.status, entry.location);
            } else {
                (void)snprintf(
                    line, sizeof line, "%s", entry.status);
            }
            if (entry.progress_total > 1) {
                size_t used = strlen(line);
                if (used < sizeof line)
                    (void)snprintf(
                        line + used, sizeof line - used,
                        " // %d/%d", entry.progress,
                        entry.progress_total);
            }
            text_at(
                canvas, view, 22.0f, 152.0f, line,
                strcmp(entry.status, "CRITICAL") == 0 ?
                GAME_PROFILE.hazard : GAME_PROFILE.text, 1);
            line_count = wrap_text(
                entry.detail, lines, 5u, 38u);
            for (row = 0; row < (int)line_count; ++row)
                text_at(
                    canvas, view, 22.0f,
                    164.0f + (float)row * 10.0f,
                    lines[row], GAME_PROFILE.text, 1);
        }
    }
    text_at(
        canvas, view, 22.0f, 211.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "LEFT/RIGHT PAGE  UP/DOWN ENTRY  B BACK" :
        "LEFT/RIGHT PAGE  UP/DOWN ENTRY  ESC BACK",
        GAME_PROFILE.wall, 1);
}

static void draw_cinematic(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    const fantasy_cinematic_data *cinematic =
        game_cinematic_at(game->cinematic_id);
    ki_td_rgba8 image = {0};
    kilix_ui_style panel_style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char title[48];
    char header[48];
    char lines[4][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    size_t index;
    bool have_image =
        cinematic &&
        game_graphics_cinematic(graphics, game->cinematic_id, &image);
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    if (!cinematic) {
        text_at(canvas, view, 18.0f, 110.0f,
                "INVALID CINEMATIC CHECKPOINT", GAME_PROFILE.enemy, 1);
        return;
    }
    if (have_image)
        ki_td_soft_rgba_resized(renderer, view, 0.0f, 0.0f,
                                &image, 320, 180, 1.0f);
    else {
        draw_world(renderer, view, game, graphics);
        ki_td_soft_fill_rect(renderer, view, 0.0f, 0.0f, 320.0f, 165.0f,
                             GAME_PROFILE.background, 0.72f);
        text_at(canvas, view, 10.0f, 27.0f,
                "ILLUSTRATION UNAVAILABLE // TEXT FALLBACK",
                accent, 1);
        line_count = wrap_text(cinematic->alt_text, lines, 4u, 38u);
        for (index = 0u; index < line_count; ++index)
            text_at(canvas, view, 10.0f, 48.0f + (float)index * 15.0f,
                    lines[index], text_color, 1);
    }
    ki_td_soft_fill_rect(renderer, view, 0.0f, 0.0f, 320.0f, 21.0f,
                         UINT32_C(0x03060c),
                         game->accessibility_mode == 0 ? 0.78f : 0.96f);
    (void)snprintf(title, sizeof title, "%.19s // %.16s",
                   cinematic->title, cinematic->location);
    text_at(canvas, view, 8.0f, 4.0f, title, accent, 1);
    panel_style.panel_color =
        present_color(game, GAME_PROFILE.panel, UINT32_C(0x05080f));
    panel_style.panel_alpha =
        game->accessibility_mode == 0 ? 0.90f : 0.995f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){5, 165, 310, 70},
                        &panel_style, NULL);
    (void)snprintf(header, sizeof header, "%s // %d/%d%s",
                   cinematic->pages[game->cinematic_page].speaker,
                   game->cinematic_page + 1, cinematic->page_count,
                   game->cinematic_replay != 0 ? " // REPLAY" : "");
    text_at(canvas, view, 11.0f, 169.0f, header, accent, 1);
    (void)memset(lines, 0, sizeof lines);
    line_count = wrap_text(
        cinematic->pages[game->cinematic_page].body, lines, 3u, 38u);
    for (index = 0u; index < line_count; ++index)
        text_at(canvas, view, 11.0f, 183.0f + (float)index * 13.0f,
                lines[index], text_color, 1);
    text_at(
        canvas, view, 11.0f, 222.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        (game->cinematic_replay != 0 ?
         "A CONTINUE  B CLOSE  HOME ACCESS" :
         "A CONTINUE  B SKIP  HOME ACCESS") :
        (game->cinematic_replay != 0 ?
         "ENTER CONTINUE  ESC CLOSE  H ACCESS" :
         "ENTER CONTINUE  ESC SKIP  H ACCESS"),
        GAME_PROFILE.wall, 1);
}

static void draw_chronicle(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    const fantasy_cinematic_data *cinematic =
        game_cinematic_at(game->chronicle_cursor);
    ki_td_rgba8 image = {0};
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[64];
    char lines[4][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    size_t index;
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    if (!cinematic) {
        text_at(canvas, view, 18.0f, 110.0f,
                "INVALID CHRONICLE SELECTION", GAME_PROFILE.enemy, 1);
        return;
    }
    if (game_graphics_cinematic(graphics, game->chronicle_cursor, &image))
        ki_td_soft_rgba_resized(renderer, view, 0.0f, 0.0f,
                                &image, 320, 180, 0.36f);
    ki_td_soft_fill_rect(renderer, view, 0.0f, 0.0f, 320.0f, 240.0f,
                         GAME_PROFILE.background,
                         game->accessibility_mode == 0 ? 0.52f : 0.76f);
    style.panel_alpha = game->accessibility_mode == 0 ? 0.94f : 0.995f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){8, 7, 304, 145},
                        &style, NULL);
    (void)snprintf(label, sizeof label, "ILLUSTRATED CHRONICLE // %d/%d",
                   game->chronicle_cursor + 1, game_cinematic_count());
    text_at(canvas, view, 15.0f, 13.0f, label, accent, 1);
    (void)snprintf(label, sizeof label, "%.34s", cinematic->title);
    text_at(canvas, view, 15.0f, 33.0f, label, text_color, 1);
    (void)snprintf(label, sizeof label, "%.34s // %.20s",
                   cinematic->chapter, cinematic->location);
    text_at(canvas, view, 15.0f, 49.0f, label, GAME_PROFILE.wall, 1);
    line_count = wrap_text(cinematic->alt_text, lines, 4u, 37u);
    for (index = 0u; index < line_count; ++index)
        text_at(canvas, view, 15.0f, 70.0f + (float)index * 15.0f,
                lines[index], text_color, 1);
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){8, 157, 304, 76},
                        &style, NULL);
    (void)snprintf(label, sizeof label, "TRANSCRIPT %d/%d // %s",
                   game->chronicle_page + 1, cinematic->page_count,
                   cinematic->pages[game->chronicle_page].speaker);
    text_at(canvas, view, 15.0f, 163.0f, label, accent, 1);
    (void)memset(lines, 0, sizeof lines);
    line_count = wrap_text(
        cinematic->pages[game->chronicle_page].body, lines, 3u, 37u);
    for (index = 0u; index < line_count; ++index)
        text_at(canvas, view, 15.0f, 178.0f + (float)index * 13.0f,
                lines[index], text_color, 1);
    text_at(
        canvas, view, 15.0f, 218.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD SCENE/TEXT  A REPLAY  B CLOSE" :
        "A/D SCENE  W/S TEXT  ENTER REPLAY  ESC CLOSE",
        GAME_PROFILE.wall, 1);
}

static void draw_inventory(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics)
{
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    int count = game_inventory_carried_count(game);
    int start = count > 0 ? game->menu_index / 8 * 8 : 0;
    int selected =
        count > 0 ? game_inventory_item_at(game, game->menu_index) : -1;
    char label[80];
    char lines[3][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
    size_t line_count;
    size_t line;
    int row;
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    style.panel_alpha = game->accessibility_mode == 0 ? 0.95f : 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){8, 7, 304, 157}, &style, NULL);
    (void)snprintf(
        label, sizeof label, "ORDINARY INVENTORY // %d/%d CARRIED",
        count, FANTASY_INVENTORY_COUNT);
    text_at(canvas, view, 15.0f, 13.0f, label, accent, 1);
    for (row = 0; row < 8 && start + row < count; ++row) {
        int slot = start + row;
        int item = game_inventory_item_at(game, slot);
        (void)snprintf(
            label, sizeof label, "%c %02d %-25.25s x%02d",
            slot == game->menu_index ? '>' : ' ',
            item + 1, game_item_name(item), game->inventory[item]);
        text_at(
            canvas, view, 17.0f, 34.0f + (float)row * 14.0f,
            label, slot == game->menu_index ? accent : text_color, 1);
    }
    if (count < 1)
        text_at(
            canvas, view, 18.0f, 55.0f,
            "NO ORDINARY GOODS CARRIED", GAME_PROFILE.wall, 1);
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){8, 169, 304, 64}, &style, NULL);
    if (selected >= 0) {
        (void)draw_atlas_cell(
            renderer, view, graphics, GAME_ATLAS_ITEMS_EFFECTS,
            selected % 8, 0, 15.0f, 177.0f, 20, 20, 1.0f);
        (void)snprintf(
            label, sizeof label, "%.24s // TARGET %.16s",
            game_item_name(selected),
            game_active_party_name(game, game->menu_slot));
        text_at(canvas, view, 40.0f, 176.0f, label, accent, 1);
        line_count = wrap_text(
            game_item_description(selected), lines, 2u, 34u);
        for (line = 0u; line < line_count; ++line)
            text_at(
                canvas, view, 40.0f, 190.0f + (float)line * 11.0f,
                lines[line], text_color, 1);
    }
    text_at(
        canvas, view, 15.0f, 218.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "UP/DOWN ITEM  LEFT/RIGHT TARGET  A USE  B CLOSE" :
        "UP/DOWN ITEM  LEFT/RIGHT TARGET  ENTER USE  ESC CLOSE",
        GAME_PROFILE.wall, 1);
}

static void draw_protected_ledger(ki_td_soft_renderer *renderer,
                                  const ki_td_view *view,
                                  const game_state *game)
{
    fantasy_protected_record_kind kind =
        (fantasy_protected_record_kind)game->menu_index;
    kilix_ui_style style =
        game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.accent);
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
    int index;
    uint32_t accent =
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    uint32_t text_color =
        present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));

    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    style.panel_alpha = game->accessibility_mode == 0 ? 0.95f : 0.995f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){8, 7, 304, 163}, &style, NULL);
    (void)snprintf(
        label, sizeof label, "PROTECTED LEDGER // %d/%d RECORDED",
        owned, count);
    text_at(canvas, view, 15.0f, 13.0f, label, accent, 1);
    text_at(
        canvas, view, 15.0f, 30.0f,
        kind == FANTASY_PROTECTED_KEY_GOOD ?
        "[ KEY GOODS ]   COVENANT LEAVES" :
        "KEY GOODS   [ COVENANT LEAVES ]",
        GAME_PROFILE.wall, 1);
    for (index = 0; index < count; ++index) {
        bool record_owned =
            game_protected_record_owned(game, kind, index);
        const char *name =
            record_owned ?
            game_protected_record_name(kind, index) :
            (kind == FANTASY_PROTECTED_KEY_GOOD ?
             "Undiscovered key good" : "Undiscovered covenant");
        (void)snprintf(
            label, sizeof label, "%c %s %s",
            index == game->menu_slot ? '>' : ' ',
            record_owned ? "[HELD]" : "[ -- ]", name);
        text_at(
            canvas, view, 18.0f, 49.0f + (float)index * 11.0f,
            label, index == game->menu_slot ? accent : text_color, 1);
    }
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){8, 175, 304, 58}, &style, NULL);
    (void)snprintf(
        label, sizeof label, "%s // PERMANENT",
        selected_owned ?
        game_protected_record_name(kind, game->menu_slot) :
        "UNDISCOVERED");
    text_at(canvas, view, 15.0f, 181.0f, label, accent, 1);
    line_count = wrap_text(description, lines, 2u, 38u);
    for (line_index = 0u; line_index < line_count; ++line_index)
        text_at(
            canvas, view, 15.0f, 196.0f + (float)line_index * 12.0f,
            lines[line_index], text_color, 1);
    text_at(
        canvas, view, 15.0f, 220.0f,
        game->prompt_device == GAME_PROMPT_CONTROLLER ?
        "DPAD TAB/RECORD  A READ  B CLOSE" :
        "ARROWS TAB/RECORD  ENTER READ  ESC CLOSE",
        GAME_PROFILE.wall, 1);
}

bool game_fit_view(const game_state *game, int framebuffer_width,
                   int framebuffer_height, ki_td_view *view)
{
    ki_td_fit_spec spec;
    int requested_scale;
    int constrained_width;
    int constrained_height;
    if (!view ||
        !ki_td_fit_spec_init(
            &spec, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT,
            framebuffer_width, framebuffer_height))
        return false;
    spec.scale_policy = KI_TD_SCALE_PIXEL_ART;
    spec.integer_scale_threshold = 2.0f;
    spec.minimum_scale = 0.5f;
    requested_scale =
        game ? game_setting_value(
            game, GAME_SETTING_DISPLAY_SCALE) : GAME_DISPLAY_SCALE_AUTO;
    if (requested_scale > GAME_DISPLAY_SCALE_AUTO) {
        constrained_width = GAME_LOGICAL_WIDTH * requested_scale;
        constrained_height = GAME_LOGICAL_HEIGHT * requested_scale;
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
    kilix_ui_style style;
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
    style = game_ui_style(
        &game, GAME_PROFILE.panel, GAME_PROFILE.accent);
    style.panel_alpha = 0.995f;
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    kilix_ui_draw_panel(
        renderer, &view, (ki_td_rect){8, 8, 304, 224},
        &style, NULL);
    canvas = ki_td_soft_canvas(renderer);
    (void)snprintf(
        label, sizeof label, "PSEUDO LAYOUT // %s",
        domain_names[domain]);
    text_at(
        canvas, &view, 18.0f, 17.0f, label,
        GAME_PROFILE.accent, 1);
    (void)snprintf(
        label, sizeof label, "%zu COLUMNS x %zu LINES // COMPLETE",
        columns, lines);
    text_at(
        canvas, &view, 18.0f, 32.0f, label,
        GAME_PROFILE.wall, 1);
    for (index = 0u; index < line_count; ++index)
        text_at(
            canvas, &view, 18.0f,
            52.0f + (float)index * 16.0f,
            wrapped[index], GAME_PROFILE.text, 1);
    text_at(
        canvas, &view, 18.0f, 145.0f,
        "STABLE STRING ID", GAME_PROFILE.accent, 1);
    for (index = 0u; index < id_line_count; ++index)
        text_at(
            canvas, &view, 18.0f,
            161.0f + (float)index * 13.0f,
            id_lines[index], GAME_PROFILE.text, 1);
    (void)snprintf(
        label, sizeof label, "GLYPHS ASCII 32-126 // %zu BYTES",
        strlen(pseudo));
    text_at(
        canvas, &view, 18.0f, 213.0f, label,
        GAME_PROFILE.wall, 1);
    return ki_td_soft_pack_rgba(renderer) != NULL;
}

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics)
{
    ki_td_view ui_view;
    ki_td_view world_view;
    sr_canvas *canvas;
    char status[128];
    char message[128];
    uint32_t accent;
    kilix_ui_style frame_style;
    kilix_ui_style header_style;
    kilix_ui_style status_style;
    if (!renderer || !game ||
        !game_fit_view(
            game, ki_td_soft_width(renderer),
            ki_td_soft_height(renderer), &ui_view))
        return false;
    if (game->mode == GAME_MODE_CINEMATIC) {
        draw_cinematic(renderer, &ui_view, game, graphics);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (game->mode == GAME_MODE_CHRONICLE) {
        draw_chronicle(renderer, &ui_view, game, graphics);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (game->mode == GAME_MODE_INVENTORY) {
        draw_inventory(renderer, &ui_view, game, graphics);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    if (game->mode == GAME_MODE_PROTECTED_LEDGER) {
        draw_protected_ledger(renderer, &ui_view, game);
        return ki_td_soft_pack_rgba(renderer) != NULL;
    }
    world_view = ui_view;
    {
        int x = -game->event_camera_x * (int)TILE_W;
        int y = -game->event_camera_y * (int)TILE_H;
        if (game->flash_ticks > 0 &&
            game->accessibility_mode != 2 &&
            game_setting_value(game, GAME_SETTING_FLASH) ==
                GAME_FLASH_STANDARD) {
            x += ki_td_shake_axis(game->tick, 4.0f, UINT32_C(0x51));
            y += ki_td_shake_axis(game->tick, 3.0f, UINT32_C(0xb9));
        }
        ki_td_view_set_offset(&world_view, x, y);
    }
    accent = present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    frame_style = game_ui_style(game, GAME_PROFILE.panel, GAME_PROFILE.wall);
    header_style = game_ui_style(game, GAME_PROFILE.background, accent);
    status_style = game_ui_style(game, GAME_PROFILE.background,
                                 GAME_PROFILE.wall);
    kilix_ui_draw_panel(renderer, &ui_view, (ki_td_rect){8, 6, 304, 226},
                        &frame_style, NULL);
    kilix_ui_draw_panel(renderer, &ui_view, (ki_td_rect){12, 10, 296, 20},
                        &header_style, NULL);
    draw_world(renderer, &world_view, game, graphics);
    canvas = ki_td_soft_canvas(renderer);
    if (game->mode == GAME_MODE_ENCOUNTER)
        draw_encounter(renderer, &world_view, &ui_view, game, graphics);
    else if (game->mode == GAME_MODE_SHOP)
        draw_shop(renderer, &ui_view, canvas, game, graphics);
    else if (game->mode == GAME_MODE_MENU)
        draw_menu(renderer, &ui_view, canvas, game, graphics);
    else if (game->mode == GAME_MODE_FORMATION)
        draw_formation(renderer, &ui_view, canvas, game);
    else if (game->mode == GAME_MODE_DIALOGUE)
        draw_dialogue(renderer, &ui_view, game, graphics);
    else if (game->mode == GAME_MODE_CHOICE)
        draw_event_choice(renderer, &ui_view, game);
    else if (game->mode == GAME_MODE_EVENT)
        draw_event_wait(renderer, &ui_view, game);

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
            renderer, &ui_view, 12.0f, 31.0f, 296.0f, 133.0f,
            UINT32_C(0xfff4d6), alpha);
    }

    kilix_ui_draw_panel(renderer, &ui_view, (ki_td_rect){16, 166, 288, 60},
                        &status_style, NULL);
    text_at(canvas, &ui_view, 18.0f, 10.0f, GAME_PROFILE.title,
            accent, title_scale(&ui_view));
    text_at(canvas, &ui_view, 163.0f, 14.0f, GAME_PROFILE.tagline,
            GAME_PROFILE.text, 1);
    (void)snprintf(message, sizeof message, "%.119s", game->message);
    if (game->mode != GAME_MODE_ENCOUNTER &&
        strncmp(message, "Victory:", 8u) == 0) {
        char lines[3][GAME_LOCALIZATION_LINE_BYTES] = {{0}};
        size_t line_count = wrap_text(message, lines, 3u, 38u);
        size_t line;
        for (line = 0u; line < line_count; ++line)
            text_at(
                canvas, &ui_view, 22.0f,
                169.0f + (float)line * 12.0f,
                lines[line],
                line == 0u ? accent : GAME_PROFILE.text, 1);
    } else {
        text_at(
            canvas, &ui_view, 22.0f, 169.0f,
            message, GAME_PROFILE.text, 1);
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        (void)game_battle_forecast_text(
            game, status, sizeof status);
    } else if (strncmp(message, "Victory:", 8u) != 0) {
        (void)snprintf(status, sizeof status,
                       "%.20s [%.10s] // %.16s",
                       game_zone_name(game), game_zone_kind(game),
                       game_world_state_name(game));
    }
    if (game->mode == GAME_MODE_ENCOUNTER ||
        strncmp(message, "Victory:", 8u) != 0)
        text_at(canvas, &ui_view, 22.0f, 185.0f, status, accent, 1);
    if (game->mode == GAME_MODE_ENCOUNTER) {
        (void)game_battle_log_text(game, 0, status, sizeof status);
        text_at(canvas, &ui_view, 22.0f, 197.0f, status,
                GAME_PROFILE.text, 1);
    } else if (strncmp(message, "Victory:", 8u) != 0) {
        (void)snprintf(status, sizeof status,
                       "PARTY %d // %.16s // GIL %d // QUEST %d",
                       game->active_party_group + 1,
                       game_vehicle_name(game), game->gil,
                       game->quest_stage);
        text_at(canvas, &ui_view, 22.0f, 197.0f, status,
                GAME_PROFILE.text, 1);
    }
    if (game->prompt_device == GAME_PROMPT_CONTROLLER) {
        if (game->mode == GAME_MODE_WORLD)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "DPAD MOVE A ACT X BATTLE Y FORM R3 RIDE/AIR B SYSTEM VIEW LOG",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_ENCOUNTER)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "A USE B ESC X DETAIL Y TARGET VIEW ATB MENU PAUSE L3/R3 TEXT",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_MENU &&
                 game_party_information_page(game) ==
                     FANTASY_PARTY_INFORMATION_MAGIC)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "DPAD ALLY/ABILITY A FILTER X SORT Y CAST L3 PAGE B CLOSE",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_MENU)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "DPAD ALLY/FOCUS A APPLY X SPELL/TARGET Y CAST L3 PAGE B",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_SHOP)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "DPAD CHOOSE A TRADE X/Y BUY-SELL B CLOSE",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_FORMATION)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "DPAD MEMBER/SLOT A ASSIGN X ROW B CLOSE",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_DIALOGUE)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "A CONTINUE B SKIP",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_CHOICE)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "DPAD CHOOSE A CONFIRM B APPLY SKIP POSTCONDITION",
                    GAME_PROFILE.text, 1);
        else if (game->mode == GAME_MODE_EVENT)
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "SCENE RUNNING B SKIP TO AUTHORED POSTCONDITION",
                    GAME_PROFILE.text, 1);
        else
            text_at(canvas, &ui_view, 22.0f, 211.0f,
                    "A SELECT DPAD CHOOSE X DETAIL B CLOSE",
                    GAME_PROFILE.text, 1);
    } else if (game->mode == GAME_MODE_WORLD)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "WASD MOVE ENTER ACT V RIDE/AIR G PARTY F FORM I GEAR C LOG H F5/F9 Q",
                GAME_PROFILE.text, 1);
    else if (game->mode == GAME_MODE_ENCOUNTER)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "T TARGET R SPELL U KIT Z/X/C/V INPUT 1-8 COMMAND",
                GAME_PROFILE.text, 1);
    else if (game->mode == GAME_MODE_MENU &&
             game_party_information_page(game) ==
                 FANTASY_PARTY_INFORMATION_MAGIC)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "ARROWS ALLY/ABILITY ENTER FILTER R SORT E CAST G PAGE ESC",
                GAME_PROFILE.text, 1);
    else if (game->mode == GAME_MODE_MENU)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "ARROWS ALLY/FOCUS ENTER APPLY R SPELL/TARGET E CAST G PAGE ESC",
                GAME_PROFILE.text, 1);
    else if (game->mode == GAME_MODE_CHOICE)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "ARROWS CHOOSE  ENTER CONFIRM  ESC APPLY SKIP POSTCONDITION",
                GAME_PROFILE.text, 1);
    else if (game->mode == GAME_MODE_EVENT)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "SCENE RUNNING  ESC SKIP TO AUTHORED POSTCONDITION  F5 SAVE",
                GAME_PROFILE.text, 1);
    else if (game->mode == GAME_MODE_SHOP)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "ARROWS CHOOSE ENTER TRADE R BUY-SELL ESC CLOSE F5 SAVE",
                GAME_PROFILE.text, 1);
    else
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "ENTER SELECT  ARROWS CHOOSE  ESC CLOSE  F5 SAVE",
                GAME_PROFILE.text, 1);
    if (game->input_system_open == GAME_INPUT_OVERLAY_SYSTEM)
        draw_system_menu(renderer, &ui_view, canvas, game);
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
    return ki_td_soft_pack_rgba(renderer) != NULL;
}
