#ifndef BRINK_CHECKPOINT_H
#define BRINK_CHECKPOINT_H

#include "game.h"

#include <stdint.h>

enum { CHECKPOINT_FIELDS = 14, SAVE_SLOTS = 3 };
typedef enum { SAVE_EMPTY, SAVE_VALID, SAVE_UNREADABLE } SaveStatus;
typedef struct {
    SaveStatus status;
    Stage stage;
    int credits;
    int64_t modified;
    bool invert_y;
} SaveInfo;
typedef struct {
    uint32_t generation;
    uint32_t saved[CHECKPOINT_FIELDS];
    unsigned slot,copy;
} Checkpoint;

void checkpoint_load(Checkpoint *state, Game *game, const char *directory);
bool checkpoint_load_slot(Checkpoint *state, Game *game, const char *directory, unsigned slot);
bool checkpoint_create(Checkpoint *state, const Game *game, const char *directory, unsigned slot);
bool checkpoint_update(Checkpoint *state, const Game *game, const char *directory);
SaveInfo checkpoint_info(const char *directory, unsigned slot);
bool checkpoint_delete(const char *directory, unsigned slot);

#endif
