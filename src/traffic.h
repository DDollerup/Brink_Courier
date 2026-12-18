#ifndef BRINK_TRAFFIC_H
#define BRINK_TRAFFIC_H

#include "game.h"

#define TRAFFIC_CONTACT_RANGE 14500.0f
#define TRAFFIC_RADAR_RANGE 5500.0f

static inline unsigned traffic_count(const Game *g) {
#ifdef BRINK_TRAFFIC_STRESS
    return TRAFFIC_SCHEDULE_COUNT+g->stress_traffic_count;
#else
    (void)g;
    return TRAFFIC_COUNT;
#endif
}

void traffic_step(Game *g,float dt);
const char *traffic_callsign(unsigned id);
const char *traffic_role(unsigned id);
bool traffic_nearby(const Game *g,unsigned id,float range);
const char *traffic_radio(Game *g);

#ifdef BRINK_TRAFFIC_STRESS
void traffic_stress_step(Game *g,Vec center,unsigned count,float seconds,float dt);
#endif

#endif
