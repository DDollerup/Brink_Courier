#include "score.h"
#include "mining.h"
#include <math.h>
#include <string.h>

enum { MENU=100, QUIET, SPACE, FIELD, PORT, ACTION, CRITICAL, LIGHT, LONG_TRIP, PAUSED_MENU };

static int context(Score *s,const Game *g,bool title,float dt) {
    if (title) {
        s->combat=s->aftermath=0;
        return MENU;
    }
    SceneId scene=g->cinematic.id;
    if (g->screen==LOST || g->radio.id==RADIO_DISTRESS) return QUIET;
    if (scene==SCENE_TUG) return g->cinematic.cue ? LIGHT : QUIET;
    if (scene==SCENE_REPORT || g->screen==DEBRIEF) return HORIZON;
    if (scene==SCENE_POWERUP || scene==SCENE_LAUNCH) return FIRST_LIGHT;
    if (scene==SCENE_AMBUSH || g->stage==RANGE_PASSED) return COLD_SIGNAL;
    if (scene==SCENE_RECORDER || g->stage==RECOVER || g->handoff==SCENE_RECORDER) {
        s->combat=s->aftermath=0;
        return AFTERGLOW;
    }
    if (scene==SCENE_DOCK || scene==SCENE_TUG_HANDOFF) return HOMEBOUND;
    if (g->screen==BERTH) {
        s->combat=s->aftermath=0;
        return PORT;
    }
    if (g->screen==PAUSE) return s->mood;
    bool engaged=g->stage==DEFEND || (g->stage==FREE_FLIGHT && flight_threats_remain(g));
    if (engaged) {
        if (s->combat<=0) s->critical=false;
        if (g->shield<=0 && g->hit_timer>0) s->critical=true;
        s->combat=10;
        s->aftermath=0;
    } else if (s->combat>0) {
        s->combat-=dt;
        if (s->combat<=0) s->aftermath=12;
    }
    if (s->combat>0) return s->critical ? CRITICAL : ACTION;
    if (s->aftermath>0) { s->aftermath-=dt; if (s->aftermath>0) return QUIET; }
    if (g->stage==RETURN || (g->tug_lesson==TUG_HANDOFF && g->stage==TUG)) return HOMEBOUND;
    if (g->gate_transit.active || (g->stage==TUG && g->tug_lesson==TUG_IN_LANE)) return LONG_TRIP;
    if (s->extracting) return FIELD;
    if (g->stage==FREE_FLIGHT && g->contract_status==CONTRACT_ACTIVE &&
        length(sub(g->position,system_site(g,MAP_BOUNTY).position))<10000) return COLD_SIGNAL;
    if (g->route.active && (g->route.destination==MAP_BREAKWATER || g->route.destination==MAP_MINING_STATION)
        && (g->contract_status==CONTRACT_REPORT || g->mining.status==CONTRACT_REPORT)) return HOMEBOUND;
    return SPACE;
}

static Track choose(Score *s,int mood,const Game *g,bool first) {
    if (mood==QUIET) return SILENT;
    if (mood==LIGHT && first) return ODD_JOBS;
    if (mood==MENU && first) return HORIZON;
    if (mood<MUSIC_COUNT && first) return (Track)mood;
    if (mood==PORT && first) return PORTSIDE;
    if (mood==FIELD && first && s->recent[0]!=BLUE_DUST) return BLUE_DUST;
    if (mood==LONG_TRIP && first && s->recent[0]!=CROSSING && s->recent[1]!=CROSSING) return CROSSING;
    if (mood==CRITICAL && first) return LAST_RESERVE;
    if (mood==ACTION && first) {
        int count=0;
        for (int i=0;i<ENEMY_COUNT;i++) count+=g->enemies[i].alive;
        return g->stage==DEFEND || count>=3 ? HARD_BURN : PURSUIT;
    }
    if (mood==MENU && s->track==HORIZON) return DRIFT;
    if (mood==COLD_SIGNAL || mood==AFTERGLOW) return (Track)mood;
    int start=mood==LIGHT ? LOOSE_CARGO : (mood==ACTION || mood==CRITICAL) ? BREAKAWAY : DRIFT;
    for (int i=0;i<4;i++) {
        Track t=(Track)(start+(s->rotation++%4));
        // Keep the mining theme available for first contact.
        if (t==BLUE_DUST && mood!=FIELD) continue;
        if (t!=s->recent[0] && t!=s->recent[1] && t!=s->recent[2]) return t;
    }
    return s->recent[0]==DRIFT ? QUIET_ORBIT : DRIFT;
}

static bool play_track(Score *s,Track next,const float durations[MUSIC_COUNT]) {
    s->track=next;
    if (next!=SILENT) {
        s->remaining=durations[next];
        s->recent[2]=s->recent[1]; s->recent[1]=s->recent[0]; s->recent[0]=next;
    }
    return true;
}

// Freeze gameplay timers during pause. Continue the current phrase and
// only change context once the menu actually needs a new track.
bool score_pause_step(Score *s,float played,const float durations[MUSIC_COUNT]) {
    s->remaining-=played;
    if (s->initialized && s->track!=SILENT && s->remaining>1.5f) return false;
    s->initialized=true;
    s->gap=0;
    s->mood=PAUSED_MENU;
    s->fade=1.5f;
    return play_track(s,choose(s,MENU,NULL,false),durations);
}

// Defer only while closing on an entrance. Stopping or turning away
// immediately releases a pending ambient start.
static bool entering_gate(const Game *g) {
    // Also cover manual approaches with no target or plotted route.
    for (unsigned gate=0;gate<ROUTE_GATES;gate++) {
        Vec offset=sub(cruise_gate_position(gate),g->position);
        float distance=length(offset);
        float closing=dot(offset,g->velocity)/fmaxf(distance,1);
        if (closing>1 && distance<CRUISE_GATE_CAPTURE_RADIUS+4*closing) return true;
    }
    return false;
}

bool score_step(Score *s,const Game *g,bool title,float dt,float played,const float durations[MUSIC_COUNT]) {
    bool initial=!s->initialized;
    if (initial) {
        s->track=SILENT;
        s->initialized=true;
    }
    bool field=!title && g->screen==FLIGHT && mining_field(g);
    if (!field) s->extracting=false;
    else for (int i=0;i<GUN_COUNT;i++)
        if (g->mining_beams[i].active && g->mining_beams[i].vein_contact) s->extracting=true;

    int mood=context(s,g,title,dt);
    bool changed=initial || mood!=s->mood;
    s->remaining-=played;
    // Let the cue finish naturally during a quick stop. Story beats
    // and launches take priority even when the station timer is pending.
    if (mood!=PORT) s->port_wait=0;
    else if (changed && !initial && s->mood!=MENU && s->mood!=PAUSED_MENU && s->mood!=ACTION && s->mood!=CRITICAL) {
        s->port_wait+=dt;
        if (s->port_wait<20) return false;
    }
    if (changed) {
        s->gap=0;
        s->mood=mood;
    } else {
        if (mood==QUIET) return false;
        if (s->gap>0) {
            s->gap-=dt;
            if (s->gap>0) return false;
            s->gap=0;
        } else {
            if (s->remaining>1.5f) return false;
            if (mood==FIELD || (mood==SPACE && field)) s->gap=10+(s->rotation++*7u)%16;
            else if (mood==SPACE || mood==PORT) s->gap=20+(s->rotation++*17u)%41;
        }
    }
    if (mood==SPACE && entering_gate(g)) {
        s->gap=.2f;
        if (s->track==SILENT || s->remaining>1.5f) return false;
    }
    Track next=s->gap>0 ? SILENT : choose(s,mood,g,changed);
    s->fade=mood==ACTION || mood==CRITICAL ? .55f : mood==QUIET ? (s->aftermath>0 ? 3.f : .4f) :
            mood==PORT ? 2.f : 1.5f;
    if (next==s->track && changed && !initial) return false;
    return play_track(s,next,durations);
}

#define CUE(x) (1u<<(x))
unsigned sound_events(const Game *old,const Game *g) {
    unsigned events=0;
    if (g->screen==BERTH && old->screen==BERTH) {
        if (g->credits!=old->credits) events|=CUE(g->credits>old->credits ? PAYOUT_SOUND : PURCHASE_SOUND);
        if (g->mining.ship==old->mining.ship && memcmp(g->loadout,old->loadout,sizeof(g->loadout))) events|=CUE(FIT_SOUND);
    }
    if (old->screen==FLIGHT && g->screen==BERTH && (g->cinematic.id==SCENE_DOCK || old->stage==TUG))
        events|=CUE(CAPTURE_SOUND);
    if (g->screen==BERTH && old->stage==TUG && old->tow_contract && g->credits>old->credits)
        events|=CUE(PAYOUT_SOUND);
    if (g->screen!=FLIGHT || old->screen!=FLIGHT) return events;
    if (g->shield<old->shield) {
        events|=CUE(SHIELD_HIT);
        if (g->shield<=0) events|=CUE(DEPLETED);
    }
    if (g->hull<old->hull) events|=CUE(HULL_HIT);
    if (g->gate_transit.active!=old->gate_transit.active)
        events|=g->gate_transit.active ? CUE(ENTERING)|CUE(GATE_IN) : CUE(GATE_OUT)|CUE(TRANSIT_DONE);
    if (g->stage==TUG && g->tug_lesson==TUG_SECURED && old->tug_lesson==TUG_LATCH) events|=CUE(LATCH_SOUND);
    if (docking_pending(g) && !docking_pending(old)) events|=CUE(REQUEST_OK);
    if (!docking_pending(g) && docking_pending(old))
        events|=CUE(g->cinematic.id==SCENE_ARRIVAL || g->cinematic.id==SCENE_DOCK ? CAPTURE_SOUND : REQUEST_CANCEL);
    if (g->kite_lock>=1 && old->kite_lock<1) events|=CUE(LOCK_SOUND);
    if (g->rounds<old->rounds) events|=CUE(LAUNCH_SOUND);
    for (int i=0;i<BOLT_COUNT;i++)
        if (g->bolts[i].hostile && g->bolts[i].guidance==-1 && g->bolts[i].remaining>0 && old->bolts[i].remaining<=0)
            events|=CUE(INCOMING);
    for (int i=0;i<GUN_COUNT;i++) {
        ItemId item=mounted_gun(g,i);
        if (g->gun_cooldown[i]>old->gun_cooldown[i] && (item==PULSE || item==NEEDLE))
            events|=CUE(item==PULSE ? PULSE_SOUND : NEEDLE_SOUND);
    }
    for (int i=0;i<ENEMY_COUNT;i++)
        if (old->enemies[i].alive && !g->enemies[i].alive && g->enemies[i].hull<=0 &&
            g->enemies[i].state!=ENEMY_DRIVEN_OFF) events|=CUE(EXPLOSION+i%4);
    if (g->mining.hold_full && !old->mining.hold_full) events|=CUE(FULL_SOUND);
    for (int i=0;i<MINING_ROCKS;i++)
        if (g->mining.hold[g->mining.ship].ore[i]>old->mining.hold[g->mining.ship].ore[i]) events|=CUE(ORE_SOUND);
    return events;
}
