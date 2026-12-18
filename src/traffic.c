#include "traffic.h"

#include <math.h>
#include <stddef.h>

typedef struct { float time; Vec point; } TrafficStop;
typedef struct {
    const char *callsign,*role;
    MapSite home,away;
    unsigned phase,dwell_home,dwell_away;
} TrafficSchedule;

static const TrafficSchedule schedules[TRAFFIC_SCHEDULE_COUNT]={
    [TRAFFIC_FREIGHT]={"Keel Two","Line freighter",MAP_BREAKWATER,MAP_CARGO,17,29,44},
    [TRAFFIC_ORE]={"Kiln Six","Ore shuttle",MAP_MINING_STATION,MAP_QUARRY,43,32,55},
    [TRAFFIC_TENDER]={"Mooring Three","Dock tender",MAP_BREAKWATER,MAP_CARGO,185,53,35},
};

const char *traffic_callsign(unsigned id) {
    return id<TRAFFIC_SCHEDULE_COUNT ? schedules[id].callsign : "Civilian traffic";
}
const char *traffic_role(unsigned id) {
    return schedules[id%TRAFFIC_SCHEDULE_COUNT].role;
}

static float ease(float t) {
    t=clamp(t,0,1);
    return t*t*(3-2*t);
}

static Vec blend(Vec a,Vec b,float t) { return add(a,scale(sub(b,a),t)); }

static float gate_progress(float elapsed,float duration) {
    const float ramp=CRUISE_GATE_ACCEL_SECONDS;
    float time=fminf(elapsed,duration-elapsed);
    float u=clamp(time/ramp,0,1);
    float distance=time>=ramp ? time-.5f*ramp : ramp*u*u*u*(1-.5f*u);
    float progress=distance/(duration-ramp);
    return elapsed>duration*.5f ? 1-progress : progress;
}

static Vec along(const TrafficStop *stops,unsigned count,unsigned gate_leg,float t) {
    if (t<=0) return stops[0].point;
    for (unsigned i=1;i<count;i++) {
        if (t>stops[i].time) continue;
        const TrafficStop *a=&stops[i-1],*b=&stops[i];
        float progress=(t-a->time)/(b->time-a->time);
        if (i==gate_leg) progress=gate_progress(t-a->time,b->time-a->time);
        // The first and last segments ease to a halt at the loading berth.
        if (i==1) progress*=progress;
        if (i==count-1) progress=1-(1-progress)*(1-progress);
        return blend(a->point,b->point,progress);
    }
    return stops[count-1].point;
}

static Vec flight_point(const TrafficStop *stops,unsigned count,unsigned gate_leg,float t) {
    // Sample across the corner to round it without changing long straight legs.
    return scale(add(add(along(stops,count,gate_leg,t-1.6f),scale(along(stops,count,gate_leg,t),2)),
                     along(stops,count,gate_leg,t+1.6f)),.25f);
}

static void traffic_yield(Game *g,TrafficShip *ship,Vec point,Vec velocity,float gate_clearance,float dt) {
    Vec separation=sub(point,g->position);
    Vec relative=sub(velocity,g->velocity);
    float time=clamp(-dot(separation,relative)/fmaxf(1,dot(relative,relative)),0,9);
    Vec closest=add(separation,scale(relative,time));
    float offset=g->route.active ? 410*gate_clearance*
        (1-ease((length(closest)-300)/800)) : 0;
    // Stay in the reserved lateral channel through the physical ring.
    ship->yield_height+=(offset-ship->yield_height)*fminf(1,dt*1.1f);
    ship->position=add(point,vec(0,ship->yield_height*gate_clearance,0));
    ship->velocity=velocity;
}

static void sample_ship(Game *g,unsigned id,float dt) {
    const TrafficSchedule *schedule=&schedules[id];
    bool ore=id==TRAFFIC_ORE;
    bool tender=id==TRAFFIC_TENDER;
    Vec home=ore ? system_sites[schedule->home].position : g->station;
    Vec away=system_sites[schedule->away].position;
    Vec entry=cruise_gate_position(2*CARGO_LANE),exit=cruise_gate_position(2*CARGO_LANE+1);
    const TrafficStop freight[]={
        {0,add(home,vec(tender ? -260 : 930,95,-1470))},
        {14,add(home,vec(tender ? -570 : 1200,250,450))},
        {24,add(home,vec(2420,240,-300))},
        {52,add(entry,vec(0,0,1050))},
        {60,entry},
        {104,exit},
        {114,add(exit,vec(0,0,-1750))},
        {138,add(away,vec(-940,220,1680))},
        {156,add(away,vec(tender ? -260 : 910,95,-1240))},
    };
    const TrafficStop shuttle[]={
        {0,add(home,vec(-365,72,-760))},
        {19,add(home,vec(-520,160,1970))},
        {32,add(home,vec(-2260,250,1790))},
        {74,add(away,vec(7500,430,1550))},
        {96,add(away,vec(3800,290,2200))},
        {116,add(away,vec(2250,185,1940))},
    };
    const TrafficStop *stops=ore ? shuttle : freight;
    unsigned count=ore ? sizeof(shuttle)/sizeof(*shuttle) : sizeof(freight)/sizeof(*freight);
    unsigned gate_leg=ore ? 0 : 5;
    unsigned trip=(unsigned)stops[count-1].time;
    unsigned cycle=2*trip+schedule->dwell_home+schedule->dwell_away;
    float clock=((g->world_seconds/WORLD_TIME_RATE)%cycle+schedule->phase)%cycle+
                (g->world_seconds%WORLD_TIME_RATE+g->clock_fraction)/WORLD_TIME_RATE;
    if (clock>=cycle-schedule->dwell_home ||
        (clock>=trip && clock<trip+schedule->dwell_away)) {
        g->traffic[id]=(TrafficShip){0};
        return;
    }
    bool returning=clock>=trip+schedule->dwell_away;
    if (returning) clock=2*trip+schedule->dwell_away-clock;
    float t=clock;
    Vec point=flight_point(stops,count,gate_leg,t);
    Vec heading=sub(flight_point(stops,count,gate_leg,t+.18f),flight_point(stops,count,gate_leg,t-.18f));
    if (returning) heading=scale(heading,-1);

    float gate_clearance=1;
    if (!ore) {
        float entrance=dot(sub(entry,point),vec(0,0,1));
        float departure=dot(sub(point,exit),vec(0,0,1));
        gate_clearance=ease(fmaxf(-entrance,-departure)/1850);
        float lane=returning ? 1 : -1;
        point.x+=lane*(tender ? 182 : 240);
        // The tender flies above the freighter on shared approaches and through the ring.
        if (tender) point.y+=105+135*gate_clearance;
    } else {
        point.y+=returning ? 175 : 0;
    }
    TrafficShip *ship=&g->traffic[id];
    traffic_yield(g,ship,point,scale(heading,1/.36f),gate_clearance,dt);
    ship->destination=returning ? schedule->home : schedule->away;
    ship->underway=true;
    ship->yaw=atan2f(heading.x,heading.z);
    ship->pitch=atan2f(heading.y,hypotf(heading.x,heading.z));
}

void traffic_step(Game *g,float dt) {
    if (g->stage!=FREE_FLIGHT || g->screen!=FLIGHT) return;
    for (unsigned id=0;id<TRAFFIC_SCHEDULE_COUNT;id++) sample_ship(g,id,dt);
    if (g->vector_selection==VECTOR_TRAFFIC && !traffic_nearby(g,g->selected_traffic,TRAFFIC_CONTACT_RANGE)) {
        g->vector_selection=VECTOR_NONE;
        g->vector_assist=false;
    }
}

#ifdef BRINK_TRAFFIC_STRESS
void traffic_stress_step(Game *g,Vec center,unsigned count,float seconds,float dt) {
    g->stress_traffic_count=count<TRAFFIC_STRESS_MAX ? count : TRAFFIC_STRESS_MAX;
    // Interleave depth bands so every density includes close and distant ships.
    for (unsigned i=0;i<g->stress_traffic_count;i++) {
        unsigned lane=i/8, band=i%8;
        float speed=lane%2 ? -110.f : 110.f;
        Vec velocity=vec(speed,0,0);
        Vec point=add(center,vec(((int)lane-4)*250.f+seconds*speed,
                                ((int)(lane%4)-1)*160.f+180.f,
                                -700.f-band*1050.f-(lane/4)*340.f));
        TrafficShip *ship=&g->traffic[TRAFFIC_SCHEDULE_COUNT+i];
        traffic_yield(g,ship,point,velocity,1,dt);
        ship->underway=true;
        ship->destination=g->route.destination;
        ship->yaw=speed>0 ? 1.5707963f : -1.5707963f;
        ship->pitch=0;
    }
}
#endif

bool traffic_nearby(const Game *g,unsigned id,float range) {
    if (g->stage!=FREE_FLIGHT || id>=traffic_count(g) || !g->traffic[id].underway) return false;
    Vec offset=sub(g->traffic[id].position,g->position);
    return dot(offset,offset)<range*range;
}

const char *traffic_radio(Game *g) {
    static const char *const inbound[TRAFFIC_SCHEDULE_COUNT]={
        [TRAFFIC_FREIGHT]="Keel Two to Breakwater. Coming in with a full load.",
        [TRAFFIC_ORE]="Cinder, Kiln Six. Bringing in a load of ore.",
    };
    for (unsigned id=0;id<TRAFFIC_SCHEDULE_COUNT;id++) {
        TrafficShip *ship=&g->traffic[id];
        if (!inbound[id] || ship->destination!=schedules[id].home || ship->radio_sent ||
            !traffic_nearby(g,id,3000)) continue;
        if (length(sub(ship->position,system_sites[ship->destination].position))>2400) continue;
        ship->radio_sent=true;
        return inbound[id];
    }
    return NULL;
}
