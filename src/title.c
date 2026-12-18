#include "title.h"

#include <stdio.h>

static bool options_path(const TitleMenu *menu,char *path,size_t size) {
    if (!menu->directory) return false;
    int count=snprintf(path,size,"%s/brink-options.cfg",menu->directory);
    return count>=0 && (size_t)count<size;
}

static bool write_options(const TitleMenu *menu) {
    char path[512];
    if (!options_path(menu,path,sizeof(path))) return false;
    FILE *f=fopen(path,"w");
    if (!f) return false;
    bool written=fprintf(f,"BRINK1 %d %d %u %u %u %u %u\n",menu->last_slot,menu->pitch,
        menu->levels[MASTER],menu->levels[MUSIC],menu->levels[ENGINE],menu->levels[EFFECTS],menu->levels[VOICE])>0;
    return fclose(f)==0 && written;
}

void title_adjust(TitleMenu *menu,unsigned row) {
    if (!row || row>LEVELS) return;
    unsigned char *level=&menu->levels[row-1];
    *level=*level>=10 ? *level-10 : 100;
    if (!write_options(menu)) menu->notice="Options could not be saved.";
}

static void refresh(TitleMenu *menu) {
    for (unsigned i=0;i<SAVE_SLOTS;i++) menu->slots[i]=checkpoint_info(menu->directory,i);
}

int title_continue_slot(const TitleMenu *menu) {
    int best=menu->last_slot;
    if (best>=0 && menu->slots[best].status==SAVE_VALID) return best;
    best=-1;
    for (int i=0;i<SAVE_SLOTS;i++)
        if (menu->slots[i].status==SAVE_VALID &&
            (best<0 || menu->slots[i].modified>menu->slots[best].modified)) best=i;
    return best;
}

bool title_pitch(const TitleMenu *menu) {
    if (menu->pitch>=0) return menu->pitch!=0;
    int slot=title_continue_slot(menu);
    return slot>=0 && menu->slots[slot].invert_y;
}

void title_set_pitch(TitleMenu *menu,bool invert) {
    menu->pitch=invert;
    if (!write_options(menu)) menu->notice="Options could not be saved.";
}

static void home(TitleMenu *menu) {
    menu->active=true;
    menu->page=TITLE_HOME;
    menu->row=title_continue_slot(menu)>=0 ? TITLE_CONTINUE : TITLE_START;
}

void title_init(TitleMenu *menu,const char *directory) {
    *menu=(TitleMenu){.directory=directory,.last_slot=-1,.pitch=-1,.levels={100,100,100,100,100}};
    char path[512];
    FILE *f=options_path(menu,path,sizeof(path)) ? fopen(path,"r") : NULL;
    if (f) {
        int selected,pitch;
        if (fscanf(f,"BRINK1 %d %d",&selected,&pitch)==2 &&
            selected>=-1 && selected<SAVE_SLOTS && pitch>=-1 && pitch<=1) {
            menu->last_slot=selected;
            menu->pitch=pitch;
            for (int i=0;i<LEVELS;i++) {
                unsigned value;
                if (fscanf(f,"%u",&value)!=1 || value>100) break;
                menu->levels[i]=(unsigned char)value;
            }
        }
        fclose(f);
    }
    refresh(menu);
    home(menu);
}

void title_open(TitleMenu *menu,bool in_flight) {
    menu->notice=NULL;
    menu->play_intro=false;
    refresh(menu);
    home(menu);
    if (in_flight) {
        menu->page=TITLE_CONFIRM_RETURN;
        menu->confirm=false;
    }
}

void title_select_slot(TitleMenu *menu,unsigned slot) {
    menu->last_slot=(int)slot;
    write_options(menu);
}

static bool enter_game(TitleMenu *menu,Game *game,Checkpoint *checkpoint,unsigned slot,bool start) {
    Game next;
    Checkpoint state;
    game_new(&next);
    if (start) {
        next.invert_y=title_pitch(menu);
        game_begin_tug(&next);
    }
    bool loaded=start ? checkpoint_create(&state,&next,menu->directory,slot) :
                       checkpoint_load_slot(&state,&next,menu->directory,slot);
    if (!loaded) {
        refresh(menu);
        menu->notice=start ? "Could not create the save." : "Could not read the save.";
        return false;
    }
    if (menu->pitch>=0) next.invert_y=menu->pitch!=0;
    title_select_slot(menu,slot);
    *game=next;
    *checkpoint=state;
    menu->play_intro=start;
    menu->active=false;
    return true;
}

bool title_load_slot(TitleMenu *menu,Game *game,Checkpoint *checkpoint,unsigned slot) {
    return enter_game(menu,game,checkpoint,slot,false);
}

static unsigned move(unsigned row,unsigned count,Input input) {
    int direction=(int)input.down-(int)input.up;
    return (row+count+direction)%count;
}

bool title_step(TitleMenu *menu,Input input,Game *game,Checkpoint *checkpoint) {
    if (input.up || input.down || input.back || input.accept) menu->notice=NULL;
    if (menu->page==TITLE_HOME) {
        menu->row=move(menu->row,TITLE_CHOICES,input);
        if (!input.accept) return true;
        int slot=title_continue_slot(menu);
        switch ((TitleChoice)menu->row) {
        case TITLE_START:
            menu->page=TITLE_NEW_SLOT;
            menu->slot=0;
            for (unsigned i=0;i<SAVE_SLOTS;i++) if (menu->slots[i].status==SAVE_EMPTY) {
                menu->slot=i;
                break;
            }
            break;
        case TITLE_CONTINUE:
            if (slot>=0) enter_game(menu,game,checkpoint,(unsigned)slot,false);
            else menu->notice="No saved game to continue.";
            break;
        case TITLE_LOAD:
        case TITLE_DELETE:
            menu->page=menu->row==TITLE_LOAD ? TITLE_LOAD_SLOT : TITLE_DELETE_SLOT;
            menu->slot=slot>=0 ? (unsigned)slot : 0;
            break;
        case TITLE_OPTIONS: menu->preference=0; menu->page=TITLE_PREFERENCES; break;
        case TITLE_EXIT: return false;
        case TITLE_CHOICES: break;
        }
        return true;
    }
    if (menu->page==TITLE_PREFERENCES) {
        if (input.back) menu->page=TITLE_HOME;
        else if (input.up || input.down) menu->preference=(menu->preference+(input.up ? LEVELS : 1))%(LEVELS+1);
        else if (input.accept && menu->preference) title_adjust(menu,menu->preference);
        else if (input.accept) title_set_pitch(menu,!title_pitch(menu));
        return true;
    }
    if (menu->page==TITLE_CONFIRM_DELETE || menu->page==TITLE_CONFIRM_RETURN) {
        bool deleting=menu->page==TITLE_CONFIRM_DELETE;
        if (!input.back && (input.up || input.down || input.left || input.aim_mode)) {
            menu->confirm=!menu->confirm;
            return true;
        }
        if (!input.accept && !input.back) return true;
        bool confirmed=input.accept && !input.back && menu->confirm;
        if (deleting) {
            menu->page=TITLE_DELETE_SLOT;
            if (!confirmed) return true;
            if (checkpoint_delete(menu->directory,menu->slot)) {
                if (menu->last_slot==(int)menu->slot) {
                    menu->last_slot=-1;
                    write_options(menu);
                }
                menu->notice="Saved game deleted.";
            } else menu->notice="Could not delete the save.";
            refresh(menu);
        } else if (confirmed) {
            home(menu);
        } else menu->active=false;
        return true;
    }
    if (input.back) {
        menu->page=TITLE_HOME;
        return true;
    }
    menu->slot=move(menu->slot,SAVE_SLOTS,input);
    if (!input.accept) return true;
    SaveStatus status=menu->slots[menu->slot].status;
    if (menu->page==TITLE_NEW_SLOT) {
        if (status==SAVE_EMPTY) enter_game(menu,game,checkpoint,menu->slot,true);
        else menu->notice="Choose an empty slot.";
    } else if (menu->page==TITLE_LOAD_SLOT) {
        if (status==SAVE_VALID) enter_game(menu,game,checkpoint,menu->slot,false);
        else menu->notice=status==SAVE_EMPTY ? "This slot is empty." : "This save is unreadable.";
    } else if (status==SAVE_EMPTY) menu->notice="This slot is empty.";
    else {
        menu->page=TITLE_CONFIRM_DELETE;
        menu->confirm=false;
    }
    return true;
}
