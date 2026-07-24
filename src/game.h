#ifndef KILIX_FANTASY_GAME_H
#define KILIX_FANTASY_GAME_H

#include "kilix_game_kit.h"
#include "kilix_assets.h"
#include "kilix_story.h"
#include "kilix_top_down.h"
#include "kilix_world.h"
#include "kilix_world_top_down.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GAME_LOGICAL_WIDTH 320
#define GAME_LOGICAL_HEIGHT 240
#define GAME_WORLD_COLUMNS 20
#define GAME_WORLD_ROWS 12
#define GAME_SAVE_BYTES 4096u
#define GAME_AUDIO_CUE_COUNT 16u
#define GAME_GRAPHICS_ATLAS_COUNT 6
#define GAME_GRAPHICS_BACKDROP_COUNT 4
#define GAME_GRAPHICS_RESOURCE_COUNT \
    (GAME_GRAPHICS_ATLAS_COUNT + GAME_GRAPHICS_BACKDROP_COUNT)
#define GAME_CINEMATIC_CAPACITY 32
#define GAME_CINEMATIC_PAGE_CAPACITY 5
#define GAME_HERO_MOTION_VARIANT_COUNT 5
#define FANTASY_PARTY_COUNT 4
#define FANTASY_ENEMY_COUNT 3
#define FANTASY_INVENTORY_COUNT 4
#define FANTASY_SPELL_COUNT 6
#define FANTASY_GEAR_COUNT 9
#define FANTASY_ATB_GAUGE_MAX UINT32_C(65535)
#define FANTASY_BATTLE_SPEED_COUNT 5
#define FANTASY_ENEMY_ATTACK_TICKS 14

/* Updated by the deterministic tests after an intentional simulation change. */
#define GAME_EXPECTED_SELFTEST_CRC UINT32_C(0x8ce9d021)
#define GAME_EXPECTED_CAMPAIGN_CRC UINT32_C(0xe5ff16b1)
#define GAME_EXPECTED_RENDER_CRC UINT32_C(0xcb7eaf3b)
#define GAME_EXPECTED_CINEMATIC_RENDER_CRC UINT32_C(0x5b64f371)
#define GAME_EXPECTED_GRAPHICS_SCENES_CRC UINT32_C(0x1e714f1d)

typedef enum game_mode {
    GAME_MODE_WORLD = 0,
    GAME_MODE_ENCOUNTER = 1,
    GAME_MODE_DIALOGUE = 2,
    GAME_MODE_SHOP = 3,
    GAME_MODE_MENU = 4,
    GAME_MODE_CINEMATIC = 5,
    GAME_MODE_CHRONICLE = 6
} game_mode;

typedef enum game_player_facing {
    GAME_PLAYER_DOWN = 0,
    GAME_PLAYER_LEFT = 1,
    GAME_PLAYER_RIGHT = 2,
    GAME_PLAYER_UP = 3
} game_player_facing;

typedef enum game_hero_motion_variant {
    GAME_HERO_MOTION_DOWN_A = 0,
    GAME_HERO_MOTION_DOWN_B = 1,
    GAME_HERO_MOTION_UP_STEP = 2,
    GAME_HERO_MOTION_MIRRORED_SIDE = 3,
    GAME_HERO_MOTION_MIRRORED_WALK = 4
} game_hero_motion_variant;

typedef enum game_event {
    GAME_EVENT_NONE = 0,
    GAME_EVENT_CONFIRM = 1,
    GAME_EVENT_ENCOUNTER = 2,
    GAME_EVENT_SAVE = 3,
    GAME_EVENT_PURCHASE = 4,
    GAME_EVENT_QUEST = 5,
    GAME_EVENT_REST = 6,
    GAME_EVENT_EQUIP = 7,
    GAME_EVENT_ERROR = 8,
    GAME_EVENT_MENU = 9,
    GAME_EVENT_ATTACK = 10,
    GAME_EVENT_MAGIC = 11,
    GAME_EVENT_ITEM = 12,
    GAME_EVENT_DEFEND = 13,
    GAME_EVENT_ROW = 14,
    GAME_EVENT_VICTORY = 15,
    GAME_EVENT_DEFEAT = 16,
    GAME_EVENT_CINEMATIC_START = 17,
    GAME_EVENT_CINEMATIC_COMPLETE = 18
} game_event;

typedef enum game_audio_cue {
    GAME_AUDIO_CONFIRM = 0,
    GAME_AUDIO_ENCOUNTER = 1,
    GAME_AUDIO_SAVE = 2,
    GAME_AUDIO_PURCHASE = 3,
    GAME_AUDIO_QUEST = 4,
    GAME_AUDIO_REST = 5,
    GAME_AUDIO_EQUIP = 6,
    GAME_AUDIO_MENU = 7,
    GAME_AUDIO_ERROR = 8,
    GAME_AUDIO_ATTACK = 9,
    GAME_AUDIO_MAGIC = 10,
    GAME_AUDIO_ITEM = 11,
    GAME_AUDIO_DEFEND = 12,
    GAME_AUDIO_ROW = 13,
    GAME_AUDIO_VICTORY = 14,
    GAME_AUDIO_DEFEAT = 15
} game_audio_cue;

typedef enum game_graphics_atlas {
    GAME_ATLAS_CHARACTERS = 0,
    GAME_ATLAS_ENEMIES = 1,
    GAME_ATLAS_ENVIRONMENT = 2,
    GAME_ATLAS_INTERFACE = 3,
    GAME_ATLAS_ITEMS_EFFECTS = 4,
    GAME_ATLAS_PORTRAITS = 5
} game_graphics_atlas;

typedef enum fantasy_job {
    FANTASY_JOB_KNIGHT = 0,
    FANTASY_JOB_BLACK_MAGE = 1,
    FANTASY_JOB_WHITE_MAGE = 2,
    FANTASY_JOB_RIGGER = 3
} fantasy_job;

typedef enum fantasy_command {
    FANTASY_COMMAND_ATTACK = 0,
    FANTASY_COMMAND_SKILL = 1,
    FANTASY_COMMAND_ITEM = 2,
    FANTASY_COMMAND_DEFEND = 3,
    FANTASY_COMMAND_ROW = 4
} fantasy_command;

typedef enum fantasy_status {
    FANTASY_STATUS_NONE = 0,
    FANTASY_STATUS_POISON = 1,
    FANTASY_STATUS_SILENCE = 2,
    FANTASY_STATUS_BLIND = 3,
    FANTASY_STATUS_SLEEP = 4
} fantasy_status;

typedef enum fantasy_time_status {
    FANTASY_TIME_NORMAL = 0,
    FANTASY_TIME_HASTE = 1,
    FANTASY_TIME_SLOW = 2,
    FANTASY_TIME_STOP = 3
} fantasy_time_status;

typedef enum fantasy_atb_mode {
    FANTASY_ATB_ACTIVE = 0,
    FANTASY_ATB_WAIT = 1
} fantasy_atb_mode;

typedef enum fantasy_atb_phase {
    FANTASY_ATB_FILLING = 0,
    FANTASY_ATB_READY = 1,
    FANTASY_ATB_SELECTING = 2,
    FANTASY_ATB_QUEUED = 3,
    FANTASY_ATB_PREPARING = 4,
    FANTASY_ATB_EXECUTING = 5,
    FANTASY_ATB_RECOVERY = 6,
    FANTASY_ATB_REMOVED = 7
} fantasy_atb_phase;

typedef enum fantasy_atb_context {
    FANTASY_ATB_CONTEXT_NONE = 0,
    FANTASY_ATB_CONTEXT_COMMAND_ROOT = 1,
    FANTASY_ATB_CONTEXT_ABILITY_LIST = 2,
    FANTASY_ATB_CONTEXT_ITEM_LIST = 3,
    FANTASY_ATB_CONTEXT_TARGET_SELECT = 4,
    FANTASY_ATB_CONTEXT_EXECUTION_LOCK = 5,
    FANTASY_ATB_CONTEXT_MANUAL_PAUSE = 6,
    FANTASY_ATB_CONTEXT_FOCUS_LOST = 7,
    FANTASY_ATB_CONTEXT_SETTINGS = 8
} fantasy_atb_context;

typedef enum fantasy_action_phase {
    FANTASY_ACTION_SELECTED = 0,
    FANTASY_ACTION_PREPARING = 1,
    FANTASY_ACTION_EXECUTING = 2,
    FANTASY_ACTION_RESOLVING = 3,
    FANTASY_ACTION_RECOVERING = 4,
    FANTASY_ACTION_COMPLETE = 5,
    FANTASY_ACTION_CANCELLED = 6
} fantasy_action_phase;

typedef enum fantasy_actor_side {
    FANTASY_ACTOR_PARTY = 0,
    FANTASY_ACTOR_ENEMY = 1
} fantasy_actor_side;

typedef enum fantasy_element {
    FANTASY_ELEMENT_NONE = 0,
    FANTASY_ELEMENT_FIRE = 1,
    FANTASY_ELEMENT_ICE = 2,
    FANTASY_ELEMENT_LIGHTNING = 3,
    FANTASY_ELEMENT_HOLY = 4
} fantasy_element;

typedef enum fantasy_spell {
    FANTASY_SPELL_CRESCENT = 0,
    FANTASY_SPELL_FIRE = 1,
    FANTASY_SPELL_BLIZZARD = 2,
    FANTASY_SPELL_CURE = 3,
    FANTASY_SPELL_ESUNA = 4,
    FANTASY_SPELL_THUNDER = 5
} fantasy_spell;

typedef enum fantasy_inventory_item {
    FANTASY_ITEM_POTION = 0,
    FANTASY_ITEM_ETHER = 1,
    FANTASY_ITEM_ANTIDOTE = 2,
    FANTASY_ITEM_PHOENIX = 3
} fantasy_inventory_item;

typedef enum fantasy_event_kind {
    FANTASY_EVENT_DIALOGUE = 0,
    FANTASY_EVENT_TRANSITION = 1,
    FANTASY_EVENT_SHOP = 2,
    FANTASY_EVENT_SAVE_POINT = 3,
    FANTASY_EVENT_BOSS = 4,
    FANTASY_EVENT_VEHICLE = 5,
    FANTASY_EVENT_CHEST = 6,
    FANTASY_EVENT_CUTSCENE = 7
} fantasy_event_kind;

typedef struct game_profile {
    const char *id;
    const char *title;
    const char *tagline;
    const char *objective;
    const char *audio_paths[GAME_AUDIO_CUE_COUNT];
    uint32_t background;
    uint32_t panel;
    uint32_t ground;
    uint32_t wall;
    uint32_t hazard;
    uint32_t accent;
    uint32_t player;
    uint32_t enemy;
    uint32_t text;
} game_profile;

typedef struct fantasy_zone_data {
    const char *id;
    const char *name;
    const char *kind;
    int encounter_stride;
    const char *rows[GAME_WORLD_ROWS];
} fantasy_zone_data;

typedef struct fantasy_event_data {
    int zone;
    int x;
    int y;
    fantasy_event_kind kind;
    int arg;
    uint32_t flag;
    uint32_t requires;
    int next_zone;
    int next_x;
    int next_y;
    const char *lines[3];
} fantasy_event_data;

typedef struct fantasy_enemy_data {
    const char *name;
    int hp;
    int attack;
    fantasy_element element;
    fantasy_element weakness;
    int ai_pattern;
    int xp;
    int gil;
} fantasy_enemy_data;

typedef struct fantasy_encounter_data {
    int zone;
    int boss;
    int enemy_count;
    int enemies[FANTASY_ENEMY_COUNT];
    const char *on_complete_cinematic;
} fantasy_encounter_data;

typedef struct fantasy_shop_data {
    const char *name;
    int item;
    int price;
    int gear;
} fantasy_shop_data;

typedef struct fantasy_party_member {
    int hp;
    int max_hp;
    int mp;
    int max_mp;
    int level;
    int xp;
    fantasy_status status;
    int row;
    int weapon;
    int armor;
    int accessory;
    uint32_t learned_spells;
    int speed;
    fantasy_time_status time_status;
} fantasy_party_member;

typedef struct fantasy_enemy {
    int hp;
    int max_hp;
    int kind;
    int phase;
    fantasy_status status;
    int part;
    int speed;
    fantasy_time_status time_status;
} fantasy_enemy;

typedef struct fantasy_atb_actor {
    uint32_t gauge;
    fantasy_atb_phase phase;
    uint32_t phase_ticks;
} fantasy_atb_actor;

typedef struct fantasy_battle_action {
    bool active;
    fantasy_actor_side side;
    int actor;
    fantasy_command command;
    int target_enemy;
    int target_party;
    int spell;
    fantasy_action_phase phase;
    uint32_t phase_ticks;
} fantasy_battle_action;

typedef struct fantasy_battle_input {
    uint32_t tick;
    int actor;
    fantasy_command command;
    int target_enemy;
    int target_party;
    int spell;
} fantasy_battle_input;

typedef struct fantasy_cinematic_page {
    const char *speaker_text_id;
    const char *speaker;
    const char *body_text_id;
    const char *body;
} fantasy_cinematic_page;

typedef struct fantasy_cinematic_data {
    const char *id;
    const char *trigger_id;
    const char *replay_key;
    const char *title_text_id;
    const char *title;
    const char *chapter_text_id;
    const char *chapter;
    const char *location_text_id;
    const char *location;
    const char *alt_text_id;
    const char *alt_text;
    const char *runtime_path;
    const char *hd_path;
    uint32_t requires_world_flags;
    const char *completion_id;
    uint32_t completion_world_flags;
    int completion_quest_stage;
    const char *completion_message_text_id;
    const char *completion_message;
    int fallback_zone;
    int page_count;
    bool skippable;
    fantasy_cinematic_page pages[GAME_CINEMATIC_PAGE_CAPACITY];
} fantasy_cinematic_data;

typedef struct game_state {
    int player_x;
    int player_y;
    int zone;
    int checkpoint_x;
    int checkpoint_y;
    int checkpoint_zone;
    int gil;
    int quest_stage;
    uint32_t world_flags;
    uint32_t event_flags;
    uint32_t steps;
    uint32_t tick;
    game_player_facing player_facing;
    uint32_t walk_ticks;
    uint32_t walk_phase;
    uint32_t rng;
    game_mode mode;
    fantasy_party_member party[FANTASY_PARTY_COUNT];
    fantasy_enemy enemies[FANTASY_ENEMY_COUNT];
    int inventory[FANTASY_INVENTORY_COUNT];
    uint32_t gear_owned;
    int active_member;
    int enemy_count;
    int battle_round;
    uint32_t defend_mask;
    int selected_enemy;
    int selected_party;
    int selected_spell;
    int encounter_id;
    int boss_phase;
    int dialogue_event;
    int dialogue_line;
    int shop_id;
    int menu_index;
    int vehicle_mode;
    int accessibility_mode;
    int flash_ticks;
    uint32_t cinematic_seen;
    int cinematic_id;
    int cinematic_page;
    game_mode cinematic_return_mode;
    int cinematic_replay;
    int chronicle_cursor;
    int chronicle_page;
    int standard_attack_ticks;
    int standard_attack_actor;
    int standard_attack_target;
    int enemy_attack_ticks;
    int enemy_attack_actor;
    int enemy_attack_target;
    int enemy_attack_damage;
    fantasy_atb_actor party_atb[FANTASY_PARTY_COUNT];
    fantasy_atb_actor enemy_atb[FANTASY_ENEMY_COUNT];
    int ready_queue[FANTASY_PARTY_COUNT];
    int ready_count;
    fantasy_battle_action battle_action;
    fantasy_atb_mode atb_mode;
    int battle_speed;
    int message_speed;
    fantasy_atb_context atb_context;
    int manual_pause;
    int focused;
    uint32_t atb_tick;
    int escape_progress;
    game_event pending_event;
    bool quit;
    char message[128];
} game_state;

typedef struct game_audio {
    kilix_game_audio runtime;
} game_audio;

typedef struct game_graphics {
    kilix_asset_cache cache;
    kilix_asset_manifest manifest;
    const kilix_asset_image *atlas_images[GAME_GRAPHICS_ATLAS_COUNT];
    kilix_asset_atlas atlases[GAME_GRAPHICS_ATLAS_COUNT];
    const kilix_asset_image *backdrops[GAME_GRAPHICS_BACKDROP_COUNT];
    const kilix_asset_image *cinematics[GAME_CINEMATIC_CAPACITY];
    uint8_t *hero_motion_pixels;
    ki_td_rgba8 hero_motion_cells[
        FANTASY_PARTY_COUNT][GAME_HERO_MOTION_VARIANT_COUNT];
    bool cache_ready;
} game_graphics;

extern const game_profile GAME_PROFILE;

const char *game_party_name(int index);
const char *game_job_name(int index);
const char *game_spell_name(int index);
const char *game_enemy_name(int kind);
const char *game_status_name(fantasy_status status);
const char *game_item_name(int index);
const char *game_gear_name(int index);
const char *game_zone_name(const game_state *game);
const char *game_zone_kind(const game_state *game);
char game_zone_tile(const game_state *game, int x, int y);
bool game_world_event_completed(const game_state *game, int x, int y);
int game_shop_count(void);
const char *game_shop_name(int slot);
int game_shop_price(int slot);
int game_cinematic_count(void);
const fantasy_cinematic_data *game_cinematic_at(int index);
int game_cinematic_find(const char *id);

void game_init(game_state *game);
void game_update(game_state *game);
game_event game_move(game_state *game, int dx, int dy);
game_event game_action(game_state *game);
game_event game_battle_command(game_state *game, fantasy_command command);
game_event game_battle_command_record(game_state *game,
                                      fantasy_command command,
                                      fantasy_battle_input *record);
bool game_battle_replay(game_state *game,
                        const fantasy_battle_input *inputs,
                        size_t input_count, uint32_t through_tick);
game_event game_standard_attack(game_state *game);
int game_standard_attack_damage(game_state *game, int party_index);
game_event game_begin_encounter(game_state *game);
game_event game_begin_encounter_id(game_state *game, int encounter_id);
game_event game_back(game_state *game);
game_event game_cycle_target(game_state *game, int direction);
game_event game_cycle_spell(game_state *game, int direction);
game_event game_cycle_ready_actor(game_state *game, int direction);
game_event game_toggle_atb_mode(game_state *game);
game_event game_adjust_battle_speed(game_state *game, int direction);
game_event game_adjust_message_speed(game_state *game, int direction);
game_event game_toggle_battle_pause(game_state *game);
void game_set_focus(game_state *game, bool focused);
game_event game_take_pending_event(game_state *game);
game_event game_shop_buy(game_state *game, int slot);
game_event game_menu_action(game_state *game, int direction);
game_event game_begin_cinematic_id(game_state *game, const char *id);
game_event game_open_chronicle(game_state *game);
game_event game_toggle_accessibility(game_state *game);
void game_autopilot(game_state *game);
bool game_validate(const game_state *game, char *error, size_t error_size);
bool game_genre_selftest(char *error, size_t error_size);
bool game_campaign_selftest(uint32_t *hash, char *error, size_t error_size);

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES]);
bool game_save_decode(game_state *game, const uint8_t *payload,
                      size_t payload_size);
kilixstate_result game_save_store(kilixstate_store *store,
                                  const game_state *game);
kilixstate_result game_load_store(kilixstate_store *store,
                                  game_state *game);

bool game_audio_init(game_audio *audio, bool live);
void game_audio_play(game_audio *audio, game_audio_cue cue);
void game_audio_update(game_audio *audio, float seconds);
void game_audio_shutdown(game_audio *audio);
bool game_audio_selftest(void);
bool game_audio_assets_selftest(size_t *loaded_cues);

bool game_graphics_init(game_graphics *graphics, const char *asset_root);
void game_graphics_shutdown(game_graphics *graphics);
size_t game_graphics_loaded_count(const game_graphics *graphics);
bool game_graphics_cell(const game_graphics *graphics,
                        game_graphics_atlas atlas, int column, int row,
                        ki_td_rgba8 *image);
bool game_graphics_hero_motion_cell(
    const game_graphics *graphics, int row,
    game_hero_motion_variant variant, ki_td_rgba8 *image);
bool game_graphics_backdrop(const game_graphics *graphics, int index,
                            ki_td_rgba8 *image);
bool game_graphics_cinematic(const game_graphics *graphics, int index,
                             ki_td_rgba8 *image);
bool game_graphics_selftest(size_t *loaded_resources);

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics);

#endif
