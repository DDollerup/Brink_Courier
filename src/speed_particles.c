#include "speed_particles.h"
#include "mining.h"

#include <math.h>

static float random_unit(SpeedParticles *particles) {
    particles->seed=particles->seed*1664525u+1013904223u;
    return (particles->seed>>8)*(1.f/16777216);
}

static float ease(float start,float end,float value) {
    float t=clamp((value-start)/(end-start),0,1);
    return t*t*(3-2*t);
}

static void respawn(SpeedParticles *particles,SpeedDust *dust,Camera camera,float depth) {
    float x=(random_unit(particles)*2-1)*depth;
    float y=(random_unit(particles)*2-1)*depth*.58f;
    dust->position=add(camera.origin,add(scale(camera.forward,depth),
                       add(scale(camera.right,x),scale(camera.up,y))));
    dust->age=0;
}

void speed_particles_step(SpeedParticles *particles,const Game *g,float dt) {
    if (g->screen!=FLIGHT || g->cinematic.id!=SCENE_NONE || g->system_map) {
        particles->seed=0;
        return;
    }
    // Reset after loading, jumping or switching scenes. Gate travel itself is continuous.
    bool fresh=!particles->seed || length(sub(g->position,particles->previous_position))>600;
    if (fresh) *particles=(SpeedParticles){.seed=40471};
    particles->previous_position=g->position;
    float blend=dt/(.16f+dt);
    float gate=g->gate_transit.active ? ease(130,TUG_LANE_SPEED,g->speed) : 0;
    float cruise=g->cruising && !g->gate_transit.active ? ease(90,560,g->speed) : 0;
    particles->gate+=blend*(gate-particles->gate);
    particles->cruise+=blend*(cruise-particles->cruise);
    particles->boost+=blend*((g->boosting && !g->gate_transit.active ? 1.f : 0.f)-particles->boost);
    Camera camera=flight_camera(g);
    for (int i=0;i<SPEED_DUST_COUNT;i++) {
        SpeedDust *dust=&particles->dust[i];
        float reach=(i%2 ? 1650.f : 820.f)*(1+particles->gate);
        Vec offset=sub(dust->position,camera.origin);
        float depth=dot(offset,camera.forward);
        if (fresh || depth<100 || depth>reach*1.35f ||
            fabsf(dot(offset,camera.right))>reach*1.1f || fabsf(dot(offset,camera.up))>reach*.78f) {
            float start=fresh ? .24f : .52f;
            respawn(particles,dust,camera,reach*(start+(1-start)*random_unit(particles)));
        } else dust->age+=dt;
    }
}

static void draw_boost(const SpeedParticles *particles,MeshScene *scene,Camera camera,Lens lens,const Game *g) {
    if (particles->boost<.02f) return;
    // Exhaust positions from the Solid Craft hulls, in flight coordinates.
    Vec nozzle=g->stage==TUG ? vec(12,-1,-17) :
               g->mining.ship==PROSPECTOR_SHIP ? scale(vec(15.3f,-1.7f,-21.2f),MINER_SCALE) :
               g->mining.ship==DRIFTER_SHIP ? scale(vec(26,-1.2f,-25),MINER_SCALE) :
               scale(vec(18,1,-37),CUTTER_SCALE);
    Attitude body=bank_attitude(g->attitude,g->bank);
    Vec center=add(g->position,add(scale(body.up,nozzle.y),scale(body.forward,nozzle.z)));
    float trail_scale=g->stage!=TUG && g->mining.ship==COURIER_SHIP ? .12f : 1;
    Vec trail=scale(body.forward,-(12+35*particles->boost)*trail_scale);
    uint32_t tint=((uint32_t)(225*particles->boost)<<24)|0x00ffc57cu;
    for (int side=-1;side<=1;side+=2) {
        Vec head=add(center,scale(body.right,side*nozzle.x));
        mesh_draw_streak(scene,camera,lens,head,add(head,trail),tint);
    }
}

void speed_particles_draw(const SpeedParticles *particles,MeshScene *scene,Camera camera,Lens lens,const Game *g) {
    if (!particles->seed) return;
    float movement=ease(4,110,g->speed);
    float strength=movement*(.30f+.16f*particles->boost+.27f*particles->cruise+.40f*particles->gate);
    if (strength>.01f) {
        float stretch=.006f+.026f*particles->boost+.094f*particles->cruise+.050f*particles->gate;
        Vec trail=scale(g->velocity,stretch);
        // Mix toward blue in cruise and white-blue in a gate. Keep rings and weapon flashes brighter.
        unsigned red=(unsigned)(145+38*particles->gate-24*particles->cruise);
        unsigned green=(unsigned)(184+27*particles->gate+21*particles->cruise);
        unsigned blue=(unsigned)(203+50*particles->gate+40*particles->cruise);
        uint32_t color=(blue<<16)|(green<<8)|red;
        for (int i=0;i<SPEED_DUST_COUNT;i++) {
            const SpeedDust *dust=&particles->dust[i];
            Vec relative=sub(dust->position,camera.origin);
            float depth=dot(relative,camera.forward);
            if (depth<=100) continue;
            float x=fabsf(dot(relative,camera.right)/depth);
            float y=fabsf(dot(relative,camera.up)/depth)*1.75f;
            float edge=fmaxf(x,y);
            float fade=ease(.19f,.60f,edge)*ease(100,235,depth)*ease(0,.15f-.06f*particles->gate,dust->age);
            fade*=1-.63f*ease(420,2700,depth);
            unsigned alpha=(unsigned)(255*strength*fade);
            if (alpha>3)
                mesh_draw_streak(scene,camera,lens,dust->position,add(dust->position,trail),(alpha<<24)|color);
        }
    }
    draw_boost(particles,scene,camera,lens,g);
}
