#ifndef BRINK_CHECKPOINT_H
#define BRINK_CHECKPOINT_H

#include "game.h"

#include <stdint.h>

enum { CHECKPOINT_FIELDS = 14 };
typedef struct {
    uint32_t generation;
    uint32_t saved[CHECKPOINT_FIELDS];
} Checkpoint;

void checkpoint_load(Checkpoint *state, Game *game, const char *directory);
void checkpoint_update(Checkpoint *state, const Game *game, const char *directory);

#endif
