#ifndef BRINK_TITLE_H
#define BRINK_TITLE_H

#include "checkpoint.h"
#include "soundtrack.h"

typedef enum {
    TITLE_START, TITLE_CONTINUE, TITLE_LOAD, TITLE_DELETE, TITLE_OPTIONS, TITLE_EXIT, TITLE_CHOICES
} TitleChoice;
typedef enum {
    TITLE_HOME, TITLE_NEW_SLOT, TITLE_LOAD_SLOT, TITLE_DELETE_SLOT,
    TITLE_PREFERENCES, TITLE_CONFIRM_DELETE, TITLE_CONFIRM_RETURN
} TitlePage;

typedef struct {
    const char *directory;
    SaveInfo slots[SAVE_SLOTS];
    TitlePage page;
    unsigned row,slot;
    int last_slot,pitch;
    unsigned preference;
    unsigned char levels[LEVELS];
    bool active,confirm,play_intro;
    const char *notice;
} TitleMenu;

void title_adjust(TitleMenu *menu,unsigned row);
void title_init(TitleMenu *menu,const char *directory);
void title_open(TitleMenu *menu,bool in_flight);
bool title_step(TitleMenu *menu,Input input,Game *game,Checkpoint *checkpoint);
int title_continue_slot(const TitleMenu *menu);
bool title_pitch(const TitleMenu *menu);
void title_set_pitch(TitleMenu *menu,bool invert);
bool title_load_slot(TitleMenu *menu,Game *game,Checkpoint *checkpoint,unsigned slot);
void title_select_slot(TitleMenu *menu,unsigned slot);

#endif
