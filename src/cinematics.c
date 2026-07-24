#include "game.h"

#include "generated_cinematics.h"

#include <string.h>

_Static_assert(FANTASY_CINEMATIC_COUNT <= GAME_CINEMATIC_CAPACITY,
               "cinematic table exceeds runtime capacity");

int game_cinematic_count(void)
{
    return FANTASY_CINEMATIC_COUNT;
}

const fantasy_cinematic_data *game_cinematic_at(int index)
{
    return index >= 0 && index < FANTASY_CINEMATIC_COUNT ?
           &FANTASY_CINEMATICS[index] : NULL;
}

int game_cinematic_find(const char *id)
{
    int index;
    if (!id) return -1;
    for (index = 0; index < FANTASY_CINEMATIC_COUNT; ++index)
        if (strcmp(FANTASY_CINEMATICS[index].id, id) == 0) return index;
    return -1;
}
