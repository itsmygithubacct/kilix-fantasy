#include "game.h"

const game_profile GAME_PROFILE = {
    .id = "kilix-fantasy",
    .title = "KILIX FANTASY",
    .tagline = "THE CRYSTAL ROAD",
    .objective = "Seek Keeper Ione, then follow the southern crystal road.",
    .audio_paths = {
        "assets/audio/core/fantasy/interface/menu_confirm.wav",
        "assets/audio/core/fantasy/battle/battle_start.wav",
        "assets/audio/core/fantasy/system/save_game.wav",
        "assets/audio/core/fantasy/items/purchase.wav",
        "assets/audio/core/fantasy/progression/quest_complete.wav",
        "assets/audio/core/fantasy/system/rest.wav",
        "assets/audio/core/fantasy/inventory/item_equip.wav",
        "assets/audio/core/fantasy/inventory/inventory_open.wav",
        "assets/audio/core/fantasy/interface/menu_error.wav",
        "assets/audio/core/fantasy/battle/attack_swing.wav",
        "assets/audio/core/fantasy/magic/magic_cast.wav",
        "assets/audio/core/fantasy/items/potion_drink.wav",
        "assets/audio/core/fantasy/battle/defend.wav",
        "assets/audio/core/fantasy/battle/row_change.wav",
        "assets/audio/core/fantasy/battle/victory.wav",
        "assets/audio/core/fantasy/battle/defeat.wav",
        "assets/audio/core/fantasy/battle/enemy_attack.wav"
    },
    .music_paths = {
        "assets/audio/core/fantasy/music/crystal-road.wav",
        "assets/audio/core/fantasy/music/lumen-hearth.wav",
        "assets/audio/core/fantasy/music/rootglass-depths.wav",
        "assets/audio/core/fantasy/music/sky-ledger.wav",
        "assets/audio/core/fantasy/music/crown-crater.wav",
        "assets/audio/core/fantasy/music/lantern-current.wav",
        "assets/audio/core/fantasy/music/overprint.wav",
        "assets/audio/core/fantasy/music/manyroad.wav"
    },
    .background = UINT32_C(0x11182b),
    .panel = UINT32_C(0x263554),
    .ground = UINT32_C(0x4f7f42),
    .wall = UINT32_C(0x826b45),
    .hazard = UINT32_C(0x315f94),
    .accent = UINT32_C(0x6edcff),
    .player = UINT32_C(0xffe7a3),
    .enemy = UINT32_C(0xb57de8),
    .text = UINT32_C(0xfff8df)
};
