#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Line %d: %s\n",__LINE__,#condition); exit(1); } } while (0)

static void frames(Game *g, Input input, int count) {
    for (int i=0;i<count;i++) game_step(g,input,1.0f/60);
}

static Game airborne(void) {
    Game g;
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=BEACON;
    return g;
}

static int active_bolts(const Game *g) {
    int active=0;
    for (int i=0;i<BOLT_COUNT;i++) active+=g->bolts[i].remaining>0;
    return active;
}

static void check_visible_targets_and_impacts(void) {
    Game g=airborne();
    CHECK(mission_objects(&g)==MISSION_PIER_BUOY);
    g.route_leg=1;
    CHECK(mission_objects(&g)==MISSION_RELAY);
    g.stage=RECOVER;
    CHECK(mission_objects(&g)==(MISSION_PLOVER|MISSION_RECORDER));
    g.stage=FREE_FLIGHT;
    g.courier_sighted=true;
    CHECK(mission_objects(&g)==0);

    g.stage=TRACK;
    g.enemies[0]=(Enemy){.position={0,0,-3000},.hull=42,.alive=true};
    CHECK(flight_target_candidate(&g).selection==VECTOR_NONE);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.target<0);
    g.enemies[0].position=vec(3000,-760,5000);
    CHECK(flight_target_visible(&g,g.enemies[0].position));
    frames(&g,(Input){.accept=true},1);
    CHECK(g.target==0);
    frames(&g,(Input){.back=true},1);
    CHECK(g.target<0);
    g.enemies[0].position=vec(0,0,12000);
    CHECK(flight_target_candidate(&g).selection==VECTOR_HOSTILE);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.target==0);
    g.enemies[1]=(Enemy){.position={2500,0,12000},.hull=42,.alive=true};
    frames(&g,(Input){.accept=true,.left=true},1);
    CHECK(g.target==0 && g.local_map);
    g.attitude=attitude_at(atan2f(2500,12000),0);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.target==1);
    g.attitude=attitude_at(0,0);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.target==0);
    g.enemies[0].position.z=-3000;
    g.enemies[1].position.z=-3000;
    frames(&g,(Input){.accept=true},1);
    CHECK(g.target==0);
    frames(&g,(Input){.back=true},1);
    CHECK(g.target<0 && g.vector_selection==VECTOR_NONE && g.local_map);

    g=airborne();
    g.position=vec(1000,0,1000);
    g.shield=0;
    g.shield_offline=5;
    for (unsigned i=0;i<2;i++) {
        g.bolts[i]=(Bolt){.position=add(g.position,vec(i ? .8f : -.8f,.35f,10)),.direction={0,0,-1},
                         .remaining=10,.speed=600,.damage=1,.hostile=true};
    }
    frames(&g,(Input){0},1);
    CHECK(g.impact_flashes[0].remaining>0 && g.impact_flashes[1].remaining>0);
    CHECK(g.impact_flashes[0].position.x<g.impact_flashes[1].position.x);
    CHECK(g.shield_ripple.remaining==0);
    frames(&g,(Input){0},8);
    CHECK(!g.impact_flashes[0].remaining && !g.impact_flashes[1].remaining);

    g.shield=8;
    g.bolts[0]=(Bolt){.position=add(g.position,vec(.8f,.35f,10)),.direction={0,0,-1},
                     .remaining=10,.speed=600,.damage=1,.hostile=true};
    frames(&g,(Input){0},1);
    CHECK(g.shield<8 && g.shield_ripple.remaining==SHIELD_RIPPLE_SECONDS);
    CHECK(g.shield_ripple.local_hit.x>0 && g.shield_ripple.local_hit.z>0);
    CHECK(g.impact_flashes[0].remaining==0);
    frames(&g,(Input){0},4);
    CHECK(g.shield_ripple.remaining>0 && g.shield_ripple.remaining<SHIELD_RIPPLE_SECONDS);
    g.shield=.5f;
    float hull=g.hull;
    g.bolts[0]=(Bolt){.position=add(g.position,vec(-.8f,.35f,10)),.direction={0,0,-1},
                     .remaining=10,.speed=600,.damage=1,.hostile=true};
    frames(&g,(Input){0},1);
    CHECK(g.shield==0 && g.hull<hull && g.impact_flashes[0].remaining>0);
    CHECK(g.shield_ripple.remaining==SHIELD_RIPPLE_SECONDS && g.shield_ripple.local_hit.x<0);
    frames(&g,(Input){0},24);
    CHECK(g.shield_ripple.remaining==0);
}

static float turn_against_sight(float pitch) {
    Game g=airborne();
    g.attitude=attitude_at(0,pitch);
    g.chase_forward=g.attitude.forward;
    frames(&g,(Input){.x=.7f},75);
    Vec right=g.attitude.right;
    frames(&g,(Input){.x=.7f},1);
    return dot(right,g.attitude.forward);
}

static void vertical_loop(int direction) {
    Game g=airborne();
    bool vertical=false,inverted=false,completed=false;
    for (int i=0;i<350;i++) {
        Attitude prior=g.attitude;
        frames(&g,(Input){.y=(float)-direction,.brake=true},1);
        Attitude axes=g.attitude;
        CHECK(dot(prior.up,axes.up)>.999f && dot(prior.forward,axes.forward)>.999f);
        CHECK(fabsf(dot(axes.up,axes.forward))<.0001f);
        CHECK(fabsf(dot(axes.right,axes.forward))<.0001f);
        CHECK(fabsf(dot(axes.up,axes.right))<.0001f);
        if (axes.forward.y*direction>.999f) vertical=true;
        if (vertical && axes.forward.z<-.999f && axes.up.y<-.999f) {
            inverted=true;
            Game bank=g;
            Vec right=bank.attitude.right;
            frames(&bank,(Input){.x=.8f,.brake=true},14);
            CHECK(dot(right,bank.attitude.forward)>.10f && bank.bank<-.06f);
        }
        if (inverted && axes.forward.z>.999f && axes.up.y>.999f) completed=true;
    }
    CHECK(vertical && inverted && completed);
}

static void idle_horizon(void) {
    Game g=airborne();
    g.attitude=attitude_at(.63f,2.77f);
    g.chase_forward=g.attitude.forward;
    Vec nose=g.attitude.forward;
    CHECK(g.attitude.up.y<-.8f);
    frames(&g,(Input){0},18);
    CHECK(g.attitude.up.y<-.8f);
    frames(&g,(Input){0},270);
    CHECK(g.attitude.up.y>.90f && length(sub(nose,g.attitude.forward))<.00001f);

    g=airborne();
    g.attitude=attitude_at(.63f,1.569f);
    g.chase_forward=g.attitude.forward;
    Vec right=g.attitude.right;
    Vec up=g.attitude.up;
    frames(&g,(Input){0},270);
    CHECK(length(sub(right,g.attitude.right))<.00001f);
    CHECK(length(sub(up,g.attitude.up))<.00001f);
}

static void vector_assist(void) {
    SelectGesture select={0};
    CHECK(select_gesture(&select,true,true,true,.1f)==SELECT_IDLE);
    CHECK(select_gesture(&select,true,false,false,.1f)==SELECT_TAP);
    CHECK(select_gesture(&select,true,true,true,.2f)==SELECT_IDLE);
    CHECK(select_gesture(&select,true,false,true,.31f)==SELECT_HOLD);
    CHECK(select_gesture(&select,true,false,true,.6f)==SELECT_IDLE);
    CHECK(select_gesture(&select,true,false,false,.1f)==SELECT_IDLE);
    CHECK(select_gesture(&select,true,true,true,.1f)==SELECT_IDLE);
    CHECK(select_gesture(&select,false,false,true,.6f)==SELECT_IDLE);
    CHECK(select_gesture(&select,true,false,false,.1f)==SELECT_IDLE);

    Game g=airborne();
    frames(&g,(Input){.assist=true},1);
    CHECK(!g.vector_assist && g.cruise_charge==0);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.vector_selection==VECTOR_WAYPOINT);
    frames(&g,(Input){.assist=true},1);
    frames(&g,(Input){0},120);
    CHECK(g.vector_assist && !g.cruising && g.position.z>150);
    frames(&g,(Input){.x=.4f},1);
    CHECK(!g.vector_assist && !g.cruising);
    frames(&g,(Input){.cruise=true},1);
    frames(&g,(Input){0},180);
    CHECK(g.vector_assist && g.cruising && g.speed>200);
    frames(&g,(Input){.cruise=true},1);
    CHECK(g.vector_assist && !g.cruising && g.cruise_charge==0);
    frames(&g,(Input){.cruise=true},1);
    for (int i=0;i<60*30 && g.route_leg==0;i++) frames(&g,(Input){0},1);
    CHECK(g.route_leg==1 && g.vector_selection==VECTOR_NONE && !g.vector_assist && !g.cruising);

    for (int guided=0;guided<=1;guided++) {
        g=airborne();
        g.beacon=vec(0,0,30000);
        if (guided) frames(&g,(Input){.accept=true},1);
        frames(&g,(Input){.cruise=true},1);
        frames(&g,(Input){0},60*10);
        CHECK(g.cruising && g.vector_assist==(bool)guided && fabsf(1000/g.speed-1.5f)<.001f);
    }

    g=airborne();
    g.beacon=vec(3000,0,30000);
    frames(&g,(Input){.cruise=true},1);
    frames(&g,(Input){0},60*10);
    float cruise_speed=g.speed;
    frames(&g,(Input){.accept=true},1);
    CHECK(g.vector_selection==VECTOR_WAYPOINT && g.cruising && !g.vector_assist);
    frames(&g,(Input){.assist=true},1);
    CHECK(g.cruising && g.vector_assist && g.cruise_charge==0);
    CHECK(fabsf(g.speed-cruise_speed)<1);
    frames(&g,(Input){0},120);
    CHECK(g.velocity.x>50 && fabsf(g.speed-cruise_speed)<1);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.vector_selection==VECTOR_WAYPOINT && g.cruising && g.vector_assist);
    frames(&g,(Input){.back=true},1);
    CHECK(g.vector_selection==VECTOR_NONE && g.cruising && !g.vector_assist && g.cruise_charge==0);
    frames(&g,(Input){.accept=true},1);
    frames(&g,(Input){.assist=true},1);
    CHECK(g.cruising && g.vector_assist && g.cruise_charge==0);
    frames(&g,(Input){.assist=true},1);
    CHECK(g.cruising && !g.vector_assist && g.cruise_charge==0);
    frames(&g,(Input){.brake=true},1);
    CHECK(!g.cruising);

    g=airborne();
    g.stage=BEACON;
    g.route_leg=3;
    g.position=sub(chapter_waypoint(&g).position,vec(0,0,12000));
    frames(&g,(Input){.accept=true},1);
    frames(&g,(Input){.cruise=true},1);
    float fastest=0;
    for (int i=0;i<60*40 && g.stage==BEACON;i++) {
        frames(&g,(Input){0},1);
        fastest=fmaxf(fastest,g.speed);
    }
    CHECK(fastest>660 && g.stage==TRACK && g.speed<65 && !g.vector_assist);

    for (int cruise=0;cruise<=1;cruise++) {
        g=airborne();
        g.stage=RETURN;
        g.route_leg=1;
        g.position=add(g.station,vec(0,0,cruise ? 12000 : 3500));
        g.attitude=attitude_at(3.14159265f,0);
        frames(&g,(Input){.accept=true},1);
        CHECK(g.vector_selection==VECTOR_STATION && !g.vector_assist);
        frames(&g,(Input){.assist=!cruise,.cruise=cruise},1);
        CHECK(g.vector_assist);
        fastest=0;
        for (int i=0;i<60*40 && g.handoff==SCENE_NONE;i++) {
            frames(&g,(Input){0},1);
            fastest=fmaxf(fastest,g.speed);
        }
        CHECK(g.handoff==SCENE_DOCK && g.route_leg==CHAPTER_DOCK_LEG);
        CHECK(!g.cruising && !g.vector_assist && g.vector_selection==VECTOR_NONE);
        CHECK(cruise ? fastest>660 : fastest<130);
        frames(&g,(Input){0},181);
        CHECK(g.cinematic.id==SCENE_DOCK && g.stage==OUTFIT);
    }

    g=airborne();
    g.stage=RETURN;
    g.route_leg=1;
    g.position=add(g.station,vec(800,0,1100));
    CHECK(!waypoint_action_ready(&g));
    g.vector_selection=VECTOR_STATION;
    g.vector_assist=true;
    g.attitude=attitude_at(3.14159265f,0);
    g.position=add(g.station,vec(800,0,750));
    frames(&g,(Input){.brake=true},1);
    CHECK(g.handoff==SCENE_NONE && !g.vector_assist && !waypoint_action_ready(&g));
    g.position=add(g.station,vec(0,0,1150));
    g.cruising=true;
    g.speed=667;
    g.velocity=vec(0,0,-667);
    CHECK(waypoint_action_ready(&g));
    frames(&g,(Input){.accept=true},1);
    CHECK(g.handoff==SCENE_DOCK && g.speed>600 && !g.cruising);
    frames(&g,(Input){.x=.8f,.up=true,.faster=true},110);
    CHECK(g.handoff==SCENE_DOCK && g.speed==0 && g.throttle==0);
    CHECK(g.attitude.forward.x<-.2f);

    g=airborne();
    g.stage=RECOVER;
    g.cargo=vec(0,0,1750);
    frames(&g,(Input){.accept=true},1);
    frames(&g,(Input){.cruise=true},1);
    frames(&g,(Input){0},60*25);
    CHECK(g.stage==RECOVER && g.vector_assist && !g.cruising && g.speed<1);
    CHECK(waypoint_action_ready(&g));
    frames(&g,(Input){.accept=true},1);
    CHECK(g.stage==RETURN && !g.vector_assist && g.vector_selection==VECTOR_NONE);

    g=airborne();
    g.stage=DEFEND;
    g.barge=vec(0,0,750);
    g.enemies[1]=(Enemy){.position={3000,0,350},.hull=54,.alive=true};
    g.barge_course=vec(0,0,1);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.vector_selection==VECTOR_FRIENDLY);
    frames(&g,(Input){.assist=true},1);
    for (int i=0;i<60*16;i++) {
        g.barge=add(g.barge,scale(g.barge_course,11.0f/60));
        flight_maneuver(&g,(Input){0},1.0f/60);
    }
    CHECK(fabsf(g.speed-11)<.1f && fabsf(length(sub(g.barge,g.position))-214)<1);
    g.barge_course=forward(.6f,0);
    for (int i=0;i<60*10;i++) {
        g.barge=add(g.barge,scale(g.barge_course,11.0f/60));
        flight_maneuver(&g,(Input){0},1.0f/60);
    }
    CHECK(dot(g.attitude.forward,g.barge_course)>.98f && fabsf(g.speed-11)<.2f);
    CHECK(fabsf(length(sub(g.barge,g.position))-214)<1);
    CHECK(fabsf(dot(sub(g.position,g.barge),g.barge_course))<1);
    frames(&g,(Input){.brake=true},1);
    CHECK(!g.vector_assist);

    g=airborne();
    g.stage=RANGE_PASSED;
    Vec distress=chapter_waypoint(&g).position;
    g.position=sub(distress,vec(0,0,12000));
    g.barge=distress;
    g.enemies[1]=(Enemy){.position=add(distress,vec(1500,0,0)),.hull=54,.alive=true};
    frames(&g,(Input){.accept=true},1);
    CHECK(g.vector_selection==VECTOR_WAYPOINT && g.target<0);
    g.attitude=attitude_at(atan2f(1500,12000),0);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.vector_selection==VECTOR_HOSTILE && g.target==1 && !weapon_aim(&g).has_lead);

    g=airborne();
    g.stage=TRACK;
    g.enemies[0]=(Enemy){.position={0,0,320},.hull=42,.alive=true};
    frames(&g,(Input){.accept=true},1);
    CHECK(g.vector_selection==VECTOR_HOSTILE && g.target==0);
    frames(&g,(Input){.assist=true},1);
    frames(&g,(Input){0},60*7);
    CHECK(g.vector_assist && fabsf(length(sub(g.enemies[0].position,g.position))-144)<1);
    g.stage=DEFEND;
    g.target=1;
    g.vector_assist=true;
    g.vector_side=1;
    g.position=vec(0,0,900);
    g.velocity=vec(0,0,0);
    g.enemies[1]=(Enemy){.position={0,0,0},.hull=54,.speed=45,.alive=true};
    float minimum_gap=900;
    for (int i=0;i<60*28;i++) {
        g.enemies[1].position.z+=45.0f/60;
        flight_maneuver(&g,(Input){0},1.0f/60);
        minimum_gap=fminf(minimum_gap,length(sub(g.position,g.enemies[1].position)));
    }
    CHECK(minimum_gap>65 && fabsf(g.speed-45)<1);
    CHECK(fabsf(g.enemies[1].position.z-g.position.z-141)<1);
    g.enemies[1].alive=false;
    g.enemies[0].alive=false;
    frames(&g,(Input){0},1);
    CHECK(!g.vector_assist);
}

static Game plover_crossing(float height) {
    Game g=airborne();
    g.stage=DEFEND;
    g.barge=vec(12000,500,85000);
    g.attitude=attitude_at(.7f,0);
    g.chase_forward=g.barge_course=g.attitude.forward;
    g.position=add(sub(g.barge,scale(g.barge_course,590)),vec(0,height,0));
    g.enemies[1]=(Enemy){.position=add(add(g.barge,scale(g.barge_course,680)),vec(0,height,0)),
                         .yaw=.7f,.hull=54,.speed=11,.alive=true};
    g.vector_selection=VECTOR_HOSTILE;
    g.target=1;
    g.throttle=1;
    return g;
}

static void plover_clearance(void) {
    for (int overflight=0;overflight<2;overflight++) {
        Game g=plover_crossing(overflight ? 175 : 0);
        g.cruising=!overflight;
        if (g.cruising) g.velocity=scale(g.barge_course,300);
        frames(&g,(Input){.assist=true},1);
        CHECK(g.vector_assist && !g.cruising);
        float widest=0;
        for (int frame=0;frame<60*34;frame++) {
            g.enemies[1].position=add(g.enemies[1].position,scale(g.barge_course,11.0f/60));
            frames(&g,(Input){0},1);
            Vec relative=sub(g.position,g.barge);
            float lateral=fabsf(dot(relative,right_axis(.7f)));
            widest=fmaxf(widest,lateral);
            if (!overflight && fabsf(dot(relative,g.barge_course)+12)<246)
                CHECK(lateral>89);
        }
        CHECK(overflight ? widest<2 : widest>170);
        CHECK(g.target==1 && g.vector_assist && g.hull==100 &&
              g.shield==items[STOCK_SHIELD].power);
        CHECK(fabsf(length(sub(g.enemies[1].position,g.position))-141)<2);
    }

    Game manual=plover_crossing(0);
    frames(&manual,(Input){0},60*7);
    CHECK(!manual.vector_assist && manual.shield<items[STOCK_SHIELD].power && manual.speed<30);

    Game approach=plover_crossing(0);
    approach.stage=RANGE_PASSED;
    approach.position=add(approach.barge,scale(right_axis(.7f),90));
    flight_maneuver(&approach,(Input){.assist=true},1.0f/60);
    for (int i=0;i<60*2;i++) flight_maneuver(&approach,(Input){0},1.0f/60);
    CHECK(approach.vector_assist &&
          dot(sub(approach.position,approach.barge),right_axis(.7f))>150);
}

static void kite_evasion(void) {
    Game g=airborne();
    g.stage=FREE_FLIGHT;
    g.contract_id=2;
    g.contract_status=CONTRACT_ACTIVE;
    g.position=system_site(&g,MAP_BOUNTY).position;
    frames(&g,(Input){0},1);
    Enemy *raider=&g.enemies[1];
    CHECK(g.bounty_started && raider->behavior);
    EnemyBehavior unalert={.ship=&raider_spec,.target=ENEMY_PLAYER,.hold_offset={660,10,-220},
        .drive=COURIER_DRIVE,.shield=STOCK_SHIELD,.gun=PULSE,.launcher=EMPTY,.guns=1,.burst_shots=3,
        .commit_range=495,.break_range=215,.rejoin_range=760};
    for (int id=BOUNTY_TARGET+1;id<ENEMY_COUNT;id++) g.enemies[id].alive=false;
    raider->behavior=&unalert;
    raider->shield=items[STOCK_SHIELD].power;
    raider->position=add(g.position,vec(0,0,270));
    raider->yaw=.78539816f;
    raider->speed=165;
    raider->velocity=scale(forward(raider->yaw,0),raider->speed);
    raider->state=ENEMY_ATTACK;
    raider->bursts=1;
    raider->boost_energy=100;
    g.loadout[CENTER]=KITE;
    g.guns_enabled=4;
    g.rounds=1;
    g.target=1;
    g.vector_selection=VECTOR_HOSTILE;
    for (int i=0;i<31;i++) {
        Vec offset=sub(raider->position,g.position);
        g.attitude=attitude_at(atan2f(offset.x,offset.z),atan2f(offset.y,hypotf(offset.x,offset.z)));
        frames(&g,(Input){.missile=i==30},1);
    }
    CHECK(g.rounds==0);
    Bolt *kite=NULL;
    for (unsigned i=0;i<BOLT_COUNT;i++)
        if (g.bolts[i].guidance==2 && !g.bolts[i].hostile) kite=&g.bolts[i];
    CHECK(kite && kite->remaining>0);
    float hull=raider->hull,shield=raider->shield;
    bool broke=false;
    for (int i=0;i<328;i++) {
        frames(&g,(Input){0},1);
        broke|=raider->state==ENEMY_BREAK;
        CHECK(kite->remaining>0);
    }
    frames(&g,(Input){0},2);
    CHECK(broke && kite->remaining<=0 && hull==raider->hull && shield==raider->shield);
}

static void alert_raider_reacts_to_lock(void) {
    Game g=airborne();
    g.stage=FREE_FLIGHT;
    g.contract_id=2;
    g.contract_status=CONTRACT_ACTIVE;
    g.position=system_site(&g,MAP_BOUNTY).position;
    frames(&g,(Input){0},1);
    Enemy *raider=&g.enemies[1];
    CHECK(g.bounty_started && raider->behavior->reacts_to_missile_lock);
    raider->position=add(g.position,vec(0,0,500));
    raider->state=ENEMY_ATTACK;
    raider->shot=20;
    raider->yaw=3.14159265f;
    g.loadout[CENTER]=KITE;
    g.guns_enabled=4;
    g.rounds=2;
    g.target=1;
    g.vector_selection=VECTOR_HOSTILE;

    frames(&g,(Input){0},15);
    CHECK(g.kite_lock>0 && g.kite_lock<1 && raider->evasive_delay==0);
    for (int i=0;i<20 && g.kite_lock<1;i++) frames(&g,(Input){0},1);
    CHECK(g.kite_lock==1 && raider->evasive_delay>.3f && raider->state!=ENEMY_EVASIVE);
    frames(&g,(Input){0},15);
    CHECK(raider->state!=ENEMY_EVASIVE);
    frames(&g,(Input){0},8);
    CHECK(raider->state==ENEMY_EVASIVE && g.rounds==2);
    for (int i=0;i<110 && raider->state==ENEMY_EVASIVE;i++) frames(&g,(Input){0},1);
    CHECK(raider->state==ENEMY_REJOIN && raider->evasive_cooldown>=6.9f);

    g.guns_enabled=0;
    frames(&g,(Input){0},1);
    CHECK(g.kite_lock==0);
    g.guns_enabled=4;
    raider->position=add(g.position,vec(0,0,500));
    raider->velocity=vec(0,0,0);
    for (int i=0;i<35;i++) {
        Vec offset=sub(raider->position,g.position);
        g.attitude=attitude_at(atan2f(offset.x,offset.z),atan2f(offset.y,hypotf(offset.x,offset.z)));
        frames(&g,(Input){0},1);
    }
    CHECK(g.kite_lock==1 && raider->evasive_delay==0 && raider->state!=ENEMY_EVASIVE);
}

int main(void) {
    check_visible_targets_and_impacts();
    const float flat=turn_against_sight(0);
    CHECK(flat>0);
    CHECK(fabsf(turn_against_sight(1.7f)/flat-1)<.01f);
    CHECK(fabsf(turn_against_sight(-1.7f)/flat-1)<.01f);
    vertical_loop(1);
    vertical_loop(-1);
    idle_horizon();
    vector_assist();
    plover_clearance();
    kite_evasion();
    alert_raider_reacts_to_lock();
    Game g=airborne();
    frames(&g,(Input){.up=true,.hold_up=true},1);
    frames(&g,(Input){.hold_up=true},45);
    CHECK(g.throttle>=.8f && g.speed>45);
    frames(&g,(Input){.left=true},1);
    CHECK(g.local_map);
    frames(&g,(Input){.x=.8f},90);
    CHECK(g.attitude.forward.x>.5f && g.velocity.x>45 && g.local_map);
    frames(&g,(Input){.left=true},1);
    CHECK(!g.local_map);
    CHECK(dot(g.chase_forward,g.attitude.forward)<.999f);
    CHECK(g.bank<-.05f);
    frames(&g,(Input){.aim_mode=true,.x=-.4f},1);
    Vec preserved_direction=g.attitude.forward;
    frames(&g,(Input){.x=-.7f},60);
    CHECK(g.aim_only && length(sub(g.attitude.forward,preserved_direction))==0);
    CHECK(dot(aim_direction(&g),g.attitude.right)<-.2f);
    Vec held_sight=aim_direction(&g),held_camera=g.chase_forward;
    frames(&g,(Input){0},120);
    CHECK(length(sub(held_sight,aim_direction(&g)))<.0001f &&
          length(sub(held_camera,g.chase_forward))<.0001f);
    frames(&g,(Input){.x=.5f,.y=-.3f},12);
    CHECK(dot(aim_direction(&g),g.attitude.right)>dot(held_sight,g.attitude.right) &&
          dot(aim_direction(&g),g.attitude.up)>dot(held_sight,g.attitude.up));
    frames(&g,(Input){.aim_mode=true},1);
    CHECK(!g.aim_only && g.aim_x==0 && g.aim_y==0);

    g=airborne();
    frames(&g,(Input){.strafe=1},40);
    CHECK(g.position.x>10 && fabsf(g.position.z)<.01f);
    frames(&g,(Input){.brake=true},30);
    CHECK(g.speed<.01f);
    frames(&g,(Input){.reverse=true},45);
    CHECK(g.velocity.z<-25 && g.position.z<-12);

    for (int direction=-1;direction<=1;direction+=2) {
        g=airborne();
        g.attitude=bank_attitude(attitude_at(.4f,.8f),1.2f);
        g.chase_forward=g.attitude.forward;
        Attitude local=g.attitude;
        frames(&g,(Input){.strafe_up=(float)direction},40);
        CHECK(direction*dot(g.position,local.up)>10 && length(sub(g.velocity,scale(local.up,48*direction)))<.02f);
        CHECK(fabsf(dot(g.position,local.forward))<.01f && fabsf(dot(g.position,local.right))<.01f);
        CHECK(dot(local.forward,g.attitude.forward)>.99999f);
    }

    g=airborne();
    frames(&g,(Input){.cruise=true,.fire=true},1);
    frames(&g,(Input){.fire=true},135);
    CHECK(g.cruising && g.speed>60 && active_bolts(&g)==0);
    frames(&g,(Input){.brake=true},1);
    CHECK(!g.cruising && g.cruise_charge==0);
    frames(&g,(Input){.fire=true},1);
    CHECK(active_bolts(&g)==2);

    g=airborne();
    g.stage=TRACK;
    g.enemies[0]=(Enemy){.position={0,0,320},.hull=42,.alive=true};
    Vec lead;
    CHECK(weapons_lead(&g,0,&lead) && lead.z==320);
    g.enemies[0].yaw=1.57079633f;
    g.enemies[0].speed=70;
    CHECK(weapons_lead(&g,0,&lead) && lead.x>25);
    g.enemies[0].speed=0;
    CHECK(g.target<0);
    frames(&g,(Input){.fire=true},1);
    CHECK(active_bolts(&g)==2 && g.enemies[0].hull==42);
    CHECK(g.bolts[0].position.x<0 && g.bolts[1].position.x>0);
    CHECK(g.weapon_charge<90 && g.energy==100);
    frames(&g,(Input){0},5);
    CHECK(g.enemies[0].hull==42);
    frames(&g,(Input){0},30);
    CHECK(g.enemies[0].hull==24 && g.target<0);
    g.enemies[0].position=vec(270,0,320);
    frames(&g,(Input){.fire=true},1);
    frames(&g,(Input){0},55);
    CHECK(g.enemies[0].hull==24);

    g=airborne();
    g.stage=TRACK;
    g.aim_only=true;
    g.target=0;
    g.enemies[0]=(Enemy){.position={0,0,320},.hull=42,.alive=true};
    frames(&g,(Input){.x=.43f,.y=-.12f},18);
    frames(&g,(Input){.x=.43f,.y=-.12f,.fire=true},1);
    WeaponAim sight=weapon_aim(&g);
    CHECK(sight.has_lead && sight.point.x>30);
    for (int mount=0;mount<2;mount++) {
        WeaponPose pose=weapon_pose(&g,mount,CUTTER_SCALE,sight.point);
        const Bolt *shot=&g.bolts[mount];
        CHECK(dot(pose.axes.forward,shot->direction)>.99999f);
        CHECK(dot(shot->direction,unit(sub(sight.point,shot->position)))>.99999f);
        CHECK(fabsf(length(sub(shot->position,pose.pivot))-(18*CUTTER_SCALE+760.0f/60))<.02f);
    }
    frames(&g,(Input){0},40);
    CHECK(g.enemies[0].hull==42);

    CHECK(weapon_menu_focus(2,8,(Input){.aim_mode=true})==6);
    CHECK(weapon_menu_focus(7,8,(Input){.down=true})==4);
    CHECK(weapon_menu_focus(4,8,(Input){.up=true})==7);
    CHECK(weapon_menu_focus(7,8,(Input){.left=true})==3);
    CHECK(weapon_menu_focus(3,5,(Input){.aim_mode=true})==4);
    g=airborne();
    g.stage=TRACK;
    g.throttle=.4f;
    g.loadout[CENTER]=KITE;
    g.guns_enabled=7;
    g.rounds=2;
    g.target=0;
    g.vector_selection=VECTOR_HOSTILE;
    g.enemies[0]=(Enemy){.position={0,0,320},.hull=42,.alive=true};
    frames(&g,(Input){.weapon_menu=true,.fire=true},1);
    Vec ahead=g.attitude.forward;
    frames(&g,(Input){.left=true,.x=.5f,.missile=true,.fire_held=true},1);
    frames(&g,(Input){.aim_mode=true,.x=.5f,.fire=true},1);
    CHECK(dot(ahead,g.attitude.forward)<1 && !g.local_map && !g.aim_only);
    frames(&g,(Input){.down=true,.hold_down=true,.accept=true,.fire=true},1);
    CHECK(g.weapon_panel && g.gun_focus==0 && g.guns_enabled==6);
    CHECK(g.throttle==.4f && g.target==0 && g.rounds==2 && !active_bolts(&g));
    frames(&g,(Input){.back=true,.up=true,.accept=true,.fire=true},1);
    CHECK(!g.weapon_panel && g.guns_enabled==6 && g.target==0 && g.throttle==.4f);
    frames(&g,(Input){.fire=true,.missile=true},1);
    CHECK(!active_bolts(&g) && g.rounds==2);
    frames(&g,(Input){0},1);
    frames(&g,(Input){.fire=true},1);
    CHECK(active_bolts(&g)==1 && g.bolts[0].position.x>0);
    g.weapon_charge=0;
    g.guns_enabled=1;
    frames(&g,(Input){.fire=true},1);
    CHECK(active_bolts(&g)==1);
    g.shield=0;
    g.shield_offline=5;
    frames(&g,(Input){.battery=true},1);
    CHECK(g.batteries==0 && g.shield>=45 && g.shield_offline==0 && g.hull==100);

    g=airborne();
    g.stage=TRACK;
    g.loadout[CENTER]=KITE;
    g.guns_enabled=7;
    g.rounds=2;
    g.enemies[0]=(Enemy){.position={17,0,320},.hull=42,.alive=true};
    frames(&g,(Input){.missile=true},1);
    CHECK(g.rounds==2 && active_bolts(&g)==0);
    g.aim_only=true;
    frames(&g,(Input){.x=-1},24);
    frames(&g,(Input){.x=-1,.accept=true,.missile=true},1);
    CHECK(g.rounds==2 && active_bolts(&g)==0);
    frames(&g,(Input){0},12);
    frames(&g,(Input){.missile=true},1);
    CHECK(g.rounds==2 && active_bolts(&g)==0 && g.kite_lock<1);
    frames(&g,(Input){.x=1},25);
    frames(&g,(Input){0},30);
    CHECK(g.kite_lock==1);
    Vec near=g.enemies[0].position;
    g.enemies[0].position=vec(0,0,910);
    frames(&g,(Input){.missile=true},1);
    CHECK(g.kite_lock==0 && g.rounds==2 && active_bolts(&g)==0);
    g.enemies[0].position=near;
    frames(&g,(Input){0},30);
    frames(&g,(Input){.missile=true},1);
    CHECK(g.rounds==1 && active_bolts(&g)==1 && g.bolts[0].guidance==1);
    CHECK(fabsf(g.bolts[0].range/items[KITE].projectile_speed-5.5f)<.001f);
    sight=weapon_aim(&g);
    CHECK(dot(g.bolts[0].direction,unit(sub(sight.point,g.bolts[0].position)))>.99999f);
    CHECK(g.weapon_charge==100);
    frames(&g,(Input){0},80);
    CHECK(g.enemies[0].hull==10);

    puts("Full vertical loops, idle horizon recovery, local steering, and combat passed.");
    return 0;
}
