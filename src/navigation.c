#include "game.h"
#include "mining.h"

#include <math.h>
#include <stddef.h>

const CruiseLane cruise_lanes[CRUISE_LANE_COUNT]={
    [CARGO_LANE]={{{1820,28,-7880},{1820,28,-417880}},
                  {MAP_BREAKWATER,MAP_CARGO}},
    [JUMP_LANE]={{{-6600,65,6200},{-6600,65,416200}},
                 {MAP_BREAKWATER,MAP_JUMP}},
    [SURVEY_LANE]={{{8000,80,900},{338000,80,900}},
                   {MAP_BREAKWATER,MAP_SURVEY}},
    [FREIGHT_LANE]={{{12000,60,-421800},{422000,60,-421800}},
                    {MAP_CARGO,MAP_FREIGHT}},
    [SALVAGE_LANE]={{{-9000,60,-431000},{-389000,60,-431000}},
                    {MAP_CARGO,MAP_SALVAGE}},
    [BELLWETHER_LANE]={{{-7900,65,4200},{-239000,65,237000}},
                       {MAP_BREAKWATER,MAP_BELLWETHER}},
    [KILN_LANE]={{{352000,80,9000},{352000,80,331000}},
                 {MAP_SURVEY,MAP_KILN}},
};

const SystemSite system_sites[MAP_SITE_COUNT]={
    [MAP_BREAKWATER]={"Breakwater",{0,0,-170},SITE_DOCK,PORT_BREAKWATER},
    [MAP_CARGO]={"Cargo Docks",{2900,28,-425650},SITE_CARGO,PORT_NONE},
    [MAP_JUMP]={"Jump Approach",{-6600,65,418200},SITE_JUMP,PORT_NONE},
    [MAP_SURVEY]={"Survey Post",{342000,80,900},SITE_RELAY,PORT_NONE},
    [MAP_FREIGHT]={"Freight Relay",{426000,60,-421800},SITE_RELAY,PORT_NONE},
    [MAP_SALVAGE]={"Salvage Belt",{-393000,60,-431000},SITE_SALVAGE,PORT_NONE},
    [MAP_MINING_STATION]={"Cinder Works",{-398400,80,-416800},SITE_DOCK,PORT_CINDER},
    [MAP_BELLWETHER]={"Bellwether Array",{-241500,65,240000},SITE_RELAY,PORT_NONE},
    [MAP_KILN]={"Kiln Depot",{352000,80,326000},SITE_DOCK,PORT_KILN},
    [MAP_QUARRY]={"Vein Field",{-414000,100,-410000},SITE_MINING,PORT_NONE},
};

static unsigned board_random(unsigned value) {
    value=(value^(value>>16))*0x7feb352du;
    value=(value^(value>>15))*0x846ca68bu;
    return value^(value>>16);
}

ContractOffer contract_offer(unsigned id) {
    if (id==CHAPTER_BOUNTY_ID)
        return (ContractOffer){.id=id,.type=CONTRACT_BOUNTY,.name="Local bounty",.target="Jackdaw",
            .issuer=MAP_BREAKWATER,.region=MAP_BREAKWATER,.position={-5500,85,13800},.payout=65};
    static const MapSite regions[]={MAP_FREIGHT,MAP_SALVAGE,MAP_SURVEY};
    static const char *names[]={"Rook","Kestrel","Wren","Kite","Sparrow","Moth"};
    unsigned day=id ? (id-1)/BOARD_OFFER_COUNT : 0;
    unsigned row=id ? (id-1)%BOARD_OFFER_COUNT : 0;
    unsigned seed=board_random(day+1741u);
    MapSite region=regions[((day==0 ? 0 : seed%3)+row)%3];
    unsigned variation=board_random(id+4273u);
    Vec offset=vec((region==MAP_SALVAGE ? -1.0f : 1.0f)*(8300.0f+variation%2900),40,
                   -3400.0f-((variation>>16)%2400));
    return (ContractOffer){.id=id,.type=CONTRACT_BOUNTY,.name="Raider bounty",
        .target=names[(day*BOARD_OFFER_COUNT+row)%(sizeof(names)/sizeof(*names))],
        .issuer=MAP_BREAKWATER,.region=region,.position=add(system_sites[region].position,offset),
        .payout=region==MAP_SURVEY ? 95 : 120};
}

unsigned bounty_board_rows(const Game *g) { return g->chapter_jobs==CHAPTER_BOUNTY ? 1 : BOARD_OFFER_COUNT; }

ContractOffer board_offer(const Game *g,unsigned row) {
    if (g->chapter_jobs==CHAPTER_BOUNTY) return contract_offer(CHAPTER_BOUNTY_ID);
    return contract_offer((g->world_seconds/BOARD_REFRESH_SECONDS)*BOARD_OFFER_COUNT+row+1);
}

SystemSite system_site(const Game *g,MapSite site) {
    if (site==MAP_PERSONAL)
        return (SystemSite){"Personal waypoint",g->personal_pin,SITE_PERSONAL,PORT_NONE};
    if (site==MAP_BOUNTY)
        return (SystemSite){"Raider search area",contract_offer(g->contract_id).position,SITE_BOUNTY,PORT_NONE};
    if (site==MAP_BELLWETHER) {
        SystemSite array=system_sites[site];
        array.position=add(array.position,vec(900,0,-1400));
        return array;
    }
    if (site==MAP_QUARRY) {
        if (g->mining.status==CONTRACT_ACTIVE)
            return (SystemSite){quarry_rocks[g->mining.rock].name,mining_approach(g->mining.rock),SITE_MINING,PORT_NONE};
        SystemSite field=system_sites[site];
        // Approach from the Salvage Belt side of the rocks.
        field.position.x+=5000;
        return field;
    }
    return system_sites[site];
}

Vec docked_position(const Game *g) {
    return g->docked_at==MAP_BREAKWATER ? g->station : system_sites[g->docked_at].position;
}

Vec station_departure_position(const Game *g) {
    return add(docked_position(g),vec(0,0,STATION_DEPARTURE_CLEARANCE));
}

Vec station_port_mouth(const Game *g) {
    return g->port_scene_site==MAP_BREAKWATER ? g->station : system_sites[g->port_scene_site].position;
}

Vec station_arrival_scene_position(const Game *g) {
    return add(station_port_mouth(g),vec(0,0,45));
}

Vec cruise_gate_position(unsigned gate) { return cruise_lanes[gate/2].ends[gate%2]; }
bool cruise_gate_contact_visible(const Game *g,unsigned gate) {
    if (gate>=2*BELLWETHER_LANE && g->stage!=FREE_FLIGHT) return false;
    Vec position=cruise_gate_position(gate);
    float range=length(sub(position,g->position));
    if (range>=12500 || (range<1400 && g->gate_transit.exit_elapsed>0 && gate==(g->gate_transit.entrance^1u)))
        return false;
    return flight_target_visible(g,position);
}

Vec cruise_gate_direction(unsigned gate) {
    return unit(sub(cruise_gate_position(gate^1u),cruise_gate_position(gate)));
}

Vec cruise_gate_exit_position(unsigned entrance) {
    return add(cruise_gate_position(entrance^1u),scale(cruise_gate_direction(entrance),CRUISE_GATE_EXIT_CLEARANCE));
}
const char *cruise_gate_destination(unsigned gate) {
    return system_sites[cruise_lanes[gate/2].sites[(gate^1u)%2]].name;
}

static float sector_distance_squared(Vec a,Vec b) {
    float x=a.x-b.x,z=a.z-b.z;
    return x*x+z*z;
}

MapSite sector_local_area(Vec position) {
    const float area_radius=18000;
    float nearest=area_radius*area_radius;
    MapSite area=MAP_SITE_COUNT;
    for (MapSite site=MAP_BREAKWATER;site<MAP_SITE_COUNT;site++) {
        if (!system_sites[site].name) continue;
        float distance=sector_distance_squared(position,system_sites[site].position);
        if (distance<nearest) {
            nearest=distance;
            area=site;
        }
    }
    // Both the local landmarks and their Cruise Gate endpoints identify the area.
    for (unsigned gate=0;gate<ROUTE_GATES;gate++) {
        float distance=sector_distance_squared(position,cruise_gate_position(gate));
        if (distance<nearest) {
            nearest=distance;
            area=cruise_lanes[gate/2].sites[gate%2];
        }
    }
    return area;
}

bool system_site_available(const Game *g,MapSite site) {
    if (chapter_jobs_active(g) && (site==MAP_JUMP || site==MAP_SURVEY || site==MAP_FREIGHT ||
                                  site==MAP_BELLWETHER || site==MAP_KILN)) return false;
    return site<MAP_SITE_COUNT && (site<MAP_BELLWETHER || g->stage==FREE_FLIGHT) && (site!=MAP_BOUNTY || g->contract_status==CONTRACT_ACTIVE) &&
           (site!=MAP_PERSONAL || g->has_personal_pin);
}

Vec sector_map_center(bool local,Vec focus,float *span) {
    float min_x=0,max_x=0,min_z=0,max_z=0;
    for (MapSite site=MAP_BREAKWATER;site<MAP_SITE_COUNT;site++) {
        if (site==MAP_BOUNTY || site==MAP_PERSONAL) continue;
        Vec point=site==MAP_JUMP ? jump_gate_position : site==MAP_CARGO ? cargo_dock_position :
                  system_sites[site].position;
        min_x=fminf(min_x,point.x);
        max_x=fmaxf(max_x,point.x);
        min_z=fminf(min_z,point.z);
        max_z=fmaxf(max_z,point.z);
    }
    for (unsigned gate=0;gate<ROUTE_GATES;gate++) {
        Vec point=cruise_gate_position(gate);
        min_x=fminf(min_x,point.x);
        max_x=fmaxf(max_x,point.x);
        min_z=fminf(min_z,point.z);
        max_z=fmaxf(max_z,point.z);
    }
    *span=local ? 64000 : ceilf((fmaxf(max_x-min_x,max_z-min_z)+64000)/100000)*100000;
    return local ? focus : vec((min_x+max_x)*.5f,0,(min_z+max_z)*.5f);
}

enum { ROUTE_BOXES=8+MINING_ROCKS, ROUTE_NODES=2+2*ROUTE_GATES+4*ROUTE_BOXES };
typedef struct { Vec center,half; } RouteBox;

static unsigned route_boxes(const Game *g,RouteBox boxes[ROUTE_BOXES]) {
    boxes[0]=(RouteBox){breakwater_core(g->station),vec(2100,450,700)};
    boxes[1]=(RouteBox){breakwater_core(cargo_dock_position),vec(2100,380,700)};
    boxes[2]=(RouteBox){add(g->station,vec(0,0,-65)),vec(220,115,175)};
    boxes[3]=(RouteBox){add(cargo_dock_position,vec(0,0,-65)),vec(220,115,175)};
    boxes[4]=(RouteBox){add(system_sites[MAP_MINING_STATION].position,vec(0,105,-795)),vec(1230,525,995)};
    boxes[5]=(RouteBox){jump_gate_position,add(jump_gate_half_size,vec(200,100,200))};
    boxes[6]=(RouteBox){add(system_sites[MAP_KILN].position,vec(0,55,-180)),vec(340,170,230)};
    boxes[7]=(RouteBox){system_sites[MAP_BELLWETHER].position,vec(570,240,150)};
    unsigned count=8;
    for (unsigned rock=0;rock<MINING_ROCKS;rock++)
        if (g->mining.quarry[rock].veins!=MINING_ALL_VEINS)
            boxes[count++]=(RouteBox){mining_center(rock),vec(850,850,850)};
    return count;
}

static bool box_contains(RouteBox box,Vec p) {
    Vec d=sub(p,box.center);
    return fabsf(d.x)<box.half.x && fabsf(d.y)<box.half.y && fabsf(d.z)<box.half.z;
}

static bool segment_clear(Vec a,Vec b,const RouteBox boxes[],unsigned count) {
    Vec delta=sub(b,a);
    for (unsigned i=0;i<count;i++) {
        Vec start=sub(a,boxes[i].center);
        Vec half=boxes[i].half;
        float enter=0,exit=1;
        float origin[]={start.x,start.y,start.z},step[]={delta.x,delta.y,delta.z},limit[]={half.x,half.y,half.z};
        for (unsigned axis=0;axis<3;axis++) {
            if (fabsf(step[axis])<.001f) {
                if (fabsf(origin[axis])>=limit[axis]) { enter=2; break; }
            } else {
                float t0=(-limit[axis]-origin[axis])/step[axis];
                float t1=(limit[axis]-origin[axis])/step[axis];
                enter=fmaxf(enter,fminf(t0,t1));
                exit=fminf(exit,fmaxf(t0,t1));
            }
        }
        if (enter<exit && (enter>0 || !box_contains(boxes[i],a) || box_contains(boxes[i],b))) return false;
    }
    return true;
}

static Vec safe_pin(const Game *g,Vec requested) {
    RouteBox boxes[ROUTE_BOXES];
    unsigned count=route_boxes(g,boxes);
    Vec point=requested;
    for (unsigned i=0;i<count;i++) if (box_contains(boxes[i],point)) {
        RouteBox box=boxes[i];
        Vec local=sub(point,box.center);
        if (box.half.x-fabsf(local.x)<box.half.z-fabsf(local.z))
            point.x=box.center.x+copysignf(box.half.x+400,local.x);
        else point.z=box.center.z+copysignf(box.half.z+400,local.z);
    }
    return point;
}

static float travel_drive_speed(const Game *g) {
    return g->mining.ship==COURIER_SHIP ? items[g->loadout[DRIVE]].power : mining_hulls[g->mining.ship].speed;
}

static float local_seconds(const Game *g,float distance) {
    float speed=travel_drive_speed(g);
    float cruise=1000.f/1.5f*speed/items[STOCK_DRIVE].power;
    return fminf(distance/(speed*.85f),distance/cruise+CRUISE_SPOOL_SECONDS+7);
}

static float lane_seconds(unsigned gate) {
    float distance=length(sub(cruise_gate_position(gate),cruise_gate_exit_position(gate)));
    return distance/TUG_LANE_SPEED+CRUISE_GATE_ACCEL_SECONDS;
}

bool plot_travel_route(Game *g,MapSite destination) {
    if (!system_site_available(g,destination)) return false;
    enum { START, GOAL, ENTRY, EXIT=ENTRY+ROUTE_GATES, CORNER=EXIT+ROUTE_GATES };
    Vec point[ROUTE_NODES];
    point[START]=g->screen==BERTH ? station_departure_position(g) : g->position;
    point[GOAL]=system_site(g,destination).position;
    if (system_site(g,destination).kind==SITE_DOCK)
        point[GOAL]=add(point[GOAL],vec(0,0,STATION_DEPARTURE_CLEARANCE));
    for (unsigned gate=0;gate<ROUTE_GATES;gate++) {
        point[ENTRY+gate]=add(cruise_gate_position(gate),scale(cruise_gate_direction(gate),-900));
        point[EXIT+gate]=cruise_gate_exit_position(gate);
    }
    RouteBox boxes[ROUTE_BOXES];
    unsigned boxes_count=route_boxes(g,boxes),nodes=CORNER;
    for (unsigned i=0;i<boxes_count;i++)
        for (int x=-1;x<=1;x+=2) for (int z=-1;z<=1;z+=2) {
            RouteBox box=boxes[i];
            point[nodes++]=vec(box.center.x+x*(box.half.x+530),PERSONAL_PIN_HEIGHT,
                                box.center.z+z*(box.half.z+530));
        }
    float cost[ROUTE_NODES];
    int via[ROUTE_NODES];
    bool done[ROUTE_NODES]={0};
    for (unsigned i=0;i<nodes;i++) { cost[i]=INFINITY; via[i]=-1; }
    cost[START]=0;
    for (;;) {
        unsigned at=nodes;
        float best=INFINITY;
        for (unsigned i=0;i<nodes;i++) {
            float estimate=cost[i]+length(sub(point[i],point[GOAL]))/TUG_LANE_SPEED;
            if (!done[i] && estimate<best) { best=estimate; at=i; }
        }
        if (at==nodes) return false;
        if (at==GOAL) break;
        done[at]=true;
        bool entrance=at>=ENTRY && at<EXIT;
        for (unsigned to=GOAL;to<nodes;to++) {
            if (done[to]) continue;
            float seconds;
            if (entrance) {
                if (to!=EXIT+at-ENTRY) continue;
                seconds=lane_seconds(at-ENTRY)+3;
            } else {
                if ((to>=EXIT && to<CORNER) || !segment_clear(point[at],point[to],boxes,boxes_count)) continue;
                seconds=local_seconds(g,length(sub(point[to],point[at])));
            }
            if (cost[at]+seconds<cost[to]) {
                cost[to]=cost[at]+seconds;
                via[to]=(int)at;
            }
        }
    }
    unsigned path[ROUTE_NODES],count=0;
    for (unsigned node=GOAL;node!=START;node=(unsigned)via[node]) path[count++]=node;
    TravelRoute route={.plotted=true,.destination=destination};
    while (count) {
        unsigned node=path[--count];
        if (node>=ENTRY && node<EXIT) route.gates[route.count++]=node-ENTRY;
        else if (node>=CORNER) {
            if (route.guide_count==ROUTE_GUIDES) return false;
            route.guides[route.guide_count++]=(RouteGuide){point[node],route.count};
        }
    }
    if (route.count && route.gates[0]==2*CARGO_LANE && point[START].z>-5000 &&
        (!route.guide_count || route.guides[0].leg!=0))
        route.dock_leg=point[START].z<0 ? 5 : 4;
    if (g->route.active) {
        vector_cancel(g);
        g->vector_selection=VECTOR_NONE;
    }
    g->route=route;
    return true;
}

bool place_personal_waypoint(Game *g,Vec position) {
    if (g->stage!=FREE_FLIGHT || g->gate_transit.active || (g->handoff!=SCENE_NONE && g->handoff!=SCENE_ARRIVAL) ||
        !isfinite(position.x) || !isfinite(position.z)) return false;
    float span;
    Vec center=sector_map_center(false,position,&span);
    position.x=clamp(position.x,center.x-.49f*span,center.x+.49f*span);
    position.z=clamp(position.z,center.z-.49f*span,center.z+.49f*span);
    Vec prior=g->personal_pin;
    bool had_pin=g->has_personal_pin;
    position.y=PERSONAL_PIN_HEIGHT;
    g->personal_pin=safe_pin(g,position);
    g->has_personal_pin=true;
    if (plot_travel_route(g,MAP_PERSONAL)) {
        g->map_cursor=MAP_PERSONAL;
        return true;
    }
    g->personal_pin=prior;
    g->has_personal_pin=had_pin;
    return false;
}

const RouteGuide *travel_current_guide(const Game *g) {
    const TravelRoute *route=&g->route;
    if (route->guide>=route->guide_count || route->guides[route->guide].leg!=route->leg) return NULL;
    return &route->guides[route->guide];
}

int travel_next_gate(const Game *g) {
    const TravelRoute *route=&g->route;
    if (!route->plotted || route->dock_leg>=4 || route->leg>=route->count || travel_current_guide(g))
        return -1;
    return (int)route->gates[route->leg];
}

const Vec breakwater_clearance[2]={{4000,100,2300},{4000,100,-6200}};

unsigned breakwater_arrival_leg(Vec position) {
    return position.z<-5000 ? 1 : position.z<50 ? 2 : 3;
}

static bool in_front_of_dock(Vec offset) {
    return offset.z>=100 && fabsf(offset.x)<=150 && fabsf(offset.y)<=80;
}

bool breakwater_approach_point(Vec position,Vec mouth,Vec *point) {
    Vec offset=sub(position,mouth);
    if (in_front_of_dock(offset)) return false;
    unsigned leg=breakwater_arrival_leg(position);
    if (offset.z<0 && fabsf(offset.x)<3900)
        *point=breakwater_clearance[leg==1 ? 1 : 0];
    else if (offset.z<100)
        *point=breakwater_clearance[0];
    else *point=add(mouth,vec(0,0,1900));
    return true;
}

bool industrial_approach_point(MapSite site,Vec position,Vec *point) {
    Vec dock=system_sites[site].position;
    Vec offset=sub(position,dock);
    if (in_front_of_dock(offset)) return false;

    // The refinery extends 1,590 m behind the bay and 1,040 m to either side.
    // Bring rear arrivals around the wing before turning in across the front.
    float side=copysignf(2500,offset.x);
    if (offset.z<650 && fabsf(offset.x)<1900)
        *point=add(dock,vec(side,0,offset.z));
    else if (offset.z<650)
        *point=add(dock,vec(side,0,1900));
    else
        *point=add(dock,vec(0,0,1900));
    return true;
}

unsigned travel_route_points(const Game *g,Vec points[TRAVEL_ROUTE_POINTS]) {
    const TravelRoute *route=&g->route;
    if (!route->plotted) return 0;
    unsigned count=0;
    points[count++]=g->screen==BERTH ? docked_position(g) : g->position;
    unsigned guide=route->guide;
    if (route->dock_leg==4) points[count++]=breakwater_clearance[0];
    if (route->dock_leg>=4) points[count++]=breakwater_clearance[1];
    for (unsigned i=route->leg;i<route->count;i++) {
        while (guide<route->guide_count && route->guides[guide].leg==i)
            points[count++]=route->guides[guide++].point;
        unsigned gate=route->gates[i];
        bool in_lane=i==route->leg && g->gate_transit.active && g->gate_transit.entrance==gate;
        if (!in_lane) points[count++]=cruise_gate_position(gate);
        points[count++]=cruise_gate_exit_position(gate);
    }
    while (guide<route->guide_count) points[count++]=route->guides[guide++].point;
    if (route->destination==MAP_BREAKWATER && !(g->screen==BERTH && g->docked_at==MAP_BREAKWATER)) {
        unsigned approach=route->dock_leg && route->dock_leg<4 ?
            route->dock_leg : breakwater_arrival_leg(points[count-1]);
        if (approach==1) points[count++]=breakwater_clearance[1];
        if (approach<=2) points[count++]=breakwater_clearance[0];
        Vec guide, mouth=system_sites[MAP_BREAKWATER].position;
        if (breakwater_approach_point(points[count-1],mouth,&guide) &&
            length(sub(guide,add(mouth,vec(0,0,1900))))<1)
            points[count++]=guide;
    }
    if (route->destination==MAP_MINING_STATION || route->destination==MAP_KILN) {
        Vec guide;
        while (industrial_approach_point(route->destination,points[count-1],&guide)) points[count++]=guide;
    }
    points[count++]=system_site(g,route->destination).position;
    return count;
}

bool travel_route_nearby(const Game *g) {
    if (!g->route.plotted || g->route.leg!=g->route.count) return false;
    Vec origin=g->screen==BERTH ? docked_position(g) : g->position;
    Vec offset=sub(system_site(g,g->route.destination).position,origin);
    return hypotf(offset.x,offset.z)<40000;
}

float route_distance(const Game *g) {
    Vec points[TRAVEL_ROUTE_POINTS];
    unsigned count=travel_route_points(g,points);
    float distance=0;
    for (unsigned i=1;i<count;i++) distance+=length(sub(points[i],points[i-1]));
    return distance;
}

static float leg_eta(float distance,float drive) {
    const float cruise_threshold=3500;
    float sublight=drive*.85f;
    if (distance<=cruise_threshold) return distance/sublight;
    float cruise=1000.f/1.5f*drive/items[STOCK_DRIVE].power;
    return distance/cruise+CRUISE_SPOOL_SECONDS+7;
}

static float gate_approach_eta(Vec origin,unsigned gate,float drive) {
    Vec center=cruise_gate_position(gate),axis=cruise_gate_direction(gate);
    Vec offset=sub(origin,center);
    float depth=dot(offset,axis);
    float lateral=length(sub(offset,scale(axis,depth)));
    if (-depth>140 && -depth>2.4f*lateral+60) return leg_eta(length(offset),drive);
    Vec lineup=sub(center,scale(axis,900));
    float lineup_distance=length(sub(lineup,origin));
    if (lineup_distance>3500) return leg_eta(fmaxf(lineup_distance,length(offset)),drive)+2;
    // Guidance switches to the gate before reaching the lineup point.
    return (lineup_distance+600)/(drive*.85f);
}

float route_eta(const Game *g) {
    Vec points[TRAVEL_ROUTE_POINTS];
    unsigned count=travel_route_points(g,points);
    if (count<2 || (g->screen==BERTH && g->route.destination==g->docked_at)) return 0;
    if (g->handoff==SCENE_ARRIVAL && g->route.destination==g->port_scene_site)
        return g->handoff_time+2;
    float drive=travel_drive_speed(g);
    float seconds=g->screen==BERTH ? 2 : 0;
    unsigned leg=g->route.leg;
    for (unsigned i=1;i<count;i++) {
        if (leg<g->route.count) {
            unsigned gate=g->route.gates[leg];
            if (i==1 && g->gate_transit.active && g->gate_transit.entrance==gate) {
                if (g->gate_transit.braking)
                    seconds+=CRUISE_GATE_ACCEL_SECONDS-g->gate_transit.exit_elapsed;
                else seconds+=length(sub(points[i],points[i-1]))/TUG_LANE_SPEED+
                        (CRUISE_GATE_ACCEL_SECONDS+fmaxf(0,CRUISE_GATE_ACCEL_SECONDS-g->gate_transit.elapsed))*.5f;
                leg++;
                continue;
            }
            if (i+1<count && length(sub(points[i],cruise_gate_position(gate)))<1 &&
                length(sub(points[i+1],cruise_gate_exit_position(gate)))<1) {
                bool on_final=i==1 && g->route.active && g->vector_selection==VECTOR_GATE && g->gate_on_final;
                seconds+=on_final ? leg_eta(length(sub(points[i],points[i-1])),drive) :
                    gate_approach_eta(points[i-1],gate,drive);
                seconds+=lane_seconds(gate);
                leg++;
                i++;
                continue;
            }
        }
        float distance=length(sub(points[i],points[i-1]));
        if (i+1==count && system_site(g,g->route.destination).kind==SITE_DOCK) {
            float radius=g->route.destination==MAP_BREAKWATER ? 1200 : 600;
            seconds+=fmaxf(0,leg_eta(distance,drive)-radius/(drive*.85f))+5;
        } else seconds+=leg_eta(distance,drive);
    }
    return seconds;
}
