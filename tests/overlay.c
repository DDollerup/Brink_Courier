#include "overlay.h"
#include "mining.h"
#include "fleet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Line %d: %s\n",__LINE__,#condition); exit(1); } } while (0)

static Game game;
static TitleMenu menu;
static Checkpoint save;
static Overlay overlay;
static void input(Input keys) {
    if (!overlay_game_input(&overlay,keys,&game,&menu,&save))
        game_step(&game,keys,1.0f/60);
}

static void bench_click(BenchControlKind kind,unsigned id) {
    OutfitBench *bench=&overlay.bench;
    BenchControl controls[BENCH_MAX_CONTROLS];
    unsigned count=outfitter_bench_controls(bench,&game,controls);
    for (unsigned i=0;i<count;i++) if (controls[i].kind==kind && controls[i].id==id) {
        bench->x=controls[i].x+controls[i].w/2;
        bench->y=controls[i].y+controls[i].h/2;
        input((Input){.accept=true});
        return;
    }
    fprintf(stderr,"Missing bench control %d/%u, selected %d/%u\n",kind,id,bench->selection,bench->id);
    CHECK(false);
}

int main(void) {
    char path[]="/tmp/brink-overlay-XXXXXX";
    CHECK(mkdtemp(path)!=NULL);
    game_new(&game);
    game.stage=FREE_FLIGHT;
    game.sold=true;
    game.docked_at=game.dock_target=MAP_MINING_STATION;
    game.station_page=STATION_MINING;
    game.mining=(MiningState){.ship=PROSPECTOR_SHIP,.laser=BEAM_LASER,.owned_ships=2,.owned_lasers=2,
                              .status=CONTRACT_ACTIVE};
    game.mining.hold[PROSPECTOR_SHIP].ore[0]=4;
    Game original=game;
    original.credits=386;
    Checkpoint guard;
    CHECK(checkpoint_create(&guard,&original,path,0));
    CHECK(checkpoint_create(&save,&game,path,1));
    title_init(&menu,path);
    menu.active=false;

    input((Input){.pause=true});
    CHECK(!overlay.active && game.station_page==STATION_OPS);
    overlay_open_launch_page(&overlay,OVERLAY_INVENTORY,&game,&menu);
    CHECK(overlay.active && overlay.launch_page && overlay.tab==OVERLAY_INVENTORY && game.screen==BERTH);
    unsigned clock=game.world_seconds;
    for (unsigned frame=0;frame<180;frame++) input((Input){0});
    CHECK(clock==game.world_seconds);
    input((Input){.back=true});
    CHECK(!overlay.active && game.station_page==STATION_OPS);
    overlay_open_launch_page(&overlay,OVERLAY_MISSIONS,&game,&menu);
    CHECK(overlay.tab==OVERLAY_MISSIONS);
    input((Input){.accept=true});
    CHECK(game.tracked==TRACK_MINING && !game.route.plotted);
    input((Input){.alternate=true});
    CHECK(overlay.tab==OVERLAY_MAP && game.map_cursor==MAP_QUARRY && !game.route.plotted);
    input((Input){.accept=true});
    CHECK(game.route.plotted && game.route.destination==MAP_QUARRY && overlay.map_local);
    Vec path_points[TRAVEL_ROUTE_POINTS];
    unsigned count=travel_route_points(&game,path_points);
    CHECK(count>=2 && !game.route.count && route_distance(&game)>0);
    CHECK(length(sub(path_points[0],docked_position(&game)))<1 &&
          length(sub(path_points[count-1],system_site(&game,MAP_QUARRY).position))<1);
    input((Input){.aim_mode=true});
    CHECK(!overlay.map_local && game.route.destination==MAP_QUARRY && game.map_cursor==MAP_QUARRY);
    input((Input){.aim_mode=true});
    CHECK(overlay.map_local && game.route.plotted);
    input((Input){.alternate=true});
    CHECK(overlay.page==OVERLAY_TRAVEL_CONFIRM && !overlay.confirm && game.screen==BERTH);
    CHECK(overlay.travel_destination==MAP_QUARRY && !game.route.active);
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_LIST && game.screen==BERTH && !game.route.active);
    game.map_cursor=MAP_SALVAGE;
    input((Input){.alternate=true});
    CHECK(overlay.page==OVERLAY_LIST && game.route.destination==MAP_QUARRY && !game.route.active);
    game.map_cursor=MAP_QUARRY;
    input((Input){.alternate=true});
    Game saved_game=game;
    Overlay saved_overlay=overlay;
    input((Input){.down=true});
    input((Input){.accept=true});
    CHECK(!overlay.active && game.screen==FLIGHT && game.route.active &&
          game.route.destination==MAP_QUARRY && game.cinematic.id==SCENE_DEPARTURE);
    game=saved_game;
    overlay=saved_overlay;
    input((Input){.back=true});
    CHECK(overlay.tab==OVERLAY_MAP && overlay.map_local && overlay.page==OVERLAY_LIST);
    input((Input){.left=true});
    CHECK(overlay.page==OVERLAY_MAP_PIN && game.route.destination==MAP_QUARRY);
    input((Input){.hold_right=true});
    input((Input){.back=true});
    CHECK(overlay.page==OVERLAY_LIST && game.route.destination==MAP_QUARRY && !game.has_personal_pin);
    input((Input){.left=true});
    for (unsigned frame=0;frame<9;frame++) input((Input){.hold_right=true});
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_LIST && game.route.destination==MAP_PERSONAL && game.has_personal_pin);
    CHECK(checkpoint_update(&save,&game,path));
    Game reloaded;
    game_new(&reloaded);
    CHECK(checkpoint_load_slot(&save,&reloaded,path,1));
    CHECK(reloaded.has_personal_pin && reloaded.route.plotted && !reloaded.route.active);
    CHECK(reloaded.route.destination==MAP_PERSONAL && length(sub(reloaded.personal_pin,game.personal_pin))<2);
    input((Input){.launch=true});
    CHECK(!game.route.plotted && game.has_personal_pin);
    input((Input){.back=true});
    CHECK(overlay.tab==OVERLAY_MISSIONS && overlay.launch_page);
    input((Input){.back=true});
    overlay_open_launch_page(&overlay,OVERLAY_OPTIONS,&game,&menu);
    CHECK(overlay.tab==OVERLAY_OPTIONS);
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_SAVE && overlay.slot==1);
    unsigned generation=save.generation;
    input((Input){.accept=true});
    CHECK(save.generation==generation+1 && !strcmp(overlay.notice,"Game saved."));
    input((Input){.up=true});
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_REPLACE && save.slot==1);
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_SAVE && checkpoint_info(path,0).credits==386);
    input((Input){.pause=true});
    CHECK(!overlay.active && game.screen==BERTH);

    input((Input){.launch=true});
    CHECK(game.screen==FLIGHT);
    CHECK(game.cinematic.id==SCENE_DEPARTURE);
    input((Input){.back=true});
    input((Input){.pause=true});
    CHECK(overlay.active && overlay.tab==OVERLAY_OPTIONS);
    generation=save.generation;
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_LIST && save.generation==generation);
    CHECK(overlay.notice && strstr(overlay.notice,"Dock"));
    Vec position=game.position;
    unsigned flight_clock=game.world_seconds;
    float clock_fraction=game.clock_fraction;
    for (unsigned frame=0;frame<180;frame++) input((Input){.fire=true,.faster=true,.x=.8f});
    CHECK(game.position.x==position.x && game.position.z==position.z &&
          game.world_seconds==flight_clock && game.clock_fraction==clock_fraction);
    input((Input){.down=true,.accept=true});
    CHECK(overlay.page==OVERLAY_LOAD && overlay.slot==1);
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_RELOAD);
    input((Input){.down=true,.accept=true});
    CHECK(!overlay.active && !menu.active && game.screen==BERTH && game.mining.hold[PROSPECTOR_SHIP].ore[0]==4);
    overlay_open_launch_page(&overlay,OVERLAY_OPTIONS,&game,&menu);
    CHECK(overlay.tab==OVERLAY_OPTIONS);
    for (int i=0;i<3;i++) input((Input){.down=true});
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_EXIT);
    input((Input){.up=true,.accept=true});
    CHECK(menu.active && menu.page==TITLE_HOME && !overlay.active && save.generation==generation+1);
    menu.active=false;
    game.screen=BERTH;
    game.docked_at=MAP_MINING_STATION;
    game.mining=(MiningState){.ship=DRIFTER_SHIP,.owned_ships=6,.tab=MINING_CARGO};
    game.mining.hold[DRIFTER_SHIP]=(CargoHold){.ore={8,0,24}};
    game.mining.hold[COURIER_SHIP].ore[1]=3;
    game.mining.hold[PROSPECTOR_SHIP].ore[1]=18;
    CHECK(cargo_stack_count(&game)==3 && cargo_stack_at(&game,1).quantity==20 &&
          cargo_stack_at(&game,2).quantity==4);
    CHECK(cargo_weight_kg(&game,DRIFTER_SHIP)==4000 && cargo_free_kg(&game,PROSPECTOR_SHIP)==0);
    overlay_open_launch_page(&overlay,OVERLAY_INVENTORY,&game,&menu);
    CHECK(overlay.active && overlay.tab==OVERLAY_INVENTORY);
    input((Input){.alternate=true});
    CHECK(overlay.page==OVERLAY_CARGO_DESTINATION && overlay_cargo_limit(&overlay,&game)==2);
    input((Input){.down=true,.accept=true});
    CHECK(overlay.page==OVERLAY_CARGO_DESTINATION && overlay_cargo_limit(&overlay,&game)==0);
    input((Input){.up=true,.accept=true});
    CHECK(overlay.page==OVERLAY_CARGO_TRANSFER && overlay.cargo_quantity==1);
    input((Input){.alternate=true});
    CHECK(overlay.cargo_quantity==2);
    input((Input){.left=true,.accept=true});
    CHECK(game.mining.hold[COURIER_SHIP].ore[0]==1 && game.mining.hold[DRIFTER_SHIP].ore[0]==7);
    overlay_visit_station(&overlay,&game,STATION_VISIT_TRADER);
    CHECK(!overlay.active && overlay.service==DOCK_COMMODITY_TRADER);
    overlay_select_commodity(&overlay,2,false);
    overlay_adjust_shop_quantity(&overlay,&game,1);
    overlay_adjust_shop_quantity(&overlay,&game,1);
    CHECK(overlay.commodity.quantity==3);
    int balance=game.credits;
    overlay_visit_station(&overlay,&game,STATION_VISIT_OUTFITTER);
    CHECK(overlay.service==DOCK_EQUIPMENT_BENCH && game.credits==balance);
    overlay_visit_station(&overlay,&game,STATION_VISIT_TRADER);
    CHECK(overlay.commodity.ore==2 && !overlay.commodity.buy && overlay.commodity.quantity==3);
    game.mining.status=CONTRACT_ACTIVE;
    game.mining.rock=2;
    input((Input){.accept=true});
    CHECK(game.credits==balance && game.mining.hold[DRIFTER_SHIP].ore[2]==24);
    game.mining.status=CONTRACT_NONE;
    overlay_adjust_shop_quantity(&overlay,&game,1);
    overlay_adjust_shop_quantity(&overlay,&game,1);
    input((Input){.accept=true});
    CHECK(game.credits==balance+30 && game.mining.hold[DRIFTER_SHIP].ore[2]==21 &&
          cargo_stack_at(&game,2).quantity==1);
    overlay_visit_station(&overlay,&game,STATION_VISIT_FLEET);
    input((Input){.alternate=true});
    overlay_cargo_select(&overlay,&game,2);
    CHECK(overlay.page==OVERLAY_CARGO_ACTIONS);
    overlay_cargo_action(&overlay,&game,OVERLAY_CARGO_MOVE);
    overlay_cargo_select(&overlay,&game,17);
    CHECK(overlay.page==OVERLAY_FLEET_CARGO && cargo_stack_at(&game,17).quantity==1 &&
          !cargo_stack_at(&game,2).quantity);
    CHECK(checkpoint_save_slot(&save,&game,path,1));
    Game loaded;
    Checkpoint copy;
    CHECK(checkpoint_load_slot(&copy,&loaded,path,1));
    CHECK(cargo_weight_kg(&loaded,PROSPECTOR_SHIP)==4500 &&
          cargo_weight_kg(&loaded,DRIFTER_SHIP)==3500 &&
          loaded.mining.hold[COURIER_SHIP].ore[0]==1 && loaded.credits==balance+30 && cargo_stack_at(&loaded,17).quantity==1);
    overlay_visit_station(&overlay,&game,STATION_VISIT_TRADER);
    overlay_select_commodity(&overlay,2,true);
    int paid=game.credits;
    input((Input){.accept=true});
    CHECK(game.credits==paid-10 && game.mining.hold[DRIFTER_SHIP].ore[2]==22);
    game_new(&game);
    overlay=(Overlay){0};
    game.stage=FREE_FLIGHT;
    game.sold=true;
    game.credits=3000;
    game.docked_at=MAP_BREAKWATER;
    game.station_page=STATION_HUB;
    game.station_service=STATION_SHIPYARD;
    game.loadout[SHIELD]=FIELD_SHIELD;
    game.owned|=1u<<FIELD_SHIELD;
    game.hull=72;
    game.shield=45;
    game.mining.hold[COURIER_SHIP].ore[0]=2;
    input((Input){.accept=true});
    CHECK(!overlay.active && overlay.service==DOCK_SHIPYARD && overlay.service_ship==PROSPECTOR_SHIP);
    input((Input){.accept=true});
    CHECK(overlay.page==OVERLAY_SHIP_PURCHASE && game.credits==3000);
    FleetExchange quote;
    CHECK(fleet_exchange_preview(&game,PROSPECTOR_SHIP,overlay.exchange,&quote));
    CHECK(quote.hull_credit==288 && quote.total==462 && quote.destination_hold.ore[0]==2);
    CHECK(quote.stored[MINING_ROCKS+FIELD_SHIELD]==1 && quote.destination.loadout[SHIELD]==STOCK_SHIELD);
    overlay_toggle_exchange(&overlay,&game,FIELD_SHIELD);
    CHECK(fleet_exchange_preview(&game,PROSPECTOR_SHIP,overlay.exchange,&quote));
    CHECK(quote.destination.owned&(1u<<FIELD_SHIELD));
    overlay_toggle_exchange(&overlay,&game,FIELD_SHIELD);
    CHECK(fleet_exchange_preview(&game,PROSPECTOR_SHIP,overlay.exchange,&quote));
    CHECK(quote.gear_credit==65 && quote.destination.loadout[SHIELD]==STOCK_SHIELD);
    input((Input){.back=true});
    CHECK(overlay.page==OVERLAY_LIST && game.credits==3000 && game.loadout[SHIELD]==FIELD_SHIELD);
    input((Input){.accept=true});
    input((Input){.accept=true});
    CHECK(game.credits==2538 && game.mining.ship==PROSPECTOR_SHIP && !mining_owns_ship(&game,COURIER_SHIP));
    CHECK(game.mining.hold[PROSPECTOR_SHIP].ore[0]==2 && !game.mining.hold[COURIER_SHIP].ore[0] &&
          game.loadout[SHIELD]==STOCK_SHIELD && game.station_storage[MINING_ROCKS+FIELD_SHIELD]==1);
    input((Input){.back=true});
    CHECK(overlay.service==DOCK_SERVICE_NONE && game.station_service==STATION_SHIPYARD);
    game.owned|=1u<<DEEP_CUT_WEAPON;
    CHECK(mining_fit_laser(&game,FOCUS_LASER));
    game.docked_at=MAP_MINING_STATION;
    overlay_visit_station(&overlay,&game,STATION_VISIT_SHIPYARD);
    CHECK(overlay.service==DOCK_SHIPYARD);
    input((Input){.down=true,.accept=true});
    CHECK(overlay.page==OVERLAY_SHIP_PURCHASE && overlay.service_ship==DRIFTER_SHIP);
    input((Input){.back=true});
    CHECK(overlay.page==OVERLAY_LIST && overlay.service==DOCK_SHIPYARD && game.credits==2538);
    input((Input){.accept=true});
    input((Input){.accept=true});
    CHECK(game.credits==1638 && game.mining.ship==DRIFTER_SHIP &&
          !mining_owns_ship(&game,PROSPECTOR_SHIP) && game.mining.laser==BEAM_LASER);
    CHECK(game.station_storage[MINING_ROCKS+DEEP_CUT_WEAPON]==1);
    overlay_visit_station(&overlay,&game,STATION_VISIT_FLEET);
    CHECK(overlay.service==DOCK_FLEET && overlay.service_ship==DRIFTER_SHIP);
    CHECK(checkpoint_save_slot(&save,&game,path,1));
    game_new(&loaded);
    CHECK(checkpoint_load_slot(&copy,&loaded,path,1));
    CHECK(loaded.mining.ship==DRIFTER_SHIP && loaded.credits==1638 &&
          loaded.mining.laser==BEAM_LASER && loaded.loadout[SHIELD]==STOCK_SHIELD);
    CHECK(loaded.station_storage[MINING_ROCKS+FIELD_SHIELD]==1);
    CHECK(!fleet_board(&loaded,COURIER_SHIP) && !fleet_board(&loaded,PROSPECTOR_SHIP));

    Game downgrade=loaded;
    downgrade.docked_at=MAP_BREAKWATER;
    downgrade.mining.hold[DRIFTER_SHIP]=(CargoHold){.ore={5,4}};
    FleetTransfer transfer=fleet_exchange_default(&downgrade);
    CHECK(fleet_exchange_preview(&downgrade,COURIER_SHIP,transfer,&quote));
    CHECK(quote.destination_hold.ore[0]==5 && !quote.destination_hold.ore[1] && quote.stored[1]==4);
    transfer.cargo&=~1u;
    CHECK(fleet_exchange_preview(&downgrade,COURIER_SHIP,transfer,&quote));
    CHECK(!quote.destination_hold.ore[0] && quote.destination_hold.ore[1]==4 && quote.stored[0]==5);
    downgrade.mining.status=CONTRACT_ACTIVE;
    downgrade.mining.rock=1;
    downgrade.mining.hold[DRIFTER_SHIP].ore[1]=7;
    CHECK(fleet_exchange_preview(&downgrade,COURIER_SHIP,transfer,&quote) && quote.reserved_blocked);
    CHECK(!fleet_exchange_purchase(&downgrade,COURIER_SHIP,transfer) && downgrade.credits==1638);
    downgrade.mining.status=CONTRACT_NONE;
    CHECK(fleet_exchange_purchase(&downgrade,COURIER_SHIP,transfer) &&
          mining_owns_ship(&downgrade,COURIER_SHIP) && !mining_owns_ship(&downgrade,DRIFTER_SHIP));
    CHECK(system_site(&loaded,MAP_JUMP).kind==SITE_JUMP &&
          system_site(&loaded,MAP_QUARRY).kind==SITE_MINING &&
          shipyard_stocks(MAP_MINING_STATION,DRIFTER_SHIP) && !shipyard_stocks(MAP_BREAKWATER,DRIFTER_SHIP));
    game=loaded;
    game.docked_at=MAP_BREAKWATER;
    overlay_visit_station(&overlay,&game,STATION_VISIT_STORAGE);
    CHECK(overlay.service==DOCK_STORAGE);
    overlay_storage_select(&overlay,true,MINING_ROCKS+DEEP_CUT_WEAPON);
    input((Input){.accept=true});
    CHECK(game.owned&(1u<<DEEP_CUT_WEAPON));
    CHECK(!game.station_storage[MINING_ROCKS+DEEP_CUT_WEAPON]);
    game.cells=2;
    overlay_storage_select(&overlay,false,CARGO_SLOTS);
    overlay_adjust_shop_quantity(&overlay,&game,0);
    input((Input){.accept=true});
    CHECK(game.cells==0 && game.station_storage[STORAGE_REPAIR]==2);
    game.docked_at=MAP_MINING_STATION;
    CHECK(storage_transfer(&game,true,STORAGE_REPAIR,2));
    CHECK(game.cells==2 && !game.station_storage[STORAGE_REPAIR]);
    overlay_visit_station(&overlay,&game,STATION_VISIT_SHIPYARD);
    CHECK(overlay.service_ship==PROSPECTOR_SHIP);
    input((Input){.alternate=true});
    CHECK(overlay.page==OVERLAY_SHIP_BUY && game.credits==1638);
    input((Input){.accept=true});
    CHECK(game.credits==888 && game.mining.ship==DRIFTER_SHIP && mining_owns_ship(&game,PROSPECTOR_SHIP));
    CHECK(fleet_board(&game,PROSPECTOR_SHIP) && mounted_gun(&game,2)==SURVEY_WEAPON);
    game_new(&game);
    overlay=(Overlay){0};
    game.credits=215;
    game.stage=OUTFIT;
    game.station_service=STATION_OUTFITTER;
    input((Input){.accept=true});
    CHECK(overlay.service==DOCK_EQUIPMENT_BENCH && overlay.bench.selection==BENCH_FITTED);
    bench_click(BENCH_STOW,0);
    CHECK(mounted_gun(&game,0)==EMPTY && mounted_gun(&game,1)==PULSE && spare_guns(&game,PULSE)==1);
    bench_click(BENCH_SPARE,PULSE);
    bench_click(BENCH_FIT,0);
    CHECK(mounted_gun(&game,0)==PULSE && game.credits==215);
    overlay_visit_station(&overlay,&game,STATION_VISIT_ARMS);
    outfitter_dealer_select(&overlay.dealer,BENCH_STOCK,NEEDLE);
    input((Input){.accept=true});
    CHECK(game.credits==75 && spare_guns(&game,NEEDLE)==1 && mounted_gun(&game,2)==EMPTY);
    overlay.dealer.category=BENCH_SUPPLIES;
    outfitter_dealer_select(&overlay.dealer,BENCH_STORE_STOCK,SALE_ROUND);
    overlay_adjust_shop_quantity(&overlay,&game,1);
    CHECK(overlay.dealer.quantity==2);
    input((Input){.accept=true});
    CHECK(game.credits==51 && game.rounds==2);
    overlay_visit_station(&overlay,&game,STATION_VISIT_OUTFITTER);
    bench_click(BENCH_FITTED,2);
    bench_click(BENCH_SPARE,NEEDLE);
    bench_click(BENCH_FIT,2);
    CHECK(mounted_gun(&game,2)==NEEDLE && game.credits==51 && game.equipped);
    input((Input){.back=true});
    CHECK(overlay.service==DOCK_SERVICE_NONE && game.station_page==STATION_OPS);

    overlay=(Overlay){0};
    game_new(&game);
    game.stage=COLLECT;
    game.cells=0;
    overlay_visit_station(&overlay,&game,STATION_VISIT_ARMS);
    overlay.dealer.category=BENCH_SUPPLIES;
    outfitter_dealer_select(&overlay.dealer,BENCH_STORE_STOCK,SALE_CELL);
    input((Input){.accept=true});
    CHECK(game.stage==COLLECT && !game.cells && game.credits==90);
    overlay_visit_station(&overlay,&game,STATION_VISIT_TRADER);
    CHECK(overlay.service==DOCK_MISSION_STORE && outfitter_issued_cell(&overlay.supplies,&game));
    input((Input){.accept=true});
    CHECK(game.stage==POWERUP && game.cells==1 && game.credits==90);
    outfitter_dealer_select(&overlay.supplies,BENCH_STORES,SALE_CELL);
    input((Input){.accept=true});
    CHECK(game.cells==1 && game.credits==90);
    game.stage=OUTFIT;
    game.salvage=1;
    overlay_visit_station(&overlay,&game,STATION_VISIT_TRADER);
    input((Input){.accept=true});
    CHECK(game.sold && !game.salvage && game.credits==200);

    overlay=(Overlay){0};
    game_new(&game);
    game.stage=FREE_FLIGHT;
    game.sold=true;
    game.credits=1900;
    game.docked_at=MAP_MINING_STATION;
    CHECK(fleet_purchase(&game,DRIFTER_SHIP) && fleet_board(&game,DRIFTER_SHIP));
    int laser_balance=game.credits;
    overlay_visit_station(&overlay,&game,STATION_VISIT_ARMS);
    outfitter_dealer_select(&overlay.dealer,BENCH_STOCK,DEEP_CUT_WEAPON);
    input((Input){.accept=true});
    CHECK(game.mining.laser==BEAM_LASER && game.credits==laser_balance-115 &&
          spare_guns(&game,DEEP_CUT_WEAPON)==1);
    overlay_visit_station(&overlay,&game,STATION_VISIT_OUTFITTER);
    bench_click(BENCH_FITTED,GUN_COUNT-1);
    bench_click(BENCH_SPARE,DEEP_CUT_WEAPON);
    bench_click(BENCH_FIT,GUN_COUNT-1);
    CHECK(game.mining.laser==FOCUS_LASER && game.credits==laser_balance-115 &&
          spare_guns(&game,SURVEY_WEAPON)==1);

    CargoStack spare=cargo_stack_at(&game,0);
    CHECK(spare.item==MINING_ROCKS+SURVEY_WEAPON && spare.quantity==1);
    CHECK(cargo_rearrange(&game,DRIFTER_SHIP,0,17));
    overlay_visit_station(&overlay,&game,STATION_VISIT_TRADER);
    overlay_sell_slot(&overlay,&game,17);
    CHECK(!overlay.commodity.buy && overlay.commodity.slot==17 &&
          !overlay_commodity_limit(&overlay,&game) && !cargo_sell_stack(&game,17,1));
    int credits_before=game.credits;
    input((Input){.accept=true});
    CHECK(game.credits==credits_before && cargo_stack_at(&game,17).item==MINING_ROCKS+SURVEY_WEAPON);
    overlay_visit_station(&overlay,&game,STATION_VISIT_ARMS);
    overlay.dealer.category=BENCH_SUPPLIES;
    outfitter_dealer_select(&overlay.dealer,BENCH_SPARE,SURVEY_WEAPON);
    CHECK(outfitter_dealer_limit(&overlay.dealer,&game)==1 &&
          outfitter_dealer_price(&overlay.dealer,&game)==items[SURVEY_WEAPON].price/2);
    outfitter_dealer_select(&overlay.dealer,BENCH_CARGO,0);
    CHECK(!outfitter_dealer_limit(&overlay.dealer,&game));
    CHECK(cargo_move_stack(&game,DRIFTER_SHIP,17,COURIER_SHIP,1));
    CHECK(cargo_ship_stack(&game,COURIER_SHIP,0).item==MINING_ROCKS+SURVEY_WEAPON);
    CHECK(cargo_rearrange(&game,COURIER_SHIP,0,16));
    CHECK(checkpoint_save_slot(&save,&game,path,1));
    game_new(&loaded);
    CHECK(checkpoint_load_slot(&copy,&loaded,path,1));
    CHECK(cargo_ship_stack(&loaded,COURIER_SHIP,16).item==MINING_ROCKS+SURVEY_WEAPON &&
          !cargo_ship_stack(&loaded,DRIFTER_SHIP,17).quantity);
    CHECK(cargo_discard(&loaded,COURIER_SHIP,16) && !cargo_ship_stack(&loaded,COURIER_SHIP,16).quantity);

    overlay_visit_station(&overlay,&game,STATION_VISIT_CONTRACTS);
    game.mining.row=2;
    overlay_open_contract_map(&overlay,&game);
    Game preview;
    overlay_contract_map_game(&overlay,&game,&preview);
    CHECK(overlay.contract_preview && preview.mining.rock==3 && game.mining.status==CONTRACT_NONE);
    input((Input){.accept=true});
    CHECK(!game.route.plotted);
    input((Input){.back=true});
    CHECK(!overlay.active && game.station_page==STATION_MINING && game.mining.row==2);

    CHECK(checkpoint_info(path,0).credits==386);
    CHECK(checkpoint_delete(path,0) && checkpoint_delete(path,1));
    char options[64];
    snprintf(options,sizeof(options),"%s/brink-options.cfg",path);
    CHECK(remove(options)==0 && rmdir(path)==0);
    puts("Overlay navigation, freeze, Outfit, tracking, save/load, overwrite cancellation and Save and Exit passed.");
    return 0;
}
