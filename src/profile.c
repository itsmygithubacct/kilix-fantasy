#include "game.h"

const game_profile GAME_PROFILE = {
    .id = "kilix-fantasy",
    .title = "KILIX FANTASY",
    .tagline = "CRYSTALS // COURAGE // A VERY LARGE MAP",
    .location = "VERDANT MARCH",
    .resource_label = "MP",
    .currency_label = "GIL",
    .enemy_name = "SLIME KNIGHT",
    .objective = "Seek the blue crystal keeper and press Enter.",
    .world = {
        "####################",
        "#....~~~~..........#",
        "#....~~~~..N.......#",
        "#..................#",
        "#..######..........#",
        "#.............~~~..#",
        "#....N........~~~..#",
        "#.........####.....#",
        "#..................#",
        "#..~~~~............#",
        "#..................#",
        "####################"
    },
    .audio_paths = {
        "assets/audio/core/fantasy/inventory/item_pickup.wav",
        "assets/audio/core/fantasy/world/encounter.wav",
        "assets/audio/core/fantasy/system/save_game.wav"
    },
    .start_x = 2,
    .start_y = 2,
    .encounter_stride = 16,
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
