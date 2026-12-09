#ifndef BRINK_CHECKPOINT_H
#define BRINK_CHECKPOINT_H

#include "game.h"

#include <stdint.h>

enum {
    BASE_CHECKPOINT_FIELDS=24+2*MINING_ROCKS+MINING_SHIP_COUNT*MINING_ROCKS,
    SHIP_FIT_FIELDS=9,
    FIT_CHECKPOINT_FIELDS=BASE_CHECKPOINT_FIELDS+SHIP_FIT_FIELDS*MINING_SHIP_COUNT,
    VEIN_CHECKPOINT_FIELDS=FIT_CHECKPOINT_FIELDS+MINING_ROCKS*MINING_VEINS,
    STORAGE_CHECKPOINT_FIELDS=VEIN_CHECKPOINT_FIELDS+MINING_SHIP_COUNT*CARGO_SLOTS,
    ROUTE_CHECKPOINT_FIELDS=STORAGE_CHECKPOINT_FIELDS+STORAGE_ITEMS-REFINED_COUNT,
    SECTOR_CHECKPOINT_FIELDS=ROUTE_CHECKPOINT_FIELDS+4,
    CHAPTER_CHECKPOINT_FIELDS=SECTOR_CHECKPOINT_FIELDS+REFINED_COUNT+1,
    CHECKPOINT_FIELDS=CHAPTER_CHECKPOINT_FIELDS+1,
    SAVE_SLOTS=3
};
typedef enum { SAVE_EMPTY, SAVE_VALID, SAVE_UNREADABLE } SaveStatus;
typedef struct {
    SaveStatus status;
    Stage stage;
    ChapterJobs chapter_jobs;
    int credits;
    int64_t modified;
    bool invert_y;
    MapSite docked_at;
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
bool checkpoint_can_save(const Game *game);
bool checkpoint_save_slot(Checkpoint *state,const Game *game,const char *directory,unsigned slot);
SaveInfo checkpoint_info(const char *directory, unsigned slot);
bool checkpoint_delete(const char *directory, unsigned slot);

#endif
