#ifndef BRINK_OVERLAY_H
#define BRINK_OVERLAY_H

#include "title.h"
#include "outfitter.h"
#include "fleet.h"

typedef enum { OVERLAY_INVENTORY, OVERLAY_MISSIONS, OVERLAY_MAP,
               OVERLAY_OPTIONS, OVERLAY_TABS } OverlayTab;
typedef enum { OVERLAY_LIST, OVERLAY_SAVE, OVERLAY_LOAD, OVERLAY_SETTINGS,
               OVERLAY_REPLACE, OVERLAY_RELOAD, OVERLAY_EXIT,
               OVERLAY_CARGO_ACTIONS, OVERLAY_CARGO_DETAILS, OVERLAY_CARGO_MOVE, OVERLAY_CARGO_DISCARD,
               OVERLAY_CARGO_DESTINATION, OVERLAY_CARGO_TRANSFER, OVERLAY_SHIP_PURCHASE, OVERLAY_FLEET_CARGO,
               OVERLAY_TRAVEL_CONFIRM, OVERLAY_SHIP_BUY, OVERLAY_MAP_PIN } OverlayPage;
typedef enum { DOCK_SERVICE_NONE, DOCK_EQUIPMENT_BENCH, DOCK_SHIPYARD, DOCK_FLEET,
               DOCK_COMMODITY_TRADER, DOCK_ARMS_SUPPLY, DOCK_MISSION_STORE, DOCK_STORAGE, DOCK_REFINERY, DOCK_KILN_DELIVERY } DockService;
typedef enum { STATION_VISIT_LAUNCH, STATION_VISIT_CONTRACTS, STATION_VISIT_TRADER,
               STATION_VISIT_OUTFITTER, STATION_VISIT_ARMS, STATION_VISIT_SHIPYARD,
               STATION_VISIT_FLEET, STATION_VISIT_STORAGE, STATION_VISIT_REFINERY, STATION_VISITS } StationVisit;
typedef struct {
    unsigned ore,quantity,slot;
    bool buy;
    const char *notice;
} CommodityDesk;
typedef struct {
    bool active,launch_page,return_to_missions,contract_map,contract_preview,map_local;
    DockService service;
    OutfitBench bench,dealer,supplies;
    CommodityDesk commodity;
    FleetTransfer exchange;
    MapSite service_port;
    MapSite travel_destination;
    Vec pin_focus,pin_position;
    OverlayTab tab;
    OverlayPage page;
    unsigned setting;
    unsigned rows[OVERLAY_TABS],slot,confirm;
    MiningShip cargo_destination,service_ship,bench_ship;
    unsigned cargo_quantity,cargo_repeat,cargo_slot;
    unsigned refine_recipe,refine_quantity;
    unsigned storage_selection,storage_quantity;
    bool storage_withdraw;
    OverlayPage cargo_parent;
    SaveInfo slots[SAVE_SLOTS];
    const char *notice;
} Overlay;

typedef struct {
    const char *name,*next;
    MapSite site;
    int payout;
    bool report;
} MissionEntry;

unsigned overlay_cargo_limit(const Overlay *overlay,const Game *g);
bool mission_entry(const Game *g,MissionTrack track,MissionEntry *entry);
MissionTrack overlay_mission_at(const Game *g,unsigned row);
bool overlay_game_input(Overlay *overlay,Input in,Game *g,TitleMenu *menu,Checkpoint *checkpoint);
void overlay_select_tab(Overlay *overlay,OverlayTab tab,Game *g,const TitleMenu *menu);
void overlay_open_map(Overlay *overlay,Game *g);
void overlay_visit_station(Overlay *overlay,Game *g,StationVisit visit);
void overlay_open_launch_page(Overlay *overlay,OverlayTab tab,Game *g,const TitleMenu *menu);
void overlay_open_contract_map(Overlay *overlay,Game *g);
void overlay_contract_map_game(const Overlay *overlay,const Game *g,Game *preview);
void overlay_cargo_select(Overlay *overlay,Game *g,unsigned slot);
void overlay_cargo_action(Overlay *overlay,Game *g,OverlayPage action);
unsigned overlay_commodity_limit(const Overlay *overlay,const Game *g);
void overlay_sell_slot(Overlay *overlay,const Game *g,unsigned slot);
void overlay_select_commodity(Overlay *overlay,unsigned ore,bool buy);
void overlay_adjust_shop_quantity(Overlay *overlay,const Game *g,int adjustment);
void overlay_toggle_exchange(Overlay *overlay,const Game *g,unsigned item);
void overlay_storage_select(Overlay *overlay,bool withdraw,unsigned selection);

#endif
