#include "checkpoint.h"
#include "game.h"
#include "mining.h"
#include "fleet.h"
#include "title.h"
#include "traffic.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Line %d: %s\n",__LINE__,#condition); exit(1); } } while (0)

static unsigned frames;

static void tick(Game *g, Input in) {
    game_step(g,in,1.0f/60);
    frames++;
}

static void exit_scene(Game *g, SceneId id, bool skip) {
    CHECK(g->cinematic.id==id);
    Stage stage=g->stage;
    Screen screen=g->screen;
    Vec position=g->position, barge=g->barge;
    float speed=g->speed, hull=g->hull, escort=g->escort_health;
    int credits=g->credits;
    if (skip) {
        tick(g,(Input){.back=true,.accept=true,.fire=true});
    } else {
        for (int i=0;i<60*100 && g->cinematic.id!=SCENE_NONE;i++) tick(g,(Input){0});
    }
    CHECK(g->cinematic.id==SCENE_NONE && g->stage==stage && g->screen==screen);
    CHECK(g->position.x==position.x && g->position.y==position.y && g->position.z==position.z);
    CHECK(g->barge.x==barge.x && g->barge.y==barge.y && g->barge.z==barge.z);
    CHECK(g->speed==speed && g->hull==hull && g->escort_health==escort && g->credits==credits);
}

static void finish_handoff(Game *g,SceneId next) {
    CHECK(g->handoff==next && g->cinematic.id==SCENE_NONE && handoff_status(g));
    for (int i=0;i<179;i++) tick(g,(Input){.accept=true,.fire=true});
    CHECK(g->handoff==next && g->cinematic.id==SCENE_NONE);
    for (int i=0;i<2 && g->cinematic.id==SCENE_NONE;i++) tick(g,(Input){0});
    CHECK(g->handoff==SCENE_NONE && g->cinematic.id==next);
}

static Input steer(const Game *g,Vec destination) {
    Vec d=sub(destination,g->position);
    float ahead=dot(d,g->attitude.forward);
    float right=dot(d,g->attitude.right),up=dot(d,g->attitude.up);
    float yaw=atan2f(right,ahead);
    float pitch=atan2f(up,hypotf(right,ahead));
    return (Input){.x=clamp(yaw*5,-1,1),.y=-clamp(pitch*5,-1,1)};
}

static Input fight(const Game *g,int id) {
    WeaponAim aim=weapon_aim(g);
    Vec offset=sub(g->enemies[id].position,g->position);
    float range=length(offset);
    Input in=steer(g,aim.has_lead ? aim.lead : g->enemies[id].position);
    float alignment=dot(unit(offset),g->attitude.forward);
    in.brake=range<300 || alignment<.25f;
    in.up=!in.brake && g->throttle<.75f;
    in.faster=range>900 && alignment>.8f;
    in.fire=aim.has_lead;
    return in;
}

static void approach(Game *g, Vec pos, float range) {
    for (int frame=0;frame<60*90 && length(sub(pos,g->position))>range;frame++) {
        Input in=steer(g,pos);
        in.brake=fabsf(in.x)>.7f || fabsf(in.y)>.7f;
        in.up=g->throttle<.57f;
        tick(g,in);
    }
    CHECK(length(sub(pos,g->position))<=range);
}

static void finish_auto_travel(Game *g) {
    for (int frame=0;frame<60*400 && g->route.active;frame++) tick(g,(Input){0});
    if (g->route.active)
        fprintf(stderr,"Auto Travel stalled at %.0f %.0f %.0f, gate %u, clearance %u, speed %.0f, destination %d, selection %d, mode %d, contract %u/%d\n",
                g->position.x,g->position.y,g->position.z,g->route.leg,g->route.dock_leg,g->speed,
                g->route.destination,g->vector_selection,g->vector_assist,g->contract_id,g->contract_status);
    CHECK(!g->route.active && g->screen!=LOST);
}

static void test_sector_expansion(Game g) {
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==FREE_FLIGHT && g.screen==BERTH);
    g.map_cursor=MAP_BELLWETHER;
    CHECK(plot_travel_route(&g,MAP_BELLWETHER) && g.route.count==1 && g.route.gates[0]==2*BELLWETHER_LANE);
    CHECK(game_map_input(&g,(Input){.alternate=true}));
    finish_auto_travel(&g);
    CHECK(!g.route.plotted && g.screen==FLIGHT &&
          length(sub(g.position,system_site(&g,MAP_BELLWETHER).position))<ROUTE_ARRIVAL_RADIUS);
    g.map_cursor=MAP_MINING_STATION;
    CHECK(plot_travel_route(&g,MAP_MINING_STATION));
    CHECK(game_map_input(&g,(Input){.alternate=true}));
    finish_auto_travel(&g);
    CHECK(g.screen==BERTH && g.docked_at==MAP_MINING_STATION);

    unsigned distribution[MINING_ROCKS]={0};
    for (unsigned rock=0;rock<MINING_ROCKS;rock++)
        for (unsigned vein=0;vein<MINING_VEINS;vein++)
            distribution[mining_vein_ore(&g,rock,vein)]++;
    CHECK(distribution[0]>distribution[1] && distribution[3]>distribution[1] &&
          distribution[1]==2 && distribution[4]==1);
    for (unsigned row=0;row<MINING_LISTINGS;row++) {
        unsigned ore=mining_listing_rock(row);
        CHECK(ore==0 || ore==2 || ore==3);
    }
    CHECK(commodity_limit(&g,1,true)==0 && commodity_limit(&g,4,true)==0);
    CHECK(kiln_delivery_action(&g) && g.kiln_delivery==CONTRACT_ACTIVE);

    g.mining.hold[COURIER_SHIP]=(CargoHold){0};
    CHECK(commodity_trade(&g,0,1,true));
    mining_damage_vein(&g,(MiningAim){.rock=0,.vein=0},BEAM_LASER,2);
    CHECK(cargo_material_count(&g,COURIER_SHIP,0)==3);
    Game reserved=g;
    reserved.mining.status=CONTRACT_ACTIVE;
    reserved.mining.rock=0;
    CHECK(refinery_limit(&reserved,0)==0 && !refinery_process(&reserved,0,1));
    CHECK(!refinery_process(&g,0,2) && refinery_process(&g,0,1));
    CHECK(commodity_trade(&g,3,1,true));
    mining_damage_vein(&g,(MiningAim){.rock=3,.vein=0},BEAM_LASER,2);
    CHECK(cargo_material_count(&g,COURIER_SHIP,3)==3 && refinery_process(&g,1,1));
    CHECK(kiln_delivery_ready(&g) && !kiln_delivery_action(&g) &&
          cargo_material_count(&g,COURIER_SHIP,0)==0 &&
          cargo_weight_kg(&g,COURIER_SHIP)==KILN_UNITS*(180+240));

    Checkpoint checkpoint;
    g.station_storage[STORAGE_REPAIR]=2;
    g.station_storage[REFINED_FIRST+2]=3;
    CHECK(checkpoint_create(&checkpoint,&g,".",2));
    Game loaded;
    game_new(&loaded);
    CHECK(checkpoint_load_slot(&checkpoint,&loaded,".",2) && kiln_delivery_ready(&loaded) &&
          loaded.kiln_delivery==CONTRACT_ACTIVE && loaded.station_storage[STORAGE_REPAIR]==2 &&
          loaded.station_storage[REFINED_FIRST+2]==3);

    g=loaded;
    g.map_cursor=MAP_KILN;
    CHECK(plot_travel_route(&g,MAP_KILN) && g.route.gates[g.route.count-1]==2*KILN_LANE);
    CHECK(game_map_input(&g,(Input){.alternate=true}));
    finish_auto_travel(&g);
    CHECK(g.screen==BERTH && g.docked_at==MAP_KILN);
    int credits=g.credits;
    CHECK(kiln_delivery_action(&g) && g.kiln_delivery==CONTRACT_PAID &&
          !kiln_delivery_ready(&g) && g.credits==credits+KILN_PAYOUT);
    CHECK(!kiln_delivery_action(&g) && g.credits==credits+KILN_PAYOUT);
    CHECK(checkpoint_save_slot(&checkpoint,&g,".",2));
    game_new(&loaded);
    CHECK(checkpoint_load_slot(&checkpoint,&loaded,".",2) && loaded.docked_at==MAP_KILN &&
          loaded.kiln_delivery==CONTRACT_PAID && loaded.credits==credits+KILN_PAYOUT);
    CHECK(checkpoint_delete(".",2));
    puts("Bellwether, ore distribution, refinery, Kiln docking and delivery payout passed.");
}

static void test_personal_travel(Game g) {
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==FREE_FLIGHT && g.screen==BERTH);
    CHECK(plot_travel_route(&g,MAP_SURVEY));
    Vec distant=vec(-416000,PERSONAL_PIN_HEIGHT,-407000);
    CHECK(place_personal_waypoint(&g,distant));
    CHECK(g.route.destination==MAP_PERSONAL && g.route.count==2 && !g.route.active);
    CHECK(game_map_input(&g,(Input){.alternate=true}));
    CHECK(g.route.active && g.cinematic.id==SCENE_DEPARTURE);
    finish_auto_travel(&g);
    CHECK(g.route.leg==2 && g.screen==FLIGHT && g.has_personal_pin && !g.route.plotted);
    CHECK(length(sub(g.position,distant))<ROUTE_ARRIVAL_RADIUS);
    Vec nearby=add(distant,vec(0,0,4500));
    CHECK(place_personal_waypoint(&g,nearby) && g.route.count==0);
    Game unconfirmed=g;
    tick(&unconfirmed,(Input){.cruise=true});
    CHECK(unconfirmed.route.plotted && !unconfirmed.route.active && unconfirmed.cruise_charge>0);
    CHECK(game_map_input(&g,(Input){.alternate=true}));
    CHECK(g.route.active);
    finish_auto_travel(&g);
    CHECK(g.screen==FLIGHT && length(sub(g.position,nearby))<ROUTE_ARRIVAL_RADIUS);
    CHECK(place_personal_waypoint(&g,mining_center(0)));
    CHECK(length(sub(g.personal_pin,mining_center(0)))>850);
    CHECK(plot_travel_route(&g,MAP_MINING_STATION) && g.route.destination==MAP_MINING_STATION);
    CHECK(g.has_personal_pin);
    clear_travel_route(&g);
    CHECK(!g.route.active && !g.route.plotted && g.has_personal_pin);
}

static void test_survey_pin_handoff(Game g) {
    tick(&g,(Input){.accept=true});
    Vec pin=vec(372838,PERSONAL_PIN_HEIGHT,-52119);
    CHECK(place_personal_waypoint(&g,pin) && g.route.count==1 && g.route.gates[0]==2*SURVEY_LANE);
    CHECK(game_map_input(&g,(Input){.alternate=true}));
    for (unsigned frame=0;frame<60*90 && g.route.active && length(sub(g.position,pin))>57600;frame++)
        tick(&g,(Input){0});
    CHECK(g.route.active && g.route.leg==1 && fabsf(length(sub(g.position,pin))-57600)<30);
    tick(&g,(Input){.x=.14f,.weapon_menu=true});
    CHECK(g.route.active && g.weapon_panel);
    int next_mount=(g.gun_focus+1)%GUN_COUNT;
    unsigned armed=g.guns_enabled;
    tick(&g,(Input){.down=true,.accept=true});
    CHECK(g.route.active && g.gun_focus==next_mount);
    if (mounted_gun(&g,next_mount)!=EMPTY) CHECK(g.guns_enabled==(armed^(1u<<next_mount)));
    tick(&g,(Input){.back=true});
    CHECK(g.route.active && !g.weapon_panel);
    Game steering=g;
    for (unsigned frame=0;frame<16;frame++) tick(&steering,(Input){.x=1});
    CHECK(steering.route.active);
    tick(&steering,(Input){0});
    for (unsigned frame=0;frame<16;frame++) tick(&steering,(Input){.x=1});
    CHECK(steering.route.active);
    for (unsigned frame=0;frame<12;frame++) tick(&steering,(Input){.x=1});
    CHECK(!steering.route.active && steering.route.interrupted && steering.route.plotted);
    Game manual=g;
    for (unsigned frame=0;frame<15;frame++) tick(&manual,(Input){.strafe_up=1,.x=.8f,.brake=true});
    CHECK(manual.route.active && manual.vector_assist);
    tick(&manual,(Input){0});
    for (unsigned frame=0;frame<15;frame++) tick(&manual,(Input){.brake=true});
    CHECK(manual.route.active);
    for (unsigned frame=0;frame<10;frame++) tick(&manual,(Input){.brake=true});
    CHECK(!manual.route.active && manual.route.plotted && manual.route.interrupted);
    manual.map_cursor=MAP_BREAKWATER;
    CHECK(!auto_travel_available(&manual) && auto_travel_resume_available(&manual));
    CHECK(!game_map_input(&manual,(Input){.alternate=true}));
    Vec prior=manual.position;
    SelectGesture select={0};
    for (unsigned frame=0;frame<60 && !manual.route.active;frame++) {
        SelectAction action=select_gesture(&select,true,frame==0,true,1.f/60);
        tick(&manual,(Input){.cruise=action==SELECT_HOLD});
    }
    CHECK(manual.route.active && !manual.route.interrupted && manual.route.destination==MAP_PERSONAL &&
          manual.map_cursor==MAP_BREAKWATER && length(sub(manual.position,prior))<1000);
    finish_auto_travel(&manual);
    finish_auto_travel(&g);
    CHECK(!g.route.plotted && !manual.route.plotted &&
          length(sub(g.position,pin))<ROUTE_ARRIVAL_RADIUS && length(sub(manual.position,pin))<ROUTE_ARRIVAL_RADIUS);
}

static void test_bounty(Game g) {
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==FREE_FLIGHT && g.screen==BERTH && g.station_page==STATION_OPS);
    station_open(&g,STATION_CONTRACTS);
    CHECK(g.station_page==STATION_CONTRACTS);
    Game refreshed=g;
    ContractOffer initial=board_offer(&refreshed,0);
    tick(&refreshed,(Input){.alternate=true});
    CHECK(refreshed.world_seconds==BOARD_REFRESH_SECONDS && board_offer(&refreshed,0).id!=initial.id);
    CHECK(board_offer(&g,1).region==MAP_SALVAGE);
    CHECK(plot_travel_route(&g,MAP_SALVAGE) && g.route.count==2);
    Vec route_points[TRAVEL_ROUTE_POINTS];
    unsigned point_count=travel_route_points(&g,route_points);
    CHECK(!travel_route_nearby(&g) && point_count>=6);
    CHECK(length(sub(route_points[0],docked_position(&g)))<1);
    unsigned next_point=1;
    for (unsigned leg=0;leg<g.route.count;leg++) {
        unsigned gate=g.route.gates[leg];
        while (next_point<point_count && length(sub(route_points[next_point],cruise_gate_position(gate)))>=1)
            next_point++;
        CHECK(next_point+1<point_count);
        CHECK(length(sub(route_points[next_point+1],cruise_gate_exit_position(gate)))<1);
        next_point+=2;
    }
    CHECK(length(sub(route_points[point_count-1],system_site(&g,MAP_SALVAGE).position))<1);
    Game in_lane=g;
    in_lane.screen=FLIGHT;
    unsigned entrance=g.route.gates[0];
    in_lane.gate_transit=(CruiseTransit){.active=true,.entrance=entrance};
    in_lane.position=scale(add(cruise_gate_position(entrance),cruise_gate_position(entrance^1u)),.5f);
    while (in_lane.route.guide<in_lane.route.guide_count && in_lane.route.guides[in_lane.route.guide].leg==0)
        in_lane.route.guide++;
    CHECK(travel_route_points(&in_lane,route_points)==point_count-in_lane.route.guide-1);
    CHECK(length(sub(route_points[1],cruise_gate_exit_position(entrance)))<1);
    CHECK(plot_travel_route(&g,MAP_SURVEY) && g.route.count==1);
    tick(&g,(Input){.accept=true});
    CHECK(!g.system_map && g.contract_status==CONTRACT_ACTIVE);
    tick(&g,(Input){.accept=true});
    CHECK(g.system_map && g.route.count==2 &&
          g.route.gates[0]==2*CARGO_LANE && g.route.gates[1]==2*FREIGHT_LANE);
    Checkpoint state;
    CHECK(checkpoint_create(&state,&g,".",1));
    Game restored;
    game_new(&restored);
    CHECK(checkpoint_load_slot(&state,&restored,".",1));
    CHECK(restored.contract_id==initial.id && restored.board_taken==1 && restored.route.count==2);
    refreshed=g;
    refreshed.system_map=false;
    refreshed.station_page=STATION_CONTRACTS;
    refreshed.world_seconds=BOARD_REFRESH_SECONDS-1;
    for (int i=0;i<60;i++) tick(&refreshed,(Input){0});
    CHECK(refreshed.world_seconds>BOARD_REFRESH_SECONDS && refreshed.board_taken==0);
    CHECK(refreshed.contract_id==initial.id &&
          length(sub(system_site(&refreshed,MAP_BOUNTY).position,initial.position))==0);
    Game alternate=g;
    alternate.map_cursor=MAP_SALVAGE;
    tick(&alternate,(Input){.alternate=true});
    CHECK(alternate.screen==BERTH && !alternate.route.active && alternate.route.destination==MAP_BOUNTY);
    tick(&alternate,(Input){.accept=true});
    tick(&alternate,(Input){.alternate=true});
    exit_scene(&alternate,SCENE_DEPARTURE,true);
    for (unsigned frame=0;frame<25;frame++) tick(&alternate,(Input){.brake=true});
    CHECK(!alternate.route.active && alternate.route.plotted);
    tick(&alternate,(Input){.pause=true});
    tick(&alternate,(Input){.brake=true});
    tick(&alternate,(Input){.alternate=true});
    finish_auto_travel(&alternate);
    CHECK(alternate.route.leg==2 && length(sub(alternate.position,system_sites[MAP_SALVAGE].position))<ROUTE_ARRIVAL_RADIUS);
    tick(&g,(Input){.alternate=true});
    CHECK(g.route.active && g.screen==FLIGHT);
    finish_auto_travel(&g);
    CHECK(g.bounty_started && g.enemies[1].alive);
    CHECK(g.enemies[BOUNTY_TARGET].max_hull>raider_spec.hull &&
          g.enemies[BOUNTY_TARGET].shield==items[FIELD_SHIELD].power);
    unsigned escorts=0;
    for (unsigned id=BOUNTY_TARGET+1;id<ENEMY_COUNT;id++)
        escorts+=g.enemies[id].alive;
    CHECK(escorts==bounty_escort_count(initial.region));
    for (int frame=0;frame<60*90 && g.contract_status==CONTRACT_ACTIVE && g.screen==FLIGHT;frame++) {
        if (g.target<0) tick(&g,(Input){.accept=true});
        tick(&g,fight(&g,1));
    }
    CHECK(g.contract_status==CONTRACT_REPORT && g.map_cursor==MAP_BREAKWATER && g.hull>0 && g.route.count==2 &&
          g.route.gates[0]==2*FREIGHT_LANE+1 && g.route.gates[1]==2*CARGO_LANE+1);
    CHECK(flight_threats_remain(&g) && !auto_travel_available(&g));
    Game blocked=g;
    blocked.route.interrupted=true;
    tick(&blocked,(Input){.cruise=true});
    CHECK(blocked.route.plotted && !blocked.route.active && !auto_travel_resume_available(&blocked));
    // Escorts can break off from damage, independently of the leader's defeat.
    for (unsigned id=BOUNTY_TARGET+1;id<ENEMY_COUNT;id++)
        if (g.enemies[id].alive) g.enemies[id].hull=1;
    tick(&g,(Input){0});
    CHECK(!flight_threats_remain(&g) && auto_travel_available(&g));
    CHECK(checkpoint_update(&state,&g,"."));
    game_new(&restored);
    CHECK(checkpoint_load_slot(&state,&restored,".",1));
    CHECK(restored.contract_status==CONTRACT_REPORT && restored.contract_id==initial.id);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.brake=true});
    CHECK(g.system_map);
    tick(&g,(Input){.alternate=true});
    finish_auto_travel(&g);
    CHECK(g.screen==BERTH && g.station_page==STATION_OPS);
    station_open(&g,STATION_CONTRACTS);
    int credits=g.credits;
    tick(&g,(Input){.accept=true});
    CHECK(g.contract_status==CONTRACT_PAID && g.credits==credits+initial.payout);
    CHECK(checkpoint_update(&state,&g,"."));
    game_new(&restored);
    CHECK(checkpoint_load_slot(&state,&restored,".",1));
    CHECK(restored.contract_status==CONTRACT_PAID && restored.credits==g.credits &&
          restored.world_seconds==g.world_seconds);
    tick(&restored,(Input){.accept=true});
    CHECK(restored.credits==g.credits);
    CHECK(checkpoint_delete(".",1));
}

static void aim_at_vein(Game *g,unsigned rock,unsigned vein,Vec origin) {
    VeinStroke strokes[MINING_STROKES];
    mining_strokes(rock,vein,strokes);
    Vec target=scale(add(strokes[0].a,strokes[0].b),.5f);
    Vec aim=sub(target,origin);
    g->position=origin;
    g->attitude=attitude_at(atan2f(aim.x,aim.z),atan2f(aim.y,hypotf(aim.x,aim.z)));
}

static void check_port_scenes(void) {
    const MapSite ports[]={MAP_BREAKWATER,MAP_MINING_STATION};
    for (unsigned port=0;port<sizeof(ports)/sizeof(*ports);port++) {
        Game manual;
        game_new(&manual);
        manual.stage=FREE_FLIGHT;
        manual.docked_at=manual.dock_target=ports[port];
        manual.station_page=port==0 ? STATION_OPS : STATION_MINING;
        Game guided=manual;
        guided.map_cursor=ports[1-port];
        CHECK(plot_travel_route(&guided,guided.map_cursor));
        guided.system_map=true;
        tick(&guided,(Input){.alternate=true});
        tick(&manual,(Input){.accept=port==0,.launch=port!=0});
        CHECK(manual.port_scene_site==ports[port] && guided.port_scene_site==ports[port]);
        CHECK(length(sub(guided.position,manual.position))==0);
        CHECK(fabsf(length(sub(manual.position,docked_position(&manual)))-STATION_DEPARTURE_CLEARANCE)<1);
        exit_scene(&guided,SCENE_DEPARTURE,true);
        Vec departure=manual.position;
        tick(&manual,(Input){0});
        CHECK(cutscene_shot_progress(&manual.cinematic)==0);
        CHECK(length(sub(manual.position,departure))==0 && manual.speed==0);
        for (unsigned frame=0;frame<180 && manual.cinematic.id!=SCENE_NONE;frame++)
            tick(&manual,(Input){0});
        CHECK(manual.cinematic.id==SCENE_NONE && length(sub(manual.position,departure))>0);
        CHECK(guided.route.active && !manual.route.active);
        finish_auto_travel(&guided);
        CHECK(guided.docked_at==ports[1-port]);

        Waypoint dock=dock_waypoint(&manual);
        {
            Game rear=manual;
            rear.position=add(dock.position,vec(450,0,-280));
            Vec look=sub(dock.position,rear.position);
            rear.attitude=attitude_at(atan2f(look.x,look.z),0);
            rear.chase_forward=rear.attitude.forward;
            rear.speed=0;
            rear.velocity=vec(0,0,0);
            tick(&rear,(Input){.accept=true});
            CHECK(rear.screen==FLIGHT && rear.handoff==SCENE_NONE);
            CHECK(rear.vector_selection==VECTOR_STATION);
            VectorContact contact;
            CHECK(vector_contact(&rear,&contact) && fabsf(contact.point.x-dock.position.x)>1700);
        }
        manual.position=add(dock.position,vec(0,0,350));
        manual.speed=0;
        manual.velocity=vec(0,0,0);
        tick(&manual,(Input){.accept=true});
        CHECK(manual.handoff==SCENE_ARRIVAL);
        CHECK(manual.handoff_time==3 && docking_progress(&manual)==0 && !docking_waiting_for_clearance(&manual));
        Game routed=manual;
        routed.route=(TravelRoute){.plotted=true,.active=true,.destination=ports[port]};
        routed.map_cursor=ports[port];
        tick(&routed,(Input){.back=true});
        CHECK(!docking_pending(&routed) && routed.cinematic.id==SCENE_NONE && routed.screen==FLIGHT &&
              routed.route.plotted && !routed.route.active && routed.route.interrupted &&
              routed.route.destination==ports[port]);
        CHECK(routed.info && !strcmp(routed.info,"Hold [SELECT] to resume Auto Travel"));
        for (unsigned frame=0;frame<60;frame++) tick(&routed,(Input){0});
        CHECK(!docking_pending(&routed) && auto_travel_resume_available(&routed));
        tick(&routed,(Input){.cruise=true});
        CHECK(routed.route.active);
        finish_auto_travel(&routed);
        CHECK(routed.screen==BERTH && routed.docked_at==ports[port]);
        Game cancelled=manual;
        cancelled.route=(TravelRoute){.plotted=true,.destination=ports[port]};
        cancelled.position=add(dock.position,vec(0,0,dock.radius+80));
        tick(&cancelled,(Input){.x=.65f});
        CHECK(cancelled.screen==FLIGHT && cancelled.handoff==SCENE_NONE &&
              cancelled.cinematic.id==SCENE_NONE && cancelled.route.plotted);
        cancelled=manual;
        cancelled.position=add(dock.position,vec(0,0,90));
        tick(&cancelled,(Input){0});
        CHECK(cancelled.handoff==SCENE_NONE && cancelled.info && strstr(cancelled.info,"Request docking again"));
        Vec heading=manual.attitude.forward;
        tick(&manual,(Input){.x=.65f});
        CHECK(length(sub(heading,manual.attitude.forward))>0);
        CHECK(docking_progress(&manual)>0);
        for (unsigned frame=0;frame<177;frame++) tick(&manual,(Input){0});
        CHECK(manual.handoff==SCENE_ARRIVAL && manual.cinematic.id==SCENE_NONE);
        for (unsigned frame=0;frame<5 && manual.cinematic.id==SCENE_NONE;frame++)
            tick(&manual,(Input){0});
        CHECK(manual.cinematic.id==SCENE_ARRIVAL);
        CHECK(cutscene_shot_progress(&manual.cinematic)==0);
        CHECK(cutscene_cue_seconds(cutscene_cue(&manual.cinematic))==2+PORT_SCENE_FADE_SECONDS);
        CHECK(length(sub(manual.position,station_arrival_scene_position(&manual)))==0);
        CHECK(manual.speed==0 && manual.attitude.forward.z<-.999f);
        Game natural=manual;
        for (unsigned frame=0;frame<180 && natural.cinematic.id!=SCENE_NONE;frame++)
            tick(&natural,(Input){0});
        CHECK(natural.cinematic.id==SCENE_NONE && natural.screen==BERTH && natural.docked_at==ports[port]);
        tick(&manual,(Input){.back=true});
        CHECK(manual.cinematic.id==SCENE_NONE && manual.docked_at==ports[port] && manual.screen==BERTH);
    }
}

static void check_dock_bay_collision(void) {
    const MapSite ports[]={MAP_BREAKWATER,MAP_MINING_STATION};
    for (unsigned port=0;port<sizeof(ports)/sizeof(*ports);port++) {
        Game open;
        game_new(&open);
        open.stage=FREE_FLIGHT;
        open.screen=FLIGHT;
        open.port_scene_site=ports[port];
        Vec mouth=station_port_mouth(&open);
        open.position=add(mouth,vec(0,0,85));
        open.attitude=attitude_at(3.14159265f,0);
        open.throttle=.75f;
        open.velocity=vec(0,0,-80);
        open.speed=80;
        Game wall=open;
        wall.position.x+=72;
        for (unsigned frame=0;frame<60*2;frame++) {
            tick(&open,(Input){0});
            tick(&wall,(Input){0});
        }
        CHECK(open.position.z<mouth.z-40 && open.speed>50);
        CHECK(wall.position.z>=mouth.z && wall.shield<items[wall.loadout[SHIELD]].power);
        for (unsigned frame=0;frame<60*8;frame++) tick(&open,(Input){0});
        CHECK(open.position.z>mouth.z-120 && open.speed<5);
    }
}

static void check_free_mining_travel(void) {
    const MapSite starts[]={MAP_MINING_STATION,MAP_BREAKWATER};
    for (unsigned i=0;i<sizeof(starts)/sizeof(*starts);i++) {
        Game g;
        game_new(&g);
        g.stage=FREE_FLIGHT;
        g.docked_at=g.dock_target=starts[i];
        g.system_map=true;
        g.map_cursor=MAP_MINING_STATION;
        CHECK(plot_travel_route(&g,g.map_cursor));
        g.map_cursor=MAP_QUARRY;
        tick(&g,(Input){.alternate=true});
        CHECK(g.screen==BERTH && g.route.destination==MAP_MINING_STATION && !g.route.active);
        tick(&g,(Input){.accept=true});
        CHECK(g.route.destination==MAP_QUARRY && g.route.count==(i ? 2 : 0));
        tick(&g,(Input){.alternate=true});
        Vec destination=system_site(&g,MAP_QUARRY).position;
        if (i==0) {
            Game manual=g;
            exit_scene(&manual,SCENE_DEPARTURE,true);
            Vec heading=sub(destination,manual.position);
            manual.attitude=attitude_at(atan2f(heading.x,heading.z),0);
            for (unsigned frame=0;frame<25;frame++) tick(&manual,(Input){.brake=true});
            CHECK(!manual.route.active && manual.handoff==SCENE_NONE);
            tick(&manual,(Input){.accept=true});
            CHECK(manual.vector_selection==VECTOR_WAYPOINT && manual.handoff==SCENE_NONE);
        }
        finish_auto_travel(&g);
        CHECK(g.route.destination==MAP_QUARRY && g.route.leg==g.route.count);
        CHECK(!g.route.plotted);
        CHECK(g.screen==FLIGHT && g.handoff==SCENE_NONE && g.cinematic.id==SCENE_NONE);
        CHECK(mining_field(&g) && length(sub(g.position,destination))<ROUTE_ARRIVAL_RADIUS && g.speed<8);
    }
}

static void check_manual_mining_return(void) {
    Game g;
    game_new(&g);
    g.stage=FREE_FLIGHT;
    g.screen=FLIGHT;
    g.mining.status=CONTRACT_REPORT;
    g.mining.rock=0;
    g.position=mining_approach(0);
    CHECK(plot_travel_route(&g,MAP_MINING_STATION) && travel_current_guide(&g));
    Vec guide=chapter_waypoint(&g).position;
    g.position=add(guide,vec(20,0,45));
    g.velocity=vec(60,0,0);
    g.speed=60;
    g.throttle=.6f;
    tick(&g,(Input){0});
    CHECK(g.route.plotted && !g.route.active && g.route.guide==1 && g.speed>50);
    CHECK(length(sub(chapter_waypoint(&g).position,guide))>1000);

    Game pin=g;
    Vec point=vec(25000,PERSONAL_PIN_HEIGHT,25000);
    pin.position=add(point,vec(-ROUTE_ARRIVAL_RADIUS-3,0,0));
    pin.attitude=attitude_at(1.57079633f,0);
    pin.chase_forward=pin.attitude.forward;
    pin.speed=120;
    pin.velocity=vec(120,0,0);
    pin.throttle=1;
    CHECK(place_personal_waypoint(&pin,point));
    pin.route.guides[0]=(RouteGuide){add(point,vec(-1500,0,-1500)),0};
    pin.route.guide_count=1;
    for (unsigned frame=0;frame<4 && pin.route.plotted;frame++) tick(&pin,(Input){0});
    CHECK(!pin.route.plotted && pin.speed>100 && length(sub(pin.position,point))>200);
}

static void check_ambient_traffic(void) {
    Game g;
    game_new(&g);
    g.stage=FREE_FLIGHT;
    g.screen=FLIGHT;
    g.world_seconds=700;
    traffic_step(&g,0);
    CHECK(g.traffic[TRAFFIC_FREIGHT].underway);
    CHECK(g.traffic[TRAFFIC_FREIGHT].destination==MAP_CARGO);
    CHECK(g.traffic[TRAFFIC_FREIGHT].position.z<-7880 &&
          g.traffic[TRAFFIC_FREIGHT].position.z>-417880);
    g.world_seconds=1100;
    traffic_step(&g,0);
    CHECK(g.traffic[TRAFFIC_FREIGHT].position.z<-417880);
    g.world_seconds=0;
    traffic_step(&g,0);
    CHECK(g.traffic[TRAFFIC_ORE].destination==MAP_QUARRY);
    Vec ore=g.traffic[TRAFFIC_ORE].position;
    g.position=sub(ore,vec(0,0,500));
    Vec aim=unit(sub(ore,g.position));
    g.attitude=attitude_at(atan2f(aim.x,aim.z),0);
    g.chase_forward=aim;
    CHECK(flight_target_candidate(&g).selection==VECTOR_TRAFFIC);
    tick(&g,(Input){.accept=true});
    CHECK(g.vector_selection==VECTOR_TRAFFIC && g.selected_traffic==TRAFFIC_ORE);
    tick(&g,(Input){.back=true});
    CHECK(g.vector_selection==VECTOR_NONE);
    g.route.active=true;
    g.velocity=g.traffic[TRAFFIC_ORE].velocity;
    for (unsigned i=0;i<120;i++) traffic_step(&g,1.f/60);
    CHECK(g.traffic[TRAFFIC_ORE].position.y>ore.y+250);
    g.route.active=false;
    for (unsigned i=0;i<240;i++) traffic_step(&g,1.f/60);
    CHECK(fabsf(g.traffic[TRAFFIC_ORE].position.y-ore.y)<10);
    g.stage=DEFEND;
    CHECK(!traffic_nearby(&g,TRAFFIC_ORE,TRAFFIC_CONTACT_RANGE));
}

enum { MINING_TEST_MOUNT = GUN_COUNT-1 };

static void arm_test_mining_laser(Game *g,ItemId item) {
    g->owned|=1u<<item;
    g->gun_focus=MINING_TEST_MOUNT;
    shop_execute(g,(ShopQuote){SHOP_FIT,item,NULL,0});
    CHECK(mounted_gun(g,MINING_TEST_MOUNT)==item);
    g->guns_enabled=1u<<MINING_TEST_MOUNT;
    g->screen=FLIGHT;
}

static void check_vein_sparks(Game g,ItemId item,Vec prospect) {
    arm_test_mining_laser(&g,item);
    aim_at_vein(&g,0,0,prospect);
    g.chase_forward=g.attitude.forward;
    const Input fire={.fire=true,.brake=true};
    Game working=g;
    tick(&working,fire);
    MiningBeam beam=working.mining_beams[MINING_TEST_MOUNT];
    CHECK(beam.active && beam.vein_contact && working.mining.quarry[0].progress[0]>0);
    Vec ray=unit(sub(beam.end,beam.start));
    float reach=mining_tools[mining_weapon_type(item)].range;
    MiningAim surface=mining_ray(&working,beam.start,ray,reach);
    CHECK(surface.rock==0 && surface.vein==0 && length(sub(surface.point,beam.end))<.1f);
    tick(&working,(Input){.brake=true});
    CHECK(!working.mining_beams[MINING_TEST_MOUNT].active);

    Game blocked=g;
    blocked.mining.hold[PROSPECTOR_SHIP].ore[1]=cargo_fit_units(&blocked,PROSPECTOR_SHIP,1);
    tick(&blocked,fire);
    CHECK(blocked.mining.hold_full && blocked.mining.quarry[0].progress[0]==0);
    CHECK(blocked.mining_beams[MINING_TEST_MOUNT].active && blocked.mining_beams[MINING_TEST_MOUNT].vein_contact);

    blocked=g;
    blocked.enemies[1]=(Enemy){.alive=true,.hull=40,.position=add(beam.start,scale(ray,200))};
    tick(&blocked,fire);
    CHECK(blocked.mining_beams[MINING_TEST_MOUNT].active && !blocked.mining_beams[MINING_TEST_MOUNT].vein_contact);
    CHECK(blocked.mining.quarry[0].progress[0]==0 && blocked.enemies[1].hull<40);

    // Keep the same aim once the vein is gone. The beam still hits the rock.
    for (unsigned frame=0;frame<112;frame++) tick(&working,fire);
    CHECK(mining_vein_count(&working,0)==1 && working.mining.hold[PROSPECTOR_SHIP].ore[0]==ORE_PER_VEIN);
    CHECK(working.mining_beams[MINING_TEST_MOUNT].active && !working.mining_beams[MINING_TEST_MOUNT].vein_contact);
    surface=mining_ray(&working,beam.start,ray,reach);
    CHECK(surface.rock==0 && surface.vein<0);

    Vec away=scale(g.attitude.forward,-1);
    g.attitude=attitude_at(atan2f(away.x,away.z),atan2f(away.y,hypotf(away.x,away.z)));
    g.chase_forward=g.attitude.forward;
    CHECK(mining_sight(&g,reach).rock==MINING_ROCKS);
    tick(&g,fire);
    CHECK(g.mining_beams[MINING_TEST_MOUNT].active && !g.mining_beams[MINING_TEST_MOUNT].vein_contact);
}

static void check_beam_combat(Game g,ItemId item) {
    arm_test_mining_laser(&g,item);
    g.position=vec(1500,100,1500);
    g.attitude=attitude_at(0,0);
    g.enemies[1]=(Enemy){.alive=true,.hull=40,.shield=40,
        .position=add(g.position,vec(0,0,320))};
    Game sustained=g;
    tick(&sustained,(Input){.fire=true});
    CHECK(sustained.enemies[1].shield<40);
    ShieldRipple first=sustained.enemies[1].shield_ripple;
    CHECK(first.remaining==SHIELD_RIPPLE_SECONDS);
    float shield=sustained.enemies[1].shield;
    for (unsigned frame=0;frame<12;frame++) tick(&sustained,(Input){.fire=true});
    ShieldRipple fading=sustained.enemies[1].shield_ripple;
    CHECK(sustained.enemies[1].shield<shield && fading.remaining>0 && fading.remaining<first.remaining);
    CHECK(length(sub(fading.local_hit,first.local_hit))<.001f);
    for (unsigned frame=0;frame<10;frame++) tick(&sustained,(Input){.fire=true});
    CHECK(sustained.enemies[1].shield_ripple.remaining==SHIELD_RIPPLE_SECONDS);

    g.enemies[1]=(Enemy){.alive=true,.hull=40,.shield=4,
        .position=add(g.position,vec(0,0,320))};
    g.enemies[2]=g.enemies[1];
    g.enemies[2].position.z+=150;
    for (unsigned frame=0;frame<32;frame++) tick(&g,(Input){.fire=true});
    CHECK(g.enemies[1].shield==0 && g.enemies[1].hull<40);
    CHECK(g.enemies[2].shield==4 && g.enemies[2].hull==40);
    float hull=g.enemies[1].hull;
    g.cruising=true;
    tick(&g,(Input){.fire=true});
    CHECK(g.enemies[1].hull==hull && !g.mining_beams[GUN_COUNT-1].active);
}

static void test_mining(void) {
    Game g;
    game_new(&g);
    g.stage=FREE_FLIGHT;
    g.sold=true;
    g.credits=435;
    g.station_service=STATION_MAP;
    tick(&g,(Input){.accept=true});
    CHECK(g.system_map);
    for (unsigned i=0;i<4;i++) tick(&g,(Input){.up=true});
    CHECK(g.map_cursor==MAP_MINING_STATION);
    tick(&g,(Input){.accept=true});
    CHECK(g.route.count==2 && g.route.gates[1]==2*SALVAGE_LANE);
    tick(&g,(Input){.alternate=true});
    finish_auto_travel(&g);
    CHECK(g.screen==BERTH && g.docked_at==MAP_MINING_STATION && g.station_page==STATION_OPS);
    station_open(&g,STATION_MINING);
    g.mining.tab=MINING_CONTRACTS;
    tick(&g,(Input){.accept=true});
    CHECK(g.mining.status==CONTRACT_NONE);
    g.credits+=585;
    CHECK(fleet_purchase(&g,PROSPECTOR_SHIP) && fleet_board(&g,PROSPECTOR_SHIP));
    CHECK(g.mining.laser==BEAM_LASER && g.credits==270);
    check_beam_combat(g,SURVEY_WEAPON);
    check_beam_combat(g,DEEP_CUT_WEAPON);
    CHECK(cargo_class_capacity_kg(CARGO_COMBAT)<cargo_capacity_kg(COURIER_SHIP) &&
          cargo_capacity_kg(COURIER_SHIP)<cargo_capacity_kg(PROSPECTOR_SHIP) &&
          cargo_capacity_kg(PROSPECTOR_SHIP)<cargo_capacity_kg(DRIFTER_SHIP) &&
          cargo_capacity_kg(DRIFTER_SHIP)<cargo_class_capacity_kg(CARGO_HAULER));
    Game independent=g;
    independent.screen=FLIGHT;
    Vec surface[3];
    VeinStroke ore[MINING_STROKES];
    mining_vein_surface(0,0,surface);
    mining_strokes(0,0,ore);
    Vec normal=unit(cross(sub(surface[1],surface[0]),sub(surface[2],surface[0])));
    Vec prospect=add(scale(add(ore[0].a,ore[0].b),.5f),scale(normal,1050));
    check_vein_sparks(g,SURVEY_WEAPON,prospect);
    check_vein_sparks(g,DEEP_CUT_WEAPON,prospect);
    aim_at_vein(&independent,0,0,prospect);
    Game fixed_sight=independent;
    fixed_sight.chase_forward=fixed_sight.attitude.forward;
    fixed_sight.aim_only=true;
    fixed_sight.guns_enabled=1u<<(GUN_COUNT-1);
    Vec target=scale(add(ore[0].a,ore[0].b),.5f);
    Vec camera=flight_camera_origin(&fixed_sight);
    Vec line=unit(sub(target,camera));
    Vec eye_to_ship=sub(fixed_sight.position,camera);
    float along=dot(eye_to_ship,line);
    Vec miss=sub(eye_to_ship,scale(line,along));
    float depth=length(sub(aim_reference(&fixed_sight),fixed_sight.position));
    Vec sight=add(camera,scale(line,along+sqrtf(depth*depth-dot(miss,miss))));
    Vec local=sub(sight,fixed_sight.position);
    float ahead=dot(local,fixed_sight.attitude.forward);
    fixed_sight.aim_x=dot(local,fixed_sight.attitude.right)/(.46f*ahead);
    fixed_sight.aim_y=dot(local,fixed_sight.attitude.up)/(.34f*ahead);
    for (unsigned frame=0;frame<60;frame++) tick(&fixed_sight,(Input){.brake=true});
    CHECK(mining_aim(&fixed_sight).vein==0);
    tick(&fixed_sight,(Input){.fire=true,.brake=true});
    CHECK(fixed_sight.mining.quarry[0].progress[0]>0);
    CHECK(dot(unit(sub(aim_reference(&fixed_sight),camera)),
              unit(sub(fixed_sight.mining.beam_tip,camera)))>.999999f);
    Game partial=independent;
    partial.guns_enabled=3;
    for (unsigned frame=0;frame<110;frame++) tick(&partial,(Input){.fire=true,.brake=true});
    CHECK(partial.mining.quarry[0].progress[0]==0 && !mining_vein_count(&partial,0));
    partial.guns_enabled=1u<<(GUN_COUNT-1);
    for (unsigned frame=0;frame<30;frame++) tick(&partial,(Input){.fire=true,.brake=true});
    float progress=partial.mining.quarry[0].progress[0];
    CHECK(progress>0 && progress<1);
    partial.screen=BERTH;
    Checkpoint probe;
    CHECK(checkpoint_create(&probe,&partial,".",2));
    Game loaded;
    game_new(&loaded);
    CHECK(checkpoint_load_slot(&probe,&loaded,".",2));
    CHECK(fabsf(progress-loaded.mining.quarry[0].progress[0])<0.0001f);
    CHECK(checkpoint_delete(".",2));
    loaded.screen=FLIGHT;
    aim_at_vein(&loaded,0,0,prospect);
    for (unsigned frame=0;frame<260;frame++) tick(&loaded,(Input){.fire=true,.brake=true});
    CHECK(mining_vein_count(&loaded,0)==1 && loaded.mining.hold[PROSPECTOR_SHIP].ore[0]==ORE_PER_VEIN);
    independent.mining.hold[PROSPECTOR_SHIP].ore[1]=cargo_fit_units(&independent,PROSPECTOR_SHIP,1);
    tick(&independent,(Input){.fire=true,.brake=true});
    CHECK(independent.mining.hold_full && mining_vein_count(&independent,0)==0);
    independent.mining.hold[PROSPECTOR_SHIP].ore[1]=0;
    for (unsigned frame=0;frame<112;frame++) tick(&independent,(Input){.fire=true,.brake=true});
    CHECK(independent.mining.status==CONTRACT_NONE && mining_vein_count(&independent,0)==1 &&
          cargo_weight_kg(&independent,PROSPECTOR_SHIP)==ORE_PER_VEIN*quarry_rocks[0].unit_kg);
    Game freelance=independent;
    for (unsigned vein=1;vein<MINING_VEINS;vein++) {
        mining_vein_surface(0,vein,surface);
        mining_strokes(0,vein,ore);
        normal=unit(cross(sub(surface[1],surface[0]),sub(surface[2],surface[0])));
        prospect=add(scale(add(ore[0].a,ore[0].b),.5f),scale(normal,1050));
        aim_at_vein(&freelance,0,vein,prospect);
        for (unsigned frame=0;frame<112;frame++) tick(&freelance,(Input){.fire=true,.brake=true});
    }
    CHECK(freelance.mining.status==CONTRACT_NONE && freelance.mining.quarry[0].veins==MINING_ALL_VEINS &&
          freelance.mining.quarry[0].blast<1 && cargo_weight_kg(&freelance,PROSPECTOR_SHIP)==CONTRACT_ORE*quarry_rocks[0].unit_kg);
    freelance.world_seconds=freelance.mining.quarry[0].refill_at;
    tick(&freelance,(Input){0});
    CHECK(freelance.mining.quarry[0].veins==MINING_ALL_VEINS);
    freelance.screen=BERTH;
    tick(&freelance,(Input){0});
    CHECK(!freelance.mining.quarry[0].veins && cargo_weight_kg(&freelance,PROSPECTOR_SHIP)==CONTRACT_ORE*quarry_rocks[0].unit_kg);
    independent.screen=BERTH;
    CHECK(cargo_transfer(&independent,0,COURIER_SHIP,1));
    CHECK(independent.mining.hold[PROSPECTOR_SHIP].ore[0]==1 &&
          independent.mining.hold[COURIER_SHIP].ore[0]==1);
    independent.mining.ship=COURIER_SHIP;
    CHECK(cargo_sell(&independent,0,1));
    CHECK(cargo_weight_kg(&independent,COURIER_SHIP)==0 && independent.credits==278);
    tick(&g,(Input){.accept=true});
    CHECK(g.mining.status==CONTRACT_ACTIVE && !g.system_map);
    tick(&g,(Input){.accept=true});
    CHECK(g.system_map && g.route.destination==MAP_QUARRY);
    Checkpoint state;
    CHECK(checkpoint_create(&state,&g,".",1));
    tick(&g,(Input){.alternate=true});
    finish_auto_travel(&g);
    CHECK(g.screen==FLIGHT && g.mining.status==CONTRACT_ACTIVE && g.throttle==0);
    CHECK(length(sub(g.position,mining_approach(0)))<ROUTE_ARRIVAL_RADIUS);
    CHECK(!chapter_waypoint(&g).label);
    for (unsigned frame=0;frame<120 && g.speed>0;frame++) tick(&g,(Input){0});
    CHECK(g.speed==0 && !g.route.plotted);
    unsigned patterns=0;
    for (unsigned rock=0;rock<MINING_ROCKS;rock++) {
        Game sample=g;
        sample.mining.rock=rock;
        sample.mining.status=CONTRACT_ACTIVE;
        sample.mining.quarry[rock]=(QuarryState){0};
        sample.screen=BERTH;
        CHECK(mining_fit_laser(&sample,FOCUS_LASER));
        sample.screen=FLIGHT;
        Vec first_view={0};
        unsigned mines_from_first_view=0;
        for (unsigned vein=0;vein<MINING_VEINS;vein++) {
            patterns|=1u<<mining_vein_pattern(rock,vein);
            CHECK(mining_vein_facets(rock,vein)>0);
            Vec face[3];
            mining_vein_surface(rock,vein,face);
            Vec normal=unit(cross(sub(face[1],face[0]),sub(face[2],face[0])));
            VeinStroke strokes[MINING_STROKES];
            mining_strokes(rock,vein,strokes);
            Vec target=scale(add(strokes[0].a,strokes[0].b),.5f);
            Vec view=add(target,scale(normal,1050));
            if (vein==0) first_view=view;
            aim_at_vein(&sample,rock,vein,first_view);
            MiningAim aim=mining_aim(&sample);
            if (aim.rock==rock && aim.vein==(int)vein) mines_from_first_view++;
            aim_at_vein(&sample,rock,vein,view);
            aim=mining_aim(&sample);
            CHECK(aim.rock==rock && aim.vein==(int)vein && !mining_collision(&sample));
            if (rock==0) {
                aim_at_vein(&g,0,vein,view);
                for (int frame=0;frame<112;frame++) tick(&g,(Input){.fire=true,.brake=true});
                CHECK(mining_vein_count(&g,0)==vein+1);
            }
        }
        CHECK(mines_from_first_view<MINING_VEINS);
    }
    CHECK(patterns==(1u<<MINING_PATTERNS)-1);
    CHECK(g.mining.status==CONTRACT_REPORT && g.mining.quarry[0].blast<1 &&
          g.map_cursor==MAP_MINING_STATION && g.route.destination==MAP_MINING_STATION);
    CHECK(cargo_weight_kg(&g,PROSPECTOR_SHIP)==CONTRACT_ORE*quarry_rocks[0].unit_kg);
    CHECK(checkpoint_update(&state,&g,"."));
    Game restored;
    game_new(&restored);
    CHECK(checkpoint_load_slot(&state,&restored,".",1));
    CHECK(restored.mining.status==CONTRACT_REPORT && restored.mining.quarry[0].veins==MINING_ALL_VEINS &&
          cargo_weight_kg(&restored,PROSPECTOR_SHIP)==CONTRACT_ORE*quarry_rocks[0].unit_kg &&
          restored.mining.ship==PROSPECTOR_SHIP && restored.mining.laser==BEAM_LASER);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.brake=true});
    tick(&g,(Input){.alternate=true});
    finish_auto_travel(&g);
    CHECK(g.docked_at==MAP_MINING_STATION && g.screen==BERTH);
    station_open(&g,STATION_MINING);
    g.mining.tab=MINING_CONTRACTS;
    tick(&g,(Input){.accept=true});
    CHECK(g.mining.status==CONTRACT_PAID && g.credits==415 && !cargo_weight_kg(&g,PROSPECTOR_SHIP));
    CHECK(checkpoint_delete(".",1));
}

static Game jump_gate_probe(float x) {
    Game g;
    game_new(&g);
    g.stage=TUG;
    g.screen=FLIGHT;
    g.tug_lesson=TUG_DOCK_APPROACH;
    g.position=add(jump_gate_position,vec(x,0,560));
    g.barge=add(g.position,vec(0,0,62));
    g.attitude=attitude_at(3.14159265f,0);
    g.tow_attitude=g.attitude;
    g.chase_forward=g.attitude.forward;
    g.throttle=1;
    return g;
}

static void check_jump_gate_collision(void) {
    // At 1055 m the tug fits, but the wider barge catches the illuminated rim.
    const float blocked_positions[]={1055,1400,2100};
    for (unsigned i=0;i<sizeof(blocked_positions)/sizeof(*blocked_positions);i++) {
        Game g=jump_gate_probe(blocked_positions[i]);
        for (unsigned frame=0;frame<60*20 && g.throttle>0;frame++) tick(&g,(Input){0});
        CHECK(g.speed==0 && g.throttle==0 && g.info && strstr(g.info,"Hit the Jump Gate frame"));
        CHECK(g.position.z>jump_gate_position.z);
        float stopped=g.position.z;
        for (unsigned frame=0;frame<60*2;frame++) tick(&g,(Input){.reverse=true});
        CHECK(g.position.z>stopped+10 && g.speed>0);
    }

    Game fast=jump_gate_probe(1400);
    fast.velocity=vec(0,0,-2000);
    game_step(&fast,(Input){0},1);
    CHECK(fast.speed==0 && fast.position.z>jump_gate_position.z);

    Game g=jump_gate_probe(950);
    for (unsigned frame=0;frame<60*25;frame++) tick(&g,(Input){0});
    CHECK(g.position.z<jump_gate_position.z-650 && g.barge.z<jump_gate_position.z-580);
    CHECK(g.speed>60 && !g.info && g.tug_lesson==TUG_DOCK_APPROACH);
}

static void check_overlapping_gate_selection(void) {
    const unsigned gate=2*JUMP_LANE+1;
    Vec center=cruise_gate_position(gate);
    Game g;
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=BEACON;
    g.position=add(center,vec(45,0,700));
    Vec to_pier=sub(g.beacon,g.position);
    g.attitude=attitude_at(atan2f(to_pier.x,to_pier.z),atan2f(to_pier.y,hypotf(to_pier.x,to_pier.z)));

    Game aligned=g;
    tick(&aligned,(Input){.accept=true});
    CHECK(aligned.vector_selection==VECTOR_GATE && aligned.selected_gate==gate);

    Game separated=g;
    separated.position.x+=55;
    tick(&separated,(Input){.accept=true});
    CHECK(separated.vector_selection==VECTOR_WAYPOINT);

    g.beacon=add(g.position,vec(-38,0,-400));
    Vec to_gate=sub(center,g.position);
    g.attitude=attitude_at(atan2f(to_gate.x,to_gate.z),0);
    tick(&g,(Input){.accept=true});
    CHECK(g.vector_selection==VECTOR_WAYPOINT);
}

static void cross_gate_manually(Game *g,unsigned gate) {
    Vec axis=cruise_gate_direction(gate);
    g->position=sub(cruise_gate_position(gate),scale(axis,90));
    g->attitude=attitude_at(atan2f(axis.x,axis.z),0);
    g->chase_forward=axis;
    g->throttle=1;
    g->speed=128;
    g->velocity=scale(axis,g->speed);
    tick(g,(Input){0});
    CHECK(g->gate_transit.active && g->gate_transit.entrance==gate);
    for (unsigned frame=0;frame<60*60 && g->gate_transit.active;frame++) tick(g,(Input){0});
    CHECK(!g->gate_transit.active);
}

static void test_manual_bounty_return(void) {
    Game g;
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=FREE_FLIGHT;
    g.contract_id=2;
    g.contract_status=CONTRACT_REPORT;
    g.position=contract_offer(g.contract_id).position;
    unsigned salvage_return=2*SALVAGE_LANE+1,cargo_return=2*CARGO_LANE+1;
    CHECK(plot_travel_route(&g,MAP_BREAKWATER) && g.route.count==2);
    CHECK(g.route.gates[0]==salvage_return && g.route.gates[1]==cargo_return);
    cross_gate_manually(&g,salvage_return);
    CHECK(!g.route.active && g.route.leg==1 && travel_next_gate(&g)==(int)cargo_return);
    CHECK(length(sub(chapter_waypoint(&g).position,g.position))<20000);
    CHECK(!cruise_gate_contact_visible(&g,cargo_return));
    tick(&g,(Input){.accept=true});
    CHECK(g.vector_selection==VECTOR_NONE);
    cross_gate_manually(&g,cargo_return);
    CHECK(!g.route.active && g.route.plotted && g.route.leg==g.route.count && g.route.destination==MAP_BREAKWATER);
    CHECK(length(sub(chapter_waypoint(&g).position,g.position))<12000);

    unsigned exit_gate=cargo_return^1u;
    Vec center=cruise_gate_position(exit_gate);
    g.position=add(center,vec(0,0,500));
    g.attitude=attitude_at(atan2f(0,-1),0);
    g.velocity=vec(0,0,0);
    CHECK(!cruise_gate_contact_visible(&g,exit_gate));
    tick(&g,(Input){.accept=true});
    CHECK(g.vector_selection!=VECTOR_GATE || g.selected_gate!=exit_gate);
    g.position=add(center,vec(0,0,2000));
    CHECK(cruise_gate_contact_visible(&g,exit_gate));
    tick(&g,(Input){.accept=true});
    CHECK(g.vector_selection==VECTOR_GATE && g.selected_gate==exit_gate);

    unsigned survey=2*SURVEY_LANE;
    center=cruise_gate_position(survey);
    g.position=add(center,vec(13000,0,0));
    g.attitude=attitude_at(atan2f(-1,0),0);
    g.vector_selection=VECTOR_NONE;
    tick(&g,(Input){.accept=true});
    CHECK(g.vector_selection!=VECTOR_GATE);
}

static void check_sector_local_areas(void) {
    for (MapSite site=MAP_BREAKWATER;site<MAP_SITE_COUNT;site++) {
        if (!system_sites[site].name) continue;
        Vec position=system_sites[site].position;
        CHECK(sector_local_area(position)==site);
        position.y+=20000;
        CHECK(sector_local_area(position)==site);
    }
    for (unsigned gate=0;gate<ROUTE_GATES;gate++) {
        const CruiseLane *lane=&cruise_lanes[gate/2];
        MapSite entrance=lane->sites[gate%2],destination=lane->sites[(gate^1u)%2];
        CHECK(sector_local_area(cruise_gate_position(gate))==entrance);
        CHECK(sector_local_area(cruise_gate_exit_position(gate))==destination);
        CHECK(!strcmp(cruise_gate_destination(gate),system_sites[destination].name));
    }
    CHECK(sector_local_area(vec(-215000,0,180000))==MAP_SITE_COUNT);
}

static void test_cruise_lane(CruiseLaneId lane) {
    Game g;
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=lane>=BELLWETHER_LANE ? FREE_FLIGHT : BEACON;
    g.route_leg=1;
    g.pier_cruise_taught=true;
    for (unsigned end=0;end<2;end++) {
        unsigned gate=2*lane+end;
        Vec axis=cruise_gate_direction(gate);
        g.position=sub(cruise_gate_position(gate),scale(axis,1650));
        g.attitude=attitude_at(atan2f(axis.x,axis.z),0);
        g.chase_forward=axis;
        g.throttle=.4f;
        g.velocity=scale(axis,49.2f);
        g.speed=49.2f;
        tick(&g,(Input){.accept=true});
        CHECK(g.vector_selection==VECTOR_GATE && g.selected_gate==gate);
        tick(&g,(Input){.assist=true});
        for (unsigned frame=0;frame<60*30 && !g.gate_transit.active;frame++) tick(&g,(Input){0});
        CHECK(g.gate_transit.active && g.gate_transit.entrance==gate && g.speed<125);
        for (unsigned frame=0;frame<60;frame++) tick(&g,(Input){0});
        CHECK(g.speed>1500 && g.speed<4500);
        for (unsigned frame=0;frame<2*60;frame++) tick(&g,(Input){0});
        CHECK(g.speed==TUG_LANE_SPEED);
        unsigned braking_frames=0;
        for (unsigned frame=0;frame<60*42 && g.gate_transit.active;frame++) {
            float previous_speed=g.speed;
            tick(&g,(Input){0});
            if (g.gate_transit.braking) {
                CHECK(previous_speed-g.speed<90 && g.speed<=previous_speed+.1f);
                braking_frames++;
            }
        }
        CHECK(!g.gate_transit.active && length(sub(g.position,cruise_gate_exit_position(gate)))<.1f);
        CHECK(fabsf(length(sub(g.position,cruise_gate_position(gate^1u)))-1230)<.1f);
        CHECK(braking_frames>=178 && braking_frames<=182 && fabsf(g.speed-49.2f)<.1f);
        CHECK(g.stage==(lane>=BELLWETHER_LANE ? FREE_FLIGHT : BEACON) && g.route_leg==1);
        CHECK(g.courier_sighted==(lane==JUMP_LANE));
        if (lane==JUMP_LANE && end==0) {
            Vec courier;
            CHECK(gate_courier_visible(&g,&courier));
            CHECK(length(sub(courier,cruise_gate_position(2*JUMP_LANE+1)))<4300);
        }
    }
}

static void fly_tug_opening(Game *g) {
    CHECK(g->screen==FLIGHT && g->stage==TUG && g->cinematic.id==SCENE_TUG);
    exit_scene(g,SCENE_TUG,false);
    float starting_throttle=g->throttle;
    tick(g,(Input){.accept=true,.up=true});
    CHECK(g->stage==TUG && g->tug_lesson==TUG_STEER && g->throttle==starting_throttle);
    Game waited=*g;
    for (unsigned frame=0;frame<60*90;frame++)
        game_step(&waited,(Input){.brake=true},1.0f/60);
    CHECK(waited.screen==FLIGHT && waited.stage==TUG && waited.tug_lesson==TUG_STEER);
    CHECK(length(sub(waited.position,g->position))==0 && length(sub(waited.barge,g->barge))==0);

    for (int frame=0;frame<60*50 && g->tug_lesson<TUG_SECURED;frame++) {
        Waypoint tow=chapter_waypoint(g);
        float distance=length(sub(tow.position,g->position));
        Input in=steer(g,tow.position);
        in.up=g->tug_lesson==TUG_THROTTLE || (g->throttle<.2f && distance>35);
        if (g->tug_lesson==TUG_THROTTLE || g->tug_lesson==TUG_LATCH ||
            (g->tug_lesson==TUG_BRAKE && distance<tow.radius)) {
            Game waiting=*g;
            tick(&waiting,(Input){0});
            CHECK(waiting.tug_lesson==g->tug_lesson && length(sub(waiting.position,g->position))==0 &&
                  length(sub(waiting.barge,g->barge))==0);
        }
        in.brake=g->tug_lesson>=TUG_BRAKE && distance<tow.radius;
        in.accept=g->tug_lesson==TUG_LATCH;
        tick(g,in);
        if (in.accept) {
            CHECK(g->tug_lesson==TUG_SECURED && g->cinematic.id==SCENE_NONE);
            CHECK(g->notice_time>1.9f && g->speed==0);
        }
    }
    CHECK(g->tug_lesson==TUG_SECURED);
    for (int frame=0;frame<3*60 && g->tug_lesson==TUG_SECURED;frame++) tick(g,(Input){0});
    CHECK(g->tug_lesson==TUG_DEPART && g->radio.id==RADIO_TOW_DEPART);
    CHECK(g->tow_camera_blend>.99f);
    Vec eye=sub(flight_camera_origin(g),g->position);
    CHECK(fabsf(dot(eye,g->attitude.up)-100)<.1f && fabsf(dot(eye,g->attitude.right))<.1f);
    CHECK(fabsf(dot(eye,g->attitude.forward)+166)<.1f);
    CHECK(dot(flight_camera_attitude(g).forward,g->attitude.up)<-.2f);
    Game maneuver=*g;
    for (unsigned frame=0;frame<120;frame++)
        tick(&maneuver,(Input){.x=.65f,.y=-.8f,.strafe=.65f});
    CHECK(fabsf(maneuver.tow_attitude.forward.y)>.1f && fabsf(maneuver.tow_attitude.right.y)>.05f);
    CHECK(fabsf(dot(maneuver.tow_attitude.forward,maneuver.tow_attitude.up))<.001f);
    CHECK(fabsf(length(maneuver.tow_attitude.up)-1)<.001f);
    CHECK(dot(maneuver.tow_attitude.up,bank_attitude(maneuver.attitude,maneuver.bank).up)>.9f);
    maneuver.tug_lesson=TUG_DOCK_CLEAR;
    Attitude detached=maneuver.tow_attitude;
    tick(&maneuver,(Input){.x=-1,.y=1});
    CHECK(length(sub(maneuver.tow_attitude.forward,detached.forward))==0 &&
          length(sub(maneuver.tow_attitude.up,detached.up))==0);
    for (unsigned frame=0;frame<120;frame++) tick(&maneuver,(Input){.brake=true});
    CHECK(maneuver.tow_camera_blend>.99f);
    maneuver.position=add(maneuver.barge,scale(maneuver.attitude.forward,300));
    tick(&maneuver,(Input){.brake=true});
    CHECK(maneuver.tow_camera_blend>.9f && maneuver.tow_camera_blend<1);
    for (unsigned frame=0;frame<120;frame++) tick(&maneuver,(Input){.brake=true});
    CHECK(maneuver.tow_camera_blend<.001f);
    Game direct=*g;
    direct.tug_lesson=TUG_DOCK_APPROACH;
    direct.position=chapter_waypoint(&direct).position;
    direct.tug_lesson=TUG_DEPART;
    tick(&direct,(Input){0});
    CHECK(direct.tug_lesson==TUG_DOCK_APPROACH && direct.speed==0);

    Game misaligned=*g;
    misaligned.tug_lesson=TUG_GATE_ENTRY;
    misaligned.position=cruise_gate_position(2*CARGO_LANE);
    misaligned.attitude=attitude_at(0,0);
    misaligned.velocity=vec(0,0,25);
    tick(&misaligned,(Input){.up=true});
    CHECK(misaligned.tug_lesson==TUG_GATE_ENTRY);

    Game assisted=misaligned;
    assisted.position=add(cruise_gate_position(2*CARGO_LANE),vec(850,120,-310));
    assisted.throttle=0;
    tick(&assisted,(Input){.assist=true});
    CHECK(!assisted.vector_assist && assisted.vector_selection==VECTOR_NONE);
    tick(&assisted,(Input){.accept=true});
    CHECK(assisted.vector_selection==VECTOR_NONE);
    Vec to_gate=sub(cruise_gate_position(2*CARGO_LANE),assisted.position);
    assisted.attitude=attitude_at(atan2f(to_gate.x,to_gate.z),atan2f(to_gate.y,hypotf(to_gate.x,to_gate.z)));
    assisted.chase_forward=assisted.attitude.forward;
    tick(&assisted,(Input){.accept=true});
    CHECK(assisted.vector_selection==VECTOR_WAYPOINT && !assisted.vector_assist);
    tick(&assisted,(Input){.assist=true});
    CHECK(assisted.vector_assist);
    Game override=assisted;
    tick(&override,(Input){.brake=true});
    CHECK(!override.vector_assist && override.vector_selection==VECTOR_WAYPOINT);
    for (unsigned frame=0;frame<60*90 && assisted.tug_lesson==TUG_GATE_ENTRY;frame++)
        tick(&assisted,(Input){0});
    CHECK(assisted.tug_lesson==TUG_IN_LANE && assisted.gate_transit.active && assisted.speed<65);
    CHECK(assisted.vector_selection==VECTOR_NONE && !assisted.vector_assist);

    unsigned lane_frames=0, flight_frames=0, approach_frames=0;
    bool handed_over=false, reached_cruise_speed=false;
    for (;flight_frames<60*420 && g->stage==TUG;flight_frames++) {
        Waypoint tow=chapter_waypoint(g);
        float distance=length(sub(tow.position,g->position));
        if (g->tug_lesson==TUG_IN_LANE) {
            Vec prior=g->position;
            tick(g,(Input){.x=1,.brake=true});
            float travelled=length(sub(g->position,prior));
            CHECK(travelled>0 && travelled<TUG_LANE_SPEED/60+.2f);
            if (g->tug_lesson==TUG_IN_LANE && g->speed==TUG_LANE_SPEED) reached_cruise_speed=true;
            lane_frames++;
            continue;
        }
        Input in=tow.label ? steer(g,tow.position) : (Input){0};
        in.up=g->throttle<.99f;
        if (g->tug_lesson==TUG_DOCK_APPROACH && distance<tow.radius) {
            in.up=false;
            in.brake=true;
            in.accept=g->speed<=tow.speed_limit;
        }
        TugLesson previous=g->tug_lesson;
        if (previous==TUG_DOCK_APPROACH) approach_frames++;
        tick(g,in);
        CHECK(!g->info || !strstr(g->info,"Hit the Jump Gate frame"));
        if (previous==TUG_DOCK_APPROACH && g->tug_lesson==TUG_DOCK_CLEAR) {
            CHECK(in.accept && g->throttle==0);
            handed_over=true;
        }
    }
    float lane_seconds=length(sub(cruise_gate_exit_position(2*CARGO_LANE),cruise_gate_position(2*CARGO_LANE)))/
                       TUG_LANE_SPEED+CRUISE_GATE_ACCEL_SECONDS;
    CHECK(fabsf(lane_frames/60.f-lane_seconds)<.25f);
    CHECK(flight_frames>=215*60 && flight_frames<=290*60);
    CHECK(approach_frames>=25*60 && approach_frames<=50*60);
    CHECK(reached_cruise_speed && handed_over && !g->courier_sighted);
    CHECK(g->screen==BERTH && g->stage==COLLECT && g->credits==90 && g->cells==0);
    CHECK(g->station_page==STATION_HUB && g->station_service==STATION_EXCHANGE);
    CHECK(g->cinematic.id==SCENE_TUG_HANDOFF);
    exit_scene(g,SCENE_TUG_HANDOFF,false);

}

static void collect_repair_cell(Game *g) {
    tick(g,(Input){.pause=true});
    CHECK(g->stage==COLLECT && g->station_page==STATION_EXCHANGE);
    CHECK(g->shop_panel==SHOP_DEALER && g->dealer_row==SALE_CELL);
    tick(g,(Input){.accept=true});
    CHECK(shop_quote(g).action==SHOP_COLLECT && shop_quote(g).credits==0);
    tick(g,(Input){.accept=true});
    CHECK(g->stage==POWERUP && g->cells==1 && g->credits==90);
    CHECK(g->shop_panel==SHOP_DEALER && shop_quote(g).action==SHOP_CELL);
}

static void power_up_cutter(Game *g) {
    CHECK(g->stage==POWERUP && g->station_page==STATION_HUB && g->station_service==STATION_OPS);
    tick(g,(Input){.accept=true});
    CHECK(g->station_page==STATION_OPS && shop_quote(g).action==SHOP_POWERUP);
    tick(g,(Input){.accept=true});
    CHECK(g->stage==POWERUP && g->cinematic.id==SCENE_POWERUP);
    Game skipped=*g;
    tick(&skipped,(Input){.back=true});
    CHECK(skipped.stage==FREE_FLIGHT && skipped.chapter_jobs==CHAPTER_BOUNTY && skipped.cells==0);

    unsigned startup_frames=0;
    for (;startup_frames<60*9 && g->cinematic.id!=SCENE_NONE;startup_frames++) {
        tick(g,(Input){0});
        if (g->cinematic.id!=SCENE_NONE) CHECK(g->stage==POWERUP && g->cells==1);
    }
    CHECK(g->cinematic.id==SCENE_NONE);
    CHECK(startup_frames>=60*7 && g->stage==FREE_FLIGHT && g->chapter_jobs==CHAPTER_BOUNTY && g->cells==0);
}

static void test_subtitle_timing(void) {
    CHECK(subtitle_seconds("Hold.")==4);
    float ten_words=10*60.0f/91;
    CHECK(fabsf(subtitle_seconds("One two  three four five six seven eight nine ten.")-ten_words)<.001f);
    CHECK(subtitle_seconds("One two three four five six seven eight nine ten eleven twelve.")>ten_words);
    Cutscene scene;
    cutscene_begin(&scene,SCENE_TUG);
    const SceneCue *cue=cutscene_cue(&scene);
    CHECK(cue->speaker==SPEAKER_TAMSIN && cue->shot==0 && !strcmp(cue->line,"Vale... Vale... VALE!!"));
    float duration=cutscene_cue_seconds(cue);
    cutscene_step(&scene,duration-.1f,false,false,false);
    CHECK(scene.cue==0);
    cutscene_step(&scene,.11f,false,false,false);
    CHECK(scene.cue==1 && cutscene_cue(&scene)->shot==1 && cutscene_cue(&scene)->speaker==SPEAKER_TAMSIN);
    cutscene_step(&scene,0,true,false,false);
    CHECK(cutscene_cue(&scene)->speaker==SPEAKER_VALE && strstr(cutscene_cue(&scene)->line,"my first run"));
    cutscene_step(&scene,0,true,false,false);
    CHECK(strstr(cutscene_cue(&scene)->line,"Its thrusters are out"));
    Radio radio;
    radio_begin(&radio,RADIO_RANGE);
    const RadioCue *transmission=radio_cue(&radio);
    CHECK(transmission->speaker==SPEAKER_OREL);
    duration=subtitle_seconds(transmission->line);
    radio_step(&radio,duration-.1f);
    CHECK(radio.cue==0);
    radio_step(&radio,.11f);
    CHECK(radio.cue==1);
}

static void fly_route_leg(Game *g) {
    Stage stage=g->stage;
    unsigned leg=g->route_leg;
    Waypoint waypoint=chapter_waypoint(g);
    bool pier=stage==BEACON && leg==0;
    if (pier_cruise_lesson(g)) {
        tick(g,(Input){.accept=true});
        tick(g,(Input){.cruise=true});
        CHECK(!pier_cruise_lesson(g) && g->vector_assist && g->cruise_charge>0);
    }
    if (waypoint.speed_limit>0) {
        Game too_fast=*g;
        too_fast.position=waypoint.position;
        too_fast.velocity=scale(g->attitude.forward,180);
        too_fast.speed=180;
        game_step(&too_fast,(Input){0},1.0f/60);
        CHECK(too_fast.stage==stage && too_fast.route_leg==leg);
        CHECK(too_fast.speed>waypoint.speed_limit);
    }
    for (int frame=0;frame<60*200 && g->stage==stage && g->route_leg==leg;frame++) {
        float distance=length(sub(waypoint.position,g->position));
        Input in=steer(g,waypoint.position);
        bool turning=fabsf(in.x)>.55f || fabsf(in.y)>.55f;
        bool slow=waypoint.speed_limit>0 && distance<waypoint.radius+750;
        float throttle=slow && waypoint.speed_limit<70 ? .4f : slow ? .6f : .8f;
        in.up=g->throttle<throttle-.05f;
        in.down=g->throttle>throttle+.05f;
        in.brake=turning || (slow && g->speed>waypoint.speed_limit);
        in.faster=pier && !turning && g->energy>25;
        in.cruise=!pier && !turning && !slow && distance>waypoint.radius+1000 &&
                  !g->cruising && g->cruise_charge==0;
        tick(g,in);
    }
    CHECK(g->stage!=stage || g->route_leg==leg+1);
}

static void inspect(Game *g,ShopPanel panel,int row) {
    tick(g,(Input){.pause=true});
    tick(g,(Input){.back=true});
    CHECK(g->station_page==STATION_HUB);
    bool supplies=panel==SHOP_INVENTORY ? row>=INV_SEAL : row>=SALE_CELL;
    StationPage page=supplies ? STATION_EXCHANGE : STATION_OUTFITTER;
    for (int attempt=0;attempt<STATION_PAGES && g->station_service!=page;attempt++)
        tick(g,(Input){.down=true});
    tick(g,(Input){.accept=true});
    CHECK(g->station_page==page);
    for (int attempt=0;attempt<2 && g->shop_panel!=panel;attempt++)
        tick(g,(Input){.left=g->shop_panel>panel,.aim_mode=g->shop_panel<panel});
    CHECK(g->shop_panel==panel);
    for (int attempt=0;attempt<INVENTORY_ROWS &&
         (panel==SHOP_INVENTORY ? g->inventory_row : g->dealer_row)!=row;attempt++)
        tick(g,(Input){.down=true});
    CHECK((panel==SHOP_INVENTORY ? g->inventory_row : g->dealer_row)==row);
    int credits=g->credits;
    tick(g,(Input){.accept=true});
    CHECK(g->shop_panel==SHOP_TRANSACTION && g->shop_source==panel && g->credits==credits);
}

static void choose_title(TitleMenu *menu,Game *g,Checkpoint *state,TitleChoice choice) {
    CHECK(menu->active && menu->page==TITLE_HOME);
    for (unsigned i=0;i<TITLE_CHOICES && menu->row!=(unsigned)choice;i++)
        CHECK(title_step(menu,(Input){.down=true},g,state));
    CHECK(menu->row==(unsigned)choice);
}

static void fly_chapter_job_route(Game *g,MapSite site) {
    CHECK(plot_travel_route(g,site));
    g->map_cursor=site;
    CHECK(game_map_input(g,(Input){.alternate=true}));
    finish_auto_travel(g);
}

static void fly_tow_contract(Game *g,unsigned listing) {
    int credits=g->credits;
    MiningShip boarded=g->mining.ship;
    unsigned plate=cargo_material_count(g,boarded,REFINED_FIRST);
    bool freight=listing==TOW_FREIGHT_RUN;
    game_open_tow_board(g);
    CHECK(g->tow_board && g->screen==BERTH);
    if (listing==1) tick(g,(Input){.down=true});
    CHECK(tow_listing(g)==listing);
    tick(g,(Input){.accept=true});
    CHECK(g->tow_contract==listing+1 && g->stage==TUG && !checkpoint_can_save(g));
    if (freight) CHECK(cargo_material_count(g,boarded,REFINED_FIRST)==plate-REFINE_OUTPUT);
    bool latched=false,released=false;
    Vec detached={0};
    unsigned gates=0;
    for (unsigned frame=0;frame<60*440 && g->stage==TUG;frame++) {
        Waypoint waypoint=chapter_waypoint(g);
        float distance=length(sub(waypoint.position,g->position));
        TugLesson leg=g->tug_lesson;
        Input input=waypoint.label ? steer(g,waypoint.position) : (Input){0};
        input.up=g->throttle<.99f && waypoint.label;
        if (leg==TUG_BRAKE || leg==TUG_DOCK_APPROACH) {
            bool inside=distance<waypoint.radius;
            input.brake=inside;
            input.up=!inside && g->throttle<(distance<waypoint.radius+85 ? .2f : .8f);
            input.down=!inside && distance<waypoint.radius+85 && g->throttle>.2f;
            input.accept=leg==TUG_DOCK_APPROACH && inside && g->speed<=waypoint.speed_limit;
        } else if (leg==TUG_LATCH) input=(Input){.accept=true};
        else if (leg==TUG_GATE_ENTRY) {
            if (g->vector_assist) input=(Input){0};
            else if (g->vector_selection==VECTOR_WAYPOINT) input=(Input){.cruise=true};
            else if (flight_target_candidate(g).selection==VECTOR_WAYPOINT) input=(Input){.accept=true};
            else {
                input.brake=hypotf(input.x,input.y)>.6f;
                input.up=!input.brake && input.up;
            }
        } else if (leg==TUG_IN_LANE) input=(Input){0};
        tick(g,input);
        if (leg==TUG_GATE_ENTRY && g->tug_lesson==TUG_IN_LANE) {
            CHECK(freight && g->gate_transit.entrance==(gates==0 ? 2*SALVAGE_LANE+1 : 2*CARGO_LANE+1));
            gates++;
        }
        if (g->tug_lesson==TUG_SECURED) latched=true;
        if (leg==TUG_DOCK_APPROACH && g->tug_lesson==TUG_DOCK_CLEAR) {
            CHECK(input.accept && g->throttle==0);
            detached=g->barge;
            released=true;
        }
        if (released && g->stage==TUG) CHECK(length(sub(g->barge,detached))==0);
    }
    CHECK(latched && released && g->stage==FREE_FLIGHT && g->screen==BERTH && !g->tow_contract);
    CHECK(gates==(freight ? 2u : 0u));
    CHECK(g->docked_at==(freight ? MAP_BREAKWATER : MAP_MINING_STATION) && g->mining.ship==boarded);
    CHECK(g->credits==credits+tow_offers[listing].payout);
    CHECK(cargo_material_count(g,boarded,REFINED_FIRST)==plate-(freight ? REFINE_OUTPUT : 0));
    tick(g,(Input){0});
    CHECK(g->credits==credits+tow_offers[listing].payout);
}

static void test_chapter_jobs(Game g) {
    Checkpoint slot;
    CHECK(checkpoint_create(&slot,&g,".",2));
    game_new(&g);
    CHECK(checkpoint_load_slot(&slot,&g,".",2));
    g.invert_y=false;
    CHECK(g.chapter_jobs==CHAPTER_BOUNTY && g.mining.ship==COURIER_SHIP);
    CHECK(!system_site_available(&g,MAP_KILN) && !system_site_available(&g,MAP_JUMP));
    CHECK(bounty_board_rows(&g)==1 && board_offer(&g,0).id==CHAPTER_BOUNTY_ID);
    station_open(&g,STATION_CONTRACTS);
    tick(&g,(Input){.accept=true});
    CHECK(g.contract_status==CONTRACT_ACTIVE && g.contract_id==CHAPTER_BOUNTY_ID);
    fly_chapter_job_route(&g,MAP_BOUNTY);
    CHECK(g.bounty_started && g.enemies[BOUNTY_TARGET].alive && g.enemies[BOUNTY_TARGET+1].alive);
    for (unsigned frame=0;frame<60*100 && g.screen==FLIGHT && flight_threats_remain(&g);frame++) {
        int enemy=g.enemies[BOUNTY_TARGET].alive ? BOUNTY_TARGET : BOUNTY_TARGET+1;
        g.target=enemy;
        tick(&g,fight(&g,enemy));
    }
    CHECK(g.contract_status==CONTRACT_REPORT && g.hull>0 && !flight_threats_remain(&g));
    fly_chapter_job_route(&g,MAP_BREAKWATER);
    station_open(&g,STATION_CONTRACTS);
    tick(&g,(Input){.accept=true});
    CHECK(g.chapter_jobs==CHAPTER_MINING && g.mining.ship==PROSPECTOR_SHIP &&
          mining_owns_ship(&g,COURIER_SHIP) && g.mining.laser==BEAM_LASER);
    CHECK(checkpoint_save_slot(&slot,&g,".",2));
    game_new(&g);
    CHECK(checkpoint_load_slot(&slot,&g,".",2) && g.chapter_jobs==CHAPTER_MINING &&
          g.mining.ship==PROSPECTOR_SHIP && g.contract_status==CONTRACT_PAID);
    fly_chapter_job_route(&g,MAP_MINING_STATION);
    station_open(&g,STATION_MINING);
    g.mining.tab=MINING_CONTRACTS;
    CHECK(mining_rows(&g)==1);
    tick(&g,(Input){.accept=true});
    CHECK(g.mining.status==CONTRACT_ACTIVE && g.mining.rock==0);
    fly_chapter_job_route(&g,MAP_QUARRY);
    CHECK(g.screen==FLIGHT && mining_field(&g));
    for (unsigned vein=0;vein<MINING_VEINS;vein++) {
        Vec surface[3];
        VeinStroke ore[MINING_STROKES];
        mining_vein_surface(0,vein,surface);
        mining_strokes(0,vein,ore);
        Vec normal=unit(cross(sub(surface[1],surface[0]),sub(surface[2],surface[0])));
        aim_at_vein(&g,0,vein,add(scale(add(ore[0].a,ore[0].b),.5f),scale(normal,1050)));
        g.chase_forward=g.attitude.forward;
        g.guns_enabled=1u<<(GUN_COUNT-1);
        for (unsigned frame=0;frame<115;frame++) tick(&g,(Input){.brake=true,.fire=true});
        CHECK(mining_vein_count(&g,0)==vein+1);
    }
    CHECK(g.mining.status==CONTRACT_REPORT);
    fly_chapter_job_route(&g,MAP_MINING_STATION);
    station_open(&g,STATION_MINING);
    g.mining.tab=MINING_CONTRACTS;
    tick(&g,(Input){.accept=true});
    CHECK(g.chapter_jobs==CHAPTER_REFINING && g.mining.status==CONTRACT_PAID &&
          cargo_material_count(&g,PROSPECTOR_SHIP,0)==REFINE_INPUT);
    CHECK(cargo_reserved(&g,0) && commodity_limit(&g,0,false)==0);
    CHECK(refinery_process(&g,0,1) && g.chapter_jobs==CHAPTER_TOWING);
    CHECK(cargo_reserved(&g,REFINED_FIRST));
    CHECK(checkpoint_save_slot(&slot,&g,".",2));
    game_new(&g);
    CHECK(checkpoint_load_slot(&slot,&g,".",2) && g.chapter_jobs==CHAPTER_TOWING &&
          cargo_material_count(&g,PROSPECTOR_SHIP,REFINED_FIRST)==REFINE_OUTPUT);
    Game interrupted=g;
    game_open_tow_board(&interrupted);
    tick(&interrupted,(Input){.accept=true});
    CHECK(chapter_freight_tow(&interrupted) &&
          cargo_material_count(&interrupted,PROSPECTOR_SHIP,REFINED_FIRST)==0);
    CHECK(checkpoint_update(&slot,&interrupted,"."));
    game_new(&interrupted);
    CHECK(checkpoint_load_slot(&slot,&interrupted,".",2) && interrupted.chapter_jobs==CHAPTER_TOWING &&
          !interrupted.tow_contract && cargo_material_count(&interrupted,PROSPECTOR_SHIP,REFINED_FIRST)==REFINE_OUTPUT);
    Game optional=g;
    optional.chapter_jobs=CHAPTER_JOBS_NONE;
    for (unsigned listing=0;listing<TOW_LISTINGS;listing++) {
        Game job=optional;
        fly_tow_contract(&job,listing);
        CHECK(job.chapter_jobs==CHAPTER_JOBS_NONE);
    }
    fly_tow_contract(&g,TOW_FREIGHT_RUN);
    CHECK(g.chapter_jobs==CHAPTER_PLATES_DELIVERED && !g.route.plotted && g.docked_at==MAP_BREAKWATER);
    CHECK(checkpoint_save_slot(&slot,&g,".",2));
    int tow_credits=g.credits;
    CHECK(checkpoint_load_slot(&slot,&g,".",2) && g.chapter_jobs==CHAPTER_PLATES_DELIVERED && g.credits==tow_credits);
    CHECK(chapter_check_ride_ready(&g) && g.mining.ship==PROSPECTOR_SHIP);
    tick(&g,(Input){.accept=true});
    CHECK(g.cinematic.id==SCENE_LAUNCH && g.stage==BEACON && g.chapter_jobs==CHAPTER_CHECK_RIDE &&
          g.mining.ship==COURIER_SHIP && mining_owns_ship(&g,PROSPECTOR_SHIP) &&
          cargo_material_count(&g,PROSPECTOR_SHIP,REFINED_FIRST)==0);
    exit_scene(&g,SCENE_LAUNCH,true);
    while (g.stage==BEACON) fly_route_leg(&g);
    CHECK(g.stage==TRACK && g.enemies[0].alive);
    tick(&g,(Input){.accept=true,.fire=true});
    for (unsigned frame=0;frame<120 && g.stage==TRACK;frame++) tick(&g,(Input){.brake=true,.fire=true});
    CHECK(g.stage==RANGE_PASSED && g.radio.id==RADIO_DISTRESS && g.mining.ship==COURIER_SHIP);
    for (unsigned frame=0;frame<60*6;frame++) tick(&g,(Input){0});
    tick(&g,(Input){.accept=true});
    tick(&g,(Input){.cruise=true});
    for (unsigned frame=0;frame<60*45 && g.handoff==SCENE_NONE;frame++) tick(&g,(Input){0});
    finish_handoff(&g,SCENE_AMBUSH);
    exit_scene(&g,SCENE_AMBUSH,true);
    for (unsigned frame=0;frame<60*35 && g.stage==RANGE_PASSED;frame++) tick(&g,(Input){0});
    CHECK(g.stage==DEFEND);
    for (unsigned frame=0;frame<60*65 && g.stage==DEFEND && g.screen==FLIGHT && g.handoff==SCENE_NONE;frame++)
        tick(&g,g.target<0 ? (Input){.accept=true,.brake=true} : fight(&g,g.target));
    CHECK(g.handoff==SCENE_RECORDER && g.escort_health>0);
    finish_handoff(&g,SCENE_RECORDER);
    exit_scene(&g,SCENE_RECORDER,true);
    approach(&g,g.cargo,77);
    for (unsigned frame=0;frame<60;frame++) tick(&g,(Input){.brake=true});
    tick(&g,(Input){.accept=true,.brake=true});
    CHECK(g.stage==RETURN && g.salvage==1);
    while (g.route_leg<CHAPTER_DOCK_LEG) fly_route_leg(&g);
    Vec dock_guide;
    for (unsigned leg=0;leg<3 && dock_approach_point(&g,&dock_guide);leg++)
        approach(&g,dock_guide,90);
    approach(&g,g.station,1050);
    tick(&g,(Input){.accept=true});
    finish_handoff(&g,SCENE_DOCK);
    exit_scene(&g,SCENE_DOCK,true);
    CHECK(g.stage==OUTFIT && g.screen==BERTH);
    CHECK(checkpoint_save_slot(&slot,&g,".",2));
    game_new(&g);
    CHECK(checkpoint_load_slot(&slot,&g,".",2) && g.stage==OUTFIT && g.chapter_jobs==CHAPTER_CHECK_RIDE &&
          mining_owns_ship(&g,COURIER_SHIP) && mining_owns_ship(&g,PROSPECTOR_SHIP));
    inspect(&g,SHOP_INVENTORY,INV_SEAL);
    tick(&g,(Input){.accept=true});
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    tick(&g,(Input){.accept=true});
    inspect(&g,SHOP_INVENTORY,INV_CENTER);
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    tick(&g,(Input){.accept=true});
    CHECK(g.sold && g.equipped);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true});
    finish_handoff(&g,SCENE_REPORT);
    exit_scene(&g,SCENE_REPORT,true);
    CHECK(g.stage==FILED && g.screen==DEBRIEF);
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==FREE_FLIGHT && g.chapter_jobs==CHAPTER_JOBS_NONE &&
          mining_owns_ship(&g,PROSPECTOR_SHIP) && system_site_available(&g,MAP_KILN));
    CHECK(checkpoint_delete(".",2));
}

static void test_title(void) {
    TitleMenu menu;
    Checkpoint state;
    Game g;
    game_new(&g);
    title_init(&menu,".");
    CHECK(menu.row==TITLE_CONTINUE && title_continue_slot(&menu)==0 && title_pitch(&menu));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && g.screen==DEBRIEF && g.credits==185 && g.invert_y && state.slot==0);

    title_open(&menu,false);
    choose_title(&menu,&g,&state,TITLE_START);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.page==TITLE_NEW_SLOT && menu.slot==1);
    CHECK(title_step(&menu,(Input){.up=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.active && !menu.play_intro && menu.notice && checkpoint_info(".",0).stage==FILED);
    CHECK(title_step(&menu,(Input){.down=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && menu.play_intro && state.slot==1 && state.generation==1 && g.credits==90);
    CHECK(checkpoint_info(".",1).stage==TUG && g.invert_y);
    title_open(&menu,false);
    choose_title(&menu,&g,&state,TITLE_CONTINUE);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && !menu.play_intro && g.stage==TUG && g.invert_y);
    fly_tug_opening(&g);
    CHECK(checkpoint_update(&state,&g,"."));
    CHECK(checkpoint_info(".",1).stage==COLLECT && state.generation==2);
    title_open(&menu,false);
    choose_title(&menu,&g,&state,TITLE_CONTINUE);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(g.stage==COLLECT && g.cells==0 && g.station_service==STATION_EXCHANGE);
    collect_repair_cell(&g);
    CHECK(checkpoint_update(&state,&g,"."));
    CHECK(checkpoint_info(".",1).stage==POWERUP && state.generation==3);
    title_open(&menu,false);
    choose_title(&menu,&g,&state,TITLE_CONTINUE);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && g.cells==1);
    power_up_cutter(&g);
    CHECK(checkpoint_update(&state,&g,"."));
    CHECK(checkpoint_info(".",1).chapter_jobs==CHAPTER_BOUNTY && state.generation==4);
    test_chapter_jobs(g);

    g.credits=101;
    CHECK(checkpoint_update(&state,&g,"."));
    CHECK(checkpoint_info(".",1).credits==101 && checkpoint_info(".",0).credits==185);
    title_init(&menu,".");
    CHECK(title_continue_slot(&menu)==1);
    choose_title(&menu,&g,&state,TITLE_OPTIONS);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(title_pitch(&menu));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!title_pitch(&menu));
    title_init(&menu,".");
    CHECK(!title_pitch(&menu) && title_continue_slot(&menu)==1);

    choose_title(&menu,&g,&state,TITLE_LOAD);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.page==TITLE_LOAD_SLOT && menu.slot==1);
    CHECK(title_step(&menu,(Input){.up=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && state.slot==0 && g.credits==185 && !g.invert_y);

    title_open(&menu,true);
    CHECK(menu.page==TITLE_CONFIRM_RETURN && !menu.confirm);
    CHECK(title_step(&menu,(Input){.back=true},&g,&state));
    CHECK(!menu.active);
    title_open(&menu,false);
    choose_title(&menu,&g,&state,TITLE_DELETE);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(title_step(&menu,(Input){.down=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.page==TITLE_CONFIRM_DELETE && !menu.confirm);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(checkpoint_info(".",1).credits==101);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(title_step(&menu,(Input){.down=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(checkpoint_info(".",1).status==SAVE_EMPTY && checkpoint_info(".",0).status==SAVE_VALID);
    CHECK(fopen("./brink-2-0.sav","rb")==NULL && fopen("./brink-2-1.sav","rb")==NULL);

    FILE *invalid=fopen("./brink-3-1.sav","w");
    CHECK(invalid && fclose(invalid)==0);
    CHECK(checkpoint_info(".",2).status==SAVE_UNREADABLE);
    CHECK(!checkpoint_create(&state,&g,".",2));
    CHECK(checkpoint_delete(".",2));
    CHECK(checkpoint_info(".",2).status==SAVE_EMPTY);

    CHECK(title_step(&menu,(Input){.back=true},&g,&state));
    choose_title(&menu,&g,&state,TITLE_EXIT);
    CHECK(!title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(checkpoint_delete(".",0) && remove("./brink-options.cfg")==0);
}

int main(void) {
    check_jump_gate_collision();
    check_overlapping_gate_selection();
    test_manual_bounty_return();
    check_sector_local_areas();
    for (CruiseLaneId lane=CARGO_LANE;lane<CRUISE_LANE_COUNT;lane++) test_cruise_lane(lane);
    test_subtitle_timing();
    check_port_scenes();
    check_dock_bay_collision();
    check_free_mining_travel();
    check_manual_mining_return();
    Game loadout;
    game_new(&loadout);
    inspect(&loadout,SHOP_DEALER,SALE_KITE);
    CHECK(shop_quote(&loadout).credits==-64);
    tick(&loadout,(Input){.back=true});
    CHECK(loadout.shop_panel==SHOP_DEALER && loadout.credits==90);
    tick(&loadout,(Input){.accept=true});
    tick(&loadout,(Input){.accept=true});
    CHECK(loadout.credits==26 && spare_guns(&loadout,KITE)==1 && mounted_gun(&loadout,2)==EMPTY);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==KITE && loadout.guns_enabled==7);
    inspect(&loadout,SHOP_DEALER,SALE_ROUND);
    tick(&loadout,(Input){.accept=true});
    CHECK(loadout.rounds==1 && loadout.credits==14);
    inspect(&loadout,SHOP_INVENTORY,INV_CENTER);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==EMPTY && spare_guns(&loadout,KITE)==1 && loadout.guns_enabled==3);
    inspect(&loadout,SHOP_INVENTORY,INV_KITE);
    CHECK(shop_can_sell(&loadout));
    tick(&loadout,(Input){.alternate=true});
    CHECK(shop_quote(&loadout).action==SHOP_SELL && shop_quote(&loadout).credits==32);
    tick(&loadout,(Input){.accept=true});
    CHECK(loadout.credits==46 && spare_guns(&loadout,KITE)==0 && loadout.rounds==1);
    loadout.credits=215;
    inspect(&loadout,SHOP_DEALER,SALE_NEEDLE);
    tick(&loadout,(Input){.accept=true});
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE);
    inspect(&loadout,SHOP_DEALER,SALE_KITE);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE && spare_guns(&loadout,KITE)==1);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==KITE && spare_guns(&loadout,NEEDLE)==1);
    inspect(&loadout,SHOP_INVENTORY,INV_NEEDLE);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE && spare_guns(&loadout,KITE)==1 && loadout.credits==11);

    Game g;
    game_new(&g);
    CHECK(g.station_page==STATION_HUB && g.station_service==STATION_OPS);
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==BERTH && g.station_page==STATION_OPS);
    tick(&g,(Input){.back=true});
    CHECK(g.station_page==STATION_HUB);
    inspect(&g,SHOP_INVENTORY,INV_SEAL);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==90 && g.stage==LAUNCH);
    tick(&g,(Input){.pause=true});
    unsigned launch_frame=frames;
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==FLIGHT && g.stage==BEACON && g.cinematic.id==SCENE_LAUNCH);
    tick(&g,(Input){.pause=true});
    float elapsed=g.cinematic.elapsed;
    tick(&g,(Input){.accept=true,.faster=true,.up=true});
    CHECK(g.cinematic.paused && g.cinematic.elapsed==elapsed && g.cinematic.cue==0);
    CHECK(g.throttle==.30f && g.energy==100);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true,.fire=true});
    CHECK(g.cinematic.cue==1 && g.impact_flashes[0].remaining==0);
    exit_scene(&g,SCENE_LAUNCH,false);
    CHECK(g.stage==BEACON && g.route_leg==0 && g.energy==100);
    Game boosted=g;
    tick(&boosted,(Input){.faster=true,.brake=true});
    CHECK(!boosted.boosting && boosted.energy==100);
    tick(&boosted,(Input){.faster=true});
    CHECK(boosted.boosting && boosted.energy<100);
    tick(&boosted,(Input){0});
    CHECK(!boosted.boosting);
    tick(&boosted,(Input){.faster=true});
    CHECK(boosted.boosting);
    Game pier_only=g;
    pier_only.position=pier_only.beacon;
    tick(&pier_only,(Input){0});
    CHECK(pier_only.stage==BEACON && pier_only.route_leg==1 && pier_only.energy==100);
    CHECK(pier_cruise_lesson(&pier_only) && pier_only.throttle==0 && pier_only.speed==0);
    tick(&pier_only,(Input){.cruise=true,.up=true});
    CHECK(pier_cruise_lesson(&pier_only) && pier_only.cruise_charge==0 && pier_only.speed==0);
    tick(&pier_only,(Input){.accept=true});
    tick(&pier_only,(Input){.assist=true});
    CHECK(pier_cruise_lesson(&pier_only) && pier_only.vector_selection==VECTOR_WAYPOINT && !pier_only.vector_assist);
    const RadioId outbound_calls[]={RADIO_NONE,RADIO_PIER,RADIO_RANGE,RADIO_EDGE};
    while (g.stage==BEACON) {
        fly_route_leg(&g);
        if (g.stage==BEACON) CHECK(g.radio.id==outbound_calls[g.route_leg]);
    }
    CHECK(g.stage==TRACK && g.enemies[0].alive);
    CHECK(g.radio.id==RADIO_NONE);
    tick(&g,(Input){.accept=true,.fire=true});
    for (int n=0;n<100 && g.stage==TRACK;n++) tick(&g,(Input){.brake=true,.fire=true});
    CHECK(g.stage==RANGE_PASSED && g.cinematic.id==SCENE_NONE && g.enemies[1].alive && g.enemies[2].alive);
    CHECK(g.info_time>0 && strstr(g.info,"Range check passed"));
    CHECK(g.notice_time<=0 && g.radio.id==RADIO_DISTRESS);
    const Vec range_exit=g.position, plover=g.barge;
    CHECK(length(sub(chapter_waypoint(&g).position,range_exit))>5000);
    Game early_scene=g;
    early_scene.position=add(plover,vec(0,0,-4960));
    early_scene.velocity=vec(0,0,0);
    early_scene.speed=early_scene.throttle=0;
    for (int n=0;n<200;n++) tick(&early_scene,(Input){0});
    CHECK(early_scene.handoff==SCENE_AMBUSH && early_scene.cinematic.id==SCENE_NONE);
    CHECK(early_scene.radio.id==RADIO_DISTRESS && early_scene.radio.elapsed>0);
    for (int n=0;n<600 && early_scene.cinematic.id==SCENE_NONE;n++) tick(&early_scene,(Input){0});
    CHECK(early_scene.cinematic.id==SCENE_AMBUSH && early_scene.radio.id==RADIO_NONE);
    for (int n=0;n<60*6;n++) tick(&g,(Input){0});
    CHECK(g.stage==RANGE_PASSED && g.handoff==SCENE_NONE && g.cinematic.id==SCENE_NONE);
    CHECK(radio_cue(&g.radio)->speaker==SPEAKER_OREL);
    tick(&g,(Input){.accept=true});
    CHECK(g.vector_selection==VECTOR_WAYPOINT);
    tick(&g,(Input){.cruise=true});
    for (int n=0;n<60*45 && g.handoff==SCENE_NONE;n++) tick(&g,(Input){0});
    CHECK(g.stage==RANGE_PASSED && g.handoff==SCENE_AMBUSH && g.speed>0);
    CHECK(length(sub(g.position,range_exit))>0);
    CHECK(length(sub(g.position,plover))>5000);
    Vec held_positions[2]={g.enemies[1].position,g.enemies[2].position};
    for (int i=1;i<=2;i++) {
        CHECK(g.enemies[i].state==ENEMY_HOLD);
        CHECK(length(sub(g.enemies[i].position,g.barge))>750);
    }
    CHECK(g.escort_health==200 && plover_hull_percent(&g)==100 && g.hull==100);
    Game stopped=g;
    stopped.velocity=vec(0,0,0);
    stopped.speed=0;
    for (int n=0;n<200;n++) tick(&stopped,(Input){.brake=true});
    CHECK(stopped.cinematic.id==SCENE_NONE && stopped.handoff==SCENE_AMBUSH);

    const Vec approach_position=g.position;
    for (int n=0;n<179;n++) tick(&g,(Input){0});
    CHECK(g.handoff==SCENE_AMBUSH && g.cinematic.id==SCENE_NONE);
    for (int n=0;n<60 && g.cinematic.id==SCENE_NONE;n++) tick(&g,(Input){0});
    CHECK(g.handoff==SCENE_NONE && g.cinematic.id==SCENE_AMBUSH);
    float scene_range=length(sub(g.position,plover));
    CHECK(scene_range>4900 && scene_range<=5000);
    CHECK(length(sub(g.position,approach_position))>10);
    CHECK(length(sub(g.barge,plover))==0);
    CHECK(g.stage==RANGE_PASSED && g.vector_assist && g.enemies[1].alive && g.enemies[2].alive);
    for (int i=1;i<=2;i++)
        CHECK(length(sub(g.enemies[i].position,held_positions[i-1]))<100);
    Vec scene_positions[2]={g.enemies[1].position,g.enemies[2].position};
    Game skipped=g;
    exit_scene(&skipped,SCENE_AMBUSH,true);
    CHECK(skipped.radio.id==RADIO_AMBUSH);
    exit_scene(&g,SCENE_AMBUSH,false);
    CHECK(radio_cue(&g.radio)->speaker==SPEAKER_TAMSIN);
    for (int i=1;i<=2;i++)
        CHECK(length(sub(g.enemies[i].position,scene_positions[i-1]))==0);
    for (int n=0;n<60*35 && g.stage==RANGE_PASSED;n++) tick(&g,(Input){0});
    CHECK(g.stage==DEFEND && g.cinematic.id==SCENE_NONE && plover_hull_percent(&g)==100);
    Game retreat=g;
    tick(&retreat,(Input){0});
    CHECK(retreat.enemies[1].state==ENEMY_APPROACH && retreat.enemies[2].state==ENEMY_INTERCEPT);
    for (int i=1;i<=2;i++) {
        Game attack=g;
        attack.enemies[3-i].alive=false;
        attack.cruising=attack.vector_assist=false;
        attack.velocity=vec(0,0,0);
        attack.speed=attack.throttle=0;
        Enemy *attacker=&attack.enemies[i];
        const EnemyBehavior *fit=attacker->behavior;
        const Item *gun=&items[fit->gun];
        attacker->position=add(i==1 ? attack.barge : attack.position,
                               vec(i==1 ? -76 : 0,0,-350));
        attacker->yaw=attacker->pitch=attacker->shot=0;
        CHECK(attacker->hull==raider_spec.hull && attacker->shield==items[fit->shield].power);
        tick(&attack,(Input){0});
        CHECK(attacker->state==ENEMY_ATTACK);
        CHECK(attack.escort_health==g.escort_health && attack.shield==g.shield);
        CHECK(attacker->weapon_charge==100-gun->charge*fit->guns);
        CHECK(attack.bolts[0].hostile && attack.bolts[0].speed==gun->projectile_speed);

        Game dodged=attack;
        if (i==2) dodged.position.x+=100;
        attacker->weapon_charge=attacker->shot=0;
        tick(&attack,(Input){0});
        CHECK(attack.escort_health==g.escort_health && attack.shield==g.shield);
        CHECK(attacker->weapon_charge>0 && attacker->weapon_charge<gun->charge);
        attacker->alive=dodged.enemies[i].alive=false;
        for (int frame=0;frame<40;frame++) {
            tick(&attack,(Input){0});
            tick(&dodged,(Input){0});
        }
        CHECK(attack.escort_health==(i==1 ? g.escort_health-gun->power : g.escort_health));
        CHECK(attack.shield==(i==2 ? g.shield-gun->power*fit->guns : g.shield));
        if (i==1) {
            CHECK(plover_hull_percent(&attack)==100-gun->power/2);
        } else {
            CHECK(dodged.shield==g.shield);
            Game missile=g;
            missile.enemies[1].alive=false;
            Enemy *launcher=&missile.enemies[i];
            launcher->position=add(missile.position,vec(0,0,-410));
            launcher->yaw=launcher->pitch=0;
            launcher->passes=1;
            tick(&missile,(Input){0});
            CHECK(launcher->rounds==0);
            CHECK(missile.bolts[0].hostile && missile.bolts[0].guidance &&
                  missile.bolts[0].speed==items[KITE].projectile_speed);
            missile.position.x+=100;
            for (int frame=0;frame<12;frame++) tick(&missile,(Input){0});
            CHECK(missile.bolts[0].direction.x>.03f);
        }
    }
    Game maneuver=g;
    maneuver.enemies[1].alive=false;
    Enemy *pilot=&maneuver.enemies[2];
    pilot->state=ENEMY_BREAK;
    pilot->break_heading=vec(0,0,1);
    pilot->yaw=pilot->pitch=0;
    pilot->position=add(maneuver.position,vec(0,0,-350));
    bool raider_boosted=false;
    for (int frame=0;frame<420;frame++) {
        tick(&maneuver,(Input){0});
        CHECK(pilot->speed<=ship_boost_speed(items[pilot->behavior->drive].power)+.01f);
        if (pilot->speed>items[pilot->behavior->drive].power && pilot->boost_energy<100)
            raider_boosted=true;
    }
    CHECK(raider_boosted && pilot->state!=ENEMY_BREAK);
    Game defense=g;
    Enemy *raider=&defense.enemies[2];
    raider->position=vec(400,60,78000);
    raider->state=ENEMY_HOLD;
    defense.stage=RANGE_PASSED;
    defense.position=add(chapter_waypoint(&defense).position,vec(0,0,-3000));
    float full_hull=raider->hull, full_shield=raider->shield;
    defense.bolts[0]=(Bolt){.position=raider->position,.direction={0,0,1},
                            .damage=full_shield+5,.speed=760,.remaining=600,.range=600};
    tick(&defense,(Input){0});
    CHECK(raider->shield==0 && raider->hull==full_hull-5 && raider->shield_offline>0);
    CHECK(raider->shield_ripple.remaining==SHIELD_RIPPLE_SECONDS);
    tick(&defense,(Input){0});
    CHECK(raider->shield==0 && raider->batteries==1);
    defense.stage=DEFEND;
    tick(&defense,(Input){0});
    CHECK(raider->shield==45 && raider->batteries==0 && raider->shield_offline==0);
    raider->hull=32;
    for (int n=0;n<125;n++) tick(&defense,(Input){0});
    CHECK(raider->alive && raider->hull==70 && raider->cells==0);

    retreat.enemies[2].cells=0;
    retreat.enemies[1].hull=retreat.enemies[2].hull=12;
    for (int n=0;n<60*15 && retreat.handoff==SCENE_NONE;n++) tick(&retreat,(Input){0});
    CHECK(retreat.enemies[1].state==ENEMY_DRIVEN_OFF && retreat.enemies[2].state==ENEMY_DRIVEN_OFF);
    CHECK(plover_hull_percent(&retreat)==100 && retreat.handoff==SCENE_RECORDER);
    tick(&g,(Input){.pause=true});
    float speed=g.speed;
    tick(&g,(Input){.faster=true});
    CHECK(g.screen==PAUSE && g.speed==speed);
    tick(&g,(Input){.pause=true});
    for (int n=0;n<60*65 && g.stage==DEFEND && g.screen==FLIGHT && g.handoff==SCENE_NONE;n++) {
        int id=g.target;
        if (id<0) {
            tick(&g,(Input){.accept=true,.brake=true});
            continue;
        }
        tick(&g,fight(&g,id));
    }
    if (g.handoff!=SCENE_RECORDER)
        fprintf(stderr,"Plover defense incomplete: %.0f escort, %.0f hull, raiders %.0f/%.0f shield %.0f/%.0f, states %d/%d\n",
                g.escort_health,g.hull,g.enemies[1].hull,g.enemies[2].hull,
                g.enemies[1].shield,g.enemies[2].shield,g.enemies[1].state,g.enemies[2].state);
    CHECK(g.stage==DEFEND && g.escort_health>0);
    Game after_combat=g;
    Vec after_combat_position=after_combat.position, after_combat_barge=after_combat.barge;
    for (int n=0;n<60;n++) tick(&after_combat,(Input){.up=n==0,.hold_up=true});
    CHECK(after_combat.handoff==SCENE_RECORDER && after_combat.cinematic.id==SCENE_NONE);
    CHECK(length(sub(after_combat.position,after_combat_position))>5);
    CHECK(length(sub(after_combat.barge,after_combat_barge))>10);
    finish_handoff(&g,SCENE_RECORDER);
    CHECK(g.stage==RECOVER);
    exit_scene(&g,SCENE_RECORDER,false);
    approach(&g,g.cargo,77);
    for (int n=0;n<60;n++) tick(&g,(Input){.brake=true});
    tick(&g,(Input){.accept=true,.brake=true});
    CHECK(g.stage==RETURN && g.salvage==1 && g.radio.id==RADIO_RECOVERY);
    CHECK(radio_cue(&g.radio)->speaker==SPEAKER_TAMSIN);
    Game feedback=g;
    tick(&feedback,(Input){.battery=true});
    CHECK(feedback.info_time>0 && feedback.info && feedback.radio.elapsed>g.radio.elapsed);
    CHECK(radio_cue(&feedback.radio)==radio_cue(&g.radio));
    Game early_relay=g;
    const RadioCue *orel=radio_cue(&early_relay.radio);
    while (orel && !strstr(orel->line,"Plover out")) {
        radio_step(&early_relay.radio,subtitle_seconds(orel->line));
        orel=radio_cue(&early_relay.radio);
    }
    CHECK(orel && orel->speaker==SPEAKER_OREL);
    const unsigned last_orel_cue=early_relay.radio.cue;
    early_relay.position=chapter_waypoint(&early_relay).position;
    tick(&early_relay,(Input){0});
    CHECK(early_relay.route_leg==1 && early_relay.radio.id==RADIO_RECOVERY &&
          early_relay.radio.cue==last_orel_cue && early_relay.radio.next==RADIO_RETURN);
    tick(&early_relay,(Input){.accept=true});
    CHECK(early_relay.radio.id==RADIO_RECOVERY && early_relay.radio.elapsed>0);
    for (int i=0;i<60*6 && early_relay.radio.id==RADIO_RECOVERY;i++) tick(&early_relay,(Input){0});
    CHECK(early_relay.radio.id==RADIO_RETURN && early_relay.radio.cue==0 &&
          strstr(radio_cue(&early_relay.radio)->line,"Return relay logged"));
    Game early_dock=g;
    early_dock.route_leg=CHAPTER_DOCK_LEG-1;
    early_dock.position=add(early_dock.station,vec(0,0,1000));
    tick(&early_dock,(Input){.accept=true});
    for (int i=0;i<60*4;i++) tick(&early_dock,(Input){0});
    CHECK(early_dock.handoff==SCENE_DOCK && early_dock.radio.id==RADIO_RECOVERY &&
          early_dock.cinematic.id==SCENE_NONE && early_dock.screen==FLIGHT);
    CHECK(docking_waiting_for_clearance(&early_dock) && early_dock.handoff_time==3 && docking_progress(&early_dock)==0);
    Game cancelled_dock=early_dock;
    tick(&cancelled_dock,(Input){.back=true});
    CHECK(!docking_pending(&cancelled_dock) && cancelled_dock.stage==RETURN &&
          cancelled_dock.route_leg==CHAPTER_DOCK_LEG && cancelled_dock.radio.id==RADIO_RECOVERY);
    tick(&cancelled_dock,(Input){.accept=true});
    CHECK(docking_waiting_for_clearance(&cancelled_dock));
    cancelled_dock.position=add(cancelled_dock.station,vec(180,0,1000));
    tick(&cancelled_dock,(Input){0});
    CHECK(!docking_pending(&cancelled_dock) && cancelled_dock.radio.id==RADIO_RECOVERY);
    for (int i=0;i<60*65 && docking_waiting_for_clearance(&early_dock);i++) tick(&early_dock,(Input){0});
    CHECK(early_dock.handoff==SCENE_DOCK && early_dock.cinematic.id==SCENE_NONE &&
          early_dock.radio.id!=RADIO_RECOVERY && early_dock.handoff_time>2.9f);
    for (int i=0;i<60*4 && early_dock.cinematic.id==SCENE_NONE;i++) tick(&early_dock,(Input){0});
    CHECK(early_dock.cinematic.id==SCENE_DOCK && early_dock.radio.id==RADIO_NONE);
    fly_route_leg(&g);
    CHECK(g.radio.id==RADIO_RETURN && g.radio.next==RADIO_NONE);
    while (g.route_leg<CHAPTER_DOCK_LEG) fly_route_leg(&g);
    Vec dock_guide;
    for (unsigned leg=0;leg<3 && dock_approach_point(&g,&dock_guide);leg++)
        approach(&g,dock_guide,90);
    approach(&g,g.station,1050);
    CHECK(waypoint_action_ready(&g));
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==FLIGHT && g.stage==RETURN && g.credits==90);
    Game docking=g;
    for (int n=0;n<45;n++) tick(&docking,(Input){.x=.8f});
    CHECK(docking.handoff==SCENE_DOCK && docking.cinematic.id==SCENE_NONE);
    CHECK(dot(docking.attitude.forward,g.attitude.forward)<.99f);
    finish_handoff(&g,SCENE_DOCK);
    CHECK(g.screen==BERTH && g.stage==OUTFIT && g.credits==215 && g.radio.id==RADIO_NONE);
    exit_scene(&g,SCENE_DOCK,false);
    CHECK(g.station_page==STATION_HUB && g.station_service==STATION_EXCHANGE);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==OUTFIT);
    inspect(&g,SHOP_INVENTORY,INV_SEAL);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==325 && g.salvage==0 && g.sold);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==325);
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && spare_guns(&g,NEEDLE)==1 && !g.equipped);
    inspect(&g,SHOP_INVENTORY,INV_PORT);
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    CHECK(shop_blocker(&g,shop_quote(&g))!=NULL);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,0)==PULSE && spare_guns(&g,NEEDLE)==1);
    inspect(&g,SHOP_INVENTORY,INV_CENTER);
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,2)==NEEDLE && g.equipped);
    inspect(&g,SHOP_INVENTORY,INV_CENTER);
    tick(&g,(Input){.accept=true});
    CHECK(mounted_gun(&g,2)==EMPTY && !g.equipped);
    inspect(&g,SHOP_INVENTORY,INV_NEEDLE);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,2)==NEEDLE);
    g.guns_enabled&=~(1u<<2);
    inspect(&g,SHOP_INVENTORY,INV_CENTER);
    CHECK(shop_quote(&g).action==SHOP_ARM);
    tick(&g,(Input){.accept=true});
    CHECK(g.guns_enabled&(1u<<2));

    const char *slot1="./brink-1.sav",*slot0="./brink-0.sav";
    CHECK(fopen(slot1,"rb")==NULL && fopen(slot0,"rb")==NULL);
    Checkpoint state;
    Game restored;
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    checkpoint_update(&state,&g,".");
    CHECK(state.generation==1);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==OUTFIT && g.screen==BERTH);
    CHECK(checkpoint_update(&state,&g,".") && state.generation==1);
    finish_handoff(&g,SCENE_REPORT);
    CHECK(g.stage==FILED && g.screen==DEBRIEF && g.cinematic.id==SCENE_REPORT);
    checkpoint_update(&state,&g,".");
    CHECK(state.generation==2);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==FILED && restored.credits==185 && mounted_gun(&restored,2)==NEEDLE);
    CHECK(mounted_gun(&restored,0)==PULSE && mounted_gun(&restored,1)==PULSE && restored.guns_enabled==7);
    CHECK(restored.cinematic.id==SCENE_NONE);
    exit_scene(&g,SCENE_REPORT,false);
    float duration=(frames-launch_frame)/60.0f;
    printf("Chapter 1 launch to debrief took %.1f seconds of gameplay.\n",duration);
    CHECK(duration>=480 && duration<=720);
    FILE *corrupt=fopen(slot0,"wb");
    CHECK(corrupt!=NULL);
    CHECK(fputs("interrupted write",corrupt)>=0 && fclose(corrupt)==0);
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==OUTFIT && restored.sold && restored.equipped);
    CHECK(remove(slot0)==0 && remove(slot1)==0);

    const uint32_t previous_version[]={0x42434b31,9,8,185,1,0,23,1,2,4,3,0x241698ba};
    FILE *old=fopen(slot1,"wb");
    CHECK(old && fwrite(previous_version,sizeof(previous_version),1,old)==1 && fclose(old)==0);
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==FILED && restored.credits==185 && restored.invert_y && restored.batteries==1);
    CHECK(mounted_gun(&restored,0)==PULSE && mounted_gun(&restored,1)==PULSE);
    CHECK(mounted_gun(&restored,2)==NEEDLE && restored.guns_enabled==7 && state.generation==9);
    test_title();
    g.screen=DEBRIEF;
    test_bounty(g);
    test_sector_expansion(g);
    test_personal_travel(g);
    test_survey_pin_handoff(g);
    test_mining();
    check_ambient_traffic();

    g.screen=FLIGHT;
    g.hull=0;
    tick(&g,(Input){0});
    CHECK(g.screen==LOST);
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==FLIGHT && g.stage==BEACON && g.hull==100 && g.cinematic.id==SCENE_NONE);
    puts("Tug opening, subtitle timing, Chapter 1 walkthrough, transactions and checkpoint recovery passed.");
    return 0;
}
