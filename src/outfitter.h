#ifndef BRINK_OUTFITTER_H
#define BRINK_OUTFITTER_H

#include "game.h"

typedef enum {
    BENCH_FITTED, BENCH_SPARE, BENCH_CATEGORY, BENCH_FIT, BENCH_STOW, BENCH_ARM,
    BENCH_UPGRADE, BENCH_RESTORE, BENCH_STORES, BENCH_STOCK, BENCH_STORE_STOCK,
    BENCH_REPAIR, BENCH_SEAL, BENCH_CARGO
} BenchControlKind;
typedef enum { BENCH_WEAPONS, BENCH_SYSTEMS, BENCH_SUPPLIES } BenchCategory;

typedef struct {
    BenchControlKind kind;
    unsigned id;
    int x,y,w,h;
    const char *label;
} BenchControl;

enum { BENCH_MAX_CONTROLS=24 };

typedef struct {
    float x,y;
    BenchCategory category;
    bool mission_store;
    BenchControlKind selection;
    unsigned id,quantity,mount;
    const char *notice;
} OutfitBench;

OutfitBench outfitter_bench_begin(void);
OutfitBench outfitter_dealer_begin(const Game *g);
OutfitBench outfitter_mission_store(const Game *g);
unsigned outfitter_dealer_stock(const Game *g,BenchCategory category,ItemId stock[2]);
unsigned outfitter_dealer_limit(const OutfitBench *bench,const Game *g);
int outfitter_dealer_price(const OutfitBench *bench,const Game *g);
bool outfitter_dealer_buying(const OutfitBench *bench);
bool outfitter_dealer_supply(const OutfitBench *bench);
bool outfitter_issued_cell(const OutfitBench *bench,const Game *g);
void outfitter_dealer_select(OutfitBench *bench,BenchControlKind kind,unsigned id);
void outfitter_dealer_commit(OutfitBench *bench,Game *g);
unsigned outfitter_bench_controls(const OutfitBench *bench,const Game *g,BenchControl controls[BENCH_MAX_CONTROLS]);
int outfitter_bench_hover(const OutfitBench *bench,const BenchControl *controls,unsigned count);
ItemId outfitter_bench_part(const OutfitBench *bench,const Game *g);
const char *outfitter_dealer_blocker(const OutfitBench *bench,const Game *g);
unsigned outfitter_supply_count(const Game *g,unsigned id);
unsigned outfitter_supply_limit(const Game *g,unsigned id,bool buy);
bool outfitter_bench_input(OutfitBench *bench,Game *g,Input in);

#endif
