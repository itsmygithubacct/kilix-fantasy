#include "game.h"

#include <stdio.h>
#include <string.h>

#define MAP_X 20.0f
#define MAP_Y 37.0f
#define TILE_W 14.0f
#define TILE_H 10.0f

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
    case 'N':
    case 'C': return present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    case 'S': return UINT32_C(0xe0a044);
    case 'V': return UINT32_C(0x79c7a5);
    case '!': return UINT32_C(0xe8d157);
    case 'B': return present_color(game, GAME_PROFILE.enemy, UINT32_C(0xff4f8b));
    case '>': return UINT32_C(0xb7a2ff);
    default: return present_color(game, GAME_PROFILE.ground, UINT32_C(0x238c48));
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

static void draw_bar(ki_td_soft_renderer *renderer, const ki_td_view *view,
                     float x, float y, float width, int value, int maximum,
                     uint32_t color)
{
    float fill = maximum > 0 ? width * (float)value / (float)maximum : 0.0f;
    if (fill < 0.0f) fill = 0.0f;
    if (fill > width) fill = width;
    ki_td_soft_fill_rect(renderer, view, x, y, width, 5.0f,
                         UINT32_C(0x080d18), 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                         fill > 2.0f ? fill - 2.0f : 0.0f, 3.0f,
                         color, 1.0f);
}

static void draw_tile_detail(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, const game_state *game,
                             char tile, float px, float py)
{
    uint32_t ink = present_color(game, GAME_PROFILE.text, UINT32_C(0xffffff));
    if (tile == '~') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 3.0f,
                        px + 11.0f, py + 3.0f, 1.0f, ink, 0.65f);
        ki_td_soft_line(renderer, view, px + 4.0f, py + 7.0f,
                        px + 12.0f, py + 7.0f, 1.0f, ink, 0.45f);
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
        if (tile == '~') return 3;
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
        if (tile == '~') return 6;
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
    if (tile == '~') return 6;
    if (tile == 'C' || tile == 'B' || tile == '!') return 7;
    if (tile == '>') return 0;
    return 5;
}

static void draw_world(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, const game_state *game,
                       const game_graphics *graphics)
{
    int x;
    int y;
    for (y = 0; y < GAME_WORLD_ROWS; ++y) {
        for (x = 0; x < GAME_WORLD_COLUMNS; ++x) {
            char tile = game_zone_tile(game, x, y);
            bool completed = game_world_event_completed(game, x, y) &&
                             (tile == '!' || tile == 'B' || tile == 'N');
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
    {
        float px = MAP_X + (float)game->player_x * TILE_W + TILE_W * 0.5f;
        float py = MAP_Y + (float)game->player_y * TILE_H + TILE_H * 0.5f;
        uint32_t body = present_color(game, GAME_PROFILE.player,
                                      UINT32_C(0xffffff));
        int animation = (game->tick / UINT32_C(12)) % UINT32_C(2) == 0u ? 1 : 2;
        ki_td_soft_fill_ellipse(renderer, view, px, py + 5.0f, 7.0f, 2.5f,
                                UINT32_C(0x05070c), 0.65f);
        if (!draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_CHARACTERS,
                             animation, game->active_member,
                             px - 11.0f, py - 15.0f, 22, 22, 1.0f)) {
            ki_td_soft_fill_circle(renderer, view, px, py - 1.0f, 4.0f,
                                   body, 1.0f);
            ki_td_soft_fill_circle(renderer, view, px - 4.0f, py + 3.0f, 2.5f,
                                   GAME_PROFILE.accent, 1.0f);
            ki_td_soft_fill_circle(renderer, view, px + 4.0f, py + 3.0f, 2.5f,
                                   GAME_PROFILE.enemy, 1.0f);
        }
        if (game->vehicle_mode != 0)
            ki_td_soft_line(renderer, view, px - 7.0f, py + 6.0f,
                            px + 7.0f, py + 6.0f, 2.0f,
                            UINT32_C(0x79c7a5), 1.0f);
    }
}

static void draw_party_card(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, sr_canvas *canvas,
                            const game_state *game,
                            const game_graphics *graphics,
                            int index, float y)
{
    const fantasy_party_member *member = &game->party[index];
    uint32_t border = index == game->active_member ?
        present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff)) :
        GAME_PROFILE.wall;
    char label[96];
    ki_td_soft_fill_rect(renderer, view, 22.0f, y, 165.0f, 28.0f,
                         border, 1.0f);
    ki_td_soft_fill_rect(renderer, view, 24.0f, y + 2.0f, 161.0f, 24.0f,
                         GAME_PROFILE.background, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_CHARACTERS,
                          member->hp > 0 ? 0 : 7, index,
                          22.0f, y + 1.0f, 23, 25,
                          member->hp > 0 ? 1.0f : 0.45f);
    (void)snprintf(label, sizeof label, "%c%s L%d %c %.5s",
                   index == game->selected_party ? '>' : ' ',
                   game_party_name(index), member->level,
                   member->row == 0 ? 'F' : 'B',
                   game_status_name(member->status));
    text_at(canvas, view, 45.0f, y + 4.0f, label, GAME_PROFILE.text, 1);
    draw_bar(renderer, view, 47.0f, y + 16.0f, 57.0f,
             member->hp, member->max_hp, GAME_PROFILE.player);
    draw_bar(renderer, view, 108.0f, y + 16.0f, 35.0f,
             member->mp, member->max_mp, GAME_PROFILE.accent);
    (void)snprintf(label, sizeof label, "%d/%d", member->hp, member->mp);
    text_at(canvas, view, 147.0f, y + 14.0f, label,
            member->hp > 0 ? GAME_PROFILE.text : GAME_PROFILE.enemy, 1);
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
    float x = 246.0f;
    float radius = enemy->part != 0 ? 10.0f : 12.0f;
    int sprite_column = enemy->hp <= 0 ? 2 :
        (enemy->phase != 0 ? 1 :
         (((game->tick / UINT32_C(18)) + (uint32_t)index) % UINT32_C(3) == 1u ?
          1 : 0));
    if (index == game->selected_enemy)
        (void)draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_INTERFACE,
                              4, 3, x - 21.0f, y - 4.0f, 42, 35, 0.9f);
    if (!draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_ENEMIES,
                         sprite_column, enemy->kind,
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
    (void)snprintf(label, sizeof label, "%c%.15s%s",
                   index == game->selected_enemy ? '>' : ' ',
                   game_enemy_name(enemy->kind), state);
    text_at(canvas, view, 194.0f, y + 25.0f, label, GAME_PROFILE.text, 1);
    draw_bar(renderer, view, 198.0f, y + 34.0f, 91.0f,
             enemy->hp, enemy->max_hp, body);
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
    int backdrop_index = game->zone == 2 ? 1 :
                         (game->zone == 3 ? 2 : (game->zone == 4 ? 3 : 0));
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
                        42.0f + (float)index * 32.0f);
    for (index = 0; index < game->enemy_count; ++index)
        draw_enemy(renderer, world_view, canvas, game, graphics, index,
                   37.0f + (float)index * 36.0f);
    {
        static const int spell_icons[FANTASY_SPELL_COUNT] = {0, 1, 2, 3, 3, 5};
        (void)draw_atlas_cell(renderer, ui_view, graphics,
                              GAME_ATLAS_ITEMS_EFFECTS,
                              spell_icons[game->selected_spell], 2,
                              278.0f, 140.0f, 20, 20, 0.95f);
    }
    if (game->boss_phase != 0)
        (void)snprintf(label, sizeof label,
                       "R%d BOSS-%d // %s: 1 HIT 2 %s 3 ITEM 4 DEF 5 ROW",
                       game->battle_round, game->boss_phase,
                       game_party_name(game->active_member),
                       game_spell_name(game->selected_spell));
    else
        (void)snprintf(label, sizeof label,
                       "R%d // %s: 1 HIT 2 %s 3 ITEM 4 DEF 5 ROW",
                       game->battle_round, game_party_name(game->active_member),
                       game_spell_name(game->selected_spell));
    text_at(canvas, ui_view, 22.0f, 151.0f, label,
            present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff)), 1);
}

static void draw_shop(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      sr_canvas *canvas, const game_state *game,
                      const game_graphics *graphics)
{
    static const int icon_columns[] = {0, 1, 4, 3};
    static const int icon_rows[] = {0, 0, 0, 1};
    char line[96];
    int index;
    ki_td_soft_fill_rect(renderer, view, 44.0f, 45.0f, 232.0f, 112.0f,
                         GAME_PROFILE.panel, 1.0f);
    text_at(canvas, view, 54.0f, 52.0f, "MALLOW & STEEL // SHOP",
            GAME_PROFILE.accent, 1);
    for (index = 0; index < game_shop_count(); ++index) {
        (void)draw_atlas_cell(renderer, view, graphics,
                              GAME_ATLAS_ITEMS_EFFECTS,
                              icon_columns[index], icon_rows[index],
                              52.0f, 67.0f + (float)index * 17.0f,
                              14, 14, 1.0f);
        (void)snprintf(line, sizeof line, "%d  %-18s %3d GIL",
                       index + 1, game_shop_name(index),
                       game_shop_price(index));
        text_at(canvas, view, 69.0f, 70.0f + (float)index * 17.0f,
                line, GAME_PROFILE.text, 1);
    }
    (void)snprintf(line, sizeof line, "PURSE %d // ESC LEAVE", game->gil);
    text_at(canvas, view, 58.0f, 143.0f, line, GAME_PROFILE.accent, 1);
}

static void draw_menu(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      sr_canvas *canvas, const game_state *game,
                      const game_graphics *graphics)
{
    static const int portrait_columns[FANTASY_PARTY_COUNT] = {0, 2, 1};
    const fantasy_party_member *member = &game->party[game->menu_index];
    char line[112];
    int index;
    ki_td_soft_fill_rect(renderer, view, 29.0f, 38.0f, 262.0f, 124.0f,
                         GAME_PROFILE.panel, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_PORTRAITS,
                          portrait_columns[game->menu_index], 0,
                          226.0f, 43.0f, 57, 57, 1.0f);
    (void)snprintf(line, sizeof line, "EQUIPMENT // <%s> %s",
                   game_party_name(game->menu_index),
                   game_job_name(game->menu_index));
    text_at(canvas, view, 40.0f, 47.0f, line, GAME_PROFILE.accent, 1);
    (void)snprintf(line, sizeof line, "WEAPON %s", game_gear_name(member->weapon));
    text_at(canvas, view, 40.0f, 66.0f, line, GAME_PROFILE.text, 1);
    (void)snprintf(line, sizeof line, "ARMOR  %s",
                   member->armor >= 0 ? game_gear_name(member->armor) : "NONE");
    text_at(canvas, view, 40.0f, 80.0f, line, GAME_PROFILE.text, 1);
    (void)snprintf(line, sizeof line, "CHARM  %s",
                   member->accessory >= 0 ? game_gear_name(member->accessory) : "NONE");
    text_at(canvas, view, 40.0f, 94.0f, line, GAME_PROFILE.text, 1);
    text_at(canvas, view, 40.0f, 113.0f, "INVENTORY", GAME_PROFILE.accent, 1);
    for (index = 0; index < FANTASY_INVENTORY_COUNT; ++index) {
        float x = 40.0f + (float)(index % 2) * 125.0f;
        float y = 126.0f + (float)(index / 2) * 15.0f;
        (void)draw_atlas_cell(renderer, view, graphics,
                              GAME_ATLAS_ITEMS_EFFECTS, index, 0,
                              x, y, 14, 14, 1.0f);
        (void)snprintf(line, sizeof line, "%s %d",
                       game_item_name(index), game->inventory[index]);
        text_at(canvas, view, x + 17.0f, y + 2.0f, line,
                GAME_PROFILE.text, 1);
    }
}

static void split_dialogue(const char *message, char first[32], char second[32])
{
    size_t length = strlen(message);
    size_t split = length < 25u ? length : 25u;
    size_t next;
    if (split < length) {
        size_t cursor = split;
        while (cursor > 12u && message[cursor] != ' ') cursor--;
        if (cursor > 12u) split = cursor;
    }
    (void)snprintf(first, 32u, "%.*s", (int)split, message);
    next = split;
    while (next < length && message[next] == ' ') next++;
    (void)snprintf(second, 32u, "%.25s", message + next);
}

static void draw_dialogue(ki_td_soft_renderer *renderer,
                          const ki_td_view *view, sr_canvas *canvas,
                          const game_state *game,
                          const game_graphics *graphics)
{
    static const int party_portraits[FANTASY_PARTY_COUNT] = {0, 2, 1};
    char header[40];
    char first[32];
    char second[32];
    int portrait = game->dialogue_event == 0 ? 3 :
                   party_portraits[(game->dialogue_event > 0 ?
                                    game->dialogue_event - 1 : 0) %
                                   FANTASY_PARTY_COUNT];
    ki_td_soft_fill_rect(renderer, view, 25.0f, 103.0f, 270.0f, 60.0f,
                         present_color(game, GAME_PROFILE.panel,
                                       UINT32_C(0x142d4f)), 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics, GAME_ATLAS_PORTRAITS,
                          portrait, game->dialogue_line > 0 ? 1 : 0,
                          29.0f, 107.0f, 54, 53, 1.0f);
    (void)snprintf(header, sizeof header, "CHRONICLE %d/3",
                   game->dialogue_line + 1);
    split_dialogue(game->message, first, second);
    text_at(canvas, view, 89.0f, 107.0f, header, GAME_PROFILE.accent, 1);
    text_at(canvas, view, 89.0f, 123.0f, first, GAME_PROFILE.text, 1);
    text_at(canvas, view, 89.0f, 137.0f, second, GAME_PROFILE.text, 1);
    text_at(canvas, view, 89.0f, 151.0f, "ENTER CONTINUE  ESC SKIP",
            GAME_PROFILE.accent, 1);
}

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics)
{
    ki_td_fit_spec spec;
    ki_td_view ui_view;
    ki_td_view world_view;
    sr_canvas *canvas;
    char status[128];
    char message[96];
    uint32_t accent;
    if (!renderer || !game ||
        !ki_td_fit_spec_init(&spec, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT,
                             ki_td_soft_width(renderer),
                             ki_td_soft_height(renderer)))
        return false;
    spec.scale_policy = KI_TD_SCALE_PIXEL_ART;
    spec.integer_scale_threshold = 2.0f;
    spec.minimum_scale = 0.5f;
    if (!ki_td_view_fit(&ui_view, &spec)) return false;
    world_view = ui_view;
    if (game->flash_ticks > 0 && game->accessibility_mode != 2) {
        int x = ki_td_shake_axis(game->tick, 4.0f, UINT32_C(0x51));
        int y = ki_td_shake_axis(game->tick, 3.0f, UINT32_C(0xb9));
        ki_td_view_set_offset(&world_view, x, y);
    }
    accent = present_color(game, GAME_PROFILE.accent, UINT32_C(0x00ffff));
    ki_td_soft_clear(renderer, GAME_PROFILE.background);
    ki_td_soft_fill_rect(renderer, &ui_view, 8.0f, 6.0f, 304.0f, 226.0f,
                         GAME_PROFILE.panel, 1.0f);
    ki_td_soft_fill_rect(renderer, &ui_view, 12.0f, 10.0f, 296.0f, 20.0f,
                         GAME_PROFILE.background, 1.0f);
    draw_world(renderer, &world_view, game, graphics);
    canvas = ki_td_soft_canvas(renderer);
    if (game->mode == GAME_MODE_ENCOUNTER)
        draw_encounter(renderer, &world_view, &ui_view, game, graphics);
    else if (game->mode == GAME_MODE_SHOP)
        draw_shop(renderer, &ui_view, canvas, game, graphics);
    else if (game->mode == GAME_MODE_MENU)
        draw_menu(renderer, &ui_view, canvas, game, graphics);
    else if (game->mode == GAME_MODE_DIALOGUE)
        draw_dialogue(renderer, &ui_view, canvas, game, graphics);

    ki_td_soft_fill_rect(renderer, &ui_view, 16.0f, 166.0f,
                         288.0f, 60.0f, GAME_PROFILE.background, 0.99f);
    text_at(canvas, &ui_view, 18.0f, 10.0f, GAME_PROFILE.title,
            accent, title_scale(&ui_view));
    text_at(canvas, &ui_view, 163.0f, 14.0f, GAME_PROFILE.tagline,
            GAME_PROFILE.text, 1);
    (void)snprintf(message, sizeof message, "%.83s", game->message);
    text_at(canvas, &ui_view, 22.0f, 169.0f, message, GAME_PROFILE.text, 1);
    (void)snprintf(status, sizeof status,
                   "%s [%s]  GIL %d  QUEST %d  FLAGS %04X  %s",
                   game_zone_name(game), game_zone_kind(game), game->gil,
                   game->quest_stage, (unsigned int)(game->world_flags & 0xffffu),
                   game->vehicle_mode != 0 ? "SKIFF" : "FOOT");
    text_at(canvas, &ui_view, 22.0f, 185.0f, status, accent, 1);
    if (game->mode == GAME_MODE_WORLD)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "WASD MOVE ENTER ACT I PARTY H ACCESS B BATTLE F5/F9 Q",
                GAME_PROFILE.text, 1);
    else if (game->mode == GAME_MODE_ENCOUNTER)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "T TARGET R SPELL 1 ATTACK 2 CAST 3 ITEM 4 DEF 5 ROW",
                GAME_PROFILE.text, 1);
    else
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "ENTER SELECT  ARROWS CHOOSE  ESC CLOSE  F5 SAVE",
                GAME_PROFILE.text, 1);
    return ki_td_soft_pack_rgba(renderer) != NULL;
}
