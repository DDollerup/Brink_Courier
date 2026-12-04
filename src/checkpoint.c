#include "checkpoint.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { RECORD_WORDS=CHECKPOINT_FIELDS+3, LEGACY_WORDS=12 };
typedef uint32_t Record[RECORD_WORDS];
static const uint32_t signature=0x42434b32; /* BCK2 */
static const uint32_t legacy_signature=0x42434b31;

static void fields(const Game *g, uint32_t value[CHECKPOINT_FIELDS]) {
    const uint32_t snapshot[]={g->stage,g->credits,g->cells,g->salvage,g->owned,
                              g->loadout[0],g->loadout[1],g->loadout[2],
                              (g->sold ? 1u : 0u)|(g->invert_y ? 2u : 0u),
                              g->loadout[STARBOARD],g->loadout[CENTER],g->guns_enabled,g->batteries,g->rounds};
    memcpy(value,snapshot,sizeof(snapshot));
}

static uint32_t checksum(const Record words,size_t count) {
    uint32_t hash=2166136261u;
    for (size_t i=0;i<count-1;i++)
        for (int shift=0;shift<32;shift+=8) hash=(hash^((words[i]>>shift)&255))*16777619u;
    return hash;
}

static bool load_record(const char *path, Record words) {
    FILE *f=fopen(path,"rb");
    if (!f) return false;
    size_t bytes=fread(words,1,sizeof(Record),f);
    size_t count=bytes/sizeof(words[0]);
    bool ok=bytes%sizeof(words[0])==0 && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    bool legacy=count==LEGACY_WORDS && words[0]==legacy_signature;
    if (!ok || (!legacy && (count!=RECORD_WORDS || words[0]!=signature)) ||
        words[count-1]!=checksum(words,count)) return false;
    uint32_t *p=words+2;
    if (legacy) {
        if (p[4]>=(1u<<KITE) || p[5]>NEEDLE || !(p[4]&(1u<<p[5]))) return false;
        p[10]=p[5]==NEEDLE ? NEEDLE : EMPTY;
        p[5]=PULSE;
        p[9]=PULSE;
        p[11]=p[10]==NEEDLE ? 7 : 3;
        p[12]=1;
        p[13]=0;
    }
    if ((p[0]!=LAUNCH && p[0]!=OUTFIT && p[0]!=FILED) || p[1]>500 ||
        p[2]>HOLD_LIMIT || p[3]>1 || p[2]+p[3]>HOLD_LIMIT ||
        p[4]>=(1u<<ITEM_COUNT) || p[8]>3 ||
        p[11]>=(1u<<GUN_COUNT) || p[12]>BATTERY_LIMIT || p[13]>ROUND_LIMIT ||
        !(p[4]&(1u<<PULSE))) return false;
    if ((p[0]==LAUNCH && (p[2]>=HOLD_LIMIT || p[3] || (p[8]&1))) ||
        (p[0]==OUTFIT && p[3]+(p[8]&1)!=1) ||
        (p[0]==FILED && (p[3] || !(p[8]&1)))) return false;
    for (int slot=SHIELD;slot<=DRIVE;slot++) {
        unsigned id=p[slot+5];
        if (id>=ITEM_COUNT || items[id].slot!=(Slot)slot || !(p[4]&(1u<<id))) return false;
    }
    const unsigned guns[]={p[5],p[9],p[10]};
    unsigned pulse=0,needle=0,kite=0;
    for (int mount=0;mount<GUN_COUNT;mount++) {
        unsigned id=guns[mount];
        if (id==EMPTY) {
            if (p[11]&(1u<<mount)) return false;
            continue;
        }
        if ((id!=PULSE && id!=NEEDLE && id!=KITE) || !(p[4]&(1u<<id)) ||
            items[id].grade>hardpoint_class(mount)) return false;
        pulse+=id==PULSE;
        needle+=id==NEEDLE;
        kite+=id==KITE;
    }
    if (pulse>2 || needle>1 || kite>1) return false;
    return true;
}

static bool slot_path(char *path,size_t size,const char *directory,unsigned slot,unsigned copy) {
    if (!directory || slot>=SAVE_SLOTS) return false;
    // The first campaign keeps the original pair of checkpoint filenames.
    int length=slot==0 ? snprintf(path,size,"%s/brink-%u.sav",directory,copy)
                       : snprintf(path,size,"%s/brink-%u-%u.sav",directory,slot+1,copy);
    return length>=0 && (size_t)length<size;
}

static SaveInfo best_record(const char *directory,unsigned slot,Record best,unsigned *current) {
    SaveInfo info={0};
    char path[512];
    for (unsigned copy=0;copy<2;copy++) {
        if (!slot_path(path,sizeof(path),directory,slot,copy)) return (SaveInfo){.status=SAVE_UNREADABLE};
        struct stat file;
        if (stat(path,&file)!=0) {
            if (info.status!=SAVE_VALID && errno!=ENOENT) info.status=SAVE_UNREADABLE;
            continue;
        }
        Record words;
        if (!S_ISREG(file.st_mode) || !load_record(path,words)) {
            if (info.status!=SAVE_VALID) info.status=SAVE_UNREADABLE;
            continue;
        }
        if (info.status!=SAVE_VALID || words[1]>best[1]) {
            memcpy(best,words,sizeof(words));
            *current=copy;
            info=(SaveInfo){SAVE_VALID,(Stage)words[2],(int)words[3],(int64_t)file.st_mtime,(words[10]&2)!=0};
        }
    }
    return info;
}

SaveInfo checkpoint_info(const char *directory,unsigned slot) {
    Record record;
    unsigned current=0;
    return best_record(directory,slot,record,&current);
}

void checkpoint_load(Checkpoint *state,Game *g,const char *directory) {
    checkpoint_load_slot(state,g,directory,0);
}

bool checkpoint_load_slot(Checkpoint *state,Game *g,const char *directory,unsigned slot) {
    *state=(Checkpoint){.slot=slot};
    fields(g,state->saved);
    Record best;
    if (best_record(directory,slot,best,&state->copy).status!=SAVE_VALID) return false;
    state->generation=best[1];
    const uint32_t *p=best+2;
    memcpy(state->saved,p,sizeof(state->saved));
    g->stage=(Stage)p[0];
    g->screen=g->stage==FILED ? DEBRIEF : BERTH;
    g->station_service=g->stage==OUTFIT ? STATION_EXCHANGE : STATION_OPS;
    g->credits=(int)p[1]; g->cells=(int)p[2]; g->salvage=(int)p[3]; g->owned=p[4];
    for (int i=0;i<3;i++) g->loadout[i]=(ItemId)p[i+5];
    g->loadout[STARBOARD]=(ItemId)p[9];
    g->loadout[CENTER]=(ItemId)p[10];
    g->guns_enabled=p[11];
    g->batteries=(int)p[12];
    g->rounds=(int)p[13];
    g->shield=items[g->loadout[SHIELD]].power;
    g->sold=p[8]&1;
    g->invert_y=p[8]&2;
    g->equipped=has_upgrade(g);
    return true;
}

static bool save_record(Checkpoint *state,Record words,const char *directory) {
    words[RECORD_WORDS-1]=checksum(words,RECORD_WORDS);
    char path[512];
    unsigned copy=1-state->copy;
    if (!slot_path(path,sizeof(path),directory,state->slot,copy)) return false;
    FILE *f=fopen(path,"wb");
    if (!f) return false;
    bool full=fwrite(words,sizeof(words[0]),RECORD_WORDS,f)==RECORD_WORDS;
    if (fclose(f)!=0 || !full) return false;
    state->copy=copy;
    state->generation=words[1];
    memcpy(state->saved,words+2,sizeof(state->saved));
    return true;
}

bool checkpoint_create(Checkpoint *state,const Game *g,const char *directory,unsigned slot) {
    if (checkpoint_info(directory,slot).status!=SAVE_EMPTY) return false;
    Record words={signature,1};
    fields(g,words+2);
    *state=(Checkpoint){.slot=slot};
    return save_record(state,words,directory);
}

bool checkpoint_update(Checkpoint *state,const Game *g,const char *directory) {
    if (g->screen!=BERTH && g->screen!=DEBRIEF) return true;
    Record words={signature,state->generation+1};
    fields(g,words+2);
    if (!memcmp(state->saved,words+2,sizeof(state->saved))) return true;
    return save_record(state,words,directory);
}

bool checkpoint_delete(const char *directory,unsigned slot) {
    Record best;
    unsigned current=0;
    if (!directory || slot>=SAVE_SLOTS) return false;
    best_record(directory,slot,best,&current);
    // Delete the older copy first so a failure leaves the newest checkpoint available.
    char path[512];
    for (unsigned i=0;i<2;i++) {
        unsigned copy=i==0 ? 1-current : current;
        if (!slot_path(path,sizeof(path),directory,slot,copy)) return false;
        if (unlink(path)!=0 && errno!=ENOENT) return false;
    }
    return true;
}
