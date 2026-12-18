#include "overlay.h"
#include "mining.h"
#include "fleet.h"

#include <math.h>
#include <stddef.h>

static unsigned step_row(unsigned row,unsigned count,Input in) {
    return (row%count+count+(int)in.down-(int)in.up)%count;
}

bool mission_entry(const Game *g,MissionTrack track,MissionEntry *entry) {
    if (track==TRACK_CHAPTER && chapter_jobs_active(g)) {
        MapSite destination;
        const char *next=chapter_job_hint(g,&destination);
        *entry=(MissionEntry){"First Light at Breakwater",next,destination,0,false};
        return true;
    }
    if (track==TRACK_KILN && g->kiln_delivery==CONTRACT_ACTIVE) {
        bool ready=kiln_delivery_ready(g);
        *entry=(MissionEntry){"Kiln Depot delivery",ready ? "Deliver the materials to Kiln Depot" :
                             "Prepare 2 Ferrite Plate and 2 Copper Wire",ready ? MAP_KILN : MAP_MINING_STATION,
                             KILN_PAYOUT,ready};
        return true;
    }
    if (track==TRACK_CHAPTER && g->stage!=FREE_FLIGHT) {
        const char *next=objective(g->stage);
        if (g->stage==TUG) next=g->tug_lesson<TUG_SECURED ? "Reach and secure the tow" :
            g->tug_lesson<TUG_DOCK_APPROACH ? "Tow the barge through the Cruise Gate" : "Deliver the barge to Dock 3";
        *entry=(MissionEntry){"First Light at Breakwater",next,g->stage==TUG ? MAP_CARGO : MAP_BREAKWATER,0,false};
        return true;
    }
    if (track==TRACK_BOUNTY && (g->contract_status==CONTRACT_ACTIVE || g->contract_status==CONTRACT_REPORT)) {
        ContractOffer job=contract_offer(g->contract_id);
        bool report=g->contract_status==CONTRACT_REPORT;
        *entry=(MissionEntry){job.target,report ? "Report the bounty at Breakwater" : "Disable the bounty target",
                              report ? MAP_BREAKWATER : MAP_BOUNTY,job.payout,report};
        return true;
    }
    if (track==TRACK_MINING && (g->mining.status==CONTRACT_ACTIVE || g->mining.status==CONTRACT_REPORT)) {
        const QuarryRock *rock=&quarry_rocks[g->mining.rock];
        bool report=g->mining.status==CONTRACT_REPORT;
        *entry=(MissionEntry){rock->name,report ? "Deliver the ore to Cinder Works" : "Mine every vein on the marked asteroid",
                              report ? MAP_MINING_STATION : MAP_QUARRY,rock->payout,report};
        return true;
    }
    return false;
}

MissionTrack overlay_mission_at(const Game *g,unsigned row) {
    for (MissionTrack mission=TRACK_CHAPTER;mission<=TRACK_KILN;mission++) {
        MissionEntry entry;
        if (mission_entry(g,mission,&entry) && row--==0) return mission;
    }
    return TRACK_AUTO;
}

static unsigned mission_rows(const Game *g) {
    unsigned count=0;
    while (overlay_mission_at(g,count)!=TRACK_AUTO) count++;
    return count ? count : 1;
}

static void refresh(Overlay *overlay,const TitleMenu *menu) {
    for (unsigned i=0;i<SAVE_SLOTS;i++) overlay->slots[i]=checkpoint_info(menu->directory,i);
}

void overlay_open_map(Overlay *overlay,Game *g) {
    if (g->station_page==STATION_MAP) g->station_page=STATION_HUB;
    if (!g->system_map) g->map_cursor=g->route.plotted ? g->route.destination :
        g->screen==BERTH ? g->docked_at : MAP_BREAKWATER;
    g->system_map=false;
    overlay->active=true;
    overlay->tab=OVERLAY_MAP;
    overlay->map_local=g->route.destination==g->map_cursor && travel_route_nearby(g);
    overlay->page=OVERLAY_LIST;
    overlay->notice=NULL;
}

void overlay_select_tab(Overlay *overlay,OverlayTab tab,Game *g,const TitleMenu *menu) {
    if (tab==overlay->tab && overlay->page==OVERLAY_LIST) return;
    overlay->tab=tab;
    overlay->page=OVERLAY_LIST;
    overlay->notice=NULL;
    if (tab==OVERLAY_OPTIONS) refresh(overlay,menu);
    if (tab==OVERLAY_MAP) overlay_open_map(overlay,g);
}

static void close_overlay(Overlay *overlay) {
    overlay->active=false;
    overlay->launch_page=false;
    overlay->return_to_missions=false;
    overlay->contract_map=false;
    overlay->contract_preview=false;
    overlay->service=DOCK_SERVICE_NONE;
    overlay->page=OVERLAY_LIST;
    overlay->notice=NULL;
}

static bool save(Overlay *overlay,Game *g,TitleMenu *menu,Checkpoint *checkpoint) {
    if (!checkpoint_save_slot(checkpoint,g,menu->directory,overlay->slot)) {
        overlay->notice="Couldn't save to this slot.";
        return false;
    }
    title_select_slot(menu,checkpoint->slot);
    refresh(overlay,menu);
    overlay->notice="Game saved.";
    return true;
}

static void options_input(Overlay *overlay,Input in,Game *g,TitleMenu *menu,Checkpoint *checkpoint) {
    if (overlay->page==OVERLAY_LIST) {
        overlay->rows[OVERLAY_OPTIONS]=step_row(overlay->rows[OVERLAY_OPTIONS],4,in);
        if (!in.accept) return;
        static const OverlayPage pages[]={OVERLAY_SAVE,OVERLAY_LOAD,OVERLAY_SETTINGS,OVERLAY_EXIT};
        OverlayPage page=pages[overlay->rows[OVERLAY_OPTIONS]];
        if (page==OVERLAY_SAVE && !checkpoint_can_save(g)) {
            overlay->notice="Dock at a station to save.";
            return;
        }
        refresh(overlay,menu);
        overlay->page=page;
        overlay->setting=0;
        overlay->slot=checkpoint->slot;
        overlay->confirm=0;
        return;
    }
    if (overlay->page==OVERLAY_SETTINGS) {
        overlay->setting=step_row(overlay->setting,LEVELS+1,in);
        if (in.accept && overlay->setting) {
            menu->notice=NULL;
            title_adjust(menu,overlay->setting);
            overlay->notice=menu->notice;
        } else if (in.accept) {
            g->invert_y=!g->invert_y;
            menu->notice=NULL;
            title_set_pitch(menu,g->invert_y);
            overlay->notice=menu->notice;
        }
        return;
    }
    if (overlay->page==OVERLAY_SAVE || overlay->page==OVERLAY_LOAD) {
        overlay->slot=step_row(overlay->slot,SAVE_SLOTS,in);
        if (!in.accept) return;
        SaveStatus status=overlay->slots[overlay->slot].status;
        if (overlay->page==OVERLAY_SAVE) {
            if (overlay->slot==checkpoint->slot || status==SAVE_EMPTY) save(overlay,g,menu,checkpoint);
            else { overlay->page=OVERLAY_REPLACE; overlay->confirm=0; }
        } else if (status==SAVE_VALID) {
            overlay->page=OVERLAY_RELOAD;
            overlay->confirm=0;
        } else overlay->notice=status==SAVE_EMPTY ? "This slot is empty." : "This save is unreadable.";
        return;
    }

    bool exit=overlay->page==OVERLAY_EXIT;
    overlay->confirm=step_row(overlay->confirm,exit && checkpoint_can_save(g) ? 3 : 2,in);
    if (!in.accept) return;
    if (overlay->confirm==0) {
        overlay->page=exit ? OVERLAY_LIST :
            overlay->page==OVERLAY_REPLACE ? OVERLAY_SAVE : OVERLAY_LOAD;
    } else if (exit) {
        if (overlay->confirm==2 && !save(overlay,g,menu,checkpoint)) return;
        close_overlay(overlay);
        title_open(menu,false);
    } else if (overlay->page==OVERLAY_REPLACE) {
        if (save(overlay,g,menu,checkpoint)) overlay->page=OVERLAY_SAVE;
    } else if (title_load_slot(menu,g,checkpoint,overlay->slot)) {
        close_overlay(overlay);
        *overlay=(Overlay){0};
    } else overlay->notice=menu->notice;
}

static MiningShip cargo_source(const Overlay *overlay,const Game *g) {
    return overlay->service==DOCK_FLEET ? overlay->service_ship : g->mining.ship;
}

unsigned overlay_cargo_limit(const Overlay *overlay,const Game *g) {
    CargoStack stack=cargo_ship_stack(g,cargo_source(overlay,g),overlay->cargo_slot);
    return cargo_move_limit(g,overlay->cargo_destination,stack);
}

static MiningShip next_cargo_destination(const Game *g,MiningShip source,MiningShip from,int direction) {
    for (unsigned i=0;i<MINING_SHIP_COUNT;i++) {
        from=(MiningShip)((from+MINING_SHIP_COUNT+direction)%MINING_SHIP_COUNT);
        if (from!=source && mining_owns_ship(g,from)) return from;
    }
    return MINING_SHIP_COUNT;
}

static unsigned inventory_slot(unsigned slot,Input in) {
    if (in.down && slot+CARGO_COLUMNS<CARGO_SLOTS) return slot+CARGO_COLUMNS;
    if (in.up && slot>=CARGO_COLUMNS) return slot-CARGO_COLUMNS;
    if (in.left && slot%CARGO_COLUMNS) return slot-1;
    if (in.aim_mode && slot%CARGO_COLUMNS<CARGO_COLUMNS-1) return slot+1;
    return slot;
}

void overlay_cargo_select(Overlay *overlay,Game *g,unsigned slot) {
    if (slot>=CARGO_SLOTS) return;
    if (overlay->page==OVERLAY_CARGO_MOVE) {
        if (slot==overlay->cargo_slot) return;
        bool moved=cargo_rearrange(g,cargo_source(overlay,g),overlay->cargo_slot,slot);
        overlay->notice=moved ? "Cargo moved." : "That stack is full.";
        if (!moved) return;
        overlay->page=overlay->cargo_parent;
    } else {
        if (overlay->page!=OVERLAY_LIST && overlay->page!=OVERLAY_FLEET_CARGO) return;
        if (!cargo_ship_stack(g,cargo_source(overlay,g),slot).quantity) return;
        overlay->cargo_parent=overlay->page;
        overlay->page=OVERLAY_CARGO_ACTIONS;
        overlay->notice=NULL;
    }
    overlay->cargo_slot=slot;
    if (overlay->service!=DOCK_FLEET) overlay->rows[OVERLAY_INVENTORY]=slot;
}

void overlay_cargo_action(Overlay *overlay,Game *g,OverlayPage action) {
    if (action==OVERLAY_CARGO_DESTINATION) {
        if (g->screen!=BERTH) return;
        MiningShip source=cargo_source(overlay,g);
        overlay->cargo_destination=next_cargo_destination(g,source,source,1);
        if (overlay->cargo_destination==MINING_SHIP_COUNT) return;
    }
    overlay->page=action;
    overlay->notice=NULL;
}

static void inventory_trade_input(Overlay *overlay,Game *g,Input in) {
    if (in.back) {
        switch (overlay->page) {
            case OVERLAY_CARGO_ACTIONS: overlay->page=overlay->cargo_parent; break;
            case OVERLAY_CARGO_TRANSFER: overlay->page=OVERLAY_CARGO_DESTINATION; break;
            default: overlay->page=OVERLAY_CARGO_ACTIONS; break;
        }
        return;
    }
    if (overlay->page==OVERLAY_CARGO_ACTIONS && g->screen==FLIGHT) {
        if (in.accept) {
            overlay->rows[OVERLAY_INVENTORY]=overlay->cargo_slot;
            overlay->page=OVERLAY_CARGO_MOVE;
        }
        else if (in.alternate) overlay->page=OVERLAY_CARGO_DETAILS;
        return;
    }
    if (overlay->page==OVERLAY_CARGO_MOVE) {
        if (g->screen==FLIGHT) {
            unsigned *selected=&overlay->rows[OVERLAY_INVENTORY];
            *selected=inventory_slot(*selected,in);
            if (in.accept) overlay_cargo_select(overlay,g,*selected);
        }
        return;
    }
    if (overlay->page==OVERLAY_CARGO_DISCARD) {
        if (in.accept && cargo_discard(g,cargo_source(overlay,g),overlay->cargo_slot)) {
            overlay->notice="Cargo discarded.";
            overlay->page=overlay->cargo_parent;
        }
        return;
    }
    if (overlay->page==OVERLAY_CARGO_DESTINATION) {
        int direction=(int)in.down-(int)in.up;
        if (direction) overlay->cargo_destination=next_cargo_destination(g,cargo_source(overlay,g),
                                                                         overlay->cargo_destination,direction);
        if (in.accept && overlay_cargo_limit(overlay,g)) {
            overlay->page=OVERLAY_CARGO_TRANSFER;
            overlay->cargo_quantity=1;
            overlay->cargo_repeat=18;
        } else if (in.accept) overlay->notice="That ship cannot take this stack.";
        return;
    }
    if (overlay->page!=OVERLAY_CARGO_TRANSFER) return;
    unsigned limit=overlay_cargo_limit(overlay,g);
    int delta=(int)in.aim_mode-(int)in.left;
    int held=(int)in.hold_right-(int)in.hold_left;
    if (delta || !held) overlay->cargo_repeat=18;
    else if (overlay->cargo_repeat>0 && --overlay->cargo_repeat==0) {
        delta=held;
        overlay->cargo_repeat=6;
    }
    if (delta<0 && overlay->cargo_quantity>1) overlay->cargo_quantity--;
    if (delta>0 && overlay->cargo_quantity<limit) overlay->cargo_quantity++;
    if (in.alternate) overlay->cargo_quantity=limit;
    if (!in.accept) return;
    bool moved=cargo_move_stack(g,cargo_source(overlay,g),overlay->cargo_slot,
                               overlay->cargo_destination,overlay->cargo_quantity);
    overlay->notice=moved ? "Cargo transferred." : "Cargo transfer unavailable.";
    overlay->page=overlay->cargo_parent;
}

static void inventory_input(Overlay *overlay,Game *g,Input in) {
    unsigned *slot=&overlay->rows[OVERLAY_INVENTORY];
    *slot=inventory_slot(*slot,in);
    if (in.accept) overlay_cargo_select(overlay,g,*slot);
    else if (in.alternate && g->screen==BERTH && cargo_stack_at(g,*slot).quantity) {
        overlay->cargo_slot=*slot;
        overlay->cargo_parent=OVERLAY_LIST;
        overlay_cargo_action(overlay,g,OVERLAY_CARGO_DESTINATION);
    }
}

static MiningShip adjacent_ship(const Game *g,MiningShip ship,int direction,bool catalog) {
    for (unsigned i=0;i<MINING_SHIP_COUNT;i++) {
        ship=(MiningShip)((ship+MINING_SHIP_COUNT+direction)%MINING_SHIP_COUNT);
        if (catalog ? shipyard_stocks(g->docked_at,ship) : mining_owns_ship(g,ship)) return ship;
    }
    return ship;
}

void overlay_open_launch_page(Overlay *overlay,OverlayTab tab,Game *g,const TitleMenu *menu) {
    overlay_visit_station(overlay,g,STATION_VISIT_LAUNCH);
    overlay->active=true;
    overlay->launch_page=true;
    overlay->page=OVERLAY_LIST;
    if (tab==OVERLAY_MAP) overlay_open_map(overlay,g);
    else {
        overlay->tab=tab;
        if (tab==OVERLAY_OPTIONS) refresh(overlay,menu);
    }
}

void overlay_open_contract_map(Overlay *overlay,Game *g) {
    bool mining=g->docked_at==MAP_MINING_STATION;
    ContractStatus status=mining ? g->mining.status : g->contract_status;
    overlay_open_map(overlay,g);
    overlay->contract_map=true;
    overlay->contract_preview=status!=CONTRACT_ACTIVE && status!=CONTRACT_REPORT;
    if (status==CONTRACT_REPORT) g->map_cursor=g->docked_at;
    else g->map_cursor=mining ? MAP_QUARRY : MAP_BOUNTY;
    overlay->map_local=!overlay->contract_preview && g->route.destination==g->map_cursor && travel_route_nearby(g);
}

void overlay_contract_map_game(const Overlay *overlay,const Game *g,Game *preview) {
    *preview=*g;
    if (!overlay->contract_preview) return;
    if (g->docked_at==MAP_MINING_STATION) {
        preview->mining.status=CONTRACT_ACTIVE;
        preview->mining.rock=mining_listing_rock(g->mining.row);
    } else {
        preview->contract_status=CONTRACT_ACTIVE;
        preview->contract_id=board_offer(g,g->contract_cursor).id;
    }
}

void overlay_visit_station(Overlay *overlay,Game *g,StationVisit visit) {
    if (g->screen!=BERTH || g->cinematic.id!=SCENE_NONE || g->handoff!=SCENE_NONE) return;
    if (g->stage!=FREE_FLIGHT && visit!=STATION_VISIT_LAUNCH &&
        visit!=STATION_VISIT_OUTFITTER && visit!=STATION_VISIT_TRADER && visit!=STATION_VISIT_ARMS) return;
    bool cinder=g->docked_at==MAP_MINING_STATION;
    if (overlay->service_port!=g->docked_at || !overlay->dealer.x) {
        overlay->service_port=g->docked_at;
        overlay->bench=outfitter_bench_begin();
        overlay->dealer=outfitter_dealer_begin(g);
        overlay->commodity=(CommodityDesk){.buy=true,.quantity=1,.slot=CARGO_SLOTS};
    }
    if (overlay->bench_ship!=g->mining.ship) {
        overlay->bench=outfitter_bench_begin();
        overlay->dealer=outfitter_dealer_begin(g);
        overlay->bench_ship=g->mining.ship;
        overlay->commodity=(CommodityDesk){.buy=true,.quantity=1,.slot=CARGO_SLOTS};
    }
    close_overlay(overlay);
    g->system_map=false;
    station_open(g,STATION_OPS);
    if (g->stage==COLLECT) g->station_page=STATION_OPS;
    switch (visit) {
        case STATION_VISIT_CONTRACTS:
            if (g->docked_at==MAP_KILN) { overlay->service=DOCK_KILN_DELIVERY; break; }
            if (g->chapter_jobs==CHAPTER_TOWING && tow_board_available(g)) {
                game_open_tow_board(g);
                break;
            }
            station_open(g,cinder ? STATION_MINING : STATION_CONTRACTS);
            if (cinder) g->mining.tab=MINING_CONTRACTS;
            break;
        case STATION_VISIT_REFINERY:
            if (cinder) { overlay->service=DOCK_REFINERY; overlay->refine_quantity=1; }
            break;
        case STATION_VISIT_TRADER:
            if (g->stage==FREE_FLIGHT) overlay->service=DOCK_COMMODITY_TRADER;
            else {
                overlay->supplies=outfitter_mission_store(g);
                overlay->service=DOCK_MISSION_STORE;
            }
            break;
        case STATION_VISIT_OUTFITTER:
            overlay->service=DOCK_EQUIPMENT_BENCH;
            break;
        case STATION_VISIT_SHIPYARD:
            overlay->service=DOCK_SHIPYARD;
            overlay->service_ship=adjacent_ship(g,COURIER_SHIP,1,true);
            break;
        case STATION_VISIT_FLEET:
            overlay->service=DOCK_FLEET;
            overlay->service_ship=g->mining.ship;
            break;
        case STATION_VISIT_STORAGE:
            overlay->service=DOCK_STORAGE;
            overlay_storage_select(overlay,false,0);
            break;
        case STATION_VISIT_ARMS:
            overlay->service=DOCK_ARMS_SUPPLY;
            break;
        default: break;
    }
}

void overlay_select_commodity(Overlay *overlay,unsigned ore,bool buy) {
    if (!cargo_material(ore)) return;
    overlay->commodity=(CommodityDesk){.ore=ore,.buy=buy,.quantity=1,.slot=CARGO_SLOTS};
}

void overlay_sell_slot(Overlay *overlay,const Game *g,unsigned slot) {
    CargoStack stack=cargo_stack_at(g,slot);
    if (!stack.quantity) return;
    unsigned ore=cargo_material(stack.item) ? stack.item : overlay->commodity.ore;
    overlay_select_commodity(overlay,ore,false);
    overlay->commodity.slot=slot;
}

unsigned overlay_commodity_limit(const Overlay *overlay,const Game *g) {
    const CommodityDesk *desk=&overlay->commodity;
    unsigned count=commodity_limit(g,desk->ore,desk->buy);
    if (desk->buy || desk->slot>=CARGO_SLOTS) return count;
    CargoStack stack=cargo_stack_at(g,desk->slot);
    if (!stack.quantity || stack.item!=desk->ore) return 0;
    return count<stack.quantity ? count : stack.quantity;
}

static unsigned shop_quantity_adjusted(unsigned quantity,unsigned limit,int adjustment) {
    if (!limit) return 0;
    if (adjustment>=2) return 1+((limit-1)*(unsigned)(adjustment-2)+4)/8;
    if (!adjustment) return limit;
    return (unsigned)clamp((float)((int)quantity+adjustment),1,(float)limit);
}

void overlay_adjust_shop_quantity(Overlay *overlay,const Game *g,int adjustment) {
    if (overlay->service==DOCK_STORAGE) {
        unsigned limit=storage_transfer_limit(g,overlay->storage_withdraw,overlay->storage_selection);
        if (limit) overlay->storage_quantity=shop_quantity_adjusted(overlay->storage_quantity,limit,adjustment);
        return;
    }
    if (overlay->service==DOCK_COMMODITY_TRADER) {
        CommodityDesk *desk=&overlay->commodity;
        unsigned limit=overlay_commodity_limit(overlay,g);
        if (limit) {
            desk->quantity=shop_quantity_adjusted(desk->quantity,limit,adjustment);
            desk->notice=NULL;
        }
        return;
    }
    OutfitBench *shop=overlay->service==DOCK_MISSION_STORE ? &overlay->supplies : &overlay->dealer;
    unsigned limit=outfitter_dealer_limit(shop,g);
    if (!limit) return;
    shop->quantity=shop_quantity_adjusted(shop->quantity,limit,adjustment);
    shop->notice=NULL;
}

void overlay_storage_select(Overlay *overlay,bool withdraw,unsigned selection) {
    overlay->storage_withdraw=withdraw;
    overlay->storage_selection=selection;
    overlay->storage_quantity=1;
    overlay->notice=NULL;
}

static void storage_input(Overlay *overlay,Game *g,Input in) {
    if (in.back) close_overlay(overlay);
    else if (in.accept) {
        bool moved=storage_transfer(g,overlay->storage_withdraw,overlay->storage_selection,overlay->storage_quantity);
        overlay->notice=moved ? (overlay->storage_withdraw ? "Moved to ship hold." : "Stored.") : "Transfer unavailable.";
        overlay->storage_quantity=1;
    }
}

static void commodity_input(Overlay *overlay,Game *g,Input in) {
    CommodityDesk *desk=&overlay->commodity;
    if (in.back) { close_overlay(overlay); return; }
    if (in.accept) {
        bool traded=!desk->buy && desk->slot<CARGO_SLOTS ? cargo_sell_stack(g,desk->slot,desk->quantity) :
                    commodity_trade(g,desk->ore,desk->quantity,desk->buy);
        desk->notice=traded ? (desk->buy ? "Cargo bought." : "Cargo sold.") : "Trade unavailable.";
        desk->quantity=1;
    }
}

static void fleet_input(Overlay *overlay,Game *g,Input in) {
    if (overlay->page!=OVERLAY_FLEET_CARGO && overlay->page!=OVERLAY_LIST) {
        inventory_trade_input(overlay,g,in);
        return;
    }
    if (in.back) {
        if (overlay->page==OVERLAY_FLEET_CARGO) overlay->page=OVERLAY_LIST;
        else close_overlay(overlay);
        return;
    }
    if (in.alternate)
        overlay->page=overlay->page==OVERLAY_FLEET_CARGO ? OVERLAY_LIST : OVERLAY_FLEET_CARGO;
    int direction=(int)in.down-(int)in.up;
    if (direction) {
        overlay->service_ship=adjacent_ship(g,overlay->service_ship,direction,false);
        overlay->notice=NULL;
    }
    if (in.accept && fleet_board(g,overlay->service_ship)) {
        overlay->rows[OVERLAY_INVENTORY]=0;
        overlay->notice="Ship ready to launch.";
    }
}

static void shipyard_input(Overlay *overlay,Game *g,Input in) {
    if (in.back) {
        if (overlay->page==OVERLAY_SHIP_PURCHASE || overlay->page==OVERLAY_SHIP_BUY) {
            overlay->page=OVERLAY_LIST;
            overlay->notice=NULL;
        } else close_overlay(overlay);
        return;
    }
    if (in.up || in.down || in.accept) overlay->notice=NULL;
    if (overlay->page==OVERLAY_SHIP_BUY) {
        if (in.accept) {
            if (fleet_purchase(g,overlay->service_ship)) {
                overlay->notice="Added to Fleet.";
                overlay->page=OVERLAY_LIST;
            } else overlay->notice="Purchase unavailable.";
        }
        return;
    }
    if (overlay->page==OVERLAY_SHIP_PURCHASE) {
        if (in.accept) {
            if (fleet_exchange_purchase(g,overlay->service_ship,overlay->exchange)) {
                overlay->rows[OVERLAY_INVENTORY]=0;
                overlay->notice="Exchange complete. New ship aboard.";
                overlay->page=OVERLAY_LIST;
            } else overlay->notice="Purchase unavailable.";
        }
        return;
    }

    int direction=(int)in.down-(int)in.up;
    if (direction) overlay->service_ship=adjacent_ship(g,overlay->service_ship,direction,true);
    if (in.alternate && !mining_owns_ship(g,overlay->service_ship))
        overlay->page=OVERLAY_SHIP_BUY;
    if (in.accept && !mining_owns_ship(g,overlay->service_ship)) {
        overlay->exchange=fleet_exchange_default(g);
        overlay->page=OVERLAY_SHIP_PURCHASE;
    }
}

void overlay_toggle_exchange(Overlay *overlay,const Game *g,unsigned item) {
    if (overlay->service!=DOCK_SHIPYARD || overlay->page!=OVERLAY_SHIP_PURCHASE ||
        item>=ITEM_COUNT+MINING_ROCKS) return;
    FleetExchange preview;
    if (!fleet_exchange_preview(g,overlay->service_ship,overlay->exchange,&preview)) return;
    FleetTransfer transfer=overlay->exchange;
    if (item<ITEM_COUNT) {
        unsigned bit=1u<<item;
        if (!(g->owned&bit) || items[item].price<=0) return;
        if (transfer.gear&bit) {
            transfer.gear&=~bit;
            transfer.sell_gear|=bit;
        } else if (transfer.sell_gear&bit) transfer.sell_gear&=~bit;
        else if (preview.gear_available&bit) transfer.gear|=bit;
        else transfer.sell_gear|=bit;
    } else if (preview.cargo_available&(1u<<(item-ITEM_COUNT))) transfer.cargo^=1u<<(item-ITEM_COUNT);
    overlay->exchange=transfer;
    overlay->notice=NULL;
}

bool overlay_game_input(Overlay *overlay,Input in,Game *g,TitleMenu *menu,Checkpoint *checkpoint) {
    if (overlay->service!=DOCK_SERVICE_NONE) {
        if (in.pause) {
            overlay_visit_station(overlay,g,STATION_VISIT_LAUNCH);
        } else if (overlay->service==DOCK_REFINERY || overlay->service==DOCK_KILN_DELIVERY) {
            if (in.back) close_overlay(overlay);
        } else if (overlay->service==DOCK_STORAGE) storage_input(overlay,g,in);
        else if (overlay->service==DOCK_COMMODITY_TRADER) commodity_input(overlay,g,in);
        else if (overlay->service==DOCK_ARMS_SUPPLY || overlay->service==DOCK_MISSION_STORE) {
            if (in.back) close_overlay(overlay);
            else if (in.accept) outfitter_dealer_commit(overlay->service==DOCK_MISSION_STORE ?
                                                        &overlay->supplies : &overlay->dealer,g);
        } else if (overlay->service==DOCK_FLEET) fleet_input(overlay,g,in);
        else if (overlay->service==DOCK_SHIPYARD) shipyard_input(overlay,g,in);
        else {
            if (!outfitter_bench_input(&overlay->bench,g,in)) close_overlay(overlay);
        }
        return true;
    }
    if (!overlay->active) {
        if (g->cinematic.id!=SCENE_NONE || (g->screen!=FLIGHT && g->screen!=BERTH)) return false;
        if (g->system_map) {
            overlay_open_map(overlay,g);
            return true;
        }
        if (g->screen==BERTH && g->handoff==SCENE_NONE && g->station_page==STATION_EXCHANGE) {
            overlay_visit_station(overlay,g,STATION_VISIT_TRADER);
            return true;
        }
        bool at_cinder=g->station_page==STATION_MINING && g->docked_at==MAP_MINING_STATION;
        if (g->screen==BERTH && in.back && (g->station_page==STATION_CONTRACTS || at_cinder)) {
            overlay_visit_station(overlay,g,STATION_VISIT_LAUNCH);
            return true;
        }
        bool at_breakwater=g->station_page==STATION_HUB && g->docked_at==MAP_BREAKWATER;
        if (g->screen==BERTH && g->handoff==SCENE_NONE && in.accept && !in.pause) {
            if ((at_breakwater && g->station_service==STATION_OUTFITTER) ||
                (at_cinder && g->mining.tab==MINING_FITTINGS)) {
                overlay->service=DOCK_EQUIPMENT_BENCH;
                overlay->bench=outfitter_bench_begin();
                return true;
            }
            if (fleet_docked(g)) {
                bool catalog=(at_breakwater && g->station_service==STATION_SHIPYARD) ||
                             (at_cinder && g->mining.tab==MINING_VESSELS);
                bool fleet=(at_breakwater && g->station_service==STATION_FLEET) ||
                           (at_cinder && g->mining.tab==MINING_FLEET);
                if (catalog || fleet) {
                    overlay->service=catalog ? DOCK_SHIPYARD : DOCK_FLEET;
                    overlay->service_ship=catalog ? PROSPECTOR_SHIP : g->mining.ship;
                    if (catalog && mining_owns_ship(g,overlay->service_ship))
                        overlay->service_ship=adjacent_ship(g,overlay->service_ship,1,true);
                    overlay->page=OVERLAY_LIST;
                    overlay->notice=NULL;
                    return true;
                }
            }
        }
        bool station_cargo=cargo_can_trade(g) && at_cinder && g->mining.tab==MINING_CARGO && in.accept;
        if (station_cargo) { overlay_visit_station(overlay,g,STATION_VISIT_TRADER); return true; }
        if (!in.pause) return false;
        if (g->screen==BERTH && g->handoff==SCENE_NONE) {
            overlay_visit_station(overlay,g,STATION_VISIT_LAUNCH);
            return true;
        }
        overlay->active=true;
        overlay->page=OVERLAY_LIST;
        overlay->notice=NULL;
        refresh(overlay,menu);
        return true;
    }
    if (in.up || in.down || in.accept || in.alternate || in.back || in.tab_left || in.tab_right)
        overlay->notice=NULL;
    if (in.pause) { close_overlay(overlay); return true; }
    if (overlay->page==OVERLAY_MAP_PIN) {
        float span;
        Vec center=sector_map_center(overlay->map_local,overlay->pin_focus,&span);
        float x=in.x*.012f + ((int)(in.hold_right || in.aim_mode)-(int)(in.hold_left || in.left))*.008f;
        float z=-in.y*.012f + ((int)(in.hold_up || in.up)-(int)(in.hold_down || in.down))*.008f;
        overlay->pin_position.x=clamp(overlay->pin_position.x+x*span,center.x-.49f*span,center.x+.49f*span);
        overlay->pin_position.z=clamp(overlay->pin_position.z+z*span,center.z-.49f*span,center.z+.49f*span);
        if (in.back) overlay->page=OVERLAY_LIST;
        else if (in.accept) {
            if (place_personal_waypoint(g,overlay->pin_position)) {
                overlay->page=OVERLAY_LIST;
                overlay->notice=length(sub(overlay->pin_position,g->personal_pin))>1 ?
                    "Waypoint moved clear of nearby geometry." : "Personal route plotted.";
            } else overlay->notice="No clear route. Move the pin to open space.";
        }
        return true;
    }
    if (overlay->page==OVERLAY_TRAVEL_CONFIRM) {
        if (in.up || in.down || in.left || in.aim_mode) overlay->confirm=1-overlay->confirm;
        if (in.back || in.accept) {
            overlay->page=OVERLAY_LIST;
            if (in.accept && !in.back && overlay->confirm) {
                if (g->map_cursor==overlay->travel_destination &&
                    game_map_input(g,(Input){.alternate=true})) close_overlay(overlay);
                else overlay->notice="This route is no longer available.";
            }
        }
        return true;
    }
    if (overlay->tab==OVERLAY_INVENTORY && overlay->page!=OVERLAY_LIST) {
        inventory_trade_input(overlay,g,in);
        return true;
    }
    if (in.back) {
        if (overlay->page==OVERLAY_REPLACE || overlay->page==OVERLAY_RELOAD)
            overlay->page=overlay->page==OVERLAY_REPLACE ? OVERLAY_SAVE : OVERLAY_LOAD;
        else if (overlay->page!=OVERLAY_LIST) overlay->page=OVERLAY_LIST;
        else if (overlay->return_to_missions) {
            overlay->return_to_missions=false;
            overlay->tab=OVERLAY_MISSIONS;
        } else close_overlay(overlay);
        return true;
    }
    int direction=(int)in.tab_right-(int)in.tab_left;
    if (direction && !overlay->launch_page && !overlay->contract_map) {
        OverlayTab tab=(OverlayTab)((overlay->tab+OVERLAY_TABS+direction)%OVERLAY_TABS);
        overlay_select_tab(overlay,tab,g,menu);
        return true;
    }
    if (overlay->tab==OVERLAY_MAP) {
        if (in.aim_mode) overlay->map_local=!overlay->map_local;
        if (overlay->contract_preview) return true;
        if (g->stage==FREE_FLIGHT && !g->gate_transit.active &&
            (g->handoff==SCENE_NONE || g->handoff==SCENE_ARRIVAL)) {
            if (in.left) {
                overlay->pin_focus=system_site(g,g->map_cursor).position;
                Vec origin=g->screen==BERTH ? docked_position(g) : g->position;
                float span;
                Vec center=sector_map_center(overlay->map_local,overlay->pin_focus,&span);
                Vec anchor=g->has_personal_pin ? g->personal_pin : origin;
                overlay->pin_position=vec(clamp(anchor.x,center.x-.48f*span,center.x+.48f*span),
                                          PERSONAL_PIN_HEIGHT,clamp(anchor.z,center.z-.48f*span,center.z+.48f*span));
                overlay->page=OVERLAY_MAP_PIN;
                return true;
            }
            if (in.launch && g->route.plotted) {
                clear_travel_route(g);
                overlay->notice="Route cleared.";
                return true;
            }
        }
        if (in.alternate) {
            if (g->stage!=FREE_FLIGHT) overlay->notice="Auto Travel unlocks after Chapter 1.";
            else if (!g->route.plotted || g->route.destination!=g->map_cursor)
                overlay->notice="Plot a route to the selected destination first.";
            else if (g->screen==BERTH && g->docked_at==g->map_cursor)
                overlay->notice="You are already docked here.";
            else if (g->route.active)
                close_overlay(overlay);
            else if (!auto_travel_available(g))
                overlay->notice="Auto Travel is unavailable right now.";
            else {
                overlay->travel_destination=g->route.destination;
                overlay->confirm=0;
                overlay->page=OVERLAY_TRAVEL_CONFIRM;
            }
        } else if (in.accept && g->gate_transit.active) {
            overlay->notice="Plot a route after exiting the Cruise Gate.";
        } else {
            game_map_input(g,in);
            if (in.accept && g->handoff==SCENE_ARRIVAL && g->route.plotted && g->route.destination==g->map_cursor)
                overlay->notice="Route ready after docking.";
        }
        if (overlay->active && in.accept && g->route.destination==g->map_cursor && travel_route_nearby(g))
            overlay->map_local=true;
    } else if (overlay->tab==OVERLAY_OPTIONS) {
        options_input(overlay,in,g,menu,checkpoint);
    } else if (overlay->tab==OVERLAY_INVENTORY) {
        inventory_input(overlay,g,in);
    } else {
        unsigned *row=&overlay->rows[OVERLAY_MISSIONS];
        *row=step_row(*row,mission_rows(g),in);
        MissionTrack track=overlay_mission_at(g,*row);
        MissionEntry entry;
        if (mission_entry(g,track,&entry)) {
            if (in.accept) g->tracked=g->tracked==track ? TRACK_AUTO : track;
            if (in.alternate) {
                overlay_open_map(overlay,g);
                g->map_cursor=entry.site;
                overlay->return_to_missions=overlay->launch_page;
            }
        }
    }
    return true;
}
