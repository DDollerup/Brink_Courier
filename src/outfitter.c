#include "outfitter.h"
#include "mining.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>

static const ItemId weapons[]={NEEDLE,KITE}, lasers[]={SURVEY_WEAPON,DEEP_CUT_WEAPON};
static const char *const bench_slots[]={"Port","Starboard","Center","Shield","Drive"};
enum { BENCH_SHIELD=GUN_COUNT, BENCH_DRIVE, BENCH_SLOT_COUNT };

OutfitBench outfitter_bench_begin(void) {
    return (OutfitBench){.x=101,.y=151,.selection=BENCH_FITTED,.quantity=1};
}

static ItemId dealer_first(const Game *g) {
    return g->docked_at==MAP_MINING_STATION ? lasers[0] : weapons[0];
}

unsigned outfitter_dealer_stock(const Game *g,BenchCategory category,ItemId stock[2]) {
    if (category==BENCH_SUPPLIES) return 0;
    if (category==BENCH_SYSTEMS) {
        stock[0]=FIELD_SHIELD;
        stock[1]=COURIER_DRIVE;
        return g->mining.ship!=COURIER_SHIP || g->docked_at==MAP_MINING_STATION ? 1 : 2;
    }
    const ItemId *parts=g->docked_at==MAP_MINING_STATION ? lasers : weapons;
    stock[0]=parts[0];
    stock[1]=parts[1];
    return 2;
}

OutfitBench outfitter_dealer_begin(const Game *g) {
    return (OutfitBench){.x=720,.y=149,.selection=BENCH_STOCK,.id=dealer_first(g),.quantity=1};
}

OutfitBench outfitter_mission_store(const Game *g) {
    OutfitBench bench=outfitter_dealer_begin(g);
    bench.mission_store=true;
    bench.category=BENCH_SUPPLIES;
    bench.selection=g->stage==COLLECT || !g->salvage ? BENCH_STORE_STOCK : BENCH_SEAL;
    bench.id=SALE_CELL;
    return bench;
}

static ItemId bench_slot_part(const Game *g,unsigned slot) {
    if (slot<GUN_COUNT) return mounted_gun(g,(int)slot);
    return g->loadout[slot==BENCH_SHIELD ? SHIELD : DRIVE];
}

ItemId outfitter_bench_part(const OutfitBench *bench,const Game *g) {
    if (bench->category==BENCH_SUPPLIES) return EMPTY;
    return bench->selection==BENCH_FITTED ? bench_slot_part(g,bench->id) : (ItemId)bench->id;
}

static ItemId bench_upgrade_for(unsigned slot) {
    return slot==BENCH_SHIELD ? FIELD_SHIELD : COURIER_DRIVE;
}

unsigned outfitter_supply_count(const Game *g,unsigned id) {
    return id==SALE_CELL ? (unsigned)g->cells :
           id==SALE_BATTERY ? (unsigned)g->batteries : (unsigned)g->rounds;
}

static ShopQuote supply_quote(unsigned id) {
    static const ShopAction actions[]={SHOP_CELL,SHOP_BATTERY,SHOP_ROUND};
    return (ShopQuote){actions[id-SALE_CELL],EMPTY,dealer_label(id),-dealer_price(id)};
}

unsigned outfitter_supply_limit(const Game *g,unsigned id,bool buy) {
    unsigned count=outfitter_supply_count(g,id);
    if (!buy) {
        if (id==SALE_CELL && (g->stage==COLLECT || g->stage==POWERUP)) return 0;
        return count;
    }
    if ((g->stage==COLLECT && id==SALE_CELL) || shop_blocker(g,supply_quote(id))) return 0;
    unsigned reserved=g->stage==LAUNCH || g->stage==POWERUP ? 1u : (unsigned)g->salvage;
    unsigned capacity=id==SALE_CELL ? HOLD_LIMIT-reserved : id==SALE_BATTERY ? BATTERY_LIMIT : ROUND_LIMIT;
    unsigned room=capacity-count;
    unsigned affordable=(unsigned)(g->credits/dealer_price(id));
    return room<affordable ? room : affordable;
}

bool outfitter_dealer_buying(const OutfitBench *bench) {
    return bench->selection==BENCH_STOCK || bench->selection==BENCH_STORE_STOCK;
}

bool outfitter_dealer_supply(const OutfitBench *bench) {
    return bench->selection==BENCH_STORES || bench->selection==BENCH_STORE_STOCK;
}

bool outfitter_issued_cell(const OutfitBench *bench,const Game *g) {
    return bench->mission_store && g->stage==COLLECT && bench->selection==BENCH_STORE_STOCK && bench->id==SALE_CELL;
}

unsigned outfitter_dealer_limit(const OutfitBench *bench,const Game *g) {
    if (outfitter_issued_cell(bench,g)) return 1;
    if (bench->selection==BENCH_CARGO || (bench->mission_store && bench->selection==BENCH_SPARE)) return 0;
    if (bench->selection==BENCH_REPAIR) return g->hull<cutter_spec.hull;
    if (bench->selection==BENCH_SEAL) return g->salvage ? 1 : 0;
    if (outfitter_dealer_supply(bench))
        return outfitter_supply_limit(g,bench->id,outfitter_dealer_buying(bench));
    ItemId part=(ItemId)bench->id;
    if (outfitter_dealer_buying(bench))
        return !(g->owned&(1u<<part)) && g->credits>=items[part].price;
    const Item *spec=&items[part];
    if (part==PULSE || spec->price<=0) return 0;
    return spec->slot==WEAPON ? spare_guns(g,part)>0 :
           (g->owned&(1u<<part)) && g->loadout[spec->slot]!=part;
}

int outfitter_dealer_price(const OutfitBench *bench,const Game *g) {
    if (outfitter_issued_cell(bench,g) || bench->selection==BENCH_REPAIR || bench->selection==BENCH_CARGO) return 0;
    if (bench->selection==BENCH_SEAL) return 110;
    if (outfitter_dealer_supply(bench)) return dealer_price(bench->id);
    return outfitter_dealer_buying(bench) ? items[bench->id].price : items[bench->id].price/2;
}

void outfitter_dealer_select(OutfitBench *bench,BenchControlKind kind,unsigned id) {
    bench->selection=kind;
    bench->id=id;
    bench->quantity=1;
    bench->notice=NULL;
}

void outfitter_dealer_commit(OutfitBench *bench,Game *g) {
    unsigned limit=outfitter_dealer_limit(bench,g);
    if (!limit || !bench->quantity || bench->quantity>limit) return;
    bool buy=outfitter_dealer_buying(bench);
    if (outfitter_issued_cell(bench,g)) {
        shop_execute(g,(ShopQuote){SHOP_COLLECT,EMPTY,"Assigned repair cell",0});
        bench->notice="Repair cell aboard.";
    } else if (bench->selection==BENCH_REPAIR) {
        g->hull=cutter_spec.hull;
        bench->notice="Hull repaired.";
    } else if (bench->selection==BENCH_SEAL) {
        shop_execute(g,(ShopQuote){SHOP_SELL_SEAL,EMPTY,"Cargo seal",110});
        bench->notice="Cargo seal sold.";
    } else if (outfitter_dealer_supply(bench)) {
        if (buy) {
            for (unsigned i=0;i<bench->quantity;i++) shop_execute(g,supply_quote(bench->id));
        } else {
            int *stock=bench->id==SALE_CELL ? &g->cells : bench->id==SALE_BATTERY ? &g->batteries : &g->rounds;
            int total=(int)bench->quantity*outfitter_dealer_price(bench,g);
            *stock-=(int)bench->quantity;
            g->credits=g->credits>INT_MAX-total ? INT_MAX : g->credits+total;
        }
        bench->notice=buy ? "Supplies bought." : "Supplies sold.";
    } else if (buy) {
        shop_execute(g,(ShopQuote){SHOP_PURCHASE,(ItemId)bench->id,NULL,-outfitter_dealer_price(bench,g)});
        bench->notice="Purchased. Fit at the Outfitter.";
    } else {
        shop_execute(g,(ShopQuote){SHOP_SELL,(ItemId)bench->id,NULL,outfitter_dealer_price(bench,g)});
        bench->notice="Spare equipment sold.";
    }
    bench->quantity=1;
}

const char *outfitter_dealer_blocker(const OutfitBench *bench,const Game *g) {
    if (bench->selection==BENCH_CARGO) return "Sell ore at the Commodity Trader.";
    if (bench->selection==BENCH_SEAL) return g->salvage ? NULL : "No cargo seal aboard.";
    if (bench->mission_store && bench->selection==BENCH_SPARE) return "Sell equipment at Arms & Supply.";
    if (outfitter_dealer_supply(bench)) {
        if (outfitter_issued_cell(bench,g)) return NULL;
        if (bench->selection==BENCH_STORE_STOCK) {
            if (g->stage==COLLECT && bench->id==SALE_CELL) return "Collect the cell in Cargo & Supplies.";
            return shop_blocker(g,supply_quote(bench->id));
        }
        if (!outfitter_dealer_limit(bench,g))
            return bench->id==SALE_CELL && outfitter_supply_count(g,bench->id) ?
                   "Reserved for the Cutter startup." : "None aboard.";
        return NULL;
    }
    if (bench->selection==BENCH_REPAIR) return g->hull<cutter_spec.hull ? NULL : "Hull is already repaired.";
    ItemId item=(ItemId)bench->id;
    if (item==PULSE) return "Standard equipment stays aboard.";
    if (bench->selection==BENCH_STOCK) {
        if (g->owned&(1u<<item)) return "Already owned. Fit at the Outfitter.";
        if (g->credits<items[item].price) return "Insufficient credits.";
    }
    if (!outfitter_dealer_buying(bench) && !outfitter_dealer_limit(bench,g))
        return "None in hold.";
    return NULL;
}

static unsigned bench_actions(const OutfitBench *bench,const Game *g,BenchControl *control) {
    ItemId item=outfitter_bench_part(bench,g);
    unsigned count=0;
    if (bench->category==BENCH_SUPPLIES) return 0;
    if (bench->selection==BENCH_SPARE) {
        bool systems=bench->category==BENCH_SYSTEMS;
        if (!systems && (item==EMPTY || items[item].grade>hardpoint_class(bench->mount))) return 0;
        BenchControlKind fit=systems ? (item==bench_upgrade_for(bench->mount) ? BENCH_UPGRADE : BENCH_RESTORE) : BENCH_FIT;
        control[count++]=(BenchControl){fit,systems ? (unsigned)item : bench->mount,
                                       339,371,283,36,systems ? "Fit system" : "Fit weapon"};
    } else if (bench->category==BENCH_WEAPONS && item!=EMPTY) {
        control[count++]=(BenchControl){BENCH_STOW,bench->mount,339,330,283,36,"Stow weapon"};
        control[count++]=(BenchControl){BENCH_ARM,bench->mount,339,371,283,36,
            g->guns_enabled&(1u<<bench->mount) ? "Disarm weapon" : "Arm weapon"};
    }
    return count;
}

unsigned outfitter_bench_controls(const OutfitBench *bench,const Game *g,BenchControl controls[BENCH_MAX_CONTROLS]) {
    unsigned count=0;
    static const char *const categories[]={"Weapons","Systems","Supplies"};
    for (unsigned i=0;i<sizeof(categories)/sizeof(*categories);i++)
        controls[count++]=(BenchControl){BENCH_CATEGORY,i,18+139*(int)i,55,132,34,categories[i]};
    if (bench->category==BENCH_SUPPLIES) {
        for (unsigned id=SALE_CELL;id<=SALE_ROUND;id++) {
            int y=134+59*(int)(id-SALE_CELL);
            controls[count++]=(BenchControl){BENCH_STORES,id,30,y,270,51,dealer_label(id)};
        }
        return count;
    }
    bool systems=bench->category==BENCH_SYSTEMS;
    unsigned first=systems ? BENCH_SHIELD : 0;
    unsigned last=systems ? BENCH_SLOT_COUNT : GUN_COUNT;
    for (unsigned i=first;i<last;i++)
        controls[count++]=(BenchControl){BENCH_FITTED,i,30,134+51*(int)(i-first),270,43,bench_slots[i]};
    if (systems && g->mining.ship!=COURIER_SHIP && bench->mount==BENCH_DRIVE)
        return count;
    int y=134;
    if (systems) {
        ItemId upgrade=bench_upgrade_for(bench->mount);
        ItemId stock=bench->mount==BENCH_SHIELD ? STOCK_SHIELD : STOCK_DRIVE;
        ItemId other=bench_slot_part(g,bench->mount)==upgrade ? stock : upgrade;
        if (g->owned&(1u<<other))
            controls[count++]=(BenchControl){BENCH_SPARE,other,662,y,267,43,items[other].name};
    } else {
        const ItemId spares[]={PULSE,NEEDLE,KITE,SURVEY_WEAPON,DEEP_CUT_WEAPON};
        for (unsigned i=0;i<sizeof(spares)/sizeof(*spares);i++) {
            ItemId item=spares[i];
            if (spare_guns(g,item)<=0) continue;
            controls[count++]=(BenchControl){BENCH_SPARE,item,662,y,267,43,items[item].name};
            y+=49;
        }
    }
    return count+bench_actions(bench,g,controls+count);
}

int outfitter_bench_hover(const OutfitBench *bench,const BenchControl *controls,unsigned count) {
    for (unsigned i=0;i<count;i++) {
        const BenchControl *c=&controls[i];
        if (bench->x>=c->x && bench->x<c->x+c->w && bench->y>=c->y && bench->y<c->y+c->h)
            return (int)i;
    }
    return -1;
}

static void bench_focus(OutfitBench *bench,const BenchControl *control) {
    bench->x=(float)control->x+control->w*.5f;
    bench->y=(float)control->y+control->h*.5f;
}

static void bench_jump(OutfitBench *bench,const BenchControl *controls,unsigned count,int dx,int dy) {
    int hovered=outfitter_bench_hover(bench,controls,count);
    float x=bench->x,y=bench->y;
    if (hovered>=0) {
        const BenchControl *current=&controls[hovered];
        x=current->x+current->w*.5f;
        y=current->y+current->h*.5f;
    }
    float best=1e6f;
    int selected=-1;
    for (unsigned i=0;i<count;i++) {
        float tx=controls[i].x+controls[i].w*.5f-x;
        float ty=controls[i].y+controls[i].h*.5f-y;
        float forward=tx*dx+ty*dy;
        if ((int)i==hovered || forward<=8) continue;
        float across=fabsf(tx*dy-ty*dx);
        float distance=forward+3*across+(across>forward ? 1000 : 0);
        if (distance<best) {
            best=distance;
            selected=(int)i;
        }
    }
    if (selected>=0) bench_focus(bench,&controls[selected]);
}

static void bench_focus_selection(OutfitBench *bench,const Game *g) {
    BenchControl controls[BENCH_MAX_CONTROLS];
    unsigned count=outfitter_bench_controls(bench,g,controls);
    for (unsigned i=0;i<count;i++) if (controls[i].kind==bench->selection && controls[i].id==bench->id) {
        bench_focus(bench,&controls[i]);
        return;
    }
}

static void bench_fit(OutfitBench *bench,Game *g,ItemId item,unsigned mount) {
    g->gun_focus=(int)mount;
    shop_execute(g,(ShopQuote){SHOP_FIT,item,NULL,0});
    bench->selection=BENCH_FITTED;
    bench->id=mount;
    bench->notice="Weapon fitted.";
    bench_focus_selection(bench,g);
}

static void bench_confirm(OutfitBench *bench,Game *g,BenchControl control) {
    bench->notice=NULL;
    ItemId item=outfitter_bench_part(bench,g);
    switch (control.kind) {
        case BENCH_CATEGORY:
            bench->category=(BenchCategory)control.id;
            bench->mount=bench->category==BENCH_SYSTEMS ? BENCH_SHIELD : 0;
            bench->selection=bench->category==BENCH_SUPPLIES ? BENCH_STORES : BENCH_FITTED;
            bench->id=bench->category==BENCH_SUPPLIES ? SALE_CELL : bench->mount;
            break;
        case BENCH_FITTED:
            if (bench->category==BENCH_WEAPONS && bench->selection==BENCH_SPARE && bench->mount!=control.id) {
                bench->mount=control.id;
                break;
            }
            bench->mount=control.id;
            bench->selection=control.kind;
            bench->id=control.id;
            break;
        case BENCH_SPARE:
        case BENCH_STORES:
            bench->selection=control.kind;
            bench->id=control.id;
            break;
        case BENCH_CARGO:
        case BENCH_SEAL:
        case BENCH_REPAIR:
        case BENCH_STOCK:
        case BENCH_STORE_STOCK:
            break;
        case BENCH_FIT:
            bench_fit(bench,g,item,control.id);
            break;
        case BENCH_STOW:
        case BENCH_ARM:
            g->gun_focus=(int)control.id;
            if (control.kind==BENCH_STOW) {
                shop_execute(g,(ShopQuote){SHOP_STOW,mounted_gun(g,g->gun_focus),NULL,0});
                bench->notice="Weapon stowed in hold.";
            } else {
                g->guns_enabled^=1u<<control.id;
                bench->notice=g->guns_enabled&(1u<<control.id) ? "Weapon armed." : "Weapon disarmed.";
            }
            bench->selection=BENCH_FITTED;
            bench->id=control.id;
            break;
        case BENCH_UPGRADE:
        case BENCH_RESTORE:
            item=(ItemId)control.id;
            shop_execute(g,(ShopQuote){control.kind==BENCH_RESTORE ? SHOP_STOCK : SHOP_OUTFIT,item,NULL,
                (g->owned&(1u<<item)) ? 0 : -items[item].price});
            bench->selection=BENCH_FITTED;
            bench->id=items[item].slot==SHIELD ? BENCH_SHIELD : BENCH_DRIVE;
            bench->notice=control.kind==BENCH_RESTORE ? "Stock part fitted." : "Upgrade fitted.";
            break;
    }
}

bool outfitter_bench_input(OutfitBench *bench,Game *g,Input in) {
    if (g->screen!=BERTH) return false;
    if (in.back) return false;
    float magnitude=hypotf(in.x,in.y);
    if (magnitude>0) {
        float effort=fminf(magnitude,1);
        float speed=(2+9*effort*effort)*effort/magnitude;
        bench->x=clamp(bench->x+in.x*speed,16,941);
        bench->y=clamp(bench->y+in.y*speed,57,479);
    }
    int dx=(int)in.aim_mode-(int)in.left;
    int dy=(int)in.down-(int)in.up;
    if (!dx && !dy && !in.accept) return true;
    BenchControl controls[BENCH_MAX_CONTROLS];
    unsigned count=outfitter_bench_controls(bench,g,controls);
    if (dx || dy) bench_jump(bench,controls,count,dx,dy);
    if (in.accept) {
        int hovered=outfitter_bench_hover(bench,controls,count);
        if (hovered>=0) bench_confirm(bench,g,controls[hovered]);
    }
    return true;
}
