/* Exercise the renderer's actual geometry and cursor predicates without
 * exposing presentation internals in the game/save API. */
#include <math.h>
#include <stdlib.h>
#include "../src/render.c"

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        (void)fprintf(stderr, "FAIL render-layout: %s (formation=%d rows=%d access=%d)\n", \
                      message, formation, rows, access); \
        goto done; \
    } \
} while (0)

int main(int argc, char **argv)
{
    game_graphics graphics = {0};
    ki_td_soft_renderer renderer = {0};
    game_state game;
    game_state before;
    int result = EXIT_FAILURE;
    int formation = 0;
    int rows = 0;
    int access = 0;
    int encounter;
    unsigned int cases = 0u;
    unsigned int catalog_cases = 0u;
    CHECK(game_graphics_init(&graphics, "."), "load graphics");
    CHECK(ki_td_soft_renderer_init(&renderer, 960, 540), "create renderer");
    {
        ki_td_view view = {.scale = 2};
        game_init(&game);
        game.zone = game.vehicle_zone[2];
        game.player_x = game.vehicle_x[2] - 1;
        game.player_y = game.vehicle_y[2];
        game.vehicle_unlocked = UINT32_C(4);
        CHECK(!game_vehicle_parked_here(&game, 2) &&
              game_vehicle_action(&game) == GAME_EVENT_ERROR,
              "Crowned March does not offer the Overprint mount");
        game.world_state = FANTASY_WORLD_OVERPRINT;
        CHECK(game_vehicle_parked_here(&game, 2) &&
              game_vehicle_action(&game) == GAME_EVENT_QUEST &&
              !game_vehicle_parked_here(&game, 2),
              "the mount leaves its parking place when boarded");
        game_init(&game);
        game.world_flags = UINT32_C(1);
        game.zone = 1;
        game.player_x = 5;
        game.player_y = 6;
        CHECK(game_field_actor_sprite(&game, 5, 7) == 13 &&
              game_field_actor_sprite(&game, 13, 7) == 9,
              "Mayor Pell and Rue have separate roster sprites");
        CHECK(!game_dialogue_field_speaker_at(&game, 5, 7), "idle speaker");
        {
            ki_td_view ui;
            int tag_x, tag_y;
            CHECK(game_fit_view(&game, 480, 270, &ui), "field tag viewport");
            field_tag_position(&ui, &ui, &game, 5, 7, 150, 32, &tag_x, &tag_y);
            CHECK(tag_y + 32 < (game.player_y + 1) * 16 - PAINTED_FIELD_DRAW_SIZE,
                  "event prompt clears leader above the speaker");
        }
        CHECK(game_action(&game) == GAME_EVENT_CONFIRM &&
              game_dialogue_field_speaker_at(&game, 5, 7) &&
              !game_dialogue_field_speaker_at(&game, 13, 7),
              "only the addressed character gestures");
        game.world_state = FANTASY_WORLD_MANYROAD;
        CHECK(game_field_actor_sprite(&game, 5, 7) == game_field_npc_style(&game, 5, 7),
              "a later world keeps its own cast");
        CHECK(draw_native_atlas_cell(&renderer, &view, &graphics,
                                     GAME_ATLAS_ITEMS_EFFECTS,
                                     5, 3, 10, 10, 11, 11, 1),
              "distant route glyph renders below atlas resolution");
        CHECK(draw_native_atlas_cell(&renderer, &view, &graphics,
                                     GAME_ATLAS_VEHICLES,
                                     0, 0, 10, 10, 48, 40, 1),
              "field vessel draws at its authored scale");
        CHECK(!draw_native_atlas_cell(&renderer, &view, &graphics,
                                      GAME_ATLAS_VEHICLES,
                                      0, 0, 10, 10, 0, 20, 1),
              "zero-width glyph is invalid");
    }
    {
        /* One logical sprite pixel covers four distinct source pixels at 2x.
         * Mirroring must reverse the samples without changing their coverage. */
        const uint8_t pixels[] = {255,0,0,255, 0,255,0,255,
                                  0,0,255,255, 255,255,255,255};
        ki_td_rgba8 sprite = ki_td_rgba8_make(pixels, 2, 2);
        ki_td_view view = {.scale = 2};
        sr_canvas *canvas = ki_td_soft_canvas(&renderer);
        CHECK(draw_painted_actor(&renderer, &view, &sprite, 0, 0, 1, false, 1),
              "draw 2x actor sample");
        CHECK(canvas->px[0] == 0xffff0000u && canvas->px[1] == 0xff00ff00u &&
              canvas->px[canvas->w] == 0xff0000ffu, "actor retains framebuffer detail");
        CHECK(draw_painted_actor(&renderer, &view, &sprite, 0, 0, 1, true, 1) &&
              canvas->px[0] == 0xff00ff00u && canvas->px[1] == 0xffff0000u,
              "mirrored actor retains framebuffer detail");
    }
    for (encounter = 0; encounter < 2; ++encounter) {
        game_init(&game);
        CHECK(game_begin_encounter_id(&game, encounter == 0 ? 58 : 7) != GAME_EVENT_NONE,
              "begin ordinary/boss encounter");
        game.encounter_intro_ticks = 0;
        for (access = 0; access < 2; ++access) {
            game.accessibility_mode = access ? GAME_ACCESSIBILITY_LARGE_TEXT :
                                              GAME_ACCESSIBILITY_STANDARD;
            for (formation = 0; formation < FANTASY_FORMATION_COUNT; ++formation) {
                game.formation = (fantasy_formation)formation;
                for (rows = 0; rows < 16; ++rows) {
                    int member;
                    int action;
                    float width = (float)presentation_width(&game);
                    float height = (float)battlefield_height(&game);
                    float size = (float)battle_actor_size(&game);
                    for (member = 0; member < FANTASY_PARTY_COUNT; ++member)
                        game.party[member].row = (rows >> member) & 1;
                    /* Alternating combat rows once collapsed the party into
                     * two overlapping pairs. Reserve a visible face-width
                     * between resting neighbors on the same flank. Lunging
                     * poses may temporarily close that gap. */
                    for (member = 1; member < FANTASY_PARTY_COUNT; ++member) {
                        if (party_stages_left(&game, member) ==
                            party_stages_left(&game, member - 1))
                            CHECK(fabsf(party_draw_x(&game, member) -
                                        party_draw_x(&game, member - 1)) + 0.01f >=
                                  22.0f * width / (float)GAME_LOGICAL_WIDTH,
                                  "resting party faces overlap after row placement");
                    }
                    for (action = -1; action < FANTASY_PARTY_COUNT; ++action) {
                        game.standard_attack_actor = action;
                        game.standard_attack_ticks = action < 0 ? 0 : 6;
                        for (member = 0; member < FANTASY_PARTY_COUNT; ++member) {
                            float x = party_draw_x(&game, member);
                            float y = party_screen_y(&game, member);
                            CHECK(x - size * 0.5f >= 0.0f && x + size * 0.5f <= width,
                                  "party silhouette clipped horizontally");
                            CHECK(y - size >= 9.0f && y + 3.0f <= height,
                                  "party head/cursor or contact clipped vertically");
                            if (formation == FANTASY_FORMATION_NORMAL ||
                                formation == FANTASY_FORMATION_BACK) {
                                CHECK((x < width * 0.5f) ==
                                      (formation == FANTASY_FORMATION_BACK),
                                      "party staged on the wrong side");
                            }
                        }
                    }
                    game.standard_attack_ticks = 0;
                    for (member = 0; member < game.enemy_count; ++member) {
                        float left;
                        float right;
                        float top;
                        float x = enemy_screen_x(&game, &graphics, member);
                        float y = enemy_screen_y(&game, &graphics, member);
                        CHECK(enemy_stage_extent(&graphics, &game, member, &left, &right, &top),
                              "enemy has no visual extent");
                        if (enemy_faces_right(&game, member)) {
                            float swap = left;
                            left = right;
                            right = swap;
                        }
                        CHECK(x - left >= 0.0f && x + right <= width,
                              "enemy silhouette clipped horizontally");
                        CHECK(y - top >= 9.0f && y + 5.0f <= height,
                              "enemy cursor or contact clipped vertically");
                        if (formation == FANTASY_FORMATION_NORMAL ||
                            formation == FANTASY_FORMATION_BACK)
                            CHECK((x < width * 0.5f) ==
                                  (formation == FANTASY_FORMATION_NORMAL),
                                  "enemy staged on the wrong side");
                    }
                    before = game;
                    CHECK(game_render(&renderer, &game, &graphics), "render formation");
                    CHECK(memcmp(&before, &game, sizeof game) == 0,
                          "render mutated campaign or battle state");
                    ++cases;
                    if (argc == 2 && rows == 5) {
                        char path[512];
                        int written = snprintf(path, sizeof path, "%s/%s-%d-%d.ppm",
                            argv[1], encounter == 0 ? "ordinary" : "boss", formation, access);
                        CHECK(written > 0 && (size_t)written < sizeof path &&
                              sr_write_ppm(ki_td_soft_canvas(&renderer), path), "write formation capture");
                    }
                }
            }
        }
    }
    /* Every authored encounter now uses painted silhouettes. Check their
     * complete pose extents in all formations, beyond the two rendered
     * fixtures above, so a newly installed body cannot cross the party line
     * or push a cursor outside either canvas. */
    for (encounter = 0; encounter < game_encounter_count(); ++encounter) {
        game_init(&game);
        CHECK(game_begin_encounter_id(&game, encounter) == GAME_EVENT_ENCOUNTER,
              "begin catalog encounter");
        game.encounter_intro_ticks = 0;
        for (access = 0; access < 2; ++access) {
            game.accessibility_mode = access ? GAME_ACCESSIBILITY_LARGE_TEXT :
                                              GAME_ACCESSIBILITY_STANDARD;
            for (formation = 0; formation < FANTASY_FORMATION_COUNT; ++formation) {
                int member;
                float width = (float)presentation_width(&game);
                float height = (float)battlefield_height(&game);
                game.formation = (fantasy_formation)formation;
                for (member = 0; member < game.enemy_count; ++member) {
                    float left, right, top;
                    float x = enemy_screen_x(&game, &graphics, member);
                    float y = enemy_screen_y(&game, &graphics, member);
                    CHECK(enemy_stage_extent(&graphics, &game, member, &left, &right, &top),
                          "catalog enemy has no visual extent");
                    if (enemy_faces_right(&game, member)) {
                        float swap = left;
                        left = right;
                        right = swap;
                    }
                    CHECK(x - left >= 0.0f && x + right <= width,
                          "catalog enemy silhouette clipped horizontally");
                    CHECK(y - top >= 9.0f && y + 5.0f <= height,
                          "catalog enemy cursor or contact clipped vertically");
                    if (formation == FANTASY_FORMATION_PINCER) {
                        ki_td_rgba8 idle;
                        int anchor_x, anchor_y;
                        float scale = width / (float)GAME_LOGICAL_WIDTH;
                        float half = (float)battle_actor_size(&game) * 0.5f;
                        CHECK(game_graphics_enemy_cell(&graphics, 0,
                              game_enemy_battle_visual(&game, member),
                              &idle, &anchor_x, &anchor_y), "catalog pincer idle sprite");
                        left = (float)(enemy_faces_right(&game, member) ?
                               idle.width - 1 - anchor_x : anchor_x) * scale;
                        right = (float)(idle.width - 1) * scale - left;
                        CHECK(x - left >= party_draw_x(&game, 0) + half + 4.0f * scale &&
                              x + right <= party_draw_x(&game, 2) - half - 4.0f * scale,
                              "pincer enemy overlaps the party flanks");
                    }
                    if (formation == FANTASY_FORMATION_NORMAL ||
                        formation == FANTASY_FORMATION_BACK)
                        CHECK((x < width * 0.5f) ==
                              (formation == FANTASY_FORMATION_NORMAL),
                              "catalog enemy staged on the wrong side");
                }
                ++catalog_cases;
            }
        }
    }
    game_init(&game);
    CHECK(game_begin_encounter_id(&game, 7) == GAME_EVENT_ENCOUNTER,
          "restore target cursor fixture");
    game.encounter_intro_ticks = 0;
    game.active_member = 0;
    game.party_atb[0].phase = FANTASY_ATB_SELECTING;
    game.atb_context = FANTASY_ATB_CONTEXT_COMMAND_ROOT;
    game.selected_party = 1;
    game.selected_enemy = 0;
    game.input_command_cursor = FANTASY_COMMAND_ATTACK;
    CHECK(battle_target_cursor(&game, true, 0) &&
          !battle_target_cursor(&game, true, 1) &&
          battle_target_cursor(&game, false, 0), "root command cursor targets");
    game.input_command_cursor = FANTASY_COMMAND_DEFEND;
    CHECK(!battle_target_cursor(&game, false, 0), "defend marks an enemy");
    game.atb_context = FANTASY_ATB_CONTEXT_TARGET_SELECT;
    game.input_command_cursor = FANTASY_COMMAND_ITEM;
    game.selected_item = FANTASY_ITEM_POTION;
    CHECK(battle_target_cursor(&game, true, 1) &&
          !battle_target_cursor(&game, true, 0) &&
          !battle_target_cursor(&game, false, 0), "potion cursor targets");
    game.input_command_cursor = FANTASY_COMMAND_MAGIC;
    game.selected_spell = FANTASY_SPELL_FIRE;
    CHECK(!battle_target_cursor(&game, true, 1) &&
          battle_target_cursor(&game, false, 0), "Fire cursor targets");
    game.party_atb[0].phase = FANTASY_ATB_EXECUTING;
    CHECK(!battle_target_cursor(&game, false, 0), "target cursor during execution");
    /* Removing the painted effect must change a live Fire frame in both
     * canvases. A source-size check used to silently select the legacy
     * fallback whenever the accessibility layout requested a smaller cell. */
    game.battle_action.active = true;
    game.battle_action.side = FANTASY_ACTOR_PARTY;
    game.battle_action.actor = 0;
    game.battle_action.command = FANTASY_COMMAND_MAGIC;
    game.battle_action.spell = FANTASY_SPELL_FIRE;
    game.battle_action.phase = FANTASY_ACTION_EXECUTING;
    game.battle_action.phase_ticks = 3u;
    game.battle_action.target_enemy_id = game.enemies[0].actor_id;
    for (access = 0; access < 2; ++access) {
        game_graphics fallback = graphics;
        uint32_t painted_crc;
        game.accessibility_mode = access ? GAME_ACCESSIBILITY_LARGE_TEXT : GAME_ACCESSIBILITY_STANDARD;
        memset(&fallback.atlases[GAME_ATLAS_PAINTED_EFFECTS], 0,
               sizeof fallback.atlases[GAME_ATLAS_PAINTED_EFFECTS]);
        CHECK(game_render(&renderer, &game, &graphics), "render painted Fire");
        painted_crc = kilixstate_crc32(renderer.rgba, renderer.rgba_size);
        CHECK(game_render(&renderer, &game, &fallback), "render missing-effect fallback");
        CHECK(painted_crc != kilixstate_crc32(renderer.rgba, renderer.rgba_size),
              "painted Fire is not used in this canvas");
    }
    for (access = 0; access < 2; ++access) {
        int corner;
        game.accessibility_mode = access ? GAME_ACCESSIBILITY_LARGE_TEXT : GAME_ACCESSIBILITY_STANDARD;
        for (corner = 0; corner < 4; ++corner) {
            int x;
            int y;
            game.player_x = corner & 1 ? GAME_WORLD_COLUMNS - 1 : 0;
            game.player_y = corner & 2 ? GAME_WORLD_ROWS - 1 : 0;
            game.event_camera_x = corner & 1 ? 8 : -8;
            game.event_camera_y = corner & 2 ? 8 : -8;
            field_camera_offset(&game, FIELD_CAMERA_ZOOM, &x, &y);
            CHECK(x <= 0 && x + GAME_WORLD_COLUMNS * (int)TILE_W >= presentation_width(&game) / FIELD_CAMERA_ZOOM &&
                  y <= 0 && y + GAME_WORLD_ROWS * (int)TILE_H >= presentation_height(&game) / FIELD_CAMERA_ZOOM,
                  "field camera exposes an unauthored map border");
        }
    }
    result = EXIT_SUCCESS;
    (void)printf("PASS render-layout cases=%u catalog-formations=%u formations=5 row-masks=16 canvases=2 enemies=ordinary,boss state=unchanged\n", cases, catalog_cases);
done:
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_shutdown(&graphics);
    return result;
}
