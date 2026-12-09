#include "mining.h"
#include "fleet.h"
#include <string.h>

#include <limits.h>
#include <math.h>
#include <stddef.h>

const MiningHull mining_hulls[]={
    [COURIER_SHIP]={"Kestrel Cutter",500,0,CARGO_COURIER,0},
    [PROSPECTOR_SHIP]={"Lark Prospector",750,108,CARGO_MINER,0},
    [DRIFTER_SHIP]={"Mule Excavator",1500,86,CARGO_MINER,6400},
};
const MiningTool mining_tools[]={
    [NO_MINING_LASER]={"Empty mount",0,0,0},
    [BEAM_LASER]={"Survey Laser",45,1550,1.7f},
    [FOCUS_LASER]={"Deep-Cut Laser",115,2100,1.1f},
};
const QuarryRock quarry_rocks[]={
    {"Split Crown","Ferrite",0xffa646,145,8,200},
    {"Blue Needle","Cobalt",0x6ab6ff,160,9,250},
    {"Hollow Ridge","Silicate",0x71ffd1,175,10,100},
    {"Hammerback","Copper",0xff8159,195,11,275},
    {"Long Shadow","Iridium",0xd497ff,220,12,300},
};

const RefiningRecipe refining_recipes[REFINED_COUNT]={
    {.ore=0,.output={.material="Ferrite Plate",.ore_value=11,.unit_kg=180}},
    {.ore=3,.output={.material="Copper Wire",.ore_value=15,.unit_kg=240}},
    {.ore=2,.output={.material="Silicate Glass",.ore_value=14,.unit_kg=125}},
};

const QuarryRock *cargo_material(unsigned item) {
    if (item<MINING_ROCKS) return &quarry_rocks[item];
    if (item>=REFINED_FIRST && item<CARGO_ITEMS) return &refining_recipes[item-REFINED_FIRST].output;
    return NULL;
}

unsigned mining_listing_rock(unsigned row) {
    static const unsigned basic[]={0,2,3};
    return row<MINING_LISTINGS ? basic[row] : MINING_ROCKS;
}

unsigned mining_vein_ore(const Game *g,unsigned rock,unsigned vein) {
    // Honour previously accepted contracts against pure Cobalt or Iridium deposits.
    if (g->mining.status==CONTRACT_ACTIVE && g->mining.rock==rock) return rock;
    if (rock==1 && vein>=2) return vein%2 ? 0 : 3;
    if (rock==4 && vein!=0) return vein%2 ? 0 : 2;
    return rock;
}

static unsigned *hold_amount(CargoHold *hold,unsigned material) {
    return material<MINING_ROCKS ? &hold->ore[material] : &hold->refined[material-REFINED_FIRST];
}

unsigned cargo_material_count(const Game *g,MiningShip ship,unsigned item) {
    const CargoHold *hold=&g->mining.hold[ship];
    if (item<MINING_ROCKS) return hold->ore[item];
    if (item>=REFINED_FIRST && item<CARGO_ITEMS) return hold->refined[item-REFINED_FIRST];
    return 0;
}

static const Vec rock_offset[MINING_ROCKS]={
    {-800,20,900},{2900,680,600},{270,820,-2600},{-3900,-710,-1500},{-4500,610,3200}
};
// Barycentric start/end coordinates within the selected face, in hundredths.
typedef struct { unsigned char au,av,bu,bv,width; } PatternStroke;
typedef Vec VeinFacet[3];
#include "mining_geometry.inc"

Vec mining_center(unsigned rock) {
    return add(system_sites[MAP_QUARRY].position,rock_offset[rock]);
}

Vec mining_approach(unsigned rock) {
    float depth=0;
    for (unsigned face=0;face<MINING_FACES;face++)
        for (unsigned i=0;i<3;i++) depth=fmaxf(depth,rock_caps[rock][face][i].z);
    return add(mining_center(rock),vec(0,5,depth+1120));
}

void mining_face(unsigned rock,unsigned face,Vec points[3]) {
    const Vec center=mining_center(rock);
    for (unsigned i=0;i<3;i++) points[i]=add(center,rock_caps[rock][face][i]);
}

Vec mining_shard_tip(unsigned rock,unsigned face) {
    return add(mining_center(rock),cad_shard_tips[rock][face]);
}

Vec mining_shard_offset(unsigned rock,unsigned face) { return cad_shard_offsets[rock][face]; }

void mining_vein_surface(unsigned rock,unsigned vein,Vec points[3]) {
    const Vec center=mining_center(rock);
    unsigned first=vein_faces[rock][vein]*MINING_FACE_PARTS;
    for (unsigned i=0;i<3;i++) points[i]=add(center,rock_caps[rock][first+i][i]);
}

unsigned mining_vein_pattern(unsigned rock,unsigned vein) {
    return (3*rock+vein)%MINING_PATTERNS;
}

void mining_strokes(unsigned rock,unsigned vein,VeinStroke strokes[MINING_STROKES]) {
    Vec points[3];
    mining_vein_surface(rock,vein,points);
    Vec u=scale(sub(points[1],points[0]),.01f);
    Vec v=scale(sub(points[2],points[0]),.01f);
    const PatternStroke *pattern=patterns[mining_vein_pattern(rock,vein)];
    for (unsigned i=0;i<MINING_STROKES;i++) {
        PatternStroke p=pattern[i];
        Vec a=add(points[0],add(scale(u,p.au),scale(v,p.av)));
        Vec b=add(points[0],add(scale(u,p.bu),scale(v,p.bv)));
        strokes[i]=(VeinStroke){a,b,p.width};
    }
}

unsigned mining_vein_facets(unsigned rock,unsigned vein) {
    unsigned pattern=mining_vein_pattern(rock,vein);
    return vein_offsets[pattern+1]-vein_offsets[pattern];
}

void mining_vein_facet(unsigned rock,unsigned vein,unsigned facet,Vec points[3]) {
    Vec face[3];
    mining_vein_surface(rock,vein,face);
    Vec u=scale(sub(face[1],face[0]),.01f);
    Vec v=scale(sub(face[2],face[0]),.01f);
    Vec normal=unit(cross(u,v));
    const Vec *flat=cad_vein_facets[vein_offsets[mining_vein_pattern(rock,vein)]+facet];
    for (unsigned i=0;i<3;i++)
        points[i]=add(face[0],add(scale(u,flat[i].x),add(scale(v,flat[i].y),
                      scale(normal,.4f+4*flat[i].z))));
}

static float ray_face(Vec origin,Vec ray,const Vec points[3]) {
    Vec u=sub(points[1],points[0]),v=sub(points[2],points[0]);
    Vec p=cross(ray,v),at=sub(origin,points[0]);
    float det=dot(u,p);
    if (fabsf(det)<.01f) return INFINITY;
    float x=dot(at,p)/det;
    if (x<0 || x>1) return INFINITY;
    Vec q=cross(at,u);
    float y=dot(ray,q)/det;
    if (y<0 || x+y>1) return INFINITY;
    float distance=dot(v,q)/det;
    return distance>0 ? distance : INFINITY;
}

static unsigned hit_face(unsigned rock,Vec origin,Vec ray,float *distance) {
    unsigned best=MINING_FACES;
    for (unsigned face=0;face<MINING_FACES;face++) {
        Vec points[3];
        mining_face(rock,face,points);
        float hit=ray_face(origin,ray,points);
        if (hit<*distance) {
            best=face;
            *distance=hit;
        }
    }
    return best;
}

static float distance_to_stroke(Vec point,VeinStroke stroke) {
    Vec segment=sub(stroke.b,stroke.a),offset=sub(point,stroke.a);
    return length(sub(offset,scale(segment,clamp(dot(offset,segment)/dot(segment,segment),0,1))));
}

unsigned cargo_class_capacity_kg(CargoClass class) {
    static const unsigned capacities[]={800,1200,3600,12800};
    return capacities[class];
}

unsigned cargo_capacity_kg(MiningShip ship) {
    return mining_hulls[ship].capacity_kg ? mining_hulls[ship].capacity_kg :
           cargo_class_capacity_kg(mining_hulls[ship].class);
}

unsigned cargo_weight_kg(const Game *g,MiningShip ship) {
    unsigned total=0;
    for (unsigned ore=0;ore<MINING_ROCKS;ore++)
        total+=g->mining.hold[ship].ore[ore]*quarry_rocks[ore].unit_kg;
    for (unsigned recipe=0;recipe<REFINED_COUNT;recipe++)
        total+=g->mining.hold[ship].refined[recipe]*refining_recipes[recipe].output.unit_kg;
    return total;
}

unsigned cargo_free_kg(const Game *g,MiningShip ship) {
    unsigned capacity=cargo_capacity_kg(ship),weight=cargo_weight_kg(g,ship);
    return weight<capacity ? capacity-weight : 0;
}

unsigned cargo_equipment_count(const ShipFit *fit,ItemId item) {
    if (item==EMPTY || item==STOCK_SHIELD || item==STOCK_DRIVE || !(fit->owned&(1u<<item))) return 0;
    unsigned fitted=0;
    for (Slot slot=WEAPON;slot<SLOT_COUNT;slot++) if (fit->loadout[slot]==item) fitted++;
    unsigned owned=item==PULSE ? 2 : 1;
    return owned>fitted ? owned-fitted : 0;
}

void cargo_layout(const Game *g,MiningShip ship,CargoStack slots[CARGO_SLOTS]) {
    const CargoHold *hold=&g->mining.hold[ship];
    unsigned remaining[CARGO_ITEMS]={0};
    memcpy(remaining,hold->ore,sizeof(hold->ore));
    memcpy(remaining+REFINED_FIRST,hold->refined,sizeof(hold->refined));
    if (mining_owns_ship(g,ship)) {
        const ShipFit fit=fleet_fit(g,ship);
        for (ItemId item=PULSE;item<ITEM_COUNT;item++)
            remaining[MINING_ROCKS+item]=cargo_equipment_count(&fit,item);
    }
    for (unsigned i=0;i<CARGO_SLOTS;i++) {
        CargoStack stack=hold->slots[i];
        if (stack.item>=CARGO_ITEMS || !stack.quantity) {
            slots[i]=(CargoStack){0};
            continue;
        }
        if (stack.quantity>remaining[stack.item]) stack.quantity=remaining[stack.item];
        remaining[stack.item]-=stack.quantity;
        slots[i]=stack;
    }
    for (unsigned item=0;item<CARGO_ITEMS;item++) {
        unsigned stack_limit=cargo_material(item) ? CARGO_STACK_LIMIT : 2;
        for (unsigned pass=0;pass<2;pass++)
            for (unsigned i=0;i<CARGO_SLOTS && remaining[item];i++) {
                CargoStack *stack=&slots[i];
                if (pass==0 ? (!stack->quantity || stack->item!=item) : stack->quantity!=0) continue;
                unsigned moved=stack_limit-stack->quantity;
                if (moved>remaining[item]) moved=remaining[item];
                stack->item=item;
                stack->quantity+=moved;
                remaining[item]-=moved;
            }
    }
}

unsigned cargo_fit_units(const Game *g,MiningShip ship,unsigned ore) {
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,ship,slots);
    unsigned room=0;
    for (unsigned i=0;i<CARGO_SLOTS;i++)
        if (!slots[i].quantity || slots[i].item==ore) room+=CARGO_STACK_LIMIT-slots[i].quantity;
    const QuarryRock *material=cargo_material(ore);
    if (!material) return 0;
    unsigned by_weight=cargo_free_kg(g,ship)/material->unit_kg;
    return room<by_weight ? room : by_weight;
}

unsigned cargo_stack_count(const Game *g) {
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,g->mining.ship,slots);
    unsigned count=0;
    for (unsigned i=0;i<CARGO_SLOTS;i++) if (slots[i].quantity) count++;
    return count;
}

CargoStack cargo_ship_stack(const Game *g,MiningShip ship,unsigned slot) {
    if (ship>=MINING_SHIP_COUNT || slot>=CARGO_SLOTS)
        return (CargoStack){0};
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,ship,slots);
    return slots[slot];
}

CargoStack cargo_stack_at(const Game *g,unsigned slot) {
    return cargo_ship_stack(g,g->mining.ship,slot);
}

static void cargo_change(Game *g,MiningShip ship,unsigned ore,int change,unsigned preferred) {
    CargoHold *hold=&g->mining.hold[ship];
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,ship,slots);
    if (change<0 && preferred<CARGO_SLOTS && slots[preferred].item==ore) {
        unsigned remove=(unsigned)-change;
        if (remove>slots[preferred].quantity) remove=slots[preferred].quantity;
        slots[preferred].quantity-=remove;
        change+=(int)remove;
        *hold_amount(hold,ore)-=remove;
    }
    if (change<0) *hold_amount(hold,ore)-=(unsigned)-change;
    else *hold_amount(hold,ore)+=(unsigned)change;
    memcpy(hold->slots,slots,sizeof(slots));
    cargo_layout(g,ship,slots);
    memcpy(hold->slots,slots,sizeof(slots));
}

bool cargo_rearrange(Game *g,MiningShip ship,unsigned from,unsigned to) {
    if (!mining_owns_ship(g,ship) ||
        from>=CARGO_SLOTS || to>=CARGO_SLOTS || from==to) return false;
    CargoHold *hold=&g->mining.hold[ship];
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,ship,slots);
    CargoStack *a=&slots[from],*b=&slots[to];
    if (!a->quantity) return false;
    if (b->quantity && a->item==b->item) {
        unsigned move=(cargo_material(a->item) ? CARGO_STACK_LIMIT : 2)-b->quantity;
        if (move>a->quantity) move=a->quantity;
        if (!move) return false;
        b->quantity+=move;
        a->quantity-=move;
    } else {
        CargoStack first=*a;
        *a=*b;
        *b=first;
    }
    memcpy(hold->slots,slots,sizeof(slots));
    return true;
}

unsigned cargo_move_limit(const Game *g,MiningShip destination,CargoStack stack) {
    if (!stack.quantity || stack.item>=CARGO_ITEMS || destination>=MINING_SHIP_COUNT || !mining_owns_ship(g,destination)) return 0;
    if (cargo_material(stack.item)) {
        unsigned fit=cargo_fit_units(g,destination,stack.item);
        return fit<stack.quantity ? fit : stack.quantity;
    }
    ItemId item=(ItemId)(stack.item-MINING_ROCKS);
    ShipFit fit=fleet_fit(g,destination);
    return item!=PULSE && !(fit.owned&(1u<<item)) ? 1 : 0;
}

static void cargo_gear_change(Game *g,MiningShip ship,ItemId item,bool add) {
    unsigned *owned=ship==g->mining.ship ? &g->owned : &g->stored_fits[ship].owned;
    if (ship!=g->mining.ship && !*owned) g->stored_fits[ship]=fleet_factory(ship);
    if (add) *owned|=1u<<item;
    else *owned&=~(1u<<item);
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,ship,slots);
    memcpy(g->mining.hold[ship].slots,slots,sizeof(slots));
    if (ship==g->mining.ship) mining_sync_loadout(g);
    else {
        MiningLaser laser=mining_weapon_type(item);
        if (laser!=NO_MINING_LASER) {
            if (add) g->stored_fits[ship].owned_lasers|=1u<<laser;
            else g->stored_fits[ship].owned_lasers&=~(1u<<laser);
        }
    }
}

bool cargo_move_stack(Game *g,MiningShip source,unsigned slot,MiningShip destination,unsigned quantity) {
    CargoStack stack=cargo_ship_stack(g,source,slot);
    if (g->screen!=BERTH || g->handoff!=SCENE_NONE || g->cinematic.id!=SCENE_NONE ||
        source>=MINING_SHIP_COUNT || source==destination || !mining_owns_ship(g,source) ||
        !quantity || quantity>cargo_move_limit(g,destination,stack)) return false;
    if (cargo_material(stack.item)) {
        cargo_change(g,source,stack.item,-(int)quantity,slot);
        cargo_change(g,destination,stack.item,(int)quantity,CARGO_SLOTS);
    } else {
        ItemId item=(ItemId)(stack.item-MINING_ROCKS);
        cargo_gear_change(g,source,item,false);
        cargo_gear_change(g,destination,item,true);
    }
    return true;
}

static int supply_count(const Game *g,unsigned item) {
    return item==STORAGE_REPAIR ? g->cells : item==STORAGE_BATTERY ? g->batteries : g->rounds;
}

CargoStack storage_source(const Game *g,bool withdraw,unsigned selection) {
    if (withdraw)
        return selection<STORAGE_ITEMS ? (CargoStack){selection,g->station_storage[selection]} : (CargoStack){0};
    if (selection<CARGO_SLOTS) return cargo_stack_at(g,selection);
    if (selection>=CARGO_SLOTS+3) return (CargoStack){0};
    unsigned item=STORAGE_REPAIR+selection-CARGO_SLOTS;
    return (CargoStack){item,(unsigned)supply_count(g,item)};
}

unsigned storage_transfer_limit(const Game *g,bool withdraw,unsigned selection) {
    if (!fleet_docked(g)) return 0;
    CargoStack stack=storage_source(g,withdraw,selection);
    if (!stack.quantity) return 0;
    unsigned room=UINT_MAX-g->station_storage[stack.item];
    if (stack.item>=STORAGE_REPAIR) {
        const unsigned capacity[]={HOLD_LIMIT,BATTERY_LIMIT,ROUND_LIMIT};
        if (withdraw) room=capacity[stack.item-STORAGE_REPAIR]-(unsigned)supply_count(g,stack.item);
    } else if (cargo_material(stack.item)) {
        if (withdraw) room=cargo_fit_units(g,g->mining.ship,stack.item);
        else if (cargo_reserved(g,stack.item)) return 0;
    } else {
        ItemId item=(ItemId)(stack.item-MINING_ROCKS);
        if (items[item].price<=0) return 0;
        if (withdraw) room=!(g->owned&(1u<<item)) && cargo_stack_count(g)<CARGO_SLOTS ? 1 : 0;
    }
    return room<stack.quantity ? room : stack.quantity;
}

bool storage_transfer(Game *g,bool withdraw,unsigned selection,unsigned quantity) {
    if (!quantity || quantity>storage_transfer_limit(g,withdraw,selection)) return false;
    CargoStack stack=storage_source(g,withdraw,selection);
    int change=withdraw ? (int)quantity : -(int)quantity;
    if (stack.item>=STORAGE_REPAIR) {
        int *supplies[]={&g->cells,&g->batteries,&g->rounds};
        *supplies[stack.item-STORAGE_REPAIR]+=change;
    } else if (cargo_material(stack.item)) {
        cargo_change(g,g->mining.ship,stack.item,change,withdraw ? CARGO_SLOTS : selection);
    } else cargo_gear_change(g,g->mining.ship,(ItemId)(stack.item-MINING_ROCKS),withdraw);
    if (withdraw) g->station_storage[stack.item]-=quantity;
    else g->station_storage[stack.item]+=quantity;
    return true;
}

bool cargo_can_discard(const Game *g,CargoStack stack) {
    return stack.quantity && (cargo_material(stack.item) ? !cargo_reserved(g,stack.item) :
                              stack.item!=MINING_ROCKS+PULSE);
}

bool cargo_discard(Game *g,MiningShip ship,unsigned slot) {
    CargoStack stack=cargo_ship_stack(g,ship,slot);
    if (!cargo_can_discard(g,stack) || !mining_owns_ship(g,ship)) return false;
    if (cargo_material(stack.item)) cargo_change(g,ship,stack.item,-(int)stack.quantity,slot);
    else cargo_gear_change(g,ship,(ItemId)(stack.item-MINING_ROCKS),false);
    return true;
}

bool cargo_sell_stack(Game *g,unsigned slot,unsigned quantity) {
    CargoStack stack=cargo_stack_at(g,slot);
    if (!cargo_material(stack.item) || !quantity || quantity>stack.quantity ||
        quantity>commodity_limit(g,stack.item,false)) return false;
    int total=(int)quantity*cargo_material(stack.item)->ore_value;
    cargo_change(g,g->mining.ship,stack.item,-(int)quantity,slot);
    g->credits=g->credits>INT_MAX-total ? INT_MAX : g->credits+total;
    return true;
}

bool cargo_can_trade(const Game *g) {
    return g->stage==FREE_FLIGHT && g->screen==BERTH &&
           g->handoff==SCENE_NONE && g->docked_at==MAP_MINING_STATION;
}

bool cargo_reserved(const Game *g,unsigned ore) {
    if (g->chapter_jobs==CHAPTER_REFINING && ore==refining_recipes[0].ore) return true;
    if (g->chapter_jobs==CHAPTER_CUTTER_RETURN && ore==REFINED_FIRST) return true;
    return ore==g->mining.rock &&
           (g->mining.status==CONTRACT_ACTIVE || g->mining.status==CONTRACT_REPORT);
}

bool cargo_transfer(Game *g,unsigned ore,MiningShip destination,unsigned quantity) {
    MiningShip source=g->mining.ship;
    if (!cargo_can_trade(g) || ore>=MINING_ROCKS || destination>=MINING_SHIP_COUNT ||
        destination==source || !mining_owns_ship(g,destination) || !quantity ||
        quantity>g->mining.hold[source].ore[ore] ||
        quantity>cargo_fit_units(g,destination,ore)) return false;
    cargo_change(g,source,ore,-(int)quantity,CARGO_SLOTS);
    cargo_change(g,destination,ore,(int)quantity,CARGO_SLOTS);
    return true;
}

unsigned commodity_limit(const Game *g,unsigned ore,bool buy) {
    const QuarryRock *material=cargo_material(ore);
    if (!fleet_docked(g) || !material) return 0;
    if (!buy) return (g->docked_at==MAP_KILN && ore<REFINED_FIRST) || cargo_reserved(g,ore) ? 0 :
        cargo_material_count(g,g->mining.ship,ore);
    if (ore>=REFINED_FIRST || g->docked_at==MAP_KILN || ore==1 || ore==4) return 0;
    unsigned fit=cargo_fit_units(g,g->mining.ship,ore);
    unsigned affordable=(unsigned)(g->credits/material->ore_value);
    return fit<affordable ? fit : affordable;
}

bool commodity_trade(Game *g,unsigned ore,unsigned quantity,bool buy) {
    if (!quantity || quantity>commodity_limit(g,ore,buy)) return false;
    int total=(int)quantity*cargo_material(ore)->ore_value;
    cargo_change(g,g->mining.ship,ore,buy ? (int)quantity : -(int)quantity,CARGO_SLOTS);
    if (buy) g->credits-=total;
    else g->credits=g->credits>INT_MAX-total ? INT_MAX : g->credits+total;
    return true;
}

static bool refinery_room(const Game *g,unsigned recipe,unsigned batches) {
    Game check=*g;
    cargo_change(&check,g->mining.ship,refining_recipes[recipe].ore,-REFINE_INPUT*(int)batches,CARGO_SLOTS);
    return cargo_fit_units(&check,g->mining.ship,REFINED_FIRST+recipe)>=REFINE_OUTPUT*batches;
}

unsigned refinery_limit(const Game *g,unsigned recipe) {
    if (!fleet_docked(g) || g->docked_at!=MAP_MINING_STATION || recipe>=REFINED_COUNT) return 0;
    unsigned ore=refining_recipes[recipe].ore;
    if (cargo_reserved(g,ore) && !(g->chapter_jobs==CHAPTER_REFINING && recipe==0)) return 0;
    unsigned batches=cargo_material_count(g,g->mining.ship,ore)/REFINE_INPUT;
    while (batches && !refinery_room(g,recipe,batches)) batches--;
    return batches;
}

bool refinery_process(Game *g,unsigned recipe,unsigned batches) {
    if (!batches || batches>refinery_limit(g,recipe) || !refinery_room(g,recipe,batches)) return false;
    cargo_change(g,g->mining.ship,refining_recipes[recipe].ore,-REFINE_INPUT*(int)batches,CARGO_SLOTS);
    cargo_change(g,g->mining.ship,REFINED_FIRST+recipe,REFINE_OUTPUT*(int)batches,CARGO_SLOTS);
    if (g->chapter_jobs==CHAPTER_REFINING && recipe==0) {
        g->chapter_jobs=CHAPTER_CUTTER_RETURN;
        if (plot_travel_route(g,MAP_BREAKWATER)) g->map_cursor=MAP_BREAKWATER;
        radio_begin(&g->radio,RADIO_CHAPTER_CUTTER);
    }
    return true;
}

bool chapter_fit_plate(Game *g) {
    unsigned available=0;
    for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++)
        available+=cargo_material_count(g,ship,REFINED_FIRST);
    if (available<REFINE_OUTPUT) return false;
    unsigned required=REFINE_OUTPUT;
    for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT && required;ship++) {
        unsigned count=cargo_material_count(g,ship,REFINED_FIRST);
        if (count>required) count=required;
        if (count) cargo_change(g,ship,REFINED_FIRST,-(int)count,CARGO_SLOTS);
        required-=count;
    }
    return true;
}

bool kiln_delivery_ready(const Game *g) {
    return cargo_material_count(g,g->mining.ship,REFINED_FIRST)>=KILN_UNITS &&
           cargo_material_count(g,g->mining.ship,REFINED_FIRST+1)>=KILN_UNITS;
}

bool kiln_delivery_action(Game *g) {
    if (chapter_jobs_active(g) || !fleet_docked(g) || (g->docked_at!=MAP_KILN && g->docked_at!=MAP_MINING_STATION)) return false;
    if (g->kiln_delivery==CONTRACT_NONE) {
        g->kiln_delivery=CONTRACT_ACTIVE;
        return true;
    }
    if (g->kiln_delivery!=CONTRACT_ACTIVE || g->docked_at!=MAP_KILN || !kiln_delivery_ready(g)) return false;
    cargo_change(g,g->mining.ship,REFINED_FIRST,-KILN_UNITS,CARGO_SLOTS);
    cargo_change(g,g->mining.ship,REFINED_FIRST+1,-KILN_UNITS,CARGO_SLOTS);
    g->credits=g->credits>INT_MAX-KILN_PAYOUT ? INT_MAX : g->credits+KILN_PAYOUT;
    g->kiln_delivery=CONTRACT_PAID;
    return true;
}

bool cargo_sell(Game *g,unsigned ore,unsigned quantity) {
    return cargo_can_trade(g) && commodity_trade(g,ore,quantity,false);
}

bool mining_owns_ship(const Game *g,MiningShip ship) {
    return ship==COURIER_SHIP ? !g->mining.cutter_traded :
           ship<MINING_SHIP_COUNT && (g->mining.owned_ships&(1u<<ship))!=0;
}

MiningLaser mining_weapon_type(ItemId item) {
    if (item==SURVEY_WEAPON) return BEAM_LASER;
    if (item==DEEP_CUT_WEAPON) return FOCUS_LASER;
    return NO_MINING_LASER;
}

ItemId mining_weapon(MiningLaser laser) {
    if (laser==BEAM_LASER) return SURVEY_WEAPON;
    if (laser==FOCUS_LASER) return DEEP_CUT_WEAPON;
    return EMPTY;
}

void mining_sync_loadout(Game *g) {
    g->mining.laser=NO_MINING_LASER;
    for (int mount=0;mount<GUN_COUNT;mount++) {
        MiningLaser laser=mining_weapon_type(mounted_gun(g,mount));
        if (laser>g->mining.laser) g->mining.laser=laser;
    }
    g->mining.owned_lasers=((g->owned&(1u<<SURVEY_WEAPON)) ? 1u<<BEAM_LASER : 0) |
                           ((g->owned&(1u<<DEEP_CUT_WEAPON)) ? 1u<<FOCUS_LASER : 0);
}

MiningAim mining_ray(const Game *g,Vec origin,Vec ray,float distance) {
    MiningAim aim={.rock=MINING_ROCKS,.vein=-1};
    unsigned face=MINING_FACES;
    for (unsigned rock=0;rock<MINING_ROCKS && mining_field(g);rock++) {
        if (g->mining.quarry[rock].veins==MINING_ALL_VEINS ||
            length(sub(mining_center(rock),origin))>distance+850) continue;
        unsigned hit=hit_face(rock,origin,ray,&distance);
        if (hit!=MINING_FACES) { aim.rock=rock; face=hit; }
    }
    aim.point=add(origin,scale(ray,distance));
    if (face==MINING_FACES) return aim;
    unsigned rock=aim.rock;
    for (unsigned vein=0;vein<MINING_VEINS;vein++) {
        if (face/MINING_FACE_PARTS!=vein_faces[rock][vein] || (g->mining.quarry[rock].veins&(1u<<vein))) continue;
        VeinStroke strokes[MINING_STROKES];
        mining_strokes(rock,vein,strokes);
        for (unsigned stroke=0;stroke<MINING_STROKES;stroke++)
            if (distance_to_stroke(aim.point,strokes[stroke])<strokes[stroke].width+10) {
                aim.vein=(int)vein;
                return aim;
            }
    }
    return aim;
}

MiningAim mining_sight(const Game *g,float range) {
    if (!g->aim_only) return mining_ray(g,g->position,aim_direction(g),range);
    // Trace through the fixed reticle while measuring reach from the ship.
    Vec camera=flight_camera_origin(g);
    Vec ray=unit(sub(aim_reference(g),camera));
    Vec offset=sub(g->position,camera);
    Vec origin=add(camera,scale(ray,dot(offset,ray)));
    Vec miss=sub(origin,g->position);
    return mining_ray(g,origin,ray,sqrtf(fmaxf(0,range*range-dot(miss,miss))));
}

MiningAim mining_aim(const Game *g) {
    return mining_sight(g,mining_tools[g->mining.laser].range);
}

bool mining_field(const Game *g) {
    return g->stage==FREE_FLIGHT && length(sub(g->position,system_sites[MAP_QUARRY].position))<8500;
}

bool mining_collision(const Game *g) {
    for (unsigned rock=0;rock<MINING_ROCKS;rock++) {
        if (g->mining.quarry[rock].veins==MINING_ALL_VEINS) continue;
        Vec center=mining_center(rock),out=sub(g->position,center);
        if (length(out)>850) continue;
        float surface=INFINITY;
        hit_face(rock,center,unit(out),&surface);
        if (length(out)<surface+22) return true;
    }
    return false;
}

bool mining_laser_ready(const Game *g) {
    return mining_field(g) && g->mining.laser!=NO_MINING_LASER && !g->cruising && g->cruise_charge<=0;
}

void mining_step(Game *g,float dt) {
    MiningState *m=&g->mining;
    m->beam=false;
    m->hold_full=false;
    for (int i=0;i<GUN_COUNT;i++) g->mining_beams[i].active=false;
    for (unsigned rock=0;rock<MINING_ROCKS;rock++)
        if (m->quarry[rock].veins==MINING_ALL_VEINS)
            m->quarry[rock].blast=fminf(MINING_BLAST_SECONDS,m->quarry[rock].blast+dt);
}

bool mining_damage_vein(Game *g,MiningAim aim,MiningLaser laser,float dt) {
    if (aim.vein<0 || (unsigned)laser>=MINING_LASER_COUNT || laser==NO_MINING_LASER)
        return false;
    MiningState *m=&g->mining;
    if (m->quarry[aim.rock].veins&(1u<<aim.vein)) return false;
    unsigned ore=mining_vein_ore(g,aim.rock,(unsigned)aim.vein);
    bool contract_deposit=m->status==CONTRACT_ACTIVE && m->rock==aim.rock;
    unsigned yield=ore==4 && !contract_deposit ? 1 : ORE_PER_VEIN;
    if (cargo_fit_units(g,m->ship,ore)<yield) {
        m->hold_full=true;
        return false;
    }
    QuarryState *rock=&m->quarry[aim.rock];
    float speed=m->ship==DRIFTER_SHIP ? 1.22f : 1;
    rock->progress[aim.vein]+=dt*speed/mining_tools[laser].seconds;
    if (rock->progress[aim.vein]<1) return false;
    rock->veins|=1u<<aim.vein;
    rock->refill_at=g->world_seconds+(!contract_deposit && (aim.rock==1 || aim.rock==4) ? 1800 : 420);
    cargo_change(g,m->ship,ore,(int)yield,CARGO_SLOTS);
    if (rock->veins!=MINING_ALL_VEINS) return false;
    rock->blast=0;
    if (m->status!=CONTRACT_ACTIVE || m->rock!=aim.rock) return false;
    m->status=CONTRACT_REPORT;
    return true;
}

void mining_refill(Game *g) {
    if (g->screen==FLIGHT && mining_field(g)) return;
    for (unsigned rock=0;rock<MINING_ROCKS;rock++) {
        QuarryState *state=&g->mining.quarry[rock];
        if (rock==g->mining.rock &&
            (g->mining.status==CONTRACT_ACTIVE || g->mining.status==CONTRACT_REPORT)) continue;
        if (state->veins && g->world_seconds>=state->refill_at)
            *state=(QuarryState){0};
    }
}

unsigned mining_vein_count(const Game *g,unsigned rock) {
    unsigned done=0;
    for (unsigned vein=0;vein<MINING_VEINS;vein++) done+=(g->mining.quarry[rock].veins>>vein)&1u;
    return done;
}

unsigned mining_rows(const Game *g) {
    if (g->mining.tab==MINING_FITTINGS) return MINING_LASER_COUNT;
    if (g->mining.tab==MINING_CONTRACTS)
        return g->mining.status==CONTRACT_ACTIVE || g->mining.status==CONTRACT_REPORT ? 1 : g->chapter_jobs==CHAPTER_MINING ? 1 : MINING_LISTINGS;
    return 1;
}

static bool buy(Game *g,unsigned *owned,unsigned row,int price) {
    if (!row || (*owned&(1u<<row))) return true;
    if (g->credits<price) return false;
    *owned|=1u<<row;
    g->credits-=price;
    return true;
}

bool mining_buy_laser(Game *g,MiningLaser laser) {
    ItemId item=mining_weapon(laser);
    if (item==EMPTY) return laser==NO_MINING_LASER;
    if (!buy(g,&g->owned,item,items[item].price)) return false;
    mining_sync_loadout(g);
    return true;
}

bool mining_fit_laser(Game *g,MiningLaser laser) {
    if (!mining_buy_laser(g,laser)) return false;
    g->gun_focus=GUN_COUNT-1;
    ItemId item=mining_weapon(laser);
    shop_execute(g,(ShopQuote){item==EMPTY ? SHOP_STOW : SHOP_FIT,item,NULL,0});
    return mounted_gun(g,g->gun_focus)==item;
}

unsigned mining_contract_ore(const Game *g) {
    return g->chapter_jobs==CHAPTER_MINING ? CONTRACT_ORE-REFINE_INPUT : CONTRACT_ORE;
}

const char *mining_contract_block(const Game *g) {
    const MiningState *m=&g->mining;
    if (m->status==CONTRACT_REPORT)
        return m->hold[m->ship].ore[m->rock]<CONTRACT_ORE ? "Load the contract ore onto this ship." : NULL;
    if (m->status==CONTRACT_ACTIVE) return NULL;
    if (chapter_jobs_active(g) && g->chapter_jobs!=CHAPTER_MINING) return "Finish the current Chapter 1 assignment.";
    if (g->chapter_jobs==CHAPTER_MINING && m->ship!=PROSPECTOR_SHIP) return "Board the Lark to take the mining job.";
    if (m->laser==NO_MINING_LASER) return "Fit a mining laser before taking a job.";
    unsigned rock=mining_listing_rock(m->row);
    if (rock>=MINING_ROCKS) return "No mining contract selected.";
    if (m->quarry[rock].veins) return "The veins are growing back.";
    if (cargo_fit_units(g,m->ship,rock)<CONTRACT_ORE) return "Make room in your hold for the contract ore.";
    return NULL;
}

const char *mining_action(Game *g,Input in) {
    MiningState *m=&g->mining;
    unsigned old_tab=m->tab;
    m->tab=(MiningTab)((m->tab+MINING_TABS+(int)in.aim_mode-(int)in.left)%MINING_TABS);
    if (m->tab!=old_tab) m->row=0;
    unsigned rows=mining_rows(g);
    m->row=(m->row+rows+(int)in.down-(int)in.up)%rows;
    if (!in.accept || m->tab==MINING_CARGO || m->tab==MINING_VESSELS || m->tab==MINING_FLEET) return NULL;
    if (m->tab==MINING_FITTINGS) {
        if (m->ship==COURIER_SHIP) return "Switch to a mining vessel to fit a laser.";
        if (!mining_fit_laser(g,(MiningLaser)m->row)) return "Not enough credits.";
        return "Mining laser fitted.";
    }
    MapSite goal=MAP_QUARRY;
    if (m->tab==MINING_CONTRACTS) {
        const char *block=mining_contract_block(g);
        if (block) return block;
        if (m->status==CONTRACT_REPORT) {
            int payout=quarry_rocks[m->rock].payout;
            cargo_change(g,m->ship,m->rock,-(int)mining_contract_ore(g),CARGO_SLOTS);
            g->credits=g->credits>INT_MAX-payout ? INT_MAX : g->credits+payout;
            m->status=CONTRACT_PAID;
            if (g->chapter_jobs==CHAPTER_MINING) {
                g->chapter_jobs=CHAPTER_REFINING;
                station_open(g,STATION_OPS);
                radio_begin(&g->radio,RADIO_CHAPTER_REFINE);
            }
            return "Mining contract paid.";
        }
        if (m->status!=CONTRACT_ACTIVE) {
            m->status=CONTRACT_ACTIVE;
            m->rock=mining_listing_rock(m->row);
            m->row=0;
            return "Mining contract accepted.";
        }
    } else goal=g->route.plotted ? g->route.destination : MAP_MINING_STATION;
    plot_travel_route(g,goal);
    g->map_cursor=goal;
    g->system_map=true;
    return NULL;
}
