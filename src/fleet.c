#include "fleet.h"
#include "mining.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

ShipFit fleet_factory(MiningShip ship) {
    ShipFit fit={
        .loadout={PULSE,STOCK_SHIELD,STOCK_DRIVE,PULSE,EMPTY},
        .owned=(1u<<PULSE)|(1u<<STOCK_SHIELD)|(1u<<STOCK_DRIVE),
        .guns_enabled=3,.hull=100,.shield=75
    };
    if (ship!=COURIER_SHIP) {
        fit.loadout[CENTER]=SURVEY_WEAPON;
        fit.owned|=1u<<SURVEY_WEAPON;
        fit.guns_enabled|=1u<<(GUN_COUNT-1);
        fit.laser=BEAM_LASER;
        fit.owned_lasers=1u<<BEAM_LASER;
    }
    return fit;
}

ShipFit fleet_fit(const Game *g,MiningShip ship) {
    if (ship!=g->mining.ship) {
        const ShipFit *stored=&g->stored_fits[ship];
        return stored->owned ? *stored : fleet_factory(ship);
    }
    ShipFit fit={.owned=g->owned,.guns_enabled=g->guns_enabled,.laser=g->mining.laser,
                 .owned_lasers=g->mining.owned_lasers,.cells=g->cells,.batteries=g->batteries,
                 .rounds=g->rounds,.hull=g->hull,.shield=g->shield};
    memcpy(fit.loadout,g->loadout,sizeof(fit.loadout));
    return fit;
}

void fleet_apply_fit(Game *g,const ShipFit *fit) {
    memcpy(g->loadout,fit->loadout,sizeof(g->loadout));
    g->owned=fit->owned;
    g->guns_enabled=fit->guns_enabled;
    mining_sync_loadout(g);
    g->cells=fit->cells;
    g->batteries=fit->batteries;
    g->rounds=fit->rounds;
    g->hull=fit->hull;
    g->shield=fit->shield;
    g->equipped=has_upgrade(g);
}

bool fleet_docked(const Game *g) {
    return g->stage==FREE_FLIGHT && g->screen==BERTH &&
           g->cinematic.id==SCENE_NONE && g->handoff==SCENE_NONE;
}

bool shipyard_stocks(MapSite site,MiningShip ship) {
    return (site==MAP_BREAKWATER && (ship==COURIER_SHIP || ship==PROSPECTOR_SHIP)) ||
           (site==MAP_MINING_STATION && (ship==PROSPECTOR_SHIP || ship==DRIFTER_SHIP));
}

bool fleet_purchase(Game *g,MiningShip ship) {
    if (!fleet_docked(g) || !shipyard_stocks(g->docked_at,ship) ||
        mining_owns_ship(g,ship) || g->credits<mining_hulls[ship].price) return false;
    g->credits-=mining_hulls[ship].price;
    g->mining.owned_ships|=1u<<ship;
    if (ship==COURIER_SHIP) g->mining.cutter_traded=false;
    g->stored_fits[ship]=fleet_factory(ship);
    return true;
}

FleetTransfer fleet_exchange_default(const Game *g) {
    (void)g;
    return (FleetTransfer){.cargo=(1u<<MINING_ROCKS)-1};
}

static void exchange_gear(const Game *g,FleetTransfer transfer,FleetExchange *quote) {
    unsigned factory=quote->destination.owned;
    for (ItemId item=PULSE;item<ITEM_COUNT;item++) {
        unsigned bit=1u<<item;
        if (!(g->owned&bit) || items[item].price<=0) continue;
        if (!(factory&bit)) quote->gear_available|=bit;
        if (quote->gear_available&transfer.gear&bit) quote->destination.owned|=bit;
        else if (transfer.sell_gear&bit) quote->gear_credit+=items[item].price/2;
        else quote->stored[MINING_ROCKS+item]=1;
    }
    quote->destination.cells=g->cells;
    quote->destination.batteries=g->batteries;
    quote->destination.rounds=g->rounds;
}

static void exchange_cargo(const Game *g,MiningShip ship,FleetTransfer transfer,FleetExchange *quote) {
    const CargoHold *hold=&g->mining.hold[g->mining.ship];
    unsigned room=cargo_capacity_kg(ship);
    // Keep contract cargo first, then load the rest in the same order as the trader lists it.
    for (unsigned pass=0;pass<2;pass++) {
        for (unsigned ore=0;ore<MINING_ROCKS;ore++) {
            bool reserved=cargo_reserved(g,ore);
            unsigned count=hold->ore[ore];
            if (reserved!=(pass==0) || !count) continue;
            unsigned bit=1u<<ore;
            if (!reserved) quote->cargo_available|=bit;
            unsigned size=quarry_rocks[ore].unit_kg;
            unsigned kept=reserved || (transfer.cargo&bit) ? room/size : 0;
            if (kept>count) kept=count;
            quote->destination_hold.ore[ore]=kept;
            room-=kept*size;
            if (reserved) quote->reserved_blocked=kept<count;
            else quote->stored[ore]=count-kept;
        }
    }
    for (unsigned recipe=0;recipe<REFINED_COUNT;recipe++)
        quote->stored[REFINED_FIRST+recipe]=hold->refined[recipe];
    quote->cargo_kg=cargo_capacity_kg(ship)-room;
}

bool fleet_exchange_preview(const Game *g,MiningShip ship,FleetTransfer transfer,FleetExchange *quote) {
    if (chapter_jobs_active(g) || !fleet_docked(g) || !shipyard_stocks(g->docked_at,ship) || mining_owns_ship(g,ship)) return false;
    *quote=(FleetExchange){.destination=fleet_factory(ship)};
    quote->hull_credit=(int)(mining_hulls[g->mining.ship].price*.8f*clamp(g->hull,0,100)/100);
    exchange_gear(g,transfer,quote);
    exchange_cargo(g,ship,transfer,quote);
    for (unsigned item=0;item<STORAGE_ITEMS;item++)
        if (quote->stored[item]>UINT_MAX-g->station_storage[item]) quote->storage_blocked=true;
    quote->total=mining_hulls[ship].price-quote->hull_credit-quote->gear_credit;
    quote->affordable=g->credits>=quote->total;
    int64_t after=(int64_t)g->credits-quote->total;
    quote->balance=after>INT_MAX ? INT_MAX : (int)after;
    return true;
}

bool fleet_exchange_purchase(Game *g,MiningShip ship,FleetTransfer transfer) {
    FleetExchange quote;
    if (!fleet_exchange_preview(g,ship,transfer,&quote) || quote.reserved_blocked ||
        quote.storage_blocked || !quote.affordable)
        return false;
    for (unsigned item=0;item<STORAGE_ITEMS;item++) g->station_storage[item]+=quote.stored[item];
    MiningShip former=g->mining.ship;
    g->mining.owned_ships&=~(1u<<former);
    g->mining.owned_ships|=1u<<ship;
    if (former==COURIER_SHIP) g->mining.cutter_traded=true;
    if (ship==COURIER_SHIP) g->mining.cutter_traded=false;
    g->stored_fits[former]=(ShipFit){0};
    g->mining.hold[former]=(CargoHold){0};
    g->mining.hold[ship]=quote.destination_hold;
    g->credits=quote.balance;
    g->mining.ship=ship;
    fleet_apply_fit(g,&quote.destination);
    g->stored_fits[ship]=fleet_fit(g,ship);
    g->shield_offline=0;
    g->weapon_panel=false;
    g->gun_focus=2;
    return true;
}

bool fleet_board(Game *g,MiningShip ship) {
    if (!fleet_docked(g) || ship>=MINING_SHIP_COUNT ||
        !mining_owns_ship(g,ship) || ship==g->mining.ship) return false;
    ShipFit arriving=fleet_fit(g,ship);
    g->stored_fits[g->mining.ship]=fleet_fit(g,g->mining.ship);
    g->mining.ship=ship;
    fleet_apply_fit(g,&arriving);
    g->shield_offline=0;
    g->weapon_panel=false;
    g->gun_focus=2;
    return true;
}
