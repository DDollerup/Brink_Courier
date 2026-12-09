#ifndef BRINK_SPEED_PARTICLES_H
#define BRINK_SPEED_PARTICLES_H

#include "mesh.h"

enum { SPEED_DUST_COUNT=60 };
typedef struct { Vec position; float age; } SpeedDust;
typedef struct {
    SpeedDust dust[SPEED_DUST_COUNT];
    Vec previous_position;
    uint32_t seed;
    float cruise,boost,gate;
} SpeedParticles;

void speed_particles_step(SpeedParticles *particles,const Game *g,float dt);
void speed_particles_draw(const SpeedParticles *particles,MeshScene *scene,Camera camera,Lens lens,const Game *g);

#endif
