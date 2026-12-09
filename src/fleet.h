#ifndef BRINK_FLEET_H
#define BRINK_FLEET_H

#include "game.h"

ShipFit fleet_factory(MiningShip ship);
ShipFit fleet_fit(const Game *g,MiningShip ship);
void fleet_apply_fit(Game *g,const ShipFit *fit);
bool fleet_docked(const Game *g);
bool shipyard_stocks(MapSite site,MiningShip ship);
bool fleet_purchase(Game *g,MiningShip ship);
bool fleet_board(Game *g,MiningShip ship);

typedef struct { unsigned gear,cargo,sell_gear; } FleetTransfer;
typedef struct {
    ShipFit destination;
    CargoHold destination_hold;
    unsigned cargo_kg,gear_available,cargo_available,stored[STORAGE_ITEMS];
    int hull_credit,gear_credit,total,balance;
    bool reserved_blocked,storage_blocked,affordable;
} FleetExchange;

FleetTransfer fleet_exchange_default(const Game *g);
bool fleet_exchange_preview(const Game *g,MiningShip ship,FleetTransfer transfer,FleetExchange *exchange);
bool fleet_exchange_purchase(Game *g,MiningShip ship,FleetTransfer transfer);

#endif
