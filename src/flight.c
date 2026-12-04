#include "game.h"

#include <math.h>

#define PI 3.14159265359f
#define RADIANS_PER_DEGREE (PI/180)

static Vec slide_toward(Vec from, Vec to, float step) {
    Vec delta=sub(to,from);
    float gap=length(delta);
    return gap<=step ? to : add(from,scale(delta,step/gap));
}

Vec aim_direction(const Game *g) {
    Attitude axes=g->attitude;
    return unit(add(axes.forward,add(scale(axes.right,.46f*g->aim_x),
                                    scale(axes.up,.34f*g->aim_y))));
}

static float turn_toward(Attitude *axes, Vec target,float dt) {
    Vec rotation=cross(axes->forward,target);
    float sine=length(rotation);
    if (sine<.00001f) return 0;
    Vec axis=scale(rotation,1/sine);
    float angle=atan2f(sine,dot(axes->forward,target));
    float rate=angle*4.05f;
    float step=fminf(angle,rate*dt);
    Vec tangent=cross(axis,axes->forward);
    float lateral_rate=dot(tangent,axes->right)*rate;
    float cs=cosf(step),sn=sinf(step);
    Vec nose=add(scale(axes->forward,cs),scale(tangent,sn));
    Vec right=add(add(scale(axes->right,cs),scale(cross(axis,axes->right),sn)),
                  scale(axis,dot(axis,axes->right)*(1-cs)));

    // Carry the local up axis through the turn, including past both vertical poles.
    axes->forward=unit(nose);
    axes->up=unit(cross(axes->forward,right));
    axes->right=cross(axes->up,axes->forward);
    return lateral_rate;
}

static void level_horizon(Attitude *axes,float dt) {
    Vec world_up=vec(0,1,0);
    Vec projected=sub(world_up,scale(axes->forward,dot(world_up,axes->forward)));
    float horizon=length(projected);
    // Fade out around vertical, where a world-up roll target has no unique direction.
    float support=clamp((horizon-.14f)/.22f,0,1);
    if (support<=0) return;
    Vec up=scale(projected,1/horizon);
    float side=dot(up,axes->right),alignment=dot(up,axes->up);
    // Pick a stable turn direction when starting exactly upside down.
    if (fabsf(side)<.00001f && alignment<0) side=.00001f;
    float angle=atan2f(side,alignment);
    float limit=fminf(fabsf(angle),1.55f*dt*support);
    float step=clamp(angle*2.7f*dt*support,-limit,limit);
    float cs=cosf(step),sn=sinf(step);
    axes->up=unit(add(scale(axes->up,cs),scale(axes->right,sn)));
    axes->right=cross(axes->up,axes->forward);
}

static void steering(Game *g, Input in, float dt) {
    float magnitude=hypotf(in.x,in.y);
    float input_scale=.65f+.35f*fminf(magnitude,1);
    if (magnitude>1) input_scale/=magnitude;
    float x=in.x*input_scale, y=in.y*input_scale*(g->invert_y?1:-1);
    float response=fminf(1,dt*14);
    g->aim_x+=(x-g->aim_x)*response;
    g->aim_y+=(y-g->aim_y)*response;
    if (in.aim_mode) g->aim_only=!g->aim_only;
    float lateral_rate=0;
    if (!g->aim_only) lateral_rate=turn_toward(&g->attitude,aim_direction(g),dt);
    if (magnitude>.01f || fabsf(in.strafe)>.01f) g->idle_steering=0;
    else g->idle_steering=fminf(1,g->idle_steering+dt);
    if (g->idle_steering>=.40f) level_horizon(&g->attitude,dt);

    float bank=(-lateral_rate*13-in.strafe*12)*RADIANS_PER_DEGREE;
    g->bank+=(bank-g->bank)*fminf(1,dt*7);

    Vec nose=g->attitude.forward;
    Vec lagged=add(g->chase_forward,scale(sub(nose,g->chase_forward),fminf(1,dt*10)));
    g->chase_forward=dot(lagged,lagged)>.001f ? unit(lagged) : nose;
    if (!g->aim_only && magnitude>.24f) g->steering_learned=true;
}

static void throttle(Game *g, Input in, float dt) {
    int pressed=(int)in.up-(int)in.down;
    int held=(int)in.hold_up-(int)in.hold_down;
    if (pressed || !held) {
        g->throttle_repeat=.29f;
    } else {
        g->throttle_repeat-=dt;
        if (g->throttle_repeat<=0) {
            pressed=held;
            g->throttle_repeat=.10f;
        }
    }
    g->throttle=clamp(g->throttle+.2f*pressed,0,1);
    if (g->throttle>=.49f) g->thrust_learned=true;
}

static bool cruise_requested(const Game *g) { return g->cruising || g->cruise_charge>0; }

void flight_maneuver(Game *g, Input in, float dt) {
    steering(g,in,dt);
    throttle(g,in,dt);

    if (in.drift) g->drifting=!g->drifting;
    if (in.brake || in.reverse || in.faster || (in.drift && g->drifting)) {
        g->cruising=false;
        g->cruise_charge=0;
    } else if (in.cruise) {
        bool engage=!cruise_requested(g);
        g->drifting=false;
        g->cruising=false;
        g->cruise_charge=engage?1.6f:0;
    }
    if (g->cruise_charge>0) {
        g->cruise_charge=fmaxf(0,g->cruise_charge-dt);
        if (g->cruise_charge==0) g->cruising=true;
    }

    bool boost=in.faster && !in.brake && !in.reverse && g->energy>2;
    if (boost) {
        g->energy=fmaxf(0,g->energy-31*dt);
        g->boosted=true;
        g->drifting=false;
    } else if (!in.faster) {
        g->energy=fminf(100,g->energy+19*dt);
    }

    const float maximum=items[g->loadout[DRIVE]].power;
    float demand=maximum*g->throttle;
    if (g->cruising) demand=maximum*2.7f;
    if (boost) demand=maximum*1.75f;
    if (in.reverse) {
        demand=-maximum*.32f;
        g->drifting=false;
    }
    if (in.brake) {
        g->velocity=slide_toward(g->velocity,vec(0,0,0),185*dt);
    } else if (!g->drifting) {
        Vec requested=scale(g->attitude.forward,demand);
        if (!g->cruising) requested=add(requested,scale(g->attitude.right,in.strafe*48));
        g->velocity=slide_toward(g->velocity,requested,(boost?155:135)*dt);
    }
    g->speed=length(g->velocity);
    g->position=add(g->position,scale(g->velocity,dt));
}
