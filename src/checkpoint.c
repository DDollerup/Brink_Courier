#include "checkpoint.h"
#include "mining.h"
#include "fleet.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { RECORD_WORDS=CHECKPOINT_FIELDS+3, PRE_CHAPTER_WORDS=CHAPTER_CHECKPOINT_FIELDS+3, SECTOR_WORDS=SECTOR_CHECKPOINT_FIELDS+3, STORAGE_WORDS=ROUTE_CHECKPOINT_FIELDS+3,
       PRE_STORAGE_WORDS=STORAGE_CHECKPOINT_FIELDS+3,
       VEIN_WORDS=VEIN_CHECKPOINT_FIELDS+3, FIT_WORDS=FIT_CHECKPOINT_FIELDS+3, CARGO_WORDS=BASE_CHECKPOINT_FIELDS+3,
       MINING_WORDS=28, BOUNTY_WORDS=21, PREVIOUS_WORDS=17, LEGACY_WORDS=12 };
enum { DOCKED_AT=18, MINING_SHIP, MINING_TOOL, MINING_OWNED, MINING_ROCK, MINING_STATUS,
       QUARRY_MASKS, QUARRY_REFILLS=QUARRY_MASKS+MINING_ROCKS, CARGO_STACKS=QUARRY_REFILLS+MINING_ROCKS };
enum { CUTTER_TRADED=1u<<(MINING_SHIP_COUNT+MINING_LASER_COUNT) };
typedef uint32_t Record[RECORD_WORDS];
static const uint32_t signature=0x42434b43; /* BCKC */
static const uint32_t sector_signature=0x42434b42;
static const uint32_t route_signature=0x42434b41;
static const uint32_t storage_signature=0x42434b39;
static const uint32_t pre_storage_signature=0x42434b38;
static const uint32_t vein_signature=0x42434b37;
static const uint32_t fit_signature=0x42434b36;
static const uint32_t cargo_signature=0x42434b35;
static const uint32_t mining_signature=0x42434b34;
static const uint32_t bounty_signature=0x42434b33;
static const uint32_t previous_signature=0x42434b32;
static const uint32_t legacy_signature=0x42434b31;

static void encode_fit(uint32_t *p,ShipFit fit) {
    p[0]=fit.owned;
    p[1]=0;
    for (unsigned i=0;i<SLOT_COUNT;i++) p[1]|=(uint32_t)fit.loadout[i]<<(4*i);
    p[2]=fit.guns_enabled;
    p[3]=(unsigned)fit.laser|(fit.owned_lasers<<8);
    p[4]=fit.cells;
    p[5]=fit.batteries;
    p[6]=fit.rounds;
    p[7]=(uint32_t)(10*clamp(fit.hull,0,100)+.5f);
    p[8]=(uint32_t)(10*clamp(fit.shield,0,items[fit.loadout[SHIELD]].power)+.5f);
}

static ShipFit decode_fit(const uint32_t *p) {
    ShipFit fit={.owned=p[0],.guns_enabled=p[2],.laser=p[3]&255,.owned_lasers=p[3]>>8,
                 .cells=(int)p[4],.batteries=(int)p[5],.rounds=(int)p[6],
                 .hull=p[7]*.1f,.shield=p[8]*.1f};
    for (unsigned i=0;i<SLOT_COUNT;i++) fit.loadout[i]=(ItemId)((p[1]>>(4*i))&15);
    return fit;
}

static bool loadout_valid(unsigned owned,unsigned armed,const ItemId loadout[SLOT_COUNT]) {
    if (owned>=(1u<<ITEM_COUNT) || !(owned&(1u<<PULSE)) || (owned&(1u<<EMPTY)) || armed>=(1u<<GUN_COUNT)) return false;
    for (Slot slot=SHIELD;slot<=DRIVE;slot++) {
        unsigned id=loadout[slot];
        if (id>=ITEM_COUNT || items[id].slot!=slot || !(owned&(1u<<id))) return false;
    }
    const Slot slots[]={WEAPON,STARBOARD,CENTER};
    unsigned counts[ITEM_COUNT]={0};
    for (unsigned mount=0;mount<GUN_COUNT;mount++) {
        unsigned id=loadout[slots[mount]];
        if (id==EMPTY) {
            if (armed&(1u<<mount)) return false;
            continue;
        }
        if (id>=ITEM_COUNT || items[id].slot!=WEAPON || !(owned&(1u<<id)) ||
            items[id].grade>hardpoint_class(mount) || ++counts[id]>(id==PULSE ? 2u : 1u))
            return false;
    }
    return true;
}

static bool stored_fit_valid(const uint32_t *p) {
    ShipFit fit=decode_fit(p);
    return !(p[1]>>(4*SLOT_COUNT)) && loadout_valid(fit.owned,fit.guns_enabled,fit.loadout) &&
        fit.laser<MINING_LASER_COUNT && fit.owned_lasers<(1u<<MINING_LASER_COUNT) &&
        (!fit.laser || (fit.owned_lasers&(1u<<fit.laser))) &&
        p[4]<=HOLD_LIMIT && p[5]<=BATTERY_LIMIT && p[6]<=ROUND_LIMIT &&
        p[7]<=1000 && p[8]<=10*items[fit.loadout[SHIELD]].power;
}

static void fields(const Game *g, uint32_t value[CHECKPOINT_FIELDS]) {
    bool fleet_progress=g->stage==FREE_FLIGHT || g->chapter_jobs==CHAPTER_CHECK_RIDE;
    const uint32_t snapshot[]={g->stage,g->credits,g->cells,g->salvage,g->owned,
                              g->loadout[0],g->loadout[1],g->loadout[2],
                              (g->sold ? 1u : 0u)|(g->invert_y ? 2u : 0u),
                              g->loadout[STARBOARD],g->loadout[CENTER],g->guns_enabled,g->batteries,g->rounds,
                              g->contract_id,g->contract_status,g->world_seconds,g->board_taken,
                              g->docked_at,g->mining.ship,g->mining.laser,
                              g->mining.owned_ships|(g->mining.owned_lasers<<MINING_SHIP_COUNT)|
                              (g->mining.cutter_traded ? CUTTER_TRADED : 0),
                              g->mining.rock,g->mining.status};
    memcpy(value,snapshot,sizeof(snapshot));
    for (unsigned rock=0;rock<MINING_ROCKS;rock++) {
        value[QUARRY_MASKS+rock]=g->mining.quarry[rock].veins;
        value[QUARRY_REFILLS+rock]=g->mining.quarry[rock].refill_at;
    }
    for (unsigned ship=0;ship<MINING_SHIP_COUNT;ship++)
        for (unsigned ore=0;ore<MINING_ROCKS;ore++)
            value[CARGO_STACKS+ship*MINING_ROCKS+ore]=g->mining.hold[ship].ore[ore];
    memset(value+BASE_CHECKPOINT_FIELDS,0,(CHECKPOINT_FIELDS-BASE_CHECKPOINT_FIELDS)*sizeof(*value));
    if (fleet_progress)
        for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++)
            if (mining_owns_ship(g,ship))
                encode_fit(value+BASE_CHECKPOINT_FIELDS+ship*SHIP_FIT_FIELDS,fleet_fit(g,ship));
    if (fleet_progress)
        for (unsigned rock=0;rock<MINING_ROCKS;rock++)
            for (unsigned vein=0;vein<MINING_VEINS;vein++)
                value[FIT_CHECKPOINT_FIELDS+rock*MINING_VEINS+vein]=
                    (uint32_t)(10000*clamp(g->mining.quarry[rock].progress[vein],0,1)+.5f);
    unsigned cargo_ships=fleet_progress ? MINING_SHIP_COUNT : 1;
    for (unsigned ship=0;ship<cargo_ships;ship++) {
        CargoStack slots[CARGO_SLOTS];
        cargo_layout(g,(MiningShip)ship,slots);
        for (unsigned slot=0;slot<CARGO_SLOTS;slot++)
            if (slots[slot].quantity)
                value[VEIN_CHECKPOINT_FIELDS+ship*CARGO_SLOTS+slot]=
                    ((slots[slot].item+1)<<5)|slots[slot].quantity;
    }
    memcpy(value+STORAGE_CHECKPOINT_FIELDS,g->station_storage,REFINED_FIRST*sizeof(*value));
    memcpy(value+STORAGE_CHECKPOINT_FIELDS+REFINED_FIRST,g->station_storage+STORAGE_REPAIR,3*sizeof(*value));
    memcpy(value+SECTOR_CHECKPOINT_FIELDS,g->station_storage+REFINED_FIRST,REFINED_COUNT*sizeof(*value));
    value[SECTOR_CHECKPOINT_FIELDS+REFINED_COUNT]=g->kiln_delivery;
    value[CHAPTER_CHECKPOINT_FIELDS]=g->chapter_jobs;
    if (fleet_progress) {
        uint32_t *route=value+ROUTE_CHECKPOINT_FIELDS;
        if (g->has_personal_pin) {
            route[0]=1;
            route[1]=(uint32_t)(1000000+g->personal_pin.x);
            route[2]=(uint32_t)(1000000+g->personal_pin.z);
        }
        route[3]=g->route.plotted ? (unsigned)g->route.destination+1 : 0;
    }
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
    bool previous=count==PREVIOUS_WORDS && words[0]==previous_signature;
    bool bounty=count==BOUNTY_WORDS && words[0]==bounty_signature;
    bool mining=count==MINING_WORDS && words[0]==mining_signature;
    bool cargo=count==CARGO_WORDS && words[0]==cargo_signature;
    bool veins=count==VEIN_WORDS && words[0]==vein_signature;
    bool previous_fit=count==FIT_WORDS && words[0]==fit_signature;
    bool pre_storage=count==PRE_STORAGE_WORDS && words[0]==pre_storage_signature;
    bool sector=count==PRE_CHAPTER_WORDS && words[0]==sector_signature;
    bool routed=count==SECTOR_WORDS && words[0]==route_signature;
    bool storage=count==STORAGE_WORDS && words[0]==storage_signature;
    if (!ok || (!legacy && !previous && !bounty && !mining && !cargo && !previous_fit && !veins && !pre_storage && !storage && !routed && !sector &&
                (count!=RECORD_WORDS || words[0]!=signature)) ||
        words[count-1]!=checksum(words,count)) return false;
    uint32_t *p=words+2;
    if (count<RECORD_WORDS)
        memset(words+count-1,0,(RECORD_WORDS-count+1)*sizeof(*words));
    unsigned chapter=p[CHAPTER_CHECKPOINT_FIELDS];
    bool fleet_progress=p[0]==FREE_FLIGHT || chapter==CHAPTER_CHECK_RIDE;
    if (chapter>CHAPTER_PLATES_DELIVERED ||
        (chapter && chapter!=CHAPTER_CHECK_RIDE && p[0]!=FREE_FLIGHT) ||
        (chapter==CHAPTER_CHECK_RIDE && p[0]!=OUTFIT && p[0]!=FILED))
        return false;
    const uint32_t *route=p+ROUTE_CHECKPOINT_FIELDS;
    if (route[0]>1 || route[1]>2000000 || route[2]>2000000 || route[3]>MAP_SITE_COUNT ||
        (!route[0] && (route[1] || route[2] || route[3]==MAP_PERSONAL+1)) ||
        (!fleet_progress && (route[0] || route[3]))) return false;
    for (unsigned i=FIT_CHECKPOINT_FIELDS;i<VEIN_CHECKPOINT_FIELDS;i++)
        if (p[i]>10000) return false;
    if (cargo) memset(p+BASE_CHECKPOINT_FIELDS,0,(CHECKPOINT_FIELDS-BASE_CHECKPOINT_FIELDS)*sizeof(*p));
    if (legacy) {
        if (p[4]>=(1u<<KITE) || p[5]>NEEDLE || !(p[4]&(1u<<p[5]))) return false;
        p[10]=p[5]==NEEDLE ? NEEDLE : EMPTY;
        p[5]=PULSE;
        p[9]=PULSE;
        p[11]=p[10]==NEEDLE ? 7 : 3;
        p[12]=1;
        p[13]=0;
    }
    if (legacy || previous) memset(p+14,0,4*sizeof(*p));
    if (legacy || previous || bounty) memset(p+DOCKED_AT,0,(CHECKPOINT_FIELDS-DOCKED_AT)*sizeof(*p));
    if (p[MINING_ROCK]>=MINING_ROCKS || p[MINING_STATUS]>CONTRACT_PAID) return false;
    if (mining) {
        unsigned old_mask=p[QUARRY_MASKS];
        if (old_mask>MINING_ALL_VEINS) return false;
        memset(p+QUARRY_MASKS,0,(CHECKPOINT_FIELDS-QUARRY_MASKS)*sizeof(*p));
        unsigned rock=p[MINING_ROCK];
        p[QUARRY_MASKS+rock]=old_mask;
        if (old_mask) p[QUARRY_REFILLS+rock]=p[16]+420;
        if (old_mask && p[MINING_STATUS]!=CONTRACT_PAID) {
            unsigned ship=p[MINING_SHIP];
            if (ship==COURIER_SHIP)
                ship=p[MINING_OWNED]&(1u<<PROSPECTOR_SHIP) ? PROSPECTOR_SHIP : DRIFTER_SHIP;
            if (ship>=MINING_SHIP_COUNT || !(p[MINING_OWNED]&(1u<<ship))) return false;
            for (unsigned vein=0;vein<MINING_VEINS;vein++)
                p[CARGO_STACKS+ship*MINING_ROCKS+rock]+=ORE_PER_VEIN*((old_mask>>vein)&1u);
        }
    }
    bool free_flight=p[0]==FREE_FLIGHT;
    if (!fleet_progress)
        for (unsigned i=DOCKED_AT;i<VEIN_CHECKPOINT_FIELDS;i++) if (p[i]) return false;
    if (p[DOCKED_AT]>=MAP_SITE_COUNT || system_sites[p[DOCKED_AT]].kind!=SITE_DOCK) return false;
    unsigned delivery=p[SECTOR_CHECKPOINT_FIELDS+REFINED_COUNT];
    if (delivery!=CONTRACT_NONE && (!free_flight || (delivery!=CONTRACT_ACTIVE && delivery!=CONTRACT_PAID)))
        return false;
    if (p[MINING_SHIP]>=MINING_SHIP_COUNT || p[MINING_TOOL]>=MINING_LASER_COUNT ||
        p[MINING_OWNED]>=(CUTTER_TRADED<<1) ||
        (!p[MINING_SHIP] && (p[MINING_OWNED]&CUTTER_TRADED)) ||
        (p[MINING_SHIP] && !(p[MINING_OWNED]&(1u<<p[MINING_SHIP]))) ||
        (p[MINING_TOOL] && !(p[MINING_OWNED]&(1u<<(MINING_SHIP_COUNT+p[MINING_TOOL]))))) return false;
    unsigned job_mask=p[QUARRY_MASKS+p[MINING_ROCK]];
    if ((p[MINING_STATUS]==CONTRACT_REPORT && job_mask!=MINING_ALL_VEINS) ||
        (p[MINING_STATUS]==CONTRACT_ACTIVE && job_mask==MINING_ALL_VEINS)) return false;
    for (unsigned rock=0;rock<MINING_ROCKS;rock++)
        if (p[QUARRY_MASKS+rock]>MINING_ALL_VEINS ||
            (p[QUARRY_REFILLS+rock] && !p[QUARRY_MASKS+rock])) return false;
    for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++) {
        uint64_t total=0,weight=0;
        for (unsigned ore=0;ore<MINING_ROCKS;ore++) {
            unsigned units=p[CARGO_STACKS+ship*MINING_ROCKS+ore];
            total+=units;
            weight+=(uint64_t)units*quarry_rocks[ore].unit_kg;
        }
        // Keep older valid holds, including cargo above the new weight limit.
        unsigned legacy_units=cargo_capacity_kg(ship)/quarry_rocks[0].unit_kg;
        if (total>legacy_units && weight>cargo_capacity_kg(ship)) return false;
        bool owned=ship==COURIER_SHIP ? !(p[MINING_OWNED]&CUTTER_TRADED) : (p[MINING_OWNED]&(1u<<ship))!=0;
        if (total && !owned) return false;
        if (words[0]==signature || sector || routed || storage || pre_storage) {
            unsigned amounts[MINING_ROCKS]={0},equipment[ITEM_COUNT]={0},refined_kg=0;
            for (unsigned slot=0;slot<CARGO_SLOTS;slot++) {
                unsigned packed=p[VEIN_CHECKPOINT_FIELDS+ship*CARGO_SLOTS+slot];
                if (!packed) continue;
                unsigned type=packed>>5,qty=packed&31;
                if (!type || type>((words[0]==signature || sector) ? CARGO_ITEMS : REFINED_FIRST) || !qty || qty>CARGO_STACK_LIMIT) return false;
                if (type<=MINING_ROCKS) amounts[type-1]+=qty;
                else if (type<=REFINED_FIRST) equipment[type-MINING_ROCKS-1]+=qty;
                else refined_kg+=qty*cargo_material(type-1)->unit_kg;
            }
            if (refined_kg && (!owned || refined_kg+weight>cargo_capacity_kg(ship))) return false;
            if (memcmp(amounts,p+CARGO_STACKS+ship*MINING_ROCKS,sizeof(amounts))) return false;
            ShipFit fit={0};
            if (owned && fleet_progress)
                fit=decode_fit(p+BASE_CHECKPOINT_FIELDS+ship*SHIP_FIT_FIELDS);
            else if (!free_flight && ship==COURIER_SHIP)
                fit=(ShipFit){.owned=p[4],.loadout={p[5],p[6],p[7],p[9],p[10]}};
            for (ItemId item=PULSE;item<ITEM_COUNT;item++)
                if (equipment[item]>cargo_equipment_count(&fit,item)) return false;
        }
    }
    if ((!free_flight && p[0]!=LAUNCH && p[0]!=OUTFIT && p[0]!=FILED &&
         p[0]!=TUG && p[0]!=COLLECT && p[0]!=POWERUP) || p[1]>INT_MAX ||
        (!fleet_progress && (p[1]>500 || p[14] || p[15] || p[16] || p[17])) ||
        p[15]>CONTRACT_PAID || (p[14]==0)!=(p[15]==CONTRACT_NONE) ||
        (p[14]==CHAPTER_BOUNTY_ID ? chapter==CHAPTER_JOBS_NONE :
         p[14]>(p[16]/BOARD_REFRESH_SECONDS+1)*BOARD_OFFER_COUNT) ||
        p[17]>=(1u<<BOARD_OFFER_COUNT) ||
        p[2]>HOLD_LIMIT || p[3]>1 || p[2]+p[3]>HOLD_LIMIT ||
        p[4]>=(1u<<ITEM_COUNT) || p[8]>3 ||
        p[11]>=(1u<<GUN_COUNT) || p[12]>BATTERY_LIMIT || p[13]>ROUND_LIMIT ||
        !(p[4]&(1u<<PULSE))) return false;
    if (((p[0]==LAUNCH || p[0]==TUG || p[0]==COLLECT || p[0]==POWERUP) && (p[2]>=HOLD_LIMIT || p[3] || (p[8]&1))) ||
        (p[0]==COLLECT && p[2]) ||
        (p[0]==POWERUP && p[2]==0) ||
        (p[0]==OUTFIT && p[3]+(p[8]&1)!=1) ||
        ((p[0]==FILED || free_flight) && (p[3] || (!(p[8]&1) && !chapter)))) return false;
    const ItemId loadout[]={p[5],p[6],p[7],p[9],p[10]};
    if (!loadout_valid(p[4],p[11],loadout)) return false;
    if ((words[0]==signature || sector || routed || storage || pre_storage || veins || previous_fit) && fleet_progress)
        for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++) {
            const uint32_t *fit=p+BASE_CHECKPOINT_FIELDS+ship*SHIP_FIT_FIELDS;
            bool owned=ship==COURIER_SHIP ? !(p[MINING_OWNED]&CUTTER_TRADED) : (p[MINING_OWNED]&(1u<<ship))!=0;
            if (owned) {
                if (!stored_fit_valid(fit)) return false;
            } else {
                for (unsigned i=0;i<SHIP_FIT_FIELDS;i++) if (fit[i]) return false;
            }
        }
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
            info=(SaveInfo){.status=SAVE_VALID,.stage=(Stage)words[2],
                .chapter_jobs=(ChapterJobs)words[2+CHAPTER_CHECKPOINT_FIELDS],.credits=(int)words[3],
                .modified=(int64_t)file.st_mtime,.invert_y=(words[10]&2)!=0,.docked_at=(MapSite)words[2+DOCKED_AT]};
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

static void migrate_laser_fit(ShipFit *fit) {
    for (MiningLaser laser=BEAM_LASER;laser<MINING_LASER_COUNT;laser++)
        if (fit->owned_lasers&(1u<<laser)) fit->owned|=1u<<mining_weapon(laser);
    if (fit->laser!=NO_MINING_LASER) {
        fit->loadout[CENTER]=mining_weapon(fit->laser);
        fit->owned|=1u<<fit->loadout[CENTER];
        fit->guns_enabled|=1u<<(GUN_COUNT-1);
    }
}

bool checkpoint_load_slot(Checkpoint *state,Game *g,const char *directory,unsigned slot) {
    *state=(Checkpoint){.slot=slot};
    Record best;
    if (best_record(directory,slot,best,&state->copy).status!=SAVE_VALID) {
        fields(g,state->saved);
        return false;
    }
    state->generation=best[1];
    const uint32_t *p=best+2;
    memcpy(state->saved,p,sizeof(state->saved));
    g->stage=(Stage)p[0];
    g->chapter_jobs=(ChapterJobs)p[CHAPTER_CHECKPOINT_FIELDS];
    g->screen=g->stage==FILED ? DEBRIEF : BERTH;
    g->station_service=g->stage==OUTFIT || g->stage==COLLECT ? STATION_EXCHANGE : STATION_OPS;
    g->credits=(int)p[1]; g->cells=(int)p[2]; g->salvage=(int)p[3]; g->owned=p[4];
    for (int i=0;i<3;i++) g->loadout[i]=(ItemId)p[i+5];
    g->loadout[STARBOARD]=(ItemId)p[9];
    g->loadout[CENTER]=(ItemId)p[10];
    g->guns_enabled=p[11];
    g->batteries=(int)p[12];
    g->rounds=(int)p[13];
    g->contract_id=p[14];
    g->contract_status=(ContractStatus)p[15];
    g->world_seconds=p[16];
    g->board_taken=p[17];
    g->hull=100;
    g->shield=items[g->loadout[SHIELD]].power;
    g->sold=p[8]&1;
    g->invert_y=p[8]&2;
    g->equipped=has_upgrade(g);
    if (g->stage==TUG) game_begin_tug(g);
    if (g->stage==FREE_FLIGHT || g->chapter_jobs==CHAPTER_CHECK_RIDE) {
        g->docked_at=g->dock_target=(MapSite)p[DOCKED_AT];
        g->position=docked_position(g);
        g->mining=(MiningState){.ship=(MiningShip)p[MINING_SHIP],.laser=(MiningLaser)p[MINING_TOOL],
            .owned_ships=p[MINING_OWNED]&((1u<<MINING_SHIP_COUNT)-1),
            .owned_lasers=(p[MINING_OWNED]&~CUTTER_TRADED)>>MINING_SHIP_COUNT,.rock=p[MINING_ROCK],
            .cutter_traded=(p[MINING_OWNED]&CUTTER_TRADED)!=0,
            .status=(ContractStatus)p[MINING_STATUS]};
        for (unsigned rock=0;rock<MINING_ROCKS;rock++) {
            g->mining.quarry[rock]=(QuarryState){.veins=p[QUARRY_MASKS+rock],
                .refill_at=p[QUARRY_REFILLS+rock],.blast=MINING_BLAST_SECONDS};
            for (unsigned vein=0;vein<MINING_VEINS;vein++)
                g->mining.quarry[rock].progress[vein]=p[FIT_CHECKPOINT_FIELDS+rock*MINING_VEINS+vein]/10000.f;
        }
        for (unsigned ship=0;ship<MINING_SHIP_COUNT;ship++)
            for (unsigned ore=0;ore<MINING_ROCKS;ore++)
                g->mining.hold[ship].ore[ore]=p[CARGO_STACKS+ship*MINING_ROCKS+ore];
        memset(g->stored_fits,0,sizeof(g->stored_fits));
        for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++) if (mining_owns_ship(g,ship)) {
            ShipFit fit=best[0]==signature || best[0]==sector_signature || best[0]==route_signature || best[0]==storage_signature || best[0]==pre_storage_signature ||
                        best[0]==vein_signature || best[0]==fit_signature ?
                        decode_fit(p+BASE_CHECKPOINT_FIELDS+ship*SHIP_FIT_FIELDS) :
                        fleet_fit(g,g->mining.ship);
            if (best[0]!=signature && best[0]!=sector_signature && best[0]!=route_signature && best[0]!=storage_signature && best[0]!=pre_storage_signature &&
                best[0]!=vein_signature) migrate_laser_fit(&fit);
            g->stored_fits[ship]=fit;
        }
        fleet_apply_fit(g,&g->stored_fits[g->mining.ship]);
        if (g->stage==FREE_FLIGHT) g->station_page=g->station_service=STATION_OPS;
        const uint32_t *route=p+ROUTE_CHECKPOINT_FIELDS;
        if (best[0]==signature || best[0]==sector_signature || best[0]==route_signature) {
            g->has_personal_pin=route[0]!=0;
            if (g->has_personal_pin)
                g->personal_pin=vec((float)route[1]-1000000,PERSONAL_PIN_HEIGHT,(float)route[2]-1000000);
            g->route=(TravelRoute){0};
            if (route[3] && plot_travel_route(g,(MapSite)(route[3]-1)))
                g->map_cursor=g->route.destination;
        } else {
            if (g->contract_status==CONTRACT_ACTIVE) plot_travel_route(g,MAP_BOUNTY);
            if (g->mining.status==CONTRACT_ACTIVE) plot_travel_route(g,MAP_QUARRY);
        }
    }
    for (unsigned ship=0;ship<MINING_SHIP_COUNT;ship++)
        for (unsigned slot=0;slot<CARGO_SLOTS;slot++) {
            unsigned packed=p[VEIN_CHECKPOINT_FIELDS+ship*CARGO_SLOTS+slot];
            if (packed) {
                unsigned item=(packed>>5)-1, quantity=packed&31;
                g->mining.hold[ship].slots[slot]=(CargoStack){item,quantity};
                if (item>=REFINED_FIRST) g->mining.hold[ship].refined[item-REFINED_FIRST]+=quantity;
            }
        }
    memcpy(g->station_storage,p+STORAGE_CHECKPOINT_FIELDS,REFINED_FIRST*sizeof(*p));
    memcpy(g->station_storage+STORAGE_REPAIR,p+STORAGE_CHECKPOINT_FIELDS+REFINED_FIRST,3*sizeof(*p));
    memcpy(g->station_storage+REFINED_FIRST,p+SECTOR_CHECKPOINT_FIELDS,REFINED_COUNT*sizeof(*p));
    g->kiln_delivery=p[SECTOR_CHECKPOINT_FIELDS+REFINED_COUNT];
    if (best[0]!=signature) fields(g,state->saved);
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

bool checkpoint_can_save(const Game *g) {
    return g->screen==BERTH && g->cinematic.id==SCENE_NONE && g->handoff==SCENE_NONE;
}

bool checkpoint_save_slot(Checkpoint *state,const Game *g,const char *directory,unsigned slot) {
    if (!checkpoint_can_save(g) || slot>=SAVE_SLOTS) return false;
    Checkpoint target={.slot=slot};
    Record previous;
    if (best_record(directory,slot,previous,&target.copy).status==SAVE_VALID)
        target.generation=previous[1];
    Record words={signature,target.generation+1};
    fields(g,words+2);
    if (!save_record(&target,words,directory)) return false;
    *state=target;
    return true;
}

bool checkpoint_update(Checkpoint *state,const Game *g,const char *directory) {
    bool flight=g->stage==FREE_FLIGHT && g->screen!=BERTH;
    bool proof=flight && g->contract_status==CONTRACT_REPORT && state->saved[15]!=CONTRACT_REPORT;
    if (!flight && g->screen!=BERTH && g->screen!=DEBRIEF) return true;
    Record words={signature,state->generation+1};
    uint32_t current[CHECKPOINT_FIELDS];
    if (flight && !proof) {
        fields(g,current);
        memcpy(words+2,state->saved,sizeof(state->saved));
        words[18]=g->world_seconds;
        words[19]=g->board_taken;
        memcpy(words+2+MINING_STATUS,current+MINING_STATUS,(BASE_CHECKPOINT_FIELDS-MINING_STATUS)*sizeof(*current));
        memcpy(words+2+VEIN_CHECKPOINT_FIELDS,current+VEIN_CHECKPOINT_FIELDS,
               (CHECKPOINT_FIELDS-VEIN_CHECKPOINT_FIELDS)*sizeof(*current));
    } else fields(g,words+2);
    if (words[18]-state->saved[16]<300 && words[18]/BOARD_REFRESH_SECONDS==
        state->saved[16]/BOARD_REFRESH_SECONDS) {
        uint32_t time=words[18];
        words[18]=state->saved[16];
        if (!memcmp(state->saved,words+2,sizeof(state->saved))) return true;
        words[18]=time;
    }
    if (!memcmp(state->saved,words+2,sizeof(state->saved))) return true;
    if (flight && !proof)
        memcpy(words+2+FIT_CHECKPOINT_FIELDS,current+FIT_CHECKPOINT_FIELDS,
               (CHECKPOINT_FIELDS-FIT_CHECKPOINT_FIELDS)*sizeof(*current));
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
