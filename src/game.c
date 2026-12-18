#include "game.h"
#include "mining.h"
#include "fleet.h"
#include "traffic.h"

#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <string.h>

#define PI 3.14159265359f
#define SHIELD_HIT_DELAY 3.0f
#define BATTERY_CHARGE 45.0f
#define REPAIR_CELL_HULL 38.0f
#define WEAPON_CAPACITY 100.0f
#define WEAPON_RECHARGE 25.0f

const Item items[ITEM_COUNT] = {
    [PULSE]         = {"PULSE REPEATER", WEAPON, 0, 9, .21f, 760, 600, 6, 1, 0, 0},
    [NEEDLE]        = {"NEEDLE REPEATER", WEAPON, 140, 22, .26f, 910, 720, 13, 3, 0, 0},
    [STOCK_SHIELD]  = {.name="DOCK SHIELD", .slot=SHIELD, .power=75,
                       .shield_recovery=11, .shield_rebuild=5},
    [FIELD_SHIELD]  = {.name="FIELD SHIELD", .slot=SHIELD, .price=130, .power=110,
                       .shield_recovery=15, .shield_rebuild=4},
    [STOCK_DRIVE]   = {.name="YARD DRIVE", .slot=DRIVE, .power=123},
    [COURIER_DRIVE] = {.name="COURIER DRIVE", .slot=DRIVE, .price=120, .power=165},
    [KITE]          = {"KITE LAUNCHER", WEAPON, 64, 32, 1.15f, 340, 850, 0, 2, 0, 0},
    [SURVEY_WEAPON] = {.name="Survey Laser",.slot=WEAPON,.price=45,.power=14,.range=500,.charge=28,.grade=2},
    [DEEP_CUT_WEAPON] = {.name="Deep-Cut Laser",.slot=WEAPON,.price=115,.power=24,.range=700,.charge=40,.grade=3},
};

static const Slot gun_slots[GUN_COUNT]={WEAPON,STARBOARD,CENTER};

ItemId mounted_gun(const Game *g,int mount) { return g->loadout[gun_slots[mount]]; }
unsigned hardpoint_class(int mount) { return mount==2 ? 3 : 2; }

int spare_guns(const Game *g,ItemId item) {
    int total=item==PULSE ? 2 : (g->owned&(1u<<item))!=0;
    for (int i=0;i<GUN_COUNT;i++) total-=mounted_gun(g,i)==item;
    return total;
}

bool has_upgrade(const Game *g) {
    for (int i=0;i<GUN_COUNT;i++)
        if (mounted_gun(g,i)==NEEDLE || mounted_gun(g,i)==KITE) return true;
    return g->loadout[SHIELD]==FIELD_SHIELD || g->loadout[DRIVE]==COURIER_DRIVE;
}

Vec vec(float x, float y, float z) { return (Vec){x, y, z}; }
Vec add(Vec a, Vec b) { return vec(a.x+b.x,a.y+b.y,a.z+b.z); }
Vec sub(Vec a, Vec b) { return vec(a.x-b.x,a.y-b.y,a.z-b.z); }
Vec scale(Vec a, float amount) { return vec(a.x*amount,a.y*amount,a.z*amount); }
float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec cross(Vec a, Vec b) { return vec(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x); }
float length(Vec a) { return sqrtf(dot(a,a)); }
Vec unit(Vec v) { float size=length(v); return size>0 ? scale(v,1/size) : v; }
float clamp(float value, float min, float max) { return fminf(max,fmaxf(min,value)); }
Vec forward(float yaw, float pitch) { return vec(sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)); }
Vec right_axis(float yaw) { return vec(cosf(yaw),0,-sinf(yaw)); }
Vec up_axis(float yaw, float pitch) { return vec(-sinf(yaw)*sinf(pitch),cosf(pitch),-cosf(yaw)*sinf(pitch)); }

Attitude attitude_at(float yaw,float pitch) {
    return (Attitude){forward(yaw,pitch),right_axis(yaw),up_axis(yaw,pitch)};
}

Attitude bank_attitude(Attitude axes,float roll) {
    float cs=cosf(roll), sn=sinf(roll);
    return (Attitude){axes.forward,
        add(scale(axes.right,cs),scale(axes.up,sn)),
        add(scale(axes.up,cs),scale(axes.right,-sn))};
}

const char *objective(Stage stage) {
    static const char *text[] = {
        [LAUNCH]="Launch from Breakwater", [BEACON]="Follow the outbound survey route",
        [TRACK]="Aim and disable the training drone", [DEFEND]="Protect the Plover and drive off the raiders",
        [RECOVER]="Brake near the recorder and recover it", [RETURN]="Return to Breakwater and request docking",
        [OUTFIT]="Sell the seal, fit an upgrade and file the report", [FILED]="Chapter 1 complete",
        [TUG]="Latch onto the drifting barge", [COLLECT]="Collect the assigned repair cell",
        [POWERUP]="Power up the Cutter", [RANGE_PASSED]="Respond to the Plover",
    };
    return text[stage];
}

static const Waypoint outbound[]={
    {{4800,300,28500},"RANGE RELAY",950,0},
    {{-6800,450,53500},"EDGE RELAY",950,0},
    {{8200,150,80500},"TRAINING RANGE",850,65}
};
static const Waypoint inbound[]={
    {{9000,-300,44000},"RETURN RELAY",950,0},
    {{-280,90,2300},"PORT APPROACH",600,0}
};
static const float dock_request_radius=1200;
static const float plover_scene_range=5000;
static const float plover_max_hull=200;
static const float handoff_seconds=3;
static const float evasive_reaction_seconds=.35f;
static const float evasive_break_seconds=1.65f;
static const float evasive_cooldown_seconds=7.0f;
static const Waypoint plover_approach={{11800,200,87100},"PLOVER DISTRESS",420,150};
static const EnemyBehavior plover_raider={
    .ship=&raider_spec,.target=ENEMY_FREIGHTER,.hold_offset={-730,95,475},.patrol_span=45,
    .drive=COURIER_DRIVE,.shield=STOCK_SHIELD,.gun=PULSE,.launcher=EMPTY,.guns=1,.burst_shots=2,
    .commit_range=565,.break_range=270,.rejoin_range=1220,
    .retreat_fraction=.38f,.escape_range=3400,
};
static const EnemyBehavior vale_raider={
    .ship=&raider_spec,.target=ENEMY_PLAYER,.hold_offset={660,40,-525},.patrol_span=130,
    .drive=COURIER_DRIVE,.shield=FIELD_SHIELD,.gun=PULSE,.launcher=KITE,.guns=2,.burst_shots=2,
    .commit_range=530,.break_range=225,.rejoin_range=1120,
    .retreat_fraction=.38f,.escape_range=3600,.batteries=1,.cells=1,.rounds=1,
    .reacts_to_missile_lock=true,
};
static const ShipSpec bounty_leader_spec={"RAIDER LEADER",156,4.7f,1.15f};
static const ShipSpec bounty_escort_spec={"RAIDER ESCORT",60,5.1f,1.16f};
static const EnemyBehavior bounty_leader={
    .ship=&bounty_leader_spec,.target=ENEMY_PLAYER,
    .drive=COURIER_DRIVE,.shield=FIELD_SHIELD,.gun=PULSE,.launcher=KITE,.guns=2,.burst_shots=2,
    .commit_range=570,.break_range=315,.rejoin_range=1150,.batteries=1,.cells=1,.rounds=1,
    .reacts_to_missile_lock=true,
};
static const EnemyBehavior bounty_escort={
    .ship=&bounty_escort_spec,.target=ENEMY_PLAYER,
    .drive=STOCK_DRIVE,.shield=STOCK_SHIELD,.gun=PULSE,.launcher=EMPTY,.guns=1,.burst_shots=1,
    .commit_range=510,.break_range=285,.rejoin_range=960,.retreat_fraction=.32f,.escape_range=3100,
    .reacts_to_missile_lock=true,
};
enum { OUTBOUND_FINAL=sizeof(outbound)/sizeof(*outbound) };
_Static_assert(sizeof(inbound)/sizeof(*inbound)==CHAPTER_DOCK_LEG,"Keep the berth after the inbound relays.");

static float lighter_drift(const Game *g) {
    return g->tow_contract ? 0 : clamp((g->barge.x+62)*.075f,0,2.1f);
}

const Vec jump_gate_position={-5350,65,422300};
const Vec jump_gate_half_size={2300,1836,464};
const Vec cargo_dock_position={2570,-502,-426370};
const Vec tug_pickup={0,-530,-170};
enum { GATE_COUNT=2*CRUISE_LANE_COUNT };

static const Waypoint tug_route[TUG_LESSON_COUNT]={
    [TUG_DEPART]={{-180,28,-2840},"DEPARTURE MARKER",220,0},
    [TUG_SERVICE_LANE]={{1820,28,-6880},"SERVICE LANE",240,0},
    [TUG_DOCK_APPROACH]={{2520,28,-420850},"BARGE HANDOFF",125,12},
    [TUG_DOCK_CLEAR]={{3240,28,-422650},"CLEAR THE DOCK",160,0},
};

const TowOffer tow_offers[TOW_OFFER_COUNT]={
    {"Foundry Backhaul","2 Rivet tool pods, 1 Halo cold pod","West transfer",
     {POD_RIVET,POD_HALO,POD_RIVET},160,-1},
    {"Night Shift Supply","1 Halo cold pod, 2 Thread gas pods","East transfer",
     {POD_THREAD,POD_HALO,POD_THREAD},175,1},
    {"Breakwater Freight","2 Ferrite Plates, pumps, dock collars","Breakwater Receiving",
     {POD_RIVET,POD_THREAD,POD_RIVET},160,1},
};

static const unsigned freight_gates[]={2*SALVAGE_LANE+1,2*CARGO_LANE+1};
static const Vec freight_receiving={2300,28,-4640};
static const Vec freight_clearance={2850,28,-4040};

bool chapter_freight_tow(const Game *g) { return g->tow_contract==TOW_FREIGHT_RUN+1; }

unsigned tug_gate(const Game *g) {
    return chapter_freight_tow(g) ? freight_gates[g->tow_gate_leg] : 2*CARGO_LANE;
}

static float tow_hitch_distance(const Game *g) {
    // The yard lorry's coupler and the freight trailer's tongue reach farther.
    return g->tow_contract ? 70 : 62;
}

static Vec tow_yard_point(const TowOffer *offer,float x,float z) {
    return add(system_sites[MAP_MINING_STATION].position,vec(x*offer->side,0,z));
}

Vec tow_offer_destination(unsigned listing) {
    return listing==TOW_FREIGHT_RUN ? freight_receiving : tow_yard_point(&tow_offers[listing],2290,3170);
}

static Waypoint tow_contract_waypoint(const Game *g) {
    const TowOffer *offer=&tow_offers[g->tow_contract-1];
    switch (g->tug_lesson) {
        case TUG_BRAKE:
        case TUG_LATCH:
            return (Waypoint){add(g->barge,vec(tow_hitch_distance(g)*offer->side,0,0)),"TRAILER HITCH",32,16};
        case TUG_DEPART:
            return (Waypoint){tow_yard_point(offer,820,2450),"FREIGHT LANE",155,0};
        case TUG_DOCK_APPROACH:
            return (Waypoint){tow_offer_destination(g->tow_contract-1),offer->handoff,125,12};
        case TUG_DOCK_CLEAR:
            return (Waypoint){chapter_freight_tow(g) ? freight_clearance : tow_yard_point(offer,2710,3500),
                              "CLEAR THE TRANSFER",145,0};
        default: return (Waypoint){0};
    }
}

bool tug_gate_aligned(const Game *g) {
    Vec axis=cruise_gate_direction(tug_gate(g));
    return g->speed>8 && dot(g->attitude.forward,axis)>.88f && dot(g->tow_attitude.forward,axis)>.85f;
}

static void orient_lighter(Game *g,Vec forward,float blend) {
    Vec tug_up=bank_attitude(g->attitude,g->bank).up;
    Vec up=add(g->tow_attitude.up,scale(sub(tug_up,g->tow_attitude.up),blend));
    Vec right=cross(up,forward);
    if (dot(right,right)<.0001f) right=cross(g->tow_attitude.up,forward);
    if (dot(right,right)<.0001f) right=cross(g->tow_attitude.right,forward);
    right=unit(right);
    g->tow_attitude=(Attitude){forward,right,cross(forward,right)};
}

unsigned mission_objects(const Game *g) {
    switch (g->stage) {
        case TUG: {
            unsigned objects=MISSION_TUG_LIGHTER;
            if (!g->tow_contract && g->tug_lesson<TUG_IN_LANE) objects|=MISSION_TUG_PICKUP;
            if (!g->tow_contract && (g->tug_lesson==TUG_DEPART || g->tug_lesson==TUG_SERVICE_LANE))
                objects|=MISSION_TUG_TRAFFIC;
            if (g->tug_lesson==TUG_DOCK_APPROACH) objects|=MISSION_HANDOFF_BEACON;
            return objects;
        }
        case BEACON: {
            unsigned objects=g->route_leg==0 ? MISSION_PIER_BUOY : MISSION_RELAY;
            if (g->courier_sighted && g->courier_time<17) objects|=MISSION_JUMP_COURIER;
            return objects;
        }
        case RANGE_PASSED:
        case DEFEND: return MISSION_PLOVER;
        case RECOVER: return MISSION_PLOVER|MISSION_RECORDER;
        case RETURN: return MISSION_PLOVER|(g->route_leg<CHAPTER_DOCK_LEG ? MISSION_RELAY : 0);
        default: return 0;
    }
}

bool gate_courier_visible(const Game *g,Vec *position) {
    if (!(mission_objects(g)&MISSION_JUMP_COURIER) || g->courier_time>=10) return false;
    *position=add(jump_gate_position,scale(vec(-45,0,-340),10-g->courier_time));
    return true;
}

float tug_relative_speed(const Game *g) {
    if (g->tug_lesson>=TUG_SECURED) return g->speed;
    return length(add(g->velocity,vec(lighter_drift(g),0,0)));
}

Waypoint dock_waypoint(const Game *g) {
    bool industrial=g->dock_target!=MAP_BREAKWATER;
    Vec position=industrial ? system_sites[g->dock_target].position : g->station;
    return (Waypoint){position,"DOCK",industrial ? 600 : dock_request_radius,g->stage==FREE_FLIGHT ? 95 : 0};
}

bool dock_approach_point(const Game *g,Vec *point) {
    return g->stage==FREE_FLIGHT && g->dock_target!=MAP_BREAKWATER ?
        industrial_approach_point(g->dock_target,g->position,point) :
        breakwater_approach_point(g->position,g->station,point);
}

static Waypoint dock_navigation(const Game *g) {
    Vec guide;
    if (g->handoff==SCENE_NONE && dock_approach_point(g,&guide))
        return (Waypoint){guide,"DOCK APPROACH",120,0};
    return dock_waypoint(g);
}

static Waypoint travel_waypoint(const Game *g) {
    if (g->route.dock_leg==4) return (Waypoint){breakwater_clearance[0],"STATION CLEARANCE",320,0};
    if (g->route.dock_leg==5) return (Waypoint){breakwater_clearance[1],"STATION CLEARANCE",320,0};
    const RouteGuide *guide=travel_current_guide(g);
    if (guide) return (Waypoint){guide->point,"CLEARANCE WAYPOINT",ROUTE_GUIDE_RADIUS,0};
    if (g->route.leg<g->route.count) {
        unsigned gate=g->route.gates[g->route.leg];
        return (Waypoint){cruise_gate_position(gate),cruise_gate_destination(gate),CRUISE_GATE_CAPTURE_RADIUS,0};
    }
    if (g->route.destination==MAP_BREAKWATER) {
        if (g->route.dock_leg==1) return (Waypoint){breakwater_clearance[1],"DOCK APPROACH",320,0};
        if (g->route.dock_leg==2) return (Waypoint){breakwater_clearance[0],"DOCK APPROACH",320,0};
    }
    if (g->route.destination==MAP_MINING_STATION || g->route.destination==MAP_KILN) {
        Vec guide;
        if (industrial_approach_point(g->route.destination,g->position,&guide)) return (Waypoint){guide,"DOCK APPROACH",120,0};
        return (Waypoint){system_sites[g->route.destination].position,"DOCK",600,95};
    }
    if (g->route.destination==MAP_BREAKWATER) {
        Vec guide, mouth=system_sites[MAP_BREAKWATER].position;
        if (breakwater_approach_point(g->position,mouth,&guide))
            return (Waypoint){guide,"DOCK APPROACH",120,0};
        return (Waypoint){system_site(g,g->route.destination).position,"DOCK",dock_request_radius,95};
    }
    SystemSite site=system_site(g,g->route.destination);
    const char *label=g->route.destination==MAP_QUARRY ? "Mining approach" : site.name;
    return (Waypoint){site.position,label,g->route.destination==MAP_BOUNTY ? 850 : ROUTE_ARRIVAL_RADIUS,8};
}

Waypoint chapter_waypoint(const Game *g) {
    if (g->stage==FREE_FLIGHT) {
        if (g->route.plotted) return travel_waypoint(g);
        if (g->mining.status==CONTRACT_REPORT)
            return (Waypoint){system_sites[MAP_MINING_STATION].position,"CINDER WORKS",dock_request_radius,95};
        if (g->mining.status==CONTRACT_ACTIVE) {
            SystemSite site=system_site(g,MAP_QUARRY);
            bool at_rock=length(sub(g->position,mining_center(g->mining.rock)))<2400;
            return (Waypoint){site.position,at_rock ? NULL : "Mining approach",ROUTE_ARRIVAL_RADIUS,0};
        }
        if (g->contract_status!=CONTRACT_ACTIVE) return dock_navigation(g);
        SystemSite site=system_site(g,MAP_BOUNTY);
        return (Waypoint){site.position,site.name,850,50};
    }
    if (g->stage==TUG) {
        if (g->tug_lesson==TUG_GATE_ENTRY) {
            unsigned gate=tug_gate(g);
            return (Waypoint){cruise_gate_position(gate),cruise_gate_destination(gate),
                              CRUISE_GATE_CAPTURE_RADIUS,0};
        }
        if (g->tug_lesson==TUG_IN_LANE)
            return (Waypoint){cruise_gate_exit_position(tug_gate(g)),"CRUISE GATE EXIT",0,0};
        if (g->tow_contract) return tow_contract_waypoint(g);
        if (g->tug_lesson<=TUG_LATCH)
            return (Waypoint){add(g->barge,vec(-48,0,9)),"TOW POINT",26,16};
        return tug_route[g->tug_lesson];
    }
    if (g->stage==RETURN)
        return g->route_leg<CHAPTER_DOCK_LEG ? inbound[g->route_leg] :
               dock_navigation(g);
    if (g->stage==BEACON && g->route_leg>0) return outbound[g->route_leg-1];
    if (g->stage==RANGE_PASSED) return plover_approach;
    if (g->stage==DEFEND) return (Waypoint){g->barge,"PLOVER",0,0};
    if (g->stage==RECOVER) return (Waypoint){g->cargo,"RECORDER",100,48};
    return (Waypoint){g->beacon,"PIER BUOY",230,0};
}

// Conservative half-extents in flight metres, including the Plover's aft loading structure.
static const Vec drone_hull={18,7,19}, raider_hull={18,7,16}, freighter_hull={89,43,267};
static const Vec plover_collision_half_size={89,43,246};
static const float formation_gap=125;

static bool crosses_hull(Vec from,Vec to,Vec half_size) {
    const float start[]={from.x,from.y,from.z};
    const float step[]={to.x-from.x,to.y-from.y,to.z-from.z};
    const float limit[]={half_size.x,half_size.y,half_size.z};
    float entry=0,exit=1;
    for (unsigned axis=0;axis<3;axis++) {
        if (fabsf(step[axis])<.001f) {
            if (fabsf(start[axis])>limit[axis]) return false;
            continue;
        }
        float low=(-limit[axis]-start[axis])/step[axis];
        float high=(limit[axis]-start[axis])/step[axis];
        entry=fmaxf(entry,fminf(low,high));
        exit=fminf(exit,fmaxf(low,high));
        if (entry>exit) return false;
    }
    return true;
}

static Vec hull_local(Attitude axes,Vec offset) {
    return vec(dot(offset,axes.right),dot(offset,axes.up),dot(offset,axes.forward));
}

static Vec plover_collision_center(const Game *g,Attitude axes) {
    return add(g->barge,scale(axes.forward,-12));
}

bool clear_plover_approach(const Game *g,VectorContact *contact,float acceleration) {
    if (!(mission_objects(g)&MISSION_PLOVER) || g->vector_selection!=VECTOR_HOSTILE || g->escort_health<=0)
        return false;

    Attitude axes=freighter_attitude(g);
    Vec center=plover_collision_center(g,axes);
    Vec start=hull_local(axes,sub(g->position,center));
    Vec goal=hull_local(axes,sub(contact->point,center));
    Vec clearance=add(plover_collision_half_size,vec(60,60,60));
    Vec plover_velocity=g->stage==DEFEND ? scale(g->barge_course,11) : vec(0,0,0);
    Vec target=goal;
    float flank=clearance.x+72,end=clearance.z+72;
    float side=fabsf(start.x)>.5f ? copysignf(1,start.x) : (g->vector_side<0 ? -1 : 1);
    if (crosses_hull(start,start,clearance)) {
        // Back out toward the closest face if assist was engaged beside the hull.
        float x_gap=clearance.x-fabsf(start.x),y_gap=clearance.y-fabsf(start.y);
        float z_gap=clearance.z-fabsf(start.z);
        target=start;
        if (x_gap<=y_gap && x_gap<=z_gap) target.x=side*flank;
        else if (y_gap<=z_gap) target.y=copysignf(clearance.y+72,start.y);
        else target.z=copysignf(end,start.z);
    } else {
        // Allow for inertia before committing to a new course beside the Plover.
        Vec relative_velocity=hull_local(axes,sub(g->velocity,plover_velocity));
        Vec braking_point=add(start,scale(relative_velocity,length(relative_velocity)/(2*acceleration)));
        if (crosses_hull(start,braking_point,clearance)) {
            target=start;
        } else {
            if (crosses_hull(goal,goal,clearance)) target.x=side*flank;
            if (crosses_hull(start,target,clearance)) {
                // Find the shortest visible path along the outside corners of the hull.
                const Vec corners[]={{-flank,start.y,-end},{-flank,start.y,end},
                                     {flank,start.y,-end},{flank,start.y,end}};
                float best=INFINITY;
                Vec next=start;
                for (unsigned i=0;i<4;i++) {
                    if (crosses_hull(start,corners[i],clearance)) continue;
                    float approach=length(sub(corners[i],start));
                    for (unsigned j=0;j<4;j++) {
                        if (crosses_hull(corners[i],corners[j],clearance) ||
                            crosses_hull(corners[j],target,clearance)) continue;
                        float distance=approach+length(sub(corners[j],corners[i]))+
                                       length(sub(target,corners[j]));
                        if (distance<best) {
                            best=distance;
                            next=approach<20 ? corners[j] : corners[i];
                        }
                    }
                }
                target=next;
            } else if (target.x==goal.x) {
                return false;
            }
        }
    }

    contact->point=add(center,add(scale(axes.right,target.x),
                        add(scale(axes.up,target.y),scale(axes.forward,target.z))));
    contact->velocity=plover_velocity;
    return true;
}

static Vec formation_point(const Game *g,Vec center,Attitude axes,Vec hull,bool alongside) {
    Vec relative=sub(g->position,center);
    Vec local=hull_local(axes,relative);
    float side=g->vector_side<0 ? -1 : 1;
    float lane=side*(hull.x+formation_gap);
    Vec goal=alongside ? vec(lane,0,0) : vec(0,0,-hull.z-formation_gap);
    Vec clearance=add(hull,vec(55,55,55));
    if (crosses_hull(local,goal,clearance)) {
        // Reach a clear flank before heading past the target's bow or stern.
        float along=clamp(local.z,-clearance.z-90,clearance.z+90);
        if (!alongside && local.x*side>clearance.x+24) along=-clearance.z-30;
        goal=vec(lane,0,along);
    }
    return add(center,add(scale(axes.right,goal.x),scale(axes.forward,goal.z)));
}

static Vec enemy_velocity(const Enemy *enemy);

bool vector_contact(const Game *g,VectorContact *contact) {
    switch (g->vector_selection) {
        case VECTOR_WAYPOINT: {
            if (g->stage==TUG && g->tug_lesson==TUG_GATE_ENTRY) {
                Waypoint gate=chapter_waypoint(g);
                Vec axis=cruise_gate_direction(tug_gate(g));
                float lead=chapter_freight_tow(g) ? 1150 : 710;
                Vec point=add(gate.position,scale(axis,g->tug_gate_final ? 600 : -lead));
                *contact=(VectorContact){.point=point,.label=gate.label};
                return true;
            }
            if (g->stage!=BEACON && g->stage!=RANGE_PASSED && g->stage!=RECOVER &&
                g->stage!=RETURN && g->stage!=FREE_FLIGHT)
                return false;
            Waypoint waypoint=chapter_waypoint(g);
            if (!waypoint.label) return false;
            *contact=(VectorContact){.point=waypoint.position,.label=waypoint.label,
                                     .radius=waypoint.radius,.speed_limit=waypoint.speed_limit};
            return true;
        }
        case VECTOR_GATE: {
            unsigned gate=g->selected_gate;
            Vec center=cruise_gate_position(gate),axis=cruise_gate_direction(gate);
            *contact=(VectorContact){.point=add(center,scale(axis,g->gate_on_final ? 600 : -900)),
                                     .label=cruise_gate_destination(gate)};
            return true;
        }
        case VECTOR_ROUTE: {
            if (!g->route.active) return false;
            Waypoint waypoint=chapter_waypoint(g);
            *contact=(VectorContact){.point=waypoint.position,.label=waypoint.label,
                                     .radius=waypoint.radius,.speed_limit=waypoint.speed_limit};
            return true;
        }
        case VECTOR_STATION: {
            if (g->stage!=FREE_FLIGHT && (g->stage!=RETURN || g->route_leg==0)) return false;
            Waypoint waypoint=dock_waypoint(g);
            Vec guide;
            if (dock_approach_point(g,&guide)) {
                *contact=(VectorContact){.point=guide,.label="DOCK APPROACH",.radius=120};
                return true;
            }
            *contact=(VectorContact){.point=waypoint.position,.label=waypoint.label,
                                     .radius=waypoint.radius,.speed_limit=g->stage==FREE_FLIGHT ? 34 : waypoint.speed_limit};
            return true;
        }
        case VECTOR_HOSTILE: {
            if (g->target<0 || g->target>=ENEMY_COUNT || !g->enemies[g->target].alive) return false;
            const Enemy *enemy=&g->enemies[g->target];
            Attitude axes=attitude_at(enemy->yaw,enemy->pitch);
            Vec hull=g->target==0 ? drone_hull : raider_hull;
            Vec point=enemy->speed>0 ? formation_point(g,enemy->position,axes,hull,false) :
                add(enemy->position,scale(unit(sub(g->position,enemy->position)),
                                          fmaxf(hull.z,hull.x)+formation_gap));
            *contact=(VectorContact){.point=point,.velocity=enemy_velocity(enemy),
                                     .label=enemy->behavior ? enemy->behavior->ship->name : "DRONE"};
            return true;
        }
        case VECTOR_FRIENDLY: {
            if (g->stage<DEFEND || g->stage>RETURN || g->escort_health<=0) return false;
            Attitude axes=freighter_attitude(g);
            *contact=(VectorContact){.point=formation_point(g,g->barge,axes,freighter_hull,true),
                                     .velocity=scale(axes.forward,g->stage==DEFEND ? 11 : 0),
                                     .label="PLOVER"};
            return true;
        }
        default: return false;
    }
}

static void notice(Game *g, const char *text) {
    g->info=text;
    g->info_time=3.5f;
}

static void dispatch(Game *g,Speaker speaker,const char *line) {
    g->notice=line;
    g->notice_speaker=speaker;
    g->notice_time=subtitle_seconds(line);
}

static void queue_handoff(Game *g,SceneId scene) {
    g->handoff=scene;
    g->handoff_time=handoff_seconds;
    g->notice_time=0;
}

bool docking_pending(const Game *g) {
    return g->handoff==SCENE_ARRIVAL || g->handoff==SCENE_DOCK;
}

bool docking_waiting_for_clearance(const Game *g) {
    return g->handoff==SCENE_DOCK && g->radio.id==RADIO_RECOVERY;
}

float docking_progress(const Game *g) {
    return docking_pending(g) && !docking_waiting_for_clearance(g) ?
        clamp(1-g->handoff_time/handoff_seconds,0,1) : 0;
}

static void queue_docking(Game *g,SceneId scene) {
    g->port_scene_site=g->dock_target;
    queue_handoff(g,scene);
}

const char *handoff_status(const Game *g) {
    switch (g->handoff) {
        case SCENE_AMBUSH: return "Plover in sight";
        case SCENE_RECORDER:
            for (int i=0;i<ENEMY_COUNT;i++)
                if (g->enemies[i].state==ENEMY_DRIVEN_OFF) return "Raider attack repelled";
            return "Both raiders down";
        case SCENE_DOCK:
        case SCENE_ARRIVAL: return docking_waiting_for_clearance(g) ? "Waiting for clearance" : "Docking";
        case SCENE_REPORT: return "Report accepted";
        default: return NULL;
    }
}

float plover_hull_percent(const Game *g) {
    return 100*g->escort_health/plover_max_hull;
}

bool chapter_jobs_active(const Game *g) {
    return (g->chapter_jobs>=CHAPTER_BOUNTY && g->chapter_jobs<=CHAPTER_CUTTER_RETURN) ||
           g->chapter_jobs==CHAPTER_TOWING || g->chapter_jobs==CHAPTER_PLATES_DELIVERED;
}

bool chapter_check_ride_ready(const Game *g) {
    return (g->chapter_jobs==CHAPTER_CUTTER_RETURN || g->chapter_jobs==CHAPTER_PLATES_DELIVERED) &&
           g->screen==BERTH && g->docked_at==MAP_BREAKWATER;
}

const char *chapter_job_hint(const Game *g,MapSite *destination) {
    switch (g->chapter_jobs) {
        case CHAPTER_BOUNTY:
            *destination=g->contract_status==CONTRACT_ACTIVE ? MAP_BOUNTY : MAP_BREAKWATER;
            if (g->contract_status==CONTRACT_REPORT)
                return flight_threats_remain(g) ? "Clear remaining ruffians" : "Report bounty at Breakwater";
            return g->contract_status==CONTRACT_ACTIVE ? (g->bounty_started ? "Defeat Jackdaw" : "Find Jackdaw") :
                                                        "Accept the bounty at Breakwater";
        case CHAPTER_MINING:
            *destination=g->mining.status==CONTRACT_ACTIVE ? MAP_QUARRY : MAP_MINING_STATION;
            return g->mining.status==CONTRACT_REPORT ? "Report the mining job at Cinder Works" :
                   g->mining.status==CONTRACT_ACTIVE ? "Mine Ferrite at Split Crown" :
                   "Take the Lark to Cinder Works for a mining job";
        case CHAPTER_REFINING:
            *destination=MAP_MINING_STATION;
            return "Refine a batch of Ferrite Plate at Cinder Works";
        case CHAPTER_TOWING:
            *destination=chapter_freight_tow(g) ? MAP_BREAKWATER : MAP_MINING_STATION;
            return chapter_freight_tow(g) ? "Deliver the freight to Breakwater" : "Load the plates for Breakwater";
        case CHAPTER_PLATES_DELIVERED:
        case CHAPTER_CUTTER_RETURN:
            *destination=MAP_BREAKWATER;
            return chapter_check_ride_ready(g) ? "Board the Cutter for the check ride" : "Return to Breakwater";
        default: return NULL;
    }
}

void game_new(Game *g) {
    *g = (Game){.screen=BERTH, .stage=LAUNCH, .credits=90, .hull=cutter_spec.hull, .shield=items[STOCK_SHIELD].power,
                .energy=100, .weapon_charge=100, .cells=1, .batteries=1, .target=-1, .escort_health=plover_max_hull,
                .owned=(1u<<PULSE)|(1u<<STOCK_SHIELD)|(1u<<STOCK_DRIVE),
                .loadout={PULSE,STOCK_SHIELD,STOCK_DRIVE,PULSE,EMPTY}, .guns_enabled=3, .gun_focus=2,
                .shop_panel=SHOP_TRANSACTION, .shop_source=SHOP_TRANSACTION, .inventory_row=INV_CENTER,
                .station_service=STATION_OPS,
                .attitude={{0,0,1},{1,0,0},{0,1,0}}, .chase_forward={0,0,1},
                .station={0,0,-170}, .beacon={120,45,4100}, .barge={8320,170,81000}};
}

void game_begin_tug(Game *g) {
    g->screen=FLIGHT;
    g->stage=TUG;
    g->position=vec(-112,28,535);
    g->attitude=attitude_at(PI,0);
    g->chase_forward=g->attitude.forward;
    g->tug_lesson=TUG_STEER;
    g->cells=0;
    g->throttle=.06f;
    g->barge=vec(-25,28,216);
    g->tow_attitude=attitude_at(0,0);
    g->station=cargo_dock_position;
    cutscene_begin(&g->cinematic,SCENE_TUG);
}

bool tow_board_available(const Game *g) {
    return g->stage==FREE_FLIGHT && g->screen==BERTH && g->docked_at==MAP_MINING_STATION &&
           (g->chapter_jobs==CHAPTER_TOWING || g->chapter_jobs==CHAPTER_JOBS_NONE);
}

void game_open_tow_board(Game *g) {
    if (!tow_board_available(g)) return;
    station_open(g,STATION_MINING);
    g->mining.tab=MINING_CONTRACTS;
    g->tow_board=true;
}

unsigned tow_listing(const Game *g) {
    return g->chapter_jobs==CHAPTER_TOWING ? TOW_FREIGHT_RUN : g->tow_cursor;
}

static void launch_tow_contract(Game *g) {
    unsigned listing=tow_listing(g);
    const TowOffer *offer=&tow_offers[listing];
    if (listing==TOW_FREIGHT_RUN && !chapter_take_plates(g)) {
        notice(g,"Load two Ferrite Plates before launching.");
        return;
    }
    // The dock checkpoint still holds the plates until the handoff completes.
    g->tow_contract=listing+1;
    g->tow_gate_leg=0;
    g->tow_board=false;
    g->stage=TUG;
    g->screen=FLIGHT;
    g->tug_lesson=TUG_BRAKE;
    g->tug_time=0;
    g->tow_camera_blend=0;
    g->position=station_departure_position(g);
    g->barge=tow_yard_point(offer,180,2180);
    g->tow_attitude=attitude_at(offer->side*PI/2,0);
    Vec bearing=sub(tow_contract_waypoint(g).position,g->position);
    g->attitude=attitude_at(atan2f(bearing.x,bearing.z),0);
    g->chase_forward=g->attitude.forward;
    g->throttle=0;
    g->speed=0;
    g->bank=0;
    g->velocity=vec(0,0,0);
    g->notice_time=0;
    clear_travel_route(g);
    radio_begin(&g->radio,chapter_freight_tow(g) ? RADIO_PLATES_LAUNCH : RADIO_FREIGHT_LAUNCH);
}

static void launch(Game *g) {
    g->screen = FLIGHT;
    g->position=station_departure_position(g);
    g->stage = BEACON;
    g->attitude=attitude_at(0,0);
    g->chase_forward=g->attitude.forward;
    g->throttle = .30f;
    g->launch_cells = g->cells;
    g->launch_batteries = g->batteries;
    g->launch_rounds = g->rounds;
    g->weapon_panel=false;
}

static void launch_free_flight(Game *g) {
    g->screen=FLIGHT;
    g->position=station_departure_position(g);
    g->attitude=attitude_at(0,0);
    g->chase_forward=g->attitude.forward;
    g->throttle=.30f;
    g->speed=0;
    g->velocity=vec(0,0,0);
    g->bounty_started=false;
    g->launch_cells=g->cells;
    g->launch_batteries=g->batteries;
    g->launch_rounds=g->rounds;
    g->port_scene_site=g->docked_at;
    cutscene_begin(&g->cinematic,SCENE_DEPARTURE);
}

static void cancel_auto_travel(Game *g) {
    if (!g->route.active) return;
    g->route.active=false;
    vector_cancel(g);
    g->vector_selection=VECTOR_NONE;
}

void clear_travel_route(Game *g) {
    cancel_auto_travel(g);
    g->route=(TravelRoute){0};
}

static bool can_start_auto_travel(const Game *g) {
    return g->stage==FREE_FLIGHT && g->route.plotted && !g->route.active &&
           !g->gate_transit.active && g->handoff==SCENE_NONE && !flight_threats_remain(g) &&
           (g->screen!=BERTH || g->docked_at!=g->route.destination);
}

bool auto_travel_available(const Game *g) {
    return g->route.destination==g->map_cursor && can_start_auto_travel(g);
}

bool auto_travel_resume_available(const Game *g) {
    return g->screen==FLIGHT && g->cinematic.id==SCENE_NONE && !g->system_map &&
           g->route.interrupted && can_start_auto_travel(g);
}

static bool start_auto_travel(Game *g) {
    MapSite destination=g->route.destination;
    if (!plot_travel_route(g,destination)) return false;
    if (g->screen==BERTH) launch_free_flight(g);
    g->screen=FLIGHT;
    g->system_map=false;
    g->route.active=true;
    g->target=-1;
    g->vector_selection=VECTOR_NONE;
    return true;
}

static void spawn(Game *g, int index, Vec pos, float yaw, float hull) {
    g->enemies[index] = (Enemy){.alive=true,.position=pos,.yaw=yaw,.hull=hull,.max_hull=hull,
                                .weapon_charge=WEAPON_CAPACITY,.shot=1.5f};
}

static void stage_raider(Game *g,int index,Vec anchor,Vec offset,const EnemyBehavior *behavior) {
    Vec position=add(anchor,offset);
    Vec inward=sub(anchor,position);
    spawn(g,index,position,atan2f(inward.x,inward.z),behavior->ship->hull);
    Enemy *enemy=&g->enemies[index];
    enemy->encounter_anchor=anchor;
    enemy->behavior=behavior;
    enemy->shield=items[behavior->shield].power;
    enemy->boost_energy=100;
    enemy->batteries=behavior->batteries;
    enemy->cells=behavior->cells;
    enemy->rounds=behavior->rounds;
}

unsigned bounty_escort_count(MapSite region) {
    return region==MAP_BREAKWATER ? 1 : region==MAP_SALVAGE ? 5 : region==MAP_FREIGHT ? 4 : 3;
}

static void stage_bounty(Game *g,Vec search) {
    Vec forward=unit(sub(search,g->position));
    if (length(forward)<.01f) forward=g->attitude.forward;
    Vec right=unit(cross(vec(0,1,0),forward));
    static const Vec formation[]={{-560,85,160},{570,-65,235},{-310,-155,725},{355,175,800},{0,-245,1140}};
    stage_raider(g,BOUNTY_TARGET,search,scale(forward,285),&bounty_leader);
    if (g->contract_id==CHAPTER_BOUNTY_ID) {
        Enemy *leader=&g->enemies[BOUNTY_TARGET];
        leader->hull=leader->max_hull=78;
        leader->shield=50;
        leader->cells=leader->batteries=leader->rounds=0;
    }
    unsigned escorts=bounty_escort_count(contract_offer(g->contract_id).region);
    for (unsigned i=0;i<escorts;i++) {
        Vec local=formation[i];
        Vec offset=add(add(scale(right,local.x),vec(0,local.y,0)),scale(forward,local.z));
        unsigned index=BOUNTY_TARGET+1+i;
        stage_raider(g,(int)index,search,offset,&bounty_escort);
        g->enemies[index].engage_delay=1.5f+i*1.6f;
    }
}

static void dock(Game *g) {
    g->screen = BERTH;
    g->stage = OUTFIT;
    g->credits += 125;
    g->hull = cutter_spec.hull;
    g->shield = items[g->loadout[SHIELD]].power;
    g->shield_offline=0;
    g->weapon_charge=100;
    g->shop_panel=SHOP_TRANSACTION;
    g->shop_source=SHOP_TRANSACTION;
    g->inventory_row=g->gun_focus;
    g->dealer_row=SALE_NEEDLE;
    g->shop_sell=false;
    g->station_page=STATION_HUB;
    g->station_service=STATION_EXCHANGE;
    radio_begin(&g->radio,RADIO_NONE);
    cutscene_begin(&g->cinematic,SCENE_DOCK);
}

Vec breakwater_core(Vec berth) { return add(berth,vec(610,120,-1880)); }

Attitude freighter_attitude(const Game *g) {
    float yaw=atan2f(g->barge_course.x,g->barge_course.z);
    return attitude_at(yaw,0);
}

static const ItemId dealer_parts[]={NEEDLE,KITE,FIELD_SHIELD,COURIER_DRIVE};

const char *dealer_label(int row) {
    const char *supplies[]={"Repair cell","Shield battery","Kite round"};
    return row<SALE_CELL ? items[dealer_parts[row]].name : supplies[row-SALE_CELL];
}

int dealer_price(int row) {
    const int supplies[]={20,25,12};
    return row<SALE_CELL ? items[dealer_parts[row]].price : supplies[row-SALE_CELL];
}

static ShopQuote gun_quote(const Game *g,ItemId item,bool for_sale) {
    if (item!=PULSE && g->shop_sell && spare_guns(g,item)>0)
        return (ShopQuote){SHOP_SELL,item,items[item].name,items[item].price/2};
    if (for_sale && !(g->owned&(1u<<item)))
        return (ShopQuote){SHOP_PURCHASE,item,items[item].name,-items[item].price};
    if (spare_guns(g,item)>0)
        return (ShopQuote){SHOP_FIT,item,items[item].name,0};
    return (ShopQuote){SHOP_INSPECT,item,items[item].name,0};
}

ShopQuote shop_quote(const Game *g) {
    if (g->shop_source==SHOP_TRANSACTION) {
        if (g->stage==POWERUP) return (ShopQuote){SHOP_POWERUP,EMPTY,"Fit cell and start Cutter",0};
        if (g->stage==LAUNCH) return (ShopQuote){SHOP_LAUNCH,EMPTY,"Launch",0};
        return (ShopQuote){SHOP_FILE,EMPTY,"File recorder report",0};
    }
    if (g->shop_source==SHOP_DEALER) {
        int row=g->dealer_row;
        if (row==SALE_NEEDLE || row==SALE_KITE) return gun_quote(g,dealer_parts[row],true);
        if (row==SALE_CELL && g->stage==COLLECT)
            return (ShopQuote){SHOP_COLLECT,EMPTY,"Assigned repair cell",0};
        if (row>=SALE_CELL) {
            const ShopAction actions[]={SHOP_CELL,SHOP_BATTERY,SHOP_ROUND};
            return (ShopQuote){actions[row-SALE_CELL],EMPTY,dealer_label(row),-dealer_price(row)};
        }
        ItemId item=dealer_parts[row];
        int cost=(g->owned&(1u<<item)) ? 0 : items[item].price;
        ShopAction action=g->loadout[items[item].slot]==item ? SHOP_INSPECT : SHOP_OUTFIT;
        return (ShopQuote){action,item,items[item].name,-cost};
    }
    int row=g->inventory_row;
    if (row<=INV_CENTER) {
        ItemId item=mounted_gun(g,row);
        if (item==EMPTY) return (ShopQuote){SHOP_INSPECT,EMPTY,"Empty hardpoint",0};
        ShopAction action=(g->guns_enabled&(1u<<row)) ? SHOP_STOW : SHOP_ARM;
        return (ShopQuote){action,item,items[item].name,0};
    }
    if (row==INV_SHIELD || row==INV_DRIVE) {
        Slot slot=row==INV_SHIELD ? SHIELD : DRIVE;
        ItemId upgrade=slot==SHIELD ? FIELD_SHIELD : COURIER_DRIVE;
        ItemId item=g->loadout[slot];
        if (item==upgrade)
            return (ShopQuote){SHOP_STOCK,item,items[item].name,0};
        if (g->owned&(1u<<upgrade))
            return (ShopQuote){SHOP_OUTFIT,upgrade,items[upgrade].name,0};
        return (ShopQuote){SHOP_INSPECT,item,items[item].name,0};
    }
    if (row<=INV_KITE) {
        const ItemId spares[]={PULSE,NEEDLE,KITE};
        return gun_quote(g,spares[row-INV_PULSE],false);
    }
    const char *supplies[]={"Cargo seal","Repair cell","Shield battery","Kite round"};
    if (row==INV_SEAL && g->salvage) return (ShopQuote){SHOP_SELL_SEAL,EMPTY,supplies[0],110};
    return (ShopQuote){SHOP_INSPECT,EMPTY,supplies[row-INV_SEAL],0};
}

bool shop_can_sell(const Game *g) {
    ShopQuote quote=shop_quote(g);
    if (g->shop_source==SHOP_INVENTORY && g->inventory_row<=INV_DRIVE) return false;
    return (quote.item==NEEDLE || quote.item==KITE) && spare_guns(g,quote.item)>0;
}

const char *shop_blocker(const Game *g,ShopQuote quote) {
    if (quote.credits<0 && g->credits<-quote.credits) return "Insufficient credits.";
    if (quote.action==SHOP_FIT && items[quote.item].grade>hardpoint_class(g->gun_focus))
        return "This weapon needs a Class 3 hardpoint.";
    if (quote.action==SHOP_FILE && (!g->sold || !g->equipped))
        return "Sell the cargo seal and fit an upgrade first.";
    if (quote.action==SHOP_LAUNCH && g->stage==COLLECT)
        return "Collect the repair cell in Cargo & Supplies.";
    if (quote.action==SHOP_POWERUP && !g->cells)
        return "Startup requires a repair cell.";
    if (quote.action==SHOP_LAUNCH) {
        for (int mount=0;mount<GUN_COUNT;mount++) {
            ItemId id=mounted_gun(g,mount);
            if ((g->guns_enabled&(1u<<mount)) && (id==PULSE || id==NEEDLE)) return NULL;
        }
        return "Fit and arm a Pulse or Needle before launch.";
    }
    bool before_launch=g->stage==LAUNCH || g->stage==POWERUP;
    if (quote.action==SHOP_CELL && g->cells+(before_launch ? 1 : g->salvage)>=HOLD_LIMIT)
        return before_launch ? "One hold slot is reserved for recovery." : "Hold is full.";
    if (quote.action==SHOP_BATTERY && g->batteries>=BATTERY_LIMIT) return "Battery rack is full.";
    if (quote.action==SHOP_ROUND && g->rounds>=ROUND_LIMIT) return "Missile rack is full.";
    return NULL;
}

static void outfit(Game *g, ItemId item, bool switch_to_stock) {
    const Item *spec = &items[item];
    if (switch_to_stock) {
        const ItemId stock[] = {PULSE,STOCK_SHIELD,STOCK_DRIVE};
        g->loadout[spec->slot] = stock[spec->slot];
        g->shield = items[g->loadout[SHIELD]].power;
        notice(g,"Stock part fitted.");
        return;
    }
    const unsigned bit = 1u << item;
    if (!(g->owned & bit)) {
        if (g->credits < spec->price) {
            notice(g,"Insufficient credits.");
            return;
        }
        g->credits -= spec->price;
        g->owned |= bit;
    }
    g->loadout[spec->slot] = item;
    g->shield = items[g->loadout[SHIELD]].power;
    notice(g,"Equipment fitted.");
}

static void fit_gun(Game *g,ItemId item) {
    int mount=g->gun_focus;
    if (item!=EMPTY) {
        if (mounted_gun(g,mount)==item) {
            g->guns_enabled|=1u<<mount;
            notice(g,"Weapon armed.");
            return;
        }
        if (items[item].grade>hardpoint_class(mount)) { notice(g,"This weapon needs a Class 3 hardpoint."); return; }
        if (spare_guns(g,item)<=0) { notice(g,"No spare of this gun in the hold."); return; }
    } else if (mounted_gun(g,mount)==EMPTY) {
        return;
    }
    g->loadout[gun_slots[mount]]=item;
    if (item==EMPTY) g->guns_enabled&=~(1u<<mount);
    else g->guns_enabled|=1u<<mount;
    mining_sync_loadout(g);
    notice(g,item==EMPTY ? "Weapon stowed in hold." : "Weapon fitted to hardpoint.");
}

void shop_execute(Game *g,ShopQuote quote) {
    const char *block=shop_blocker(g,quote);
    if (block) { notice(g,block); return; }
    switch (quote.action) {
        case SHOP_INSPECT: break;
        case SHOP_POWERUP:
            cutscene_begin(&g->cinematic,SCENE_POWERUP);
            break;
        case SHOP_LAUNCH:
            launch(g);
            cutscene_begin(&g->cinematic,SCENE_LAUNCH);
            break;
        case SHOP_FILE:
            queue_handoff(g,SCENE_REPORT);
            break;
        case SHOP_SELL_SEAL:
            g->salvage--;
            g->credits+=quote.credits;
            g->sold=true;
            notice(g,"Seal filed. You received 110 cr.");
            break;
        case SHOP_PURCHASE:
            g->credits+=quote.credits;
            g->owned|=1u<<quote.item;
            notice(g,items[quote.item].slot==WEAPON ? "Weapon added to your hold." : "Equipment purchased.");
            break;
        case SHOP_FIT:
        case SHOP_ARM: fit_gun(g,quote.item); break;
        case SHOP_STOW: fit_gun(g,EMPTY); break;
        case SHOP_SELL:
            g->owned&=~(1u<<quote.item);
            g->credits=g->credits>INT_MAX-quote.credits ? INT_MAX : g->credits+quote.credits;
            g->shop_sell=false;
            notice(g,"Spare weapon sold.");
            break;
        case SHOP_OUTFIT: outfit(g,quote.item,false); break;
        case SHOP_STOCK: outfit(g,quote.item,true); break;
        case SHOP_COLLECT:
            g->cells++;
            g->stage=POWERUP;
            g->station_service=STATION_OPS;
            g->shop_panel=g->shop_source=SHOP_DEALER;
            notice(g,"Repair cell aboard. Go to the Launch Pad for startup.");
            break;
        case SHOP_CELL:
            g->credits+=quote.credits;
            g->cells++;
            notice(g,"Repair cell transferred.");
            break;
        case SHOP_BATTERY:
            g->credits+=quote.credits;
            g->batteries++;
            notice(g,"Shield battery transferred.");
            break;
        case SHOP_ROUND:
            g->credits+=quote.credits;
            g->rounds++;
            notice(g,"Kite round transferred.");
            break;
    }
    mining_sync_loadout(g);
    g->equipped=has_upgrade(g);
}

static void shop_open_transaction(Game *g) {
    if (g->shop_source==SHOP_INVENTORY && g->inventory_row<=INV_CENTER)
        g->gun_focus=g->inventory_row;
    g->shop_panel=SHOP_TRANSACTION;
}

StationStock station_stock(StationPage page) {
    if (page==STATION_EXCHANGE)
        return (StationStock){INV_SEAL,INVENTORY_ROWS-INV_SEAL,SALE_CELL,DEALER_ROWS-SALE_CELL};
    return (StationStock){INV_PORT,INV_SEAL,SALE_NEEDLE,SALE_CELL};
}

void station_open(Game *g,StationPage page) {
    g->tow_board=false;
    if (page==STATION_OPS && g->stage==COLLECT) page=STATION_EXCHANGE;
    if (page==STATION_MAP) {
        g->system_map=true;
        g->map_cursor=g->route.plotted ? g->route.destination : MAP_BREAKWATER;
        return;
    }
    g->station_page=page;
    g->shop_sell=false;
    if (page==STATION_HUB) return;
    if (page==STATION_CONTRACTS || page==STATION_SHIPYARD || page==STATION_FLEET) return;
    if (page==STATION_OPS) {
        g->shop_panel=g->shop_source=SHOP_TRANSACTION;
        return;
    }
    StationStock stock=station_stock(page);
    g->inventory_row=page==STATION_OUTFITTER ? g->gun_focus : stock.inventory_first;
    g->dealer_row=stock.dealer_first;
    g->shop_panel=g->shop_source=(page==STATION_OUTFITTER || g->stage==COLLECT) ? SHOP_DEALER : SHOP_INVENTORY;
}

static int next_row(int row,int first,int count,int direction) {
    return first+(row-first+direction+count)%count;
}

void game_open_supplies(Game *g) { station_open(g,STATION_EXCHANGE); }

bool game_map_input(Game *g,Input in) {
    if (in.back || in.pause) {
        g->system_map=false;
        if (g->screen==BERTH)
            station_open(g,g->docked_at==MAP_MINING_STATION ? STATION_MINING : STATION_HUB);
        return false;
    }
    int direction=(int)in.down-(int)in.up;
    if (direction) {
        do {
            g->map_cursor=(MapSite)next_row(g->map_cursor,0,MAP_SITE_COUNT,direction);
        } while (!system_site_available(g,g->map_cursor));
    }
    if (in.accept && g->stage==FREE_FLIGHT && !g->gate_transit.active &&
        (!g->route.plotted || g->route.destination!=g->map_cursor)) {
        if (plot_travel_route(g,g->map_cursor)) notice(g,"Route plotted.");
        else notice(g,"No clear route to this destination.");
    }
    return in.alternate && auto_travel_available(g) && start_auto_travel(g);
}

static void berth_step(Game *g,Input in) {
    if (g->tow_board && tow_board_available(g) && g->station_page==STATION_MINING &&
        g->mining.tab==MINING_CONTRACTS) {
        if (in.back) {
            g->tow_board=false;
            station_open(g,STATION_OPS);
        } else {
            g->tow_cursor=(unsigned)next_row((int)g->tow_cursor,0,TOW_LISTINGS,(int)in.down-(int)in.up);
            if (in.accept) launch_tow_contract(g);
        }
        return;
    }
    if (g->docked_at==MAP_MINING_STATION) {
        if (in.launch || in.pause || (g->station_page==STATION_OPS && in.accept)) launch_free_flight(g);
        else if (g->station_page!=STATION_MINING) return;
        else {
            const char *result=mining_action(g,in);
            if (result) notice(g,result);
        }
        return;
    }
    if (in.pause) { station_open(g,STATION_OPS); return; }
    int direction=(int)in.down-(int)in.up;
    if (g->station_page==STATION_HUB) {
        int services=g->stage==FREE_FLIGHT ? STATION_PAGES-1 : STATION_OPS;
        g->station_service=(StationPage)next_row(g->station_service,STATION_OUTFITTER,services,direction);
        if (in.accept) station_open(g,g->station_service);
        return;
    }
    if (g->station_page==STATION_OPS) {
        if (in.back) station_open(g,STATION_HUB);
        else if (in.accept && chapter_check_ride_ready(g)) {
            if (!mining_owns_ship(g,COURIER_SHIP) ||
                (g->chapter_jobs==CHAPTER_CUTTER_RETURN && !chapter_take_plates(g))) {
                notice(g,"Bring two Ferrite Plate for the Cutter.");
                return;
            }
            if (g->mining.ship!=COURIER_SHIP && !fleet_board(g,COURIER_SHIP)) return;
            clear_travel_route(g);
            g->chapter_jobs=CHAPTER_CHECK_RIDE;
            launch(g);
            cutscene_begin(&g->cinematic,SCENE_LAUNCH);
        } else if (in.accept && g->stage==FREE_FLIGHT) launch_free_flight(g);
        else if (in.accept) shop_execute(g,shop_quote(g));
        return;
    }
    if (g->station_page==STATION_CONTRACTS) {
        if (in.back) station_open(g,STATION_HUB);
        else if (chapter_jobs_active(g) && g->chapter_jobs!=CHAPTER_BOUNTY) return;
        else if (g->contract_status==CONTRACT_ACTIVE && in.accept) {
            plot_travel_route(g,MAP_BOUNTY);
            station_open(g,STATION_MAP);
        } else if (g->contract_status==CONTRACT_REPORT && in.accept) {
            int payout=contract_offer(g->contract_id).payout;
            g->credits=g->credits>INT_MAX-payout ? INT_MAX : g->credits+payout;
            g->contract_status=CONTRACT_PAID;
            notice(g,"Bounty paid.");
            if (g->chapter_jobs==CHAPTER_BOUNTY) {
                g->chapter_jobs=CHAPTER_MINING;
                g->mining.owned_ships|=1u<<PROSPECTOR_SHIP;
                fleet_board(g,PROSPECTOR_SHIP);
                station_open(g,STATION_OPS);
                if (plot_travel_route(g,MAP_MINING_STATION)) g->map_cursor=MAP_MINING_STATION;
                radio_begin(&g->radio,RADIO_CHAPTER_LARK);
            }
        } else if (g->contract_status==CONTRACT_NONE || g->contract_status==CONTRACT_PAID) {
            g->contract_cursor=(unsigned)next_row((int)g->contract_cursor,0,BOARD_OFFER_COUNT,direction);
            if (in.alternate && g->chapter_jobs!=CHAPTER_BOUNTY) {
                g->world_seconds+=BOARD_REFRESH_SECONDS-g->world_seconds%BOARD_REFRESH_SECONDS;
                g->board_taken=0;
                g->contract_cursor=0;
                notice(g,"New contracts posted.");
                return;
            }
            if (!in.accept || (g->board_taken&(1u<<g->contract_cursor))) return;
            unsigned offer_id=board_offer(g,g->contract_cursor).id;
            if (in.bounty_offer_id && in.bounty_offer_id!=offer_id) {
                notice(g,"Listings refreshed. Review the new bounty.");
                return;
            }
            g->contract_id=offer_id;
            g->contract_status=CONTRACT_ACTIVE;
            g->board_taken|=1u<<g->contract_cursor;
            notice(g,"Bounty accepted.");
        }
        return;
    }
    int horizontal=(int)in.aim_mode-(int)in.left;
    if (horizontal) {
        int panel=(int)g->shop_panel+horizontal;
        if (panel<SHOP_INVENTORY || panel>SHOP_DEALER) return;
        if (panel==SHOP_TRANSACTION) shop_open_transaction(g);
        else {
            g->shop_panel=(ShopPanel)panel;
            g->shop_source=(ShopPanel)panel;
            g->shop_sell=false;
        }
        return;
    }
    if (g->shop_panel==SHOP_TRANSACTION) {
        if (in.back) {
            g->shop_panel=g->shop_source;
            g->shop_sell=false;
        } else if (in.alternate && shop_can_sell(g)) {
            g->shop_sell=!g->shop_sell;
        } else if (in.accept) {
            shop_execute(g,shop_quote(g));
        }
        return;
    }
    if (in.back) {
        station_open(g,STATION_HUB);
        return;
    }
    StationStock stock=station_stock(g->station_page);
    if (g->shop_panel==SHOP_INVENTORY)
        g->inventory_row=next_row(g->inventory_row,stock.inventory_first,stock.inventory_count,direction);
    else
        g->dealer_row=next_row(g->dealer_row,stock.dealer_first,stock.dealer_count,direction);
    if (in.accept) shop_open_transaction(g);
}

static void damage_ship(float *hull,float *shield,float *offline,float rebuild,float damage) {
    float absorbed=fminf(*shield,damage);
    *shield-=absorbed;
    if (absorbed>0 && *shield<=0) *offline=rebuild;
    *hull=fmaxf(0,*hull-(damage-absorbed));
}

static void recharge_shield(float *shield,float *offline,float hit_timer,
                            float capacity,float recovery,float dt) {
    *offline=fmaxf(0,*offline-dt);
    if (hit_timer<=0 && *offline==0) *shield=fminf(capacity,*shield+recovery*dt);
}

static void start_shield_ripple(ShieldRipple *ripple,Vec offset,Attitude body) {
    *ripple=(ShieldRipple){
        .local_hit=vec(dot(offset,body.right),dot(offset,body.up),dot(offset,body.forward)),
        .remaining=SHIELD_RIPPLE_SECONDS
    };
}

static void damage_player(Game *g,float damage,Vec impact_offset) {
    if (g->shield>0 && damage>0)
        start_shield_ripple(&g->shield_ripple,impact_offset,bank_attitude(g->attitude,g->bank));
    damage_ship(&g->hull,&g->shield,&g->shield_offline,items[g->loadout[SHIELD]].shield_rebuild,damage);
    g->hit_timer=SHIELD_HIT_DELAY;
}

static void clear_enemy(Game *g,int index) {
    g->enemies[index].alive=false;
    if (g->target!=index) return;
    g->target=-1;
    if (g->vector_selection==VECTOR_HOSTILE) {
        g->vector_selection=VECTOR_NONE;
        vector_cancel(g);
    }
}

static void enemy_state(Enemy *enemy,EnemyState state) {
    enemy->state=state;
    enemy->timer=0;
}

static void enemy_retreat(Enemy *enemy) {
    enemy->escape_heading=unit(add(sub(enemy->position,enemy->encounter_anchor),vec(0,350,0)));
    enemy_state(enemy,ENEMY_FLEE);
}

static Vec enemy_velocity(const Enemy *enemy) {
    return enemy->behavior ? enemy->velocity : scale(forward(enemy->yaw,enemy->pitch),enemy->speed);
}

static void enemy_fly(Enemy *enemy,Vec direction,float speed,bool accelerate,float dt) {
    const ShipSpec *ship=enemy->behavior->ship;
    Attitude axes=attitude_at(enemy->yaw,enemy->pitch);
    Vec bearing=unit(direction);
    float turn=length(direction)>0 ? ship_turn(&axes,bearing,ship,dt) : 0;
    enemy->yaw=atan2f(axes.forward.x,axes.forward.z);
    enemy->pitch=atan2f(axes.forward.y,hypotf(axes.forward.x,axes.forward.z));
    enemy->bank+=(clamp(-turn*.23f,-.85f,.85f)-enemy->bank)*fminf(1,7*dt);
    float alignment=dot(axes.forward,bearing);
    bool boost=ship_boost(&enemy->boost_energy,accelerate && alignment>.68f &&
                         enemy->boost_energy>(enemy->boosting ? 3 : 32),true,dt);
    enemy->boosting=boost;
    float demand=boost ? ship_boost_speed(speed) : speed;
    // Brake into a reversal before accelerating down the new line.
    Vec requested=scale(axes.forward,demand*clamp((alignment+.25f)/1.15f,.12f,1));
    float thrust=alignment<.25f ? 185*ship->thrust : ship_thrust(ship,boost);
    enemy->velocity=ship_velocity_toward(enemy->velocity,requested,thrust,dt);
    enemy->speed=length(enemy->velocity);
    enemy->position=add(enemy->position,scale(enemy->velocity,dt));
}

static bool raider_fire(Game *g,Enemy *enemy,Vec target,Vec target_velocity);

static void enemy_use_supplies(Game *g,int index) {
    Enemy *e=&g->enemies[index];
    const Item *shield=&items[e->behavior->shield];
    if (e->supply_cooldown>0 || e->state==ENEMY_FLEE) return;
    const char *message;
    if (e->cells && e->hull<=e->max_hull*.5f) {
        e->cells--;
        e->hull=fminf(e->max_hull,e->hull+REPAIR_CELL_HULL);
        message="Target used a repair cell.";
    } else if (e->batteries && shield->power>0 &&
               e->shield<=shield->power*.25f) {
        e->batteries--;
        e->shield=fminf(shield->power,e->shield+BATTERY_CHARGE);
        e->shield_offline=0;
        message="Target used a shield battery.";
    } else return;
    e->supply_cooldown=2.0f;
    if (g->target==index) notice(g,message);
}

static void enemy_step(Game *g,int index,float dt) {
    Enemy *e=&g->enemies[index];
    const EnemyBehavior *behavior=e->behavior;
    if (!e->alive || !behavior) return;

    const Item *shield=&items[behavior->shield];
    e->hit_timer-=dt;
    e->supply_cooldown-=dt;
    e->shot-=dt;
    e->missile_cooldown-=dt;
    e->evasive_cooldown=fmaxf(0,e->evasive_cooldown-dt);
    recharge_shield(&e->shield,&e->shield_offline,e->hit_timer,shield->power,shield->shield_recovery,dt);
    e->weapon_charge=fminf(WEAPON_CAPACITY,e->weapon_charge+WEAPON_RECHARGE*dt);
    e->timer+=dt;
    if (e->state==ENEMY_HOLD && e->engage_delay>0 && e->hit_timer<=0) {
        e->engage_delay-=dt;
        return;
    }
    if (e->state==ENEMY_HOLD && g->stage!=DEFEND && g->stage!=FREE_FLIGHT) {
        Vec patrol=add(behavior->hold_offset,vec(0,0,sinf(e->timer*.23f)*behavior->patrol_span));
        Vec delta=sub(add(e->encounter_anchor,patrol),e->position);
        Vec direction=length(delta)>6 ? delta : sub(e->encounter_anchor,e->position);
        enemy_fly(e,direction,fminf(32,length(delta)*.85f),false,dt);
        return;
    }

    bool intercept=behavior->target==ENEMY_PLAYER;
    EnemyState approach=intercept ? ENEMY_INTERCEPT : ENEMY_APPROACH;
    if (e->state==ENEMY_HOLD) enemy_state(e,approach);
    enemy_use_supplies(g,index);
    if (e->state!=ENEMY_FLEE && behavior->retreat_fraction>0 &&
        e->hull<=e->max_hull*behavior->retreat_fraction) {
        enemy_retreat(e);
        notice(g,"Raider breaking off.");
    }

    float cruise=items[behavior->drive].power;
    if (e->state==ENEMY_FLEE) {
        e->evasive_delay=0;
        enemy_fly(e,e->escape_heading,cruise,true,dt);
        if (length(sub(e->position,e->encounter_anchor))>=behavior->escape_range) {
            enemy_state(e,ENEMY_DRIVEN_OFF);
            clear_enemy(g,index);
            notice(g,"Raider driven off.");
        }
        return;
    }

    if (e->evasive_delay>0) {
        e->evasive_delay=fmaxf(0,e->evasive_delay-dt);
        if (e->evasive_delay==0) {
            Attitude axes=attitude_at(e->yaw,e->pitch);
            Vec outward=unit(sub(e->position,g->position));
            Vec lateral=cross(vec(0,1,0),outward);
            lateral=length(lateral)>.01f ? unit(lateral) : axes.right;
            float side=copysignf(1,dot(lateral,axes.forward));
            e->break_heading=unit(add(scale(lateral,side),
                add(scale(outward,.48f),vec(0,side*.30f,0))));
            enemy_state(e,ENEMY_EVASIVE);
        }
    }

    Vec target=intercept ? g->position : add(g->barge,scale(freighter_attitude(g).right,
                                                        copysignf(38,behavior->hold_offset.x)));
    Vec delta=sub(target,e->position);
    float range=length(delta);
    Vec velocity=intercept ? g->velocity : scale(g->barge_course,11);
    Vec direction=add(delta,scale(velocity,fminf(intercept ? 2.4f : 1.4f,range/cruise)));
    bool accelerate=range>1200;

    if ((e->state==ENEMY_APPROACH || e->state==ENEMY_INTERCEPT) && range<behavior->commit_range) {
        enemy_state(e,ENEMY_ATTACK);
        e->bursts=0;
    }
    switch (e->state) {
        case ENEMY_EVASIVE:
            direction=e->break_heading;
            accelerate=true;
            if (e->timer>=evasive_break_seconds) {
                e->evasive_cooldown=evasive_cooldown_seconds;
                enemy_state(e,ENEMY_REJOIN);
            }
            break;
        case ENEMY_ATTACK: {
            direction=add(delta,scale(velocity,range/items[behavior->gun].projectile_speed));
            if (raider_fire(g,e,target,velocity)) e->bursts++;
            bool under_fire=g->target==index && e->hit_timer>0 && e->shield<shield->power*.40f;
            if (range<behavior->break_range || e->bursts>=behavior->burst_shots ||
                (under_fire && e->timer>.55f) || e->timer>4.5f) {
                float wing=behavior==&bounty_escort ? (index%2 ? 1 : -1) : behavior->hold_offset.x;
                float side=copysignf(1,wing)*(e->passes%2 ? -1 : 1);
                Attitude axes=attitude_at(e->yaw,e->pitch);
                e->break_heading=unit(add(scale(axes.right,side),
                    add(scale(axes.forward,.90f),vec(0,side*(intercept?.62f:.32f),0))));
                e->passes++;
                enemy_state(e,ENEMY_BREAK);
            }
            break;
        }
        case ENEMY_BREAK:
            direction=e->break_heading;
            accelerate=true;
            if ((e->timer>2.2f && range>=behavior->rejoin_range) || e->timer>5.0f)
                enemy_state(e,ENEMY_REJOIN);
            break;
        case ENEMY_REJOIN:
            direction=add(direction,scale(e->break_heading,260));
            if (e->timer>1.0f && e->weapon_charge>=items[behavior->gun].charge*behavior->guns)
                enemy_state(e,approach);
            break;
        default: break;
    }
    enemy_fly(e,direction,cruise,accelerate,dt);
}

static const float enemy_radius=17;

static Vec mount_pivot(const Game *g,Attitude axes,int mount,float size) {
    // Positions in Cutter model units, with the vertical axis already converted from CAD.
    const Vec sockets[GUN_COUNT]={{-30,8,-17},{30,8,-17},{0,16,-14}};
    static const Vec miner_sockets[2][GUN_COUNT]={
        {{-15,4,0},{15,4,0},{0,0,20}},
        {{-25,8,7},{25,8,7},{0,0,20}}
    };
    Vec socket=g->mining.ship==COURIER_SHIP ? sockets[mount] : miner_sockets[g->mining.ship-1][mount];
    return add(g->position,scale(add(scale(axes.right,socket.x),
        add(scale(axes.up,socket.y),scale(axes.forward,socket.z))),size));
}

WeaponPose weapon_pose(const Game *g,int mount,float size,Vec aim) {
    Attitude body=bank_attitude(g->attitude,g->bank);
    Vec pivot=mount_pivot(g,body,mount,size);
    Vec heading=unit(sub(aim,pivot));
    Vec right=unit(cross(body.up,heading));
    return (WeaponPose){pivot,{heading,right,cross(heading,right)}};
}

float ship_model_scale(const Game *g) {
    return g->mining.ship==COURIER_SHIP ? CUTTER_SCALE : MINER_SCALE;
}

static float muzzle_offset(ItemId id,float model_scale) {
    // Match the forward tips in the Solid Craft exports.
    if (id==SURVEY_WEAPON || id==DEEP_CUT_WEAPON) return (id==SURVEY_WEAPON ? 13 : 15)*model_scale;
    return (id==NEEDLE ? 26 : 18)*model_scale;
}

static bool lead_point(ItemId item,Vec origin,Vec position,Vec velocity,float muzzle,Vec *point) {
    const Item *gun=&items[item];
    Vec offset=sub(position,origin);
    float a=gun->projectile_speed*gun->projectile_speed-dot(velocity,velocity);
    if (a<=0) return false;
    float b=dot(offset,velocity)-muzzle*gun->projectile_speed;
    float c=dot(offset,offset)-muzzle*muzzle;
    float intercept=c>0 ? (b+sqrtf(b*b+a*c))/a : 0;
    if (intercept*gun->projectile_speed>gun->range) return false;
    *point=add(position,scale(velocity,intercept));
    return true;
}

static bool gun_lead(const Game *g,int id,ItemId item,Vec origin,Vec *point) {
    if (id<0 || id>=ENEMY_COUNT || !g->enemies[id].alive) return false;
    const Enemy *enemy=&g->enemies[id];
    return lead_point(item,origin,enemy->position,enemy_velocity(enemy),muzzle_offset(item,ship_model_scale(g)),point);
}

bool weapons_lead(const Game *g,int id,Vec *point) {
    Attitude body=bank_attitude(g->attitude,g->bank);
    for (int mount=0;mount<GUN_COUNT;mount++) {
        ItemId item=mounted_gun(g,mount);
        if ((g->guns_enabled&(1u<<mount)) && item!=EMPTY && item!=KITE &&
            items[item].projectile_speed>0 &&
            gun_lead(g,id,item,mount_pivot(g,body,mount,ship_model_scale(g)),point)) return true;
    }
    return false;
}

WeaponAim weapon_aim(const Game *g) {
    WeaponAim aim={0};
    aim.has_lead=weapons_lead(g,g->target,&aim.lead);
    aim.point=aim.has_lead && !g->aim_only ?
        add(g->position,scale(aim_direction(g),fmaxf(100,length(sub(aim.lead,g->position))))) : aim_reference(g);
    return aim;
}

static bool sight_prefers(Vec aim,Vec candidate,Vec current,float minimum) {
    const float overlap_cosine=.996194698f; // Targets within five degrees share a sight line.
    float distance=length(candidate);
    if (distance<=0) return false;
    Vec bearing=scale(candidate,1/distance);
    float alignment=dot(aim,bearing);
    if (alignment<=minimum) return false;

    float current_distance=length(current);
    if (current_distance<=0) return true;
    Vec current_bearing=scale(current,1/current_distance);
    float current_alignment=dot(aim,current_bearing);
    if (current_alignment>minimum && dot(bearing,current_bearing)>=overlap_cosine &&
        distance!=current_distance)
        return distance<current_distance;
    return alignment>current_alignment;
}

static int hostile_at_sight(const Game *g,Vec aim,float minimum) {
    int selected=-1;
    Vec best=vec(0,0,0);
    for (int id=0;id<ENEMY_COUNT;id++) if (g->enemies[id].alive) {
        Vec delta=sub(g->enemies[id].position,g->position);
        if (length(delta)<=HOSTILE_CONTACT_RANGE && flight_target_visible(g,g->enemies[id].position) &&
            sight_prefers(aim,delta,best,minimum)) {
            best=delta;
            selected=id;
        }
    }
    return selected;
}

static int choose_target(const Game *g,Vec aim) {
    int under_sight=hostile_at_sight(g,aim,.969f);
    if (under_sight>=0 || g->target>=0) return under_sight;
    for (int id=0;id<ENEMY_COUNT;id++) {
        if (g->enemies[id].alive && flight_target_visible(g,g->enemies[id].position) &&
            length(sub(g->enemies[id].position,g->position))<=HOSTILE_CONTACT_RANGE) return id;
    }
    return -1;
}

static int gate_at_sight(const Game *g,Vec aim,Vec best) {
    int selected=-1;
    for (unsigned gate=0;gate<GATE_COUNT;gate++) {
        Vec offset=sub(cruise_gate_position(gate),g->position);
        if (!cruise_gate_contact_visible(g,gate) || !sight_prefers(aim,offset,best,.975f)) continue;
        best=offset;
        selected=(int)gate;
    }
    return selected;
}

TargetCandidate flight_target_candidate(const Game *g) {
    if (g->screen!=FLIGHT || g->cinematic.id!=SCENE_NONE || g->gate_transit.active ||
        g->route.active || g->weapon_panel || (g->handoff!=SCENE_NONE && g->handoff!=SCENE_AMBUSH))
        return (TargetCandidate){0};
    Waypoint navigation=chapter_waypoint(g);
    Vec nav=navigation.position;
    if (g->stage==TUG) {
        return g->tug_lesson==TUG_GATE_ENTRY && flight_target_visible(g,nav) ?
            (TargetCandidate){VECTOR_WAYPOINT,-1,nav} : (TargetCandidate){0};
    }
    bool combat=g->stage==TRACK || g->stage==DEFEND || (g->stage==FREE_FLIGHT && flight_threats_remain(g));
    bool waypoint=g->stage==BEACON || g->stage==RANGE_PASSED || g->stage==RECOVER ||
                  g->stage==RETURN || (g->stage==FREE_FLIGHT && !combat && travel_next_gate(g)<0);
    bool station=(g->stage==RETURN && g->route_leg>0) ||
                 (g->stage==FREE_FLIGHT && length(sub(dock_waypoint(g).position,g->position))<12000);
    Vec dock_position=dock_waypoint(g).position;
    waypoint=waypoint && navigation.label && flight_target_visible(g,nav);
    station=station && flight_target_visible(g,dock_position);
    bool friendly=g->stage>=DEFEND && g->stage<=RETURN && g->escort_health>0 &&
                  flight_target_visible(g,g->barge);
    Vec aim=aim_direction(g),best=vec(0,0,0);
    int target=combat ? choose_target(g,aim) : -1;
    if (station && g->stage==FREE_FLIGHT && g->route.plotted &&
        system_site(g,g->route.destination).kind!=SITE_DOCK) {
        station=sight_prefers(aim,sub(dock_position,g->position),waypoint ? sub(nav,g->position) : best,.975f);
    }
    if (g->stage==RANGE_PASSED) {
        // Keep the distress waypoint as the default. Let an aimed contact take priority.
        int raider=hostile_at_sight(g,aim,.9945f);
        if (raider>=0 && (!waypoint || dot(aim,unit(sub(g->enemies[raider].position,g->position)))>
                         dot(aim,unit(sub(nav,g->position)))+.0001f))
            target=raider;
    }
    if (station) best=sub(dock_position,g->position);
    else if (target>=0) best=sub(g->enemies[target].position,g->position);
    else if (waypoint) best=sub(nav,g->position);
    Vec friend_offset=sub(g->barge,g->position);
    bool select_friend=friendly &&
                       sight_prefers(aim,friend_offset,best,.98f);
    int gate=combat || pier_cruise_lesson(g) ? -1 : gate_at_sight(g,aim,select_friend ? friend_offset : best);
    if (gate>=0) return (TargetCandidate){VECTOR_GATE,gate,cruise_gate_position((unsigned)gate)};
    if (!combat && !select_friend) {
        int traffic=-1;
        // A civilian contact needs a deliberate aim and gives the route marker priority.
        float alignment=(station || waypoint) ? fmaxf(.998f,dot(aim,unit(best))+.0004f) : .998f;
        for (unsigned id=0;id<traffic_count(g);id++) {
            Vec point=g->traffic[id].position;
            if (!traffic_nearby(g,id,TRAFFIC_CONTACT_RANGE) || !flight_target_visible(g,point)) continue;
            float sight=dot(aim,unit(sub(point,g->position)));
            if (sight>alignment) {
                alignment=sight;
                traffic=(int)id;
            }
        }
        if (traffic>=0) return (TargetCandidate){VECTOR_TRAFFIC,traffic,g->traffic[traffic].position};
    }
    if (select_friend) return (TargetCandidate){VECTOR_FRIENDLY,-1,g->barge};
    if (target>=0) return (TargetCandidate){VECTOR_HOSTILE,target,g->enemies[target].position};
    if (station) return (TargetCandidate){VECTOR_STATION,-1,dock_position};
    if (waypoint) return (TargetCandidate){VECTOR_WAYPOINT,-1,nav};
    return (TargetCandidate){0};
}

static void select_contact(Game *g) {
    TargetCandidate candidate=flight_target_candidate(g);
    VectorSelection selection=candidate.selection;
    int target=selection==VECTOR_HOSTILE ? candidate.id : -1;
    int gate=selection==VECTOR_GATE ? candidate.id : -1;
    if (selection==VECTOR_NONE) return;
    if (g->vector_selection==selection && g->target==target &&
        (selection!=VECTOR_GATE || g->selected_gate==(unsigned)gate) &&
        (selection!=VECTOR_TRAFFIC || g->selected_traffic==(unsigned)candidate.id)) return;
    if (g->cruising) g->vector_assist=false;
    else vector_cancel(g);
    if (selection==VECTOR_FRIENDLY) {
        Vec offset=sub(g->position,g->barge);
        g->vector_side=dot(offset,freighter_attitude(g).right)<0 ? -1 : 1;
    } else if (selection==VECTOR_HOSTILE) {
        const Enemy *enemy=&g->enemies[target];
        Vec offset=sub(g->position,enemy->position);
        g->vector_side=dot(offset,right_axis(enemy->yaw))<0 ? -1 : 1;
    }
    g->vector_selection=selection;
    g->target=target;
    if (selection==VECTOR_GATE) {
        g->selected_gate=(unsigned)gate;
        g->gate_on_final=false;
    }
    if (selection==VECTOR_TRAFFIC) g->selected_traffic=(unsigned)candidate.id;
    if (pier_cruise_lesson(g)) return;
    VectorContact contact;
    if (vector_contact(g,&contact)) {
        notice(g,selection==VECTOR_HOSTILE ? "Hostile locked." :
                  selection==VECTOR_STATION ? "Dock selected. Tap [SELECT] to dock automatically." :
                  selection==VECTOR_GATE ? "Gate selected. Tap [SELECT] to line up and enter." :
                  "Target selected. Tap [SELECT] for Auto Approach.");
    }
}

static void cancel_flight_target(Game *g) {
    if (g->route.active || g->vector_selection==VECTOR_NONE) return;
    if (g->cruising) g->vector_assist=false;
    else vector_cancel(g);
    g->vector_selection=VECTOR_NONE;
    g->target=-1;
    g->kite_lock=0;
    g->kite_lock_target=-1;
    g->gate_on_final=g->tug_gate_final=false;
    notice(g,"Target cleared.");
}

enum { GUIDE_PLAYER=-1, GUIDE_PLOVER=-2 };

static bool emit_bolt(Game *g,ItemId item,Vec origin,Vec heading,int guidance,bool hostile) {
    const Item *weapon=&items[item];
    float reach=item==KITE ? weapon->projectile_speed*KITE_FLIGHT_SECONDS : weapon->range;
    for (int i=0;i<BOLT_COUNT;i++) if (g->bolts[i].remaining<=0) {
        g->bolts[i]=(Bolt){.position=origin,.direction=heading,.remaining=reach,
                           .damage=weapon->power,.speed=weapon->projectile_speed,.range=reach,
                           .guidance=guidance,.hostile=hostile};
        return true;
    }
    return false;
}

static bool raider_fire(Game *g,Enemy *enemy,Vec target,Vec target_velocity) {
    const EnemyBehavior *fit=enemy->behavior;
    Attitude axes=bank_attitude(attitude_at(enemy->yaw,enemy->pitch),enemy->bank);
    if (fit->launcher!=EMPTY && enemy->rounds && enemy->missile_cooldown<=0 && enemy->passes>0) {
        const Item *launcher=&items[fit->launcher];
        Vec nose=add(enemy->position,scale(axes.forward,17));
        Vec offset=sub(target,nose);
        float range=length(offset);
        if (range>300 && range<launcher->range && dot(offset,axes.forward)>range*.985f &&
            emit_bolt(g,fit->launcher,nose,axes.forward,fit->target==ENEMY_PLAYER ? GUIDE_PLAYER : GUIDE_PLOVER,true)) {
            enemy->rounds--;
            enemy->missile_cooldown=launcher->cadence;
        }
    }

    const Item *gun=&items[fit->gun];
    if (enemy->shot>0 || enemy->weapon_charge<gun->charge) return false;
    bool fired=false;
    for (unsigned mount=0;mount<fit->guns && enemy->weapon_charge>=gun->charge;mount++) {
        Vec pivot=add(enemy->position,add(scale(axes.right,(mount==0 ? -31 : 31)*RAIDER_SCALE),
                                          scale(axes.forward,20*RAIDER_SCALE)));
        Vec intercept;
        float muzzle=muzzle_offset(fit->gun,RAIDER_SCALE);
        if (!lead_point(fit->gun,pivot,target,target_velocity,muzzle,&intercept)) continue;
        Vec heading=unit(sub(intercept,pivot));
        if (dot(heading,axes.forward)<.973f) continue;
        if (emit_bolt(g,fit->gun,add(pivot,scale(heading,muzzle)),heading,0,true)) {
            enemy->weapon_charge-=gun->charge;
            fired=true;
        }
    }
    if (fired) enemy->shot=gun->cadence;
    return fired;
}

static void fire_mount(Game *g,int mount,ItemId item,Vec aim) {
    const Item *weapon=&items[item];
    float size=ship_model_scale(g);
    WeaponPose pose=weapon_pose(g,mount,size,aim);
    Vec firing=pose.axes.forward;
    Vec origin=add(pose.pivot,scale(firing,muzzle_offset(item,size)));
    if (emit_bolt(g,item,origin,firing,0,false)) {
        g->weapon_charge-=weapon->charge;
        g->gun_cooldown[mount]=weapon->cadence;
        g->cooldown=weapon->cadence;
    }
}

static bool fire_mining_beam(Game *g,int mount,ItemId item,float dt);

static void fire(Game *g,float dt) {
    if (g->cruise_charge>0 || g->cruising) return;
    Vec aim=weapon_aim(g).point;
    for (int mount=0;mount<GUN_COUNT;mount++) {
        ItemId item=mounted_gun(g,mount);
        if (item==EMPTY || item==KITE || !(g->guns_enabled&(1u<<mount))) continue;
        if (mining_weapon_type(item)!=NO_MINING_LASER) {
            if (fire_mining_beam(g,mount,item,dt)) {
                plot_travel_route(g,MAP_MINING_STATION);
                g->map_cursor=MAP_MINING_STATION;
                notice(g,"All veins extracted. Report to Cinder Works.");
            }
        } else if (g->gun_cooldown[mount]<=0 && g->weapon_charge>=items[item].charge)
            fire_mount(g,mount,item,aim);
    }
}

static void step_kite(Game *g,bool trigger,float dt) {
    int mount=0;
    while (mount<GUN_COUNT && (mounted_gun(g,mount)!=KITE || !(g->guns_enabled&(1u<<mount))))
        mount++;
    int target=g->target;
    const char *block=NULL;
    Vec origin={0},heading={0};
    if (g->cruise_charge>0 || g->cruising) block="Exit cruise to fire missiles.";
    else if (mount==GUN_COUNT) block="Arm your Kite launcher.";
    else if (!g->rounds) block="Kite launcher has no rounds.";
    else if (g->weapon_panel || target<0 || !g->enemies[target].alive)
        block="Select a target to lock onto.";
    else {
        float size=ship_model_scale(g);
        WeaponPose pose=weapon_pose(g,mount,size,weapon_aim(g).point);
        heading=pose.axes.forward;
        origin=add(pose.pivot,scale(heading,muzzle_offset(KITE,size)));
        Vec offset=sub(g->enemies[target].position,origin);
        float distance=length(offset);
        if (distance>items[KITE].range) block="Close to 850 m for missile lock.";
        else if (dot(offset,heading)<distance*.985f) block="Aim at the target to lock.";
    }
    if (block) {
        g->kite_lock=0;
        if (trigger) notice(g,block);
        return;
    }
    if (target!=g->kite_lock_target) g->kite_lock=0;
    g->kite_lock_target=target;
    bool was_locked=g->kite_lock>=1;
    g->kite_lock=fminf(1,g->kite_lock+dt/.45f);
    if (!was_locked && g->kite_lock>=1) {
        Enemy *enemy=&g->enemies[target];
        if (enemy->behavior && enemy->behavior->reacts_to_missile_lock &&
            enemy->state!=ENEMY_HOLD && enemy->state!=ENEMY_FLEE &&
            enemy->state!=ENEMY_EVASIVE && enemy->evasive_delay==0 && enemy->evasive_cooldown==0)
            enemy->evasive_delay=evasive_reaction_seconds;
    }
    if (!trigger || g->gun_cooldown[mount]>0) return;
    if (g->kite_lock<1) {
        notice(g,"Keep aiming until the Kite locks.");
    } else if (emit_bolt(g,KITE,origin,heading,target+1,false)) {
        g->rounds--;
        g->gun_cooldown[mount]=items[KITE].cadence;
        if (!g->rounds) g->kite_lock=0;
    }
}

static void guide_bolt(const Game *g,Bolt *bolt,float dt) {
    int target=bolt->guidance;
    if (!target || bolt->remaining>=bolt->range-18) return;
    Vec point;
    if (target==GUIDE_PLAYER) point=g->position;
    else if (target==GUIDE_PLOVER && g->stage==DEFEND) point=g->barge;
    else if (target>0 && target<=ENEMY_COUNT && g->enemies[target-1].alive)
        point=g->enemies[target-1].position;
    else return;
    Vec sought=unit(sub(point,bolt->position));
    bolt->direction=unit(add(bolt->direction,scale(sub(sought,bolt->direction),fminf(1,3*dt))));
}

static float sphere_intersection(const Bolt *bolt,Vec center,float radius) {
    Vec offset=sub(center,bolt->position);
    float entry=dot(offset,bolt->direction);
    float miss=dot(offset,offset)-entry*entry;
    if (miss>radius*radius) return INFINITY;
    float reach=sqrtf(radius*radius-miss);
    return entry+reach<0 ? INFINITY : fmaxf(0,entry-reach);
}

static float hull_intersection(const Bolt *bolt,Vec center,Attitude axes,Vec size) {
    Vec offset=sub(bolt->position,center),ray=bolt->direction;
    Vec local=vec(dot(offset,axes.right)/size.x,dot(offset,axes.up)/size.y,dot(offset,axes.forward)/size.z);
    Vec step=vec(dot(ray,axes.right)/size.x,dot(ray,axes.up)/size.y,dot(ray,axes.forward)/size.z);
    float a=dot(step,step),b=dot(local,step),c=dot(local,local)-1;
    float discriminant=b*b-a*c;
    if (discriminant<0) return INFINITY;
    float root=sqrtf(discriminant);
    return -b+root<0 ? INFINITY : fmaxf(0,(-b-root)/a);
}

static void impact_bolt(Game *g,Bolt *bolt,float travel,bool hull_flash) {
    bolt->position=add(bolt->position,scale(bolt->direction,travel));
    bolt->remaining=0;
    if (!hull_flash) return;
    ImpactFlash *flash=&g->impact_flashes[0];
    for (unsigned i=1;i<IMPACT_FLASH_COUNT && flash->remaining>0;i++)
        if (g->impact_flashes[i].remaining<flash->remaining) flash=&g->impact_flashes[i];
    *flash=(ImpactFlash){.position=bolt->position,.remaining=.12f};
}

static void advance_hostile_bolt(Game *g,Bolt *bolt,float distance) {
    Vec player_hull=g->mining.ship==COURIER_SHIP ? vec(2.4f,.78f,2.25f) :
                    g->mining.ship==PROSPECTOR_SHIP ? vec(20,8,19) : vec(33,12,25);
    Vec player_center=g->mining.ship==COURIER_SHIP ? add(g->position,scale(g->attitude.up,.35f)) : g->position;
    float player=hull_intersection(bolt,player_center,g->attitude,player_hull);
    float plover=g->stage==DEFEND ?
        hull_intersection(bolt,g->barge,freighter_attitude(g),freighter_hull) : INFINITY;
    float first=fminf(player,plover);
    if (first>distance) {
        bolt->position=add(bolt->position,scale(bolt->direction,distance));
        bolt->remaining-=distance;
        return;
    }
    bool player_hit=player<=plover;
    impact_bolt(g,bolt,first,!player_hit || bolt->damage>g->shield);
    if (player_hit) damage_player(g,bolt->damage,sub(bolt->position,g->position));
    else g->escort_health=fmaxf(0,g->escort_health-bolt->damage);
}

static void hit_hostile(Game *g,int hit,float damage,Vec point,bool continuous) {
    Enemy *enemy=&g->enemies[hit];
    float rebuild=enemy->behavior ? items[enemy->behavior->shield].shield_rebuild : 0;
    if (enemy->shield>0 && damage>0 && (!continuous || enemy->shield_ripple.remaining<=0))
        start_shield_ripple(&enemy->shield_ripple,sub(point,enemy->position),
                            bank_attitude(attitude_at(enemy->yaw,enemy->pitch),enemy->bank));
    damage_ship(&enemy->hull,&enemy->shield,&enemy->shield_offline,rebuild,damage);
    enemy->hit_timer=SHIELD_HIT_DELAY;
    if (enemy->hull>0) return;
    clear_enemy(g,hit);
    notice(g,hit==0 ? "Training drone disabled." : g->stage==FREE_FLIGHT && hit==BOUNTY_TARGET ?
             "Bounty target disabled." : "Raider disabled.");
}

static bool fire_mining_beam(Game *g,int mount,ItemId item,float dt) {
    const Item *spec=&items[item];
    float charge=spec->charge*dt;
    MiningLaser laser=mining_weapon_type(item);
    float range=mining_field(g) ? mining_tools[laser].range : spec->range;
    MiningAim sight_hit=mining_sight(g,range);
    Vec aim=sight_hit.rock<MINING_ROCKS || g->aim_only ? sight_hit.point :
            add(g->position,scale(aim_direction(g),spec->range));
    float size=ship_model_scale(g);
    WeaponPose pose=weapon_pose(g,mount,size,aim);
    Vec ray=pose.axes.forward;
    Vec origin=add(pose.pivot,scale(ray,muzzle_offset(item,size)));
    MiningAim rock=mining_ray(g,origin,ray,range);
    float rock_distance=length(sub(rock.point,origin));
    Bolt probe={.position=origin,.direction=ray};
    float nearest=rock_distance;
    int hit=-1;
    for (int id=0;id<ENEMY_COUNT;id++) if (g->enemies[id].alive) {
        float distance=sphere_intersection(&probe,g->enemies[id].position,enemy_radius);
        if (distance<nearest) { nearest=distance; hit=id; }
    }
    bool extracting=hit<0 && rock.vein>=0;
    if (!extracting && g->weapon_charge<charge) return false;
    Vec end=rock.point;
    if (hit>=0) {
        end=add(origin,scale(ray,nearest));
        if (nearest<=spec->range) hit_hostile(g,hit,spec->power*dt,end,true);
    }
    if (!extracting) g->weapon_charge-=charge;
    g->mining_beams[mount]=(MiningBeam){
        .start=origin,.end=end,.active=true,.vein_contact=extracting
    };
    g->mining.beam=true;
    g->mining.beam_tip=end;
    return extracting && mining_damage_vein(g,rock,laser,dt);
}

static void advance_bolts(Game *g,float dt) {
    for (int i=0;i<BOLT_COUNT;i++) {
        Bolt *bolt=&g->bolts[i];
        if (bolt->remaining<=0) continue;
        guide_bolt(g,bolt,dt);
        float distance=fminf(bolt->remaining,bolt->speed*dt);
        if (bolt->hostile) {
            advance_hostile_bolt(g,bolt,distance);
            continue;
        }
        float nearest=distance;
        int hit=-1;
        for (int id=0;id<ENEMY_COUNT;id++) if (g->enemies[id].alive) {
            float intersection=sphere_intersection(bolt,g->enemies[id].position,enemy_radius);
            if (intersection>nearest) continue;
            nearest=intersection;
            hit=id;
        }
        if (hit<0) {
            bolt->position=add(bolt->position,scale(bolt->direction,distance));
            bolt->remaining-=distance;
            continue;
        }
        impact_bolt(g,bolt,nearest,bolt->damage>g->enemies[hit].shield);
        hit_hostile(g,hit,bolt->damage,bolt->position,false);
    }
}

static bool reached(const Game *g,Waypoint waypoint) {
    return length(sub(g->position,waypoint.position))<waypoint.radius &&
           (waypoint.speed_limit==0 || g->speed<waypoint.speed_limit);
}

bool waypoint_action_ready(const Game *g) {
    if (g->stage==RECOVER) return reached(g,chapter_waypoint(g));
    if (g->stage==FREE_FLIGHT) {
        Waypoint dock=dock_waypoint(g);
        if (flight_threats_remain(g) || !reached(g,dock)) return false;
        Vec guide;
        if (dock_approach_point(g,&guide)) return false;
        if (!g->route.plotted || g->handoff==SCENE_ARRIVAL ||
            system_site(g,g->route.destination).kind==SITE_DOCK) return true;
        return !g->route.active && sight_prefers(aim_direction(g),sub(dock.position,g->position),
                                                sub(travel_waypoint(g).position,g->position),.975f);
    }
    Vec guide;
    return g->stage==RETURN && g->route_leg>0 && reached(g,dock_waypoint(g)) &&
           !dock_approach_point(g,&guide);
}

bool pier_cruise_lesson(const Game *g) {
    return g->stage==BEACON && g->route_leg==1 && !g->pier_cruise_taught;
}

static void advance_vector_waypoint(Game *g) {
    if (g->vector_selection!=VECTOR_WAYPOINT) return;
    if (g->vector_assist) g->throttle=0;
    vector_cancel(g);
    g->vector_selection=VECTOR_NONE;
}

static void halt_flight(Game *g) {
    vector_cancel(g);
    g->cruising=false;
    g->cruise_charge=0;
    g->throttle=0;
    g->velocity=vec(0,0,0);
    g->speed=0;
}

bool flight_threats_remain(const Game *g) {
    for (int i=0;i<ENEMY_COUNT;i++)
        if (g->enemies[i].alive && !(g->stage==FREE_FLIGHT && g->enemies[i].state==ENEMY_FLEE)) return true;
    return false;
}

static void advance_clock(Game *g,float dt) {
    g->clock_fraction+=dt*WORLD_TIME_RATE;
    unsigned elapsed=(unsigned)g->clock_fraction;
    if (!elapsed) return;
    unsigned posting=g->world_seconds/BOARD_REFRESH_SECONDS;
    g->world_seconds+=elapsed;
    g->clock_fraction-=elapsed;
    if (posting!=g->world_seconds/BOARD_REFRESH_SECONDS) g->board_taken=0;
}

static void clear_flight_effects(Game *g) {
    memset(g->bolts,0,sizeof(g->bolts));
    memset(g->impact_flashes,0,sizeof(g->impact_flashes));
    g->shield_ripple=(ShieldRipple){0};
    for (unsigned i=0;i<ENEMY_COUNT;i++) g->enemies[i].shield_ripple=(ShieldRipple){0};
}

static void free_flight_dock(Game *g) {
    bool keep_route=g->route.plotted && g->route.destination!=g->dock_target;
    MapSite next_destination=g->route.destination;
    cancel_auto_travel(g);
    halt_flight(g);
    g->screen=BERTH;
    g->docked_at=g->dock_target;
    g->position=docked_position(g);
    g->mining.beam=false;
    g->vector_selection=VECTOR_NONE;
    g->target=-1;
    g->hull=cutter_spec.hull;
    g->shield=items[g->loadout[SHIELD]].power;
    g->shield_offline=0;
    g->weapon_charge=WEAPON_CAPACITY;
    g->bounty_started=false;
    g->weapon_panel=false;
    g->route=(TravelRoute){0};
    if (keep_route && plot_travel_route(g,next_destination)) g->map_cursor=next_destination;
    memset(g->enemies,0,sizeof(g->enemies));
    clear_flight_effects(g);
    radio_begin(&g->radio,RADIO_NONE);
    g->station_page=STATION_OPS;
    g->station_service=STATION_OPS;
    g->mining.row=0;
}

static void check_auto_travel_takeover(Game *g,Input in,float dt) {
    if (!g->route.active) return;
    TravelRoute *route=&g->route;
    route->brake_hold=in.brake || in.reverse ? route->brake_hold+dt : 0;
    bool firm_steering=!g->gate_transit.active && hypotf(in.x,in.y)>.75f;
    route->steer_hold=firm_steering ? route->steer_hold+dt : 0;
    bool steering_at_dock=g->handoff==SCENE_ARRIVAL &&
        (hypotf(in.x,in.y)>.28f || hypotf(in.strafe,in.strafe_up)>.28f);
    if (route->brake_hold>=.4f || route->steer_hold>=.45f || steering_at_dock) {
        cancel_auto_travel(g);
        route->interrupted=true;
        notice(g,"Auto Travel disengaged.");
    }
}

static bool route_passed(const Game *g,Vec prior,Waypoint waypoint) {
    Vec movement=sub(g->position,prior);
    float along=dot(movement,movement);
    float fraction=along>0 ? clamp(dot(sub(waypoint.position,prior),movement)/along,0,1) : 0;
    Vec closest=add(prior,scale(movement,fraction));
    return length(sub(closest,waypoint.position))<=waypoint.radius;
}

static void advance_travel_waypoints(Game *g,Vec prior) {
    TravelRoute *route=&g->route;
    if (!route->plotted || g->handoff!=SCENE_NONE) return;
    if (!route->active && route->destination==g->dock_target &&
        system_site(g,route->destination).kind==SITE_DOCK) {
        Vec guide;
        if (route_passed(g,prior,dock_waypoint(g)) && !dock_approach_point(g,&guide)) {
            route->leg=route->count;
            route->guide=route->guide_count;
            route->dock_leg=3;
            return;
        }
    }
    for (;;) {
        if (route->dock_leg>=4) {
            if (!route_passed(g,prior,travel_waypoint(g))) return;
            route->dock_leg=route->dock_leg==5 ? 0 : 5;
        } else if (travel_current_guide(g)) {
            if (!route_passed(g,prior,travel_waypoint(g))) return;
            route->guide++;
        } else if (route->leg<route->count) return;
        else if (route->destination==MAP_BREAKWATER) {
            if (!route->dock_leg) route->dock_leg=breakwater_arrival_leg(prior);
            if (route->dock_leg>=3 || !route_passed(g,prior,travel_waypoint(g))) return;
            route->dock_leg++;
        } else return;
    }
}

static void prepare_auto_travel(Game *g,Input *in) {
    if (!g->route.active) return;
    TravelRoute *route=&g->route;
    in->x=in->y=in->strafe=in->strafe_up=0;
    in->brake=in->reverse=in->faster=in->aim_mode=in->assist=in->cruise=false;
    in->accept=in->up=in->down=in->hold_up=in->hold_down=in->fire=in->missile=false;

    bool has_gate=route->leg<route->count;
    bool has_guide=travel_current_guide(g)!=NULL;

    if (has_gate && !has_guide && route->dock_leg<4) {
        unsigned gate=route->gates[route->leg];
        if (g->vector_selection!=VECTOR_GATE || g->selected_gate!=gate) {
            g->selected_gate=gate;
            g->gate_on_final=false;
        }
        g->vector_selection=VECTOR_GATE;
    } else {
        bool home_dock=route->destination==MAP_BREAKWATER && route->dock_leg==3;
        bool industrial_dock=route->destination==MAP_MINING_STATION || route->destination==MAP_KILN;
        g->vector_selection=!has_gate && !has_guide && (home_dock || industrial_dock) ? VECTOR_STATION : VECTOR_ROUTE;
        if (g->vector_selection==VECTOR_STATION) g->dock_target=route->destination;
    }
    g->vector_assist=true;
    VectorContact contact;
    if (vector_contact(g,&contact)) {
        Vec offset=sub(contact.point,g->position);
        if (length(offset)>3500 && dot(unit(offset),g->attitude.forward)>.94f &&
            !g->cruising && !g->cruise_charge)
            g->cruise_charge=CRUISE_SPOOL_SECONDS;
    }
}

static void step_handoff(Game *g,float dt);

static void cancel_docking(Game *g) {
    g->handoff=SCENE_NONE;
    g->handoff_time=0;
    if (g->route.active) {
        cancel_auto_travel(g);
        g->route.interrupted=true;
    }
    vector_cancel(g);
    g->vector_selection=VECTOR_NONE;
    notice(g,auto_travel_resume_available(g) ? "Hold [SELECT] to resume Auto Travel" :
                                            "Docking cancelled. Request docking again when ready.");
}

static void finish_plotted_route(Game *g) {
    if (g->route.active) {
        cancel_auto_travel(g);
        g->throttle=0;
    } else advance_vector_waypoint(g);
    g->route.plotted=false;
    g->route.interrupted=false;
}

static void free_flight_objectives(Game *g,bool interact,Vec prior) {
    bool assisted_dock=g->vector_selection==VECTOR_STATION && g->vector_assist &&
                       (!g->route.active || (g->route.destination==g->dock_target &&
                        g->route.leg==g->route.count));
    if (interact || (assisted_dock && waypoint_action_ready(g) && g->speed<34)) {
        queue_docking(g,SCENE_ARRIVAL);
        return;
    }
    if (g->contract_status==CONTRACT_ACTIVE) {
        Vec search=system_site(g,MAP_BOUNTY).position;
        if (!g->bounty_started && route_passed(g,prior,(Waypoint){search,NULL,850,0})) {
            finish_plotted_route(g);
            g->cruising=false;
            g->cruise_charge=0;
            g->bounty_started=true;
            stage_bounty(g,search);
            notice(g,"Bounty target and escorts ahead.");
        } else if (g->bounty_started && !g->enemies[BOUNTY_TARGET].alive && g->enemies[BOUNTY_TARGET].hull<=0) {
            g->contract_status=CONTRACT_REPORT;
            cancel_auto_travel(g);
            plot_travel_route(g,MAP_BREAKWATER);
            g->map_cursor=MAP_BREAKWATER;
            notice(g,flight_threats_remain(g) ? "Bounty confirmed. Ruffians are still attacking." :
                                               "Bounty confirmed. Report to Breakwater.");
        }
    }
    if (!g->route.plotted || g->route.destination==MAP_BOUNTY) return;
    SystemSite destination=system_site(g,g->route.destination);
    if (destination.kind==SITE_DOCK ||
        !route_passed(g,prior,(Waypoint){destination.position,NULL,ROUTE_ARRIVAL_RADIUS,0})) return;
    finish_plotted_route(g);
    notice(g,"Destination reached.");
}

static void next_objective(Game *g, Input in) {
    switch (g->stage) {
        case BEACON:
            if (!reached(g,chapter_waypoint(g))) break;
            advance_vector_waypoint(g);
            if (g->route_leg<OUTBOUND_FINAL) {
                static const char *cues[]={
                    "Pier clear. Let's try cruise on the next leg.",
                    "Range relay logged. Steer for the next relay.",
                    "Training range ahead. Drop cruise and brake."
                };
                static const RadioId calls[]={RADIO_PIER,RADIO_RANGE,RADIO_EDGE};
                radio_begin(&g->radio,calls[g->route_leg]);
                dispatch(g,SPEAKER_TAMSIN,cues[g->route_leg++]);
                if (pier_cruise_lesson(g)) {
                    halt_flight(g);
                    g->weapon_panel=false;
                }
            } else {
                g->stage = TRACK;
                radio_begin(&g->radio,RADIO_NONE);
                spawn(g,0,add(g->position,scale(g->attitude.forward,290)),PI,42);
                dispatch(g,SPEAKER_TAMSIN,"Put the sight on the drone. [R] fires.");
            }
            break;
        case TRACK:
            if (!g->enemies[0].alive) {
                g->stage=RANGE_PASSED;
                g->barge=add(plover_approach.position,vec(310,0,450));
                g->barge_course=vec(0,0,1);
                stage_raider(g,1,g->barge,plover_raider.hold_offset,&plover_raider);
                stage_raider(g,2,g->barge,vale_raider.hold_offset,&vale_raider);
                g->notice_time=0;
                notice(g,"Range check passed.");
                radio_begin(&g->radio,RADIO_DISTRESS);
            }
            break;
        case RANGE_PASSED:
            if (!g->plover_scene_seen) {
                Vec to_plover=sub(g->barge,g->position);
                Vec after_handoff=sub(to_plover,scale(g->velocity,handoff_seconds));
                // Allow for acceleration during cruise. The cut still waits until the ship is in range.
                float lead_margin=g->cruising ? 350 : 0;
                if (length(to_plover)<=plover_scene_range ||
                    length(after_handoff)<=plover_scene_range+lead_margin)
                    queue_handoff(g,SCENE_AMBUSH);
            } else if (reached(g,plover_approach)) {
                advance_vector_waypoint(g);
                g->stage=DEFEND;
            }
            break;
        case DEFEND:
            if (!flight_threats_remain(g)) {
                queue_handoff(g,SCENE_RECORDER);
            }
            break;
        case RECOVER:
            if (in.accept) {
                advance_vector_waypoint(g);
                g->stage = RETURN;
                g->route_leg = 0;
                g->salvage = 1;
                radio_begin(&g->radio,RADIO_RECOVERY);
                g->notice_time=0;
            }
            break;
        case RETURN:
            if (in.accept || (g->vector_selection==VECTOR_STATION && g->vector_assist &&
                              waypoint_action_ready(g))) {
                vector_cancel(g);
                g->vector_selection=VECTOR_NONE;
                g->route_leg=CHAPTER_DOCK_LEG;
                g->cruising=false;
                g->cruise_charge=0;
                g->throttle=0;
                queue_docking(g,SCENE_DOCK);
            } else if (g->route_leg<CHAPTER_DOCK_LEG) {
                if (reached(g,chapter_waypoint(g))) {
                    advance_vector_waypoint(g);
                    g->route_leg++;
                    if (g->route_leg==1) radio_queue(&g->radio,RADIO_RETURN);
                    else dispatch(g,SPEAKER_TAMSIN,"You're cleared in.");
                }
            }
            break;
        default: break;
    }
}

static void resolve_collision(Game *g,Vec center,Attitude axes,Vec half_size) {
    Vec delta=sub(g->position,center);
    float x=dot(delta,axes.right),y=dot(delta,axes.up),z=dot(delta,axes.forward);
    float dx=half_size.x-fabsf(x),dy=half_size.y-fabsf(y),dz=half_size.z-fabsf(z);
    if (dx<=0 || dy<=0 || dz<=0) return;
    Vec push;
    if (dx<=dy && dx<=dz) push=scale(axes.right,copysignf(dx+.5f,x));
    else if (dy<=dz) push=scale(axes.up,copysignf(dy+.5f,y));
    else push=scale(axes.forward,copysignf(dz+.5f,z));
    g->position=add(g->position,push);
    if (g->speed>34) {
        damage_player(g,fminf(32,g->speed*.19f),scale(push,-1));
        notice(g,"Contact with structure.");
    }
    g->speed=0;
    g->velocity=vec(0,0,0);
    g->cruising=false;
    g->cruise_charge=0;
}

static void resolve_dock_bay(Game *g,Vec mouth,Attitude aligned) {
    // Match the deck, roof, recessed bulkhead and wall bodies in capital_dock.
    for (int side=-1;side<=1;side+=2) {
        resolve_collision(g,add(mouth,vec(side*72,0,-61.5f)),aligned,vec(11,27,62));
        resolve_collision(g,add(mouth,vec(side*92,-4.2f,-69.6f)),aligned,vec(13.5f,21,47));
    }
    resolve_collision(g,add(mouth,vec(0,31.65f,-61.5f)),aligned,vec(83,6,62));
    resolve_collision(g,add(mouth,vec(0,-27.75f,-61.5f)),aligned,vec(83,6.6f,62));
    resolve_collision(g,add(mouth,vec(0,2.25f,-123)),aligned,vec(83,24.6f,3.6f));
}

static void resolve_station_collision(Game *g,Vec station) {
    if (length(sub(station,g->position))>6500) return;
    Attitude aligned={{0,0,1},{1,0,0},{0,1,0}};
    Vec core=breakwater_core(station);
    resolve_collision(g,core,aligned,vec(474,263,542));
    resolve_collision(g,add(core,vec(0,-64,-20)),aligned,vec(1882,94,172));
    resolve_collision(g,add(core,vec(-610,-120,1110)),aligned,vec(60,30,648));
    for (int side=-1;side<=1;side+=2) {
        resolve_collision(g,add(core,vec(side*1242,12,-55)),aligned,vec(695,245,350));
        resolve_collision(g,add(core,vec(side*1242,318,-125)),aligned,vec(643,77,264));
    }
    resolve_dock_bay(g,station,aligned);
}

static void resolve_structure_collisions(Game *g) {
    resolve_station_collision(g,g->station);
    resolve_station_collision(g,cargo_dock_position);
    Vec cinder=system_sites[MAP_MINING_STATION].position;
    if (length(sub(g->position,cinder))<6500) {
        Attitude aligned=attitude_at(0,0);
        resolve_dock_bay(g,cinder,aligned);
        resolve_collision(g,add(cinder,vec(0,0,-860)),aligned,vec(430,215,730));
    }
    if (g->stage==FREE_FLIGHT) {
        Attitude aligned=attitude_at(0,0);
        Vec kiln=system_sites[MAP_KILN].position;
        resolve_collision(g,add(kiln,vec(0,65,-331)),aligned,vec(210,99.5f,27.5f));
        resolve_collision(g,add(kiln,vec(0,-52,-180)),aligned,vec(210,18,180));
        resolve_collision(g,add(kiln,vec(0,134,-144)),aligned,vec(209,19,145));
        for (int side=-1;side<=1;side+=2)
            resolve_collision(g,add(kiln,vec(side*167,45,-144)),aligned,vec(43.5f,69,148.5f));
        resolve_collision(g,system_sites[MAP_BELLWETHER].position,aligned,vec(546,206,125));
    }
    if (mission_objects(g)&MISSION_PLOVER) {
        Attitude hull=freighter_attitude(g);
        resolve_collision(g,plover_collision_center(g,hull),hull,plover_collision_half_size);
    }
}

typedef struct { Vec normal; float limit; } CollisionPlane;

// Clip the centre's path against the solid, expanded by the ship's clearance radius.
static float swept_contact(Vec from,Vec to,const CollisionPlane *planes,unsigned count,float radius) {
    float enter=0,exit=1;
    for (unsigned i=0;i<count;i++) {
        CollisionPlane plane=planes[i];
        float start=dot(plane.normal,from)-plane.limit-radius;
        float end=dot(plane.normal,to)-plane.limit-radius;
        if (start>0 && end>0) return 1;
        if (start>0) enter=fmaxf(enter,start/(start-end));
        if (end>0) exit=fminf(exit,start/(start-end));
        if (enter>exit) return 1;
    }
    return enter;
}

static float swept_box_contact(Vec from,Vec to,Vec center,Vec half,float radius) {
    from=sub(from,center);
    to=sub(to,center);
    if (!crosses_hull(from,to,add(half,vec(radius,radius,radius)))) return 1;
    CollisionPlane box[]={
        {{1,0,0},half.x}, {{-1,0,0},half.x}, {{0,1,0},half.y},
        {{0,-1,0},half.y}, {{0,0,1},half.z}, {{0,0,-1},half.z}
    };
    return swept_contact(from,to,box,6,radius);
}

static float jump_gate_contact(Vec from,Vec to,float radius) {
    // SolidCraft's octagon has flats on the horizontal, vertical and diagonal axes.
    // Each side is a trapezoid, with the central aperture excluded from every prism.
    const float cos_half=.923879533f, sin_half=.382683432f;
    static const Vec normals[]={
        {1,0,0},{.707106781f,.707106781f,0},{0,1,0},{-.707106781f,.707106781f,0},
        {-1,0,0},{-.707106781f,-.707106781f,0},{0,-1,0},{.707106781f,-.707106781f,0}
    };
    static const struct { float inner,outer,near,far; } bands[]={
        {1180,1656,-196,196}, {1240,1812,188,296}, {1240,1812,-296,-188},
        {1192,1324,292,336}, {1192,1324,-336,-292}
    };
    static const struct { Vec center,half; } fittings[]={
        {{1820,0,0},{352,712,368}}, {{2132,0,0},{168,552,464}},
        {{1772,-416,376},{224,74,30}}, {{1772,0,376},{224,74,30}},
        {{1772,416,376},{224,74,30}}, {{1772,-416,-376},{224,74,30}},
        {{1772,0,-376},{224,74,30}}, {{1772,416,-376},{224,74,30}},
    };
    from=sub(from,jump_gate_position);
    to=sub(to,jump_gate_position);
    if (!crosses_hull(from,to,add(jump_gate_half_size,vec(radius,radius,radius)))) return 1;

    float fraction=1;
    for (unsigned i=0;i<sizeof(bands)/sizeof(*bands);i++) {
        for (unsigned face=0;face<sizeof(normals)/sizeof(*normals);face++) {
            Vec outward=normals[face],along=vec(-outward.y,outward.x,0);
            Vec edge=scale(outward,-sin_half);
            CollisionPlane prism[]={
                {outward,bands[i].outer*cos_half}, {scale(outward,-1),-bands[i].inner*cos_half},
                {add(edge,scale(along,cos_half)),0}, {sub(edge,scale(along,cos_half)),0},
                {{0,0,1},bands[i].far}, {{0,0,-1},-bands[i].near},
            };
            fraction=fminf(fraction,swept_contact(from,to,prism,6,radius));
        }
    }
    for (int side=-1;side<=1;side+=2) {
        for (unsigned i=0;i<sizeof(fittings)/sizeof(*fittings);i++) {
            Vec center=fittings[i].center;
            center.x*=side;
            fraction=fminf(fraction,swept_box_contact(from,to,center,fittings[i].half,radius));
        }
        fraction=fminf(fraction,swept_box_contact(from,to,vec(0,side*1588,0),vec(450,248,276),radius));
        fraction=fminf(fraction,swept_box_contact(from,to,vec(0,side*1700,292),vec(328,46,24),radius));
    }
    return fraction;
}

static void stop_tow_at_gate(Game *g,Vec prior_tug,Vec prior_barge,bool towing) {
    Vec tug_travel=sub(g->position,prior_tug),barge_travel=sub(g->barge,prior_barge);
    float hit=jump_gate_contact(prior_tug,g->position,g->stage==TUG ? 23 : 33);
    if (towing) {
        float barge_hit=jump_gate_contact(prior_barge,g->barge,54);
        // The barge can still be drifting toward the frame when the tug starts backing away.
        if (hit>=1 && barge_hit<1 && dot(tug_travel,barge_travel)<=0) {
            float safe=fmaxf(0,barge_hit-.5f/fmaxf(length(barge_travel),.5f));
            g->barge=add(prior_barge,scale(barge_travel,safe));
            return;
        }
        hit=fminf(hit,barge_hit);
    }
    if (hit>=1) return;
    // Leave room to turn or reverse without re-entering the touching volume on the next step.
    float travel=fmaxf(length(tug_travel),length(barge_travel));
    float safe=fmaxf(0,hit-.5f/fmaxf(travel,.5f));
    g->position=add(prior_tug,scale(tug_travel,safe));
    if (towing) g->barge=add(prior_barge,scale(barge_travel,safe));
    g->velocity=vec(0,0,0);
    g->speed=0;
    g->throttle=0;
    if (g->route.active) {
        cancel_auto_travel(g);
        g->route.interrupted=true;
    }
    vector_cancel(g);
    g->cruising=false;
    g->cruise_charge=0;
    notice(g,"Hit the Jump Gate frame. Reverse to clear it.");
}

static void begin_gate_transit(Game *g,unsigned gate) {
    g->gate_transit=(CruiseTransit){.active=true,.entrance=gate,.entry_speed=fminf(g->speed,TUG_LANE_SPEED)};
    vector_cancel(g);
    g->vector_selection=VECTOR_NONE;
    g->target=-1;
    g->weapon_panel=false;
    g->cruising=false;
    g->cruise_charge=0;
    g->aim_x=g->aim_y=0;
    clear_flight_effects(g);
    if (g->stage==TUG) {
        g->tug_lesson=TUG_IN_LANE;
        radio_begin(&g->radio,RADIO_TOW_CRUISE);
    }
}

static void step_gate_transit(Game *g,float dt) {
    CruiseTransit *transit=&g->gate_transit;
    Vec start=cruise_gate_position(transit->entrance),exit=cruise_gate_exit_position(transit->entrance);
    Vec axis=cruise_gate_direction(transit->entrance);
    transit->elapsed+=dt;
    float p=clamp(transit->elapsed/CRUISE_GATE_ACCEL_SECONDS,0,1);
    float ease=p*p*(3-2*p);
    float speed=transit->entry_speed+(TUG_LANE_SPEED-transit->entry_speed)*ease;
    float travel=.5f*(speed+g->speed)*dt;
    const float exit_speed=49.2f;
    const float exit_distance=.5f*(TUG_LANE_SPEED+49.2f)*CRUISE_GATE_ACCEL_SECONDS;
    float remaining=dot(sub(exit,g->position),axis);
    if (transit->braking || remaining-travel<=exit_distance) {
        float approach_dt=transit->braking ? 0 : fmaxf(0,(remaining-exit_distance)/TUG_LANE_SPEED);
        transit->braking=true;
        transit->exit_elapsed=fminf(CRUISE_GATE_ACCEL_SECONDS,transit->exit_elapsed+dt-approach_dt);
        float t=transit->exit_elapsed/CRUISE_GATE_ACCEL_SECONDS;
        speed=TUG_LANE_SPEED+(exit_speed-TUG_LANE_SPEED)*t*t*(3-2*t);
        // Integrate the easing curve so the ship reaches exit speed past the ring.
        float braking_travel=CRUISE_GATE_ACCEL_SECONDS*
            (TUG_LANE_SPEED*t+(exit_speed-TUG_LANE_SPEED)*t*t*t*(1-.5f*t));
        travel=fmaxf(0,remaining-exit_distance+braking_travel);
        // The last centimetres can round to the exit position before the clock reaches exactly three seconds.
        if (remaining-travel<=.05f && speed<=exit_speed+.1f)
            transit->exit_elapsed=CRUISE_GATE_ACCEL_SECONDS;
    }
    float settle=fminf(1,dt*2);
    Vec offset=sub(g->position,start);
    Vec off_axis=sub(offset,scale(axis,dot(offset,axis)));
    radio_step(&g->radio,dt);
    if (transit->braking && transit->exit_elapsed>=CRUISE_GATE_ACCEL_SECONDS) {
        g->position=add(g->position,sub(scale(axis,fmaxf(0,remaining)),scale(off_axis,settle)));
        transit->active=false;
        if (g->route.plotted && g->route.leg<g->route.count &&
            transit->entrance==g->route.gates[g->route.leg]) {
            g->route.leg++;
            g->route.dock_leg=0;
            while (g->route.guide<g->route.guide_count &&
                   g->route.guides[g->route.guide].leg<g->route.leg) g->route.guide++;
        }
        else if (!g->route.active && g->route.plotted) {
            bool interrupted=g->route.interrupted;
            if (plot_travel_route(g,g->route.destination)) g->route.interrupted=interrupted;
        }
        g->speed=exit_speed;
        g->velocity=scale(axis,g->speed);
        g->throttle=g->stage==TUG ? .8f : .4f;
        if (g->stage==TUG) {
            if (chapter_freight_tow(g) && g->tow_gate_leg+1<sizeof(freight_gates)/sizeof(*freight_gates)) {
                g->tow_gate_leg++;
                g->tug_gate_final=false;
                g->tug_lesson=TUG_GATE_ENTRY;
                radio_begin(&g->radio,RADIO_PLATES_SECOND_GATE);
            } else {
                g->tug_lesson=TUG_DOCK_APPROACH;
                radio_begin(&g->radio,chapter_freight_tow(g) ? RADIO_PLATES_ARRIVAL : RADIO_TOW_ARRIVAL);
            }
        } else if (g->stage==BEACON && transit->entrance==2*JUMP_LANE && !g->courier_sighted) {
            g->courier_sighted=true;
            g->courier_time=0;
            radio_queue(&g->radio,RADIO_JUMP_APPROACH);
        }
    } else {
        g->position=add(g->position,sub(scale(axis,travel),scale(off_axis,settle)));
        g->speed=speed;
        g->velocity=scale(axis,speed);
    }
    Vec forward=unit(add(g->attitude.forward,scale(sub(axis,g->attitude.forward),settle)));
    Vec right=unit(cross(g->attitude.up,forward));
    g->attitude=(Attitude){forward,right,cross(forward,right)};
    g->chase_forward=unit(add(g->chase_forward,scale(sub(forward,g->chase_forward),settle)));
    g->bank*=1-settle;
    if (g->stage==TUG) {
        Vec towed=g->tow_attitude.forward;
        orient_lighter(g,unit(add(towed,scale(sub(forward,towed),settle))),settle);
        g->barge=sub(g->position,scale(g->tow_attitude.forward,tow_hitch_distance(g)));
    }
}

static bool enters_cruise_gate(const Game *g,unsigned gate) {
    Vec axis=cruise_gate_direction(gate),offset=sub(g->position,cruise_gate_position(gate));
    float depth=dot(offset,axis);
    return fabsf(depth)<100 && length(sub(offset,scale(axis,depth)))<CRUISE_GATE_CAPTURE_RADIUS &&
           dot(g->velocity,axis)>8 && dot(g->attitude.forward,axis)>.88f;
}

int weapon_menu_focus(int focus,int count,Input in) {
    if (count<=0) return 0;
    int pages=(count+WEAPON_MOUNTS_PER_PAGE-1)/WEAPON_MOUNTS_PER_PAGE;
    int page=(focus/WEAPON_MOUNTS_PER_PAGE+pages+(int)in.aim_mode-(int)in.left)%pages;
    int first=page*WEAPON_MOUNTS_PER_PAGE;
    int size=count-first<WEAPON_MOUNTS_PER_PAGE ? count-first : WEAPON_MOUNTS_PER_PAGE;
    int row=focus%WEAPON_MOUNTS_PER_PAGE;
    if (row>=size) row=size-1;
    return first+(row+size+(int)in.down-(int)in.up)%size;
}

static void weapon_menu_input(Game *g,Input *in) {
    bool menu=g->weapon_panel || in->weapon_menu;
    bool trigger=in->fire_held || in->fire || in->missile;
    if (menu) {
        if (in->weapon_menu) g->weapon_panel=!g->weapon_panel;
        if (in->back) g->weapon_panel=false;
        if (g->weapon_panel) {
            g->gun_focus=weapon_menu_focus(g->gun_focus,GUN_COUNT,*in);
            if (in->accept && mounted_gun(g,g->gun_focus)!=EMPTY)
                g->guns_enabled^=1u<<g->gun_focus;
        }
        g->weapon_release_pending=trigger;
        in->up=in->down=in->hold_up=in->hold_down=in->left=in->aim_mode=false;
        in->accept=in->back=in->fire=in->missile=false;
    } else if (g->weapon_release_pending) {
        g->weapon_release_pending=trigger;
        in->fire=in->missile=false;
    }
}

static bool control_flight(Game *g, Input in, float dt) {
    if (in.back) {
        cancel_flight_target(g);
        in.accept=false;
    }
    const Item *shield=&items[g->loadout[SHIELD]];
    if (in.battery) {
        if (g->batteries && g->shield<shield->power) {
            g->batteries--;
            g->shield=fminf(shield->power,g->shield+BATTERY_CHARGE);
            g->shield_offline=0;
            notice(g,"Shield battery used.");
        } else notice(g,g->batteries ? "Shield charge full." : "No shield batteries.");
    }
    if (in.alternate) {
        if (g->cells && g->hull < cutter_spec.hull) {
            g->cells--;
            g->hull = fminf(cutter_spec.hull,g->hull+REPAIR_CELL_HULL);
            notice(g,"Repair cell used.");
        } else notice(g,g->cells ? "Hull already at full strength." : "No repair cells.");
    }
    if (in.assist) {
        VectorContact contact;
        if (!vector_contact(g,&contact)) notice(g,"Select a target with [CROSS].");
    }
    if (g->vector_selection==VECTOR_GATE) {
        unsigned gate=g->selected_gate;
        Vec axis=cruise_gate_direction(gate),offset=sub(g->position,cruise_gate_position(gate));
        float depth=dot(offset,axis);
        if (!g->vector_assist) g->gate_on_final=false;
        if (-depth>140 && -depth>2.4f*length(sub(offset,scale(axis,depth)))+60) g->gate_on_final=true;
    }
    Vec prior=g->position;
    flight_maneuver(g,in,dt);
    if (mining_field(g) && mining_collision(g)) {
        g->position=prior;
        halt_flight(g);
        if (g->route.active) g->route.interrupted=true;
        cancel_auto_travel(g);
        notice(g,"Hit the asteroid. Steer clear.");
    }
    stop_tow_at_gate(g,prior,g->barge,false);
    resolve_structure_collisions(g);
    if (g->handoff==SCENE_NONE && g->stage!=TRACK && g->stage!=DEFEND &&
        (g->stage!=FREE_FLIGHT || !flight_threats_remain(g)))
        for (unsigned gate=0;gate<GATE_COUNT;gate++)
            if ((gate<2*BELLWETHER_LANE || g->stage==FREE_FLIGHT) &&
                (!g->route.active || (g->route.leg<g->route.count && gate==g->route.gates[g->route.leg])) &&
                enters_cruise_gate(g,gate)) { begin_gate_transit(g,gate); return false; }
    bool interact=in.accept && waypoint_action_ready(g);
    if (in.accept && !interact) select_contact(g);
    recharge_shield(&g->shield,&g->shield_offline,g->hit_timer,shield->power,shield->shield_recovery,dt);
    g->weapon_charge=fminf(WEAPON_CAPACITY,g->weapon_charge+WEAPON_RECHARGE*dt);
    for (int mount=0;mount<GUN_COUNT;mount++) g->gun_cooldown[mount]-=dt;
    mining_step(g,dt);
    if (in.fire) fire(g,dt);
    step_kite(g,in.missile,dt);
    return interact;
}

static void tug_step(Game *g,Input in,float dt) {
    Waypoint tow=chapter_waypoint(g);
    if (g->tow_contract && g->tug_lesson<=TUG_LATCH) radio_step(&g->radio,dt);
    if (g->tug_lesson==TUG_STEER) {
        flight_maneuver(g,(Input){.x=in.x,.y=in.y,.brake=true},dt);
        if (hypotf(in.x,in.y)>.12f && dot(g->attitude.forward,unit(sub(tow.position,g->position)))>.996f)
            g->tug_lesson=TUG_THROTTLE;
        return;
    }
    if (g->tug_lesson==TUG_THROTTLE) {
        if (!in.up) return;
        g->tug_lesson=TUG_BRAKE;
    }
    if (g->tug_lesson==TUG_BRAKE) {
        if (length(sub(tow.position,g->position))<tow.radius && !in.brake) return;
        g->barge.x-=lighter_drift(g)*dt;
        Vec prior=g->position;
        flight_maneuver(g,(Input){.x=in.x,.y=in.y,.strafe=in.strafe,.strafe_up=in.strafe_up,.up=in.up,.down=in.down,
                          .hold_up=in.hold_up,.hold_down=in.hold_down,.brake=in.brake,
                          .reverse=in.reverse},dt);
        stop_tow_at_gate(g,prior,g->barge,false);
        tow=chapter_waypoint(g);
        if (in.brake && length(sub(tow.position,g->position))<tow.radius &&
            tug_relative_speed(g)<tow.speed_limit) {
            g->tug_lesson=TUG_LATCH;
            g->velocity=vec(0,0,0);
            g->speed=0;
        }
        return;
    }
    if (g->tug_lesson==TUG_LATCH) {
        if (in.accept) {
            g->tug_lesson=TUG_SECURED;
            g->throttle=0;
            g->notice_time=2.0f;
        }
        return;
    }
    if (g->tug_lesson==TUG_SECURED && g->notice_time>0) {
        Vec drift=vec(-lighter_drift(g)*dt,0,0);
        g->barge=add(g->barge,drift);
        g->position=add(g->position,drift);
        return;
    }
    if (g->tug_lesson==TUG_SECURED) {
        orient_lighter(g,unit(sub(g->position,g->barge)),1);
        g->tug_lesson=TUG_DEPART;
        radio_begin(&g->radio,chapter_freight_tow(g) ? RADIO_PLATES_LATCH :
                    g->tow_contract ? RADIO_FREIGHT_LATCH : RADIO_TOW_DEPART);
        return;
    }

    radio_step(&g->radio,dt);
    TugLesson leg=g->tug_lesson;
    bool freight=chapter_freight_tow(g);
    bool gate_cruise=freight && leg==TUG_GATE_ENTRY;
    if (leg==TUG_GATE_ENTRY) {
        if (in.back) cancel_flight_target(g);
        else if (in.accept) select_contact(g);
        if (!g->vector_assist) g->tug_gate_final=false;
        unsigned gate=tug_gate(g);
        Vec offset=sub(g->position,cruise_gate_position(gate)),axis=cruise_gate_direction(gate);
        float approach=-dot(offset,axis);
        float lateral=length(add(offset,scale(axis,approach)));
        if (freight) {
            if (approach< -130) g->tug_gate_final=false;
            if (approach>360 && approach<1300 && lateral<135 && g->speed<100)
                g->tug_gate_final=true;
        } else if (approach>140 && approach>2.4f*lateral+60) {
            g->tug_gate_final=true;
        }
    }
    Vec prior_tug=g->position,prior_barge=g->barge;
    flight_maneuver(g,(Input){.x=in.x,.y=in.y,.strafe=in.strafe,.strafe_up=in.strafe_up,.up=in.up,.down=in.down,
                      .hold_up=in.hold_up,.hold_down=in.hold_down,.brake=in.brake,
                      .reverse=in.reverse,.assist=in.assist || (in.cruise && !gate_cruise),
                      .cruise=in.cruise && gate_cruise},dt);
    if (leg<=TUG_DOCK_APPROACH) {
        Vec towed=g->tow_attitude.forward;
        Vec next=add(towed,scale(sub(g->attitude.forward,towed),fminf(1,dt*.7f)));
        orient_lighter(g,unit(next),fminf(1,dt*3));
        Vec hitch=sub(g->position,scale(g->tow_attitude.forward,tow_hitch_distance(g)));
        g->barge=add(g->barge,scale(sub(hitch,g->barge),fminf(1,dt*3)));
    }
    stop_tow_at_gate(g,prior_tug,prior_barge,leg<=TUG_DOCK_APPROACH);

    Vec to_waypoint=sub(tow.position,g->position);
    bool inside=tow.label && length(to_waypoint)<tow.radius;
    bool near_destination=!g->tow_contract && leg<=TUG_GATE_ENTRY &&
        length(sub(tug_route[TUG_DOCK_APPROACH].position,g->position))<1200;
    if (near_destination) {
        g->tug_lesson=TUG_DOCK_APPROACH;
        g->vector_selection=VECTOR_NONE;
        vector_cancel(g);
        radio_begin(&g->radio,RADIO_NONE);
    } else if (leg==TUG_DEPART && inside) {
        g->tug_lesson=freight ? TUG_GATE_ENTRY : g->tow_contract ? TUG_DOCK_APPROACH : TUG_SERVICE_LANE;
        if (!freight) radio_queue(&g->radio,g->tow_contract ? RADIO_FREIGHT_APPROACH : RADIO_TOW_SERVICE);
    } else if (leg==TUG_SERVICE_LANE && inside) {
        g->tug_lesson=TUG_GATE_ENTRY;
        radio_queue(&g->radio,RADIO_TOW_ENTRY);
    } else if (leg==TUG_GATE_ENTRY && enters_cruise_gate(g,tug_gate(g)) && tug_gate_aligned(g)) {
        begin_gate_transit(g,tug_gate(g));
    } else if (leg==TUG_DOCK_APPROACH && inside && g->speed<=tow.speed_limit && in.accept) {
        g->tug_lesson=TUG_DOCK_CLEAR;
        g->throttle=0;
        radio_queue(&g->radio,freight ? RADIO_PLATES_CLEAR :
                    g->tow_contract ? RADIO_FREIGHT_CLEAR : RADIO_TOW_CLEAR);
    } else if (leg==TUG_DOCK_CLEAR && inside) {
        g->tug_lesson=TUG_HANDOFF;
        g->tug_time=3;
    }
    if (leg!=TUG_HANDOFF) return;
    g->tug_time-=dt;
    if (g->tug_time>0 || g->radio.id!=RADIO_NONE) return;

    if (g->tow_contract) {
        int payout=tow_offers[g->tow_contract-1].payout;
        g->credits=g->credits>INT_MAX-payout ? INT_MAX : g->credits+payout;
        g->tow_contract=0;
        g->tow_camera_blend=0;
        g->stage=FREE_FLIGHT;
        g->dock_target=freight ? MAP_BREAKWATER : MAP_MINING_STATION;
        if (freight) g->chapter_jobs=CHAPTER_PLATES_DELIVERED;
        free_flight_dock(g);
        if (freight) radio_begin(&g->radio,RADIO_PLATES_DELIVERED);
        notice(g,freight ? "Freight delivered. Your Cutter is ready." : "Tow contract paid. Yard lorry returned.");
        return;
    }
    bool invert_y=g->invert_y;
    game_new(g);
    g->invert_y=invert_y;
    g->stage=COLLECT;
    g->cells=0;
    g->station_service=STATION_EXCHANGE;
    cutscene_begin(&g->cinematic,SCENE_TUG_HANDOFF);
}

static void step_handoff(Game *g,float dt) {
    if (docking_waiting_for_clearance(g)) return;
    g->handoff_time=fmaxf(0,g->handoff_time-dt);
    if (g->handoff_time>0) return;
    SceneId scene=g->handoff;
    if (scene==SCENE_AMBUSH &&
        (g->radio.id==RADIO_DISTRESS || length(sub(g->barge,g->position))>plover_scene_range))
        return;
    g->handoff=SCENE_NONE;
    switch (scene) {
        case SCENE_AMBUSH:
            g->plover_scene_seen=true;
            radio_begin(&g->radio,RADIO_NONE);
            cutscene_begin(&g->cinematic,scene);
            break;
        case SCENE_RECORDER:
            radio_begin(&g->radio,RADIO_NONE);
            g->stage=RECOVER;
            g->cargo=add(g->position,scale(g->attitude.forward,145));
            cutscene_begin(&g->cinematic,scene);
            dispatch(g,SPEAKER_OREL,"That's the pod. Slow down before you pick it up.");
            break;
        case SCENE_DOCK:
            dock(g);
            break;
        case SCENE_ARRIVAL:
            halt_flight(g);
            g->position=station_arrival_scene_position(g);
            g->attitude=attitude_at(PI,0);
            g->chase_forward=g->attitude.forward;
            g->bank=0;
            cutscene_begin(&g->cinematic,SCENE_ARRIVAL);
            break;
        case SCENE_REPORT:
            g->screen=DEBRIEF;
            g->stage=FILED;
            cutscene_begin(&g->cinematic,scene);
            break;
        default: break;
    }
}

void game_step(Game *g, Input in, float dt) {
    g->boosting=false;
    if (g->cinematic.id!=SCENE_NONE) {
        SceneId previous_scene=g->cinematic.id;
        cutscene_step(&g->cinematic,dt,in.accept,in.back,in.pause);
        if (previous_scene==SCENE_DEPARTURE && g->cinematic.id!=SCENE_NONE && !g->cinematic.paused &&
            g->cinematic.elapsed>PORT_SCENE_FADE_SECONDS)
            flight_maneuver(g,(Input){0},dt);
        if (g->cinematic.id==SCENE_NONE) {
            if (previous_scene==SCENE_POWERUP) {
                g->cells--;
                g->stage=FREE_FLIGHT;
                g->chapter_jobs=CHAPTER_BOUNTY;
                station_open(g,STATION_OPS);
                radio_begin(&g->radio,RADIO_CHAPTER_BOUNTY);
                g->notice_time=0;
            }
            if (previous_scene==SCENE_AMBUSH) radio_begin(&g->radio,RADIO_AMBUSH);
            if (previous_scene==SCENE_ARRIVAL) free_flight_dock(g);
        }
        return;
    }
    g->notice_time -= dt;
    g->info_time -= dt;
    if (g->stage==FREE_FLIGHT && (g->screen==BERTH || g->screen==FLIGHT)) {
        advance_clock(g,dt);
        traffic_step(g,dt);
        if (g->screen==FLIGHT && !g->system_map && g->handoff==SCENE_NONE && !g->gate_transit.active &&
            g->notice_time<=0 && !radio_cue(&g->radio) && !flight_threats_remain(g)) {
            const char *call=traffic_radio(g);
            if (call) dispatch(g,SPEAKER_NONE,call);
        }
    }
    if (g->stage==FREE_FLIGHT && (g->screen==BERTH || g->screen==FLIGHT)) mining_refill(g);
    if (g->system_map) { game_map_input(g,in); return; }
    if (g->screen == BERTH) {
        if (g->handoff!=SCENE_NONE) step_handoff(g,dt);
        else {
            if (chapter_jobs_active(g)) radio_step(&g->radio,dt);
            berth_step(g,in);
        }
        return;
    }
    if (g->screen==DEBRIEF) {
        if (in.accept) {
            g->stage=FREE_FLIGHT;
            g->chapter_jobs=CHAPTER_JOBS_NONE;
            if (g->contract_id==CHAPTER_BOUNTY_ID) {
                g->contract_id=0;
                g->contract_status=CONTRACT_NONE;
                g->board_taken=0;
            }
            free_flight_dock(g);
        }
        return;
    }
    if (g->screen==LOST && g->stage==FREE_FLIGHT) {
        if (in.accept) {
            g->cells=g->launch_cells;
            g->batteries=g->launch_batteries;
            g->rounds=g->launch_rounds;
            g->dock_target=g->docked_at;
            free_flight_dock(g);
        }
        return;
    }
    if (g->screen == LOST) {
        if (in.accept) {
            Game prior = *g;
            game_new(g);
            g->invert_y = prior.invert_y;
            g->chapter_jobs=prior.chapter_jobs;
            g->mining=prior.mining;
            if (prior.chapter_jobs==CHAPTER_CHECK_RIDE) {
                g->contract_id=prior.contract_id;
                g->contract_status=prior.contract_status;
                g->board_taken=prior.board_taken;
                g->world_seconds=prior.world_seconds;
            }
            memcpy(g->stored_fits,prior.stored_fits,sizeof(g->stored_fits));
            memcpy(g->station_storage,prior.station_storage,sizeof(g->station_storage));
            if (prior.screen == LOST) {
                g->cells = prior.launch_cells;
                g->batteries = prior.launch_batteries;
                g->rounds = prior.launch_rounds;
                g->credits = prior.credits;
                g->owned = prior.owned;
                for (int slot=0;slot<SLOT_COUNT;slot++) g->loadout[slot] = prior.loadout[slot];
                g->guns_enabled=prior.guns_enabled;
                if (!g->guns_enabled)
                    for (int mount=0;mount<GUN_COUNT;mount++)
                        if (mounted_gun(g,mount)!=EMPTY) g->guns_enabled|=1u<<mount;
                g->shield = items[g->loadout[SHIELD]].power;
                launch(g);
            }
        }
        return;
    }
    if (in.pause) { g->screen = g->screen == PAUSE ? FLIGHT : PAUSE; return; }
    if (g->screen == PAUSE) {
        if (in.brake && g->stage==FREE_FLIGHT) {
            g->map_cursor=g->route.plotted ? g->route.destination : MAP_BREAKWATER;
            g->system_map=true;
            return;
        }
        if (in.alternate) g->invert_y = !g->invert_y;
        if (in.accept || in.back) g->screen = FLIGHT;
        return;
    }
    if (g->stage==TUG) {
        float target=g->tug_lesson>=TUG_SECURED && g->tug_lesson<=TUG_DOCK_APPROACH ? 1 : 0;
        if (g->tug_lesson==TUG_DOCK_CLEAR) {
            // Keep the detached barge clear of the low chase camera as the tug pulls away.
            float clearance=length(sub(g->position,g->barge));
            target=clamp((280-clearance)/60,0,1);
        }
        g->tow_camera_blend+=(target-g->tow_camera_blend)*fminf(1,dt*4);
    }
    bool cancel_dock=docking_pending(g) && in.back;
    if (cancel_dock) in.back=false;
    if (g->stage!=TUG && !g->gate_transit.active && !pier_cruise_lesson(g))
        weapon_menu_input(g,&in);
    if (in.left) g->local_map=!g->local_map;
    if (g->gate_transit.active) {
        check_auto_travel_takeover(g,in,dt);
        step_gate_transit(g,dt);
        return;
    }
    if (g->courier_sighted && g->courier_time<18) g->courier_time+=dt;
    if (g->stage==TUG) { tug_step(g,in,dt); return; }
    if (pier_cruise_lesson(g)) {
        if (in.back) cancel_flight_target(g);
        else if (in.accept) select_contact(g);
        if (in.cruise && g->vector_selection==VECTOR_WAYPOINT) {
            g->pier_cruise_taught=true;
            flight_maneuver(g,(Input){.cruise=true},dt);
        }
        return;
    }
    if (g->notice_time<=0 || radio_has_priority(&g->radio)) radio_step(&g->radio,dt);
    g->cooldown -= dt;
    for (unsigned i=0;i<IMPACT_FLASH_COUNT;i++)
        g->impact_flashes[i].remaining=fmaxf(0,g->impact_flashes[i].remaining-dt);
    g->shield_ripple.remaining=fmaxf(0,g->shield_ripple.remaining-dt);
    for (unsigned i=0;i<ENEMY_COUNT;i++)
        g->enemies[i].shield_ripple.remaining=fmaxf(0,g->enemies[i].shield_ripple.remaining-dt);
    g->hit_timer -= dt;
    if (g->stage==DEFEND) g->barge = add(g->barge,scale(g->barge_course,11*dt));
    if (g->handoff!=SCENE_NONE && g->handoff!=SCENE_AMBUSH) in.accept=false;
    if (g->stage==FREE_FLIGHT) {
        if (in.cruise && auto_travel_resume_available(g)) {
            in.cruise=false;
            notice(g,start_auto_travel(g) ? "Auto Travel resumed." : "No clear route. Open Sector View to replot.");
        }
        g->dock_target=MAP_BREAKWATER;
        float nearest=length(sub(g->station,g->position));
        const MapSite industrial_ports[]={MAP_MINING_STATION,MAP_KILN};
        for (unsigned i=0;i<sizeof(industrial_ports)/sizeof(*industrial_ports);i++) {
            MapSite port=industrial_ports[i];
            float distance=length(sub(system_sites[port].position,g->position));
            if (distance<nearest) { nearest=distance; g->dock_target=port; }
        }
        check_auto_travel_takeover(g,in,dt);
        prepare_auto_travel(g,&in);
    }
    Vec prior=g->position;
    in.accept=control_flight(g,in,dt);
    if (g->gate_transit.active) return;
    for (int i=0; i<ENEMY_COUNT; i++) enemy_step(g,i,dt);
    advance_bolts(g,dt);
    if (g->hull <= 0 || g->escort_health <= 0) { g->screen=LOST; return; }
    if (docking_pending(g)) {
        if (cancel_dock || g->dock_target!=g->port_scene_site || !waypoint_action_ready(g)) cancel_docking(g);
        else step_handoff(g,dt);
        return;
    }
    if (g->stage==FREE_FLIGHT) {
        advance_travel_waypoints(g,prior);
        free_flight_objectives(g,in.accept,prior);
    }
    else if (g->handoff!=SCENE_NONE) step_handoff(g,dt);
    else next_objective(g,in);
}
