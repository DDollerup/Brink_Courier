#include "game.h"
#include "mining.h"

#include <math.h>
#include <stddef.h>

#define PI 3.14159265359f
#define RADIANS_PER_DEGREE (PI/180)

const ShipSpec cutter_spec={"Kestrel Cutter",100,4.05f,1};
const ShipSpec raider_spec={"RAIDER INTERCEPTOR",78,5.6f,1.28f};

Vec ship_velocity_toward(Vec from,Vec to,float acceleration,float dt) {
    Vec delta=sub(to,from);
    float gap=length(delta);
    float step=acceleration*dt;
    return gap<=step ? to : add(from,scale(delta,step/gap));
}

float ship_thrust(const ShipSpec *ship,bool boost) {
    return ship->thrust*(boost ? 155 : 135);
}

float ship_boost_speed(float speed) { return speed*1.75f; }

bool ship_boost(float *energy,bool request,bool can_boost,float dt) {
    bool boost=request && can_boost && *energy>2;
    if (boost) *energy=fmaxf(0,*energy-31*dt);
    else if (!request) *energy=fminf(100,*energy+19*dt);
    return boost;
}

Vec aim_direction(const Game *g) {
    Attitude axes=g->attitude;
    return unit(add(axes.forward,add(scale(axes.right,.46f*g->aim_x),
                                    scale(axes.up,.34f*g->aim_y))));
}

Vec aim_reference(const Game *g) {
    return add(g->position,scale(aim_direction(g),420));
}

Vec flight_camera_origin(const Game *g) {
    float distance=g->stage!=TUG && g->mining.ship==COURIER_SHIP ? 13.6f : 136.f;
    float tow=g->stage==TUG ? g->tow_camera_blend : 0;
    // The tug is 36 m long, and the 86 m barge rides 62 m behind it.
    // Stay within one tug length of the normal view and lift above both hulls.
    Vec chase=tow>0 ? unit(add(scale(g->chase_forward,1-tow),scale(g->attitude.forward,tow)))
                    : g->chase_forward;
    Vec origin=sub(g->position,scale(chase,distance+30*tow));
    return add(origin,scale(g->attitude.up,distance*.25f+66*tow));
}

Attitude flight_camera_attitude(const Game *g) {
    float tow=g->stage==TUG ? g->tow_camera_blend : 0;
    if (tow==0) return g->attitude;
    Vec forward=unit(sub(g->attitude.forward,scale(g->attitude.up,.325f*tow)));
    Vec right=g->attitude.right;
    return (Attitude){forward,right,cross(forward,right)};
}

float flight_camera_aim_y(const Game *g) {
    return FLIGHT_AIM_Y+(g->stage==TUG ? 30*g->tow_camera_blend : 0);
}

bool flight_target_visible(const Game *g,Vec position) {
    Vec relative=sub(position,flight_camera_origin(g));
    Attitude view=flight_camera_attitude(g);
    float depth=dot(relative,view.forward);
    if (depth<=0) return false;
    float magnification=FLIGHT_FOCAL/fmaxf(depth,15);
    int x=FLIGHT_AIM_X+(int)clamp(dot(relative,view.right)*magnification,-8000,8000);
    int y=(int)flight_camera_aim_y(g)-(int)clamp(dot(relative,view.up)*magnification,-8000,8000);
    bool behind_map=g->local_map && x>=FLIGHT_LOCAL_MAP_X && y>=FLIGHT_LOCAL_MAP_Y &&
                    x<FLIGHT_LOCAL_MAP_X+FLIGHT_LOCAL_MAP_SIZE && y<FLIGHT_LOCAL_MAP_Y+FLIGHT_LOCAL_MAP_SIZE;
    return !behind_map && x>=82 && x<=878 && y>=120 && y<=385;
}

float ship_turn(Attitude *axes,Vec target,const ShipSpec *ship,float dt) {
    Vec rotation=cross(axes->forward,target);
    float sine=length(rotation);
    float cosine=dot(axes->forward,target);
    if (sine<.00001f && cosine>=0) return 0;
    Vec axis=sine<.00001f ? axes->up : scale(rotation,1/sine);
    float angle=atan2f(sine,cosine);
    float rate=angle*ship->turn_response;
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

static void steering(Game *g, Input in, const Vec *guide, float dt) {
    float magnitude=hypotf(in.x,in.y);
    float input_scale=.65f+.35f*fminf(magnitude,1);
    if (magnitude>1) input_scale/=magnitude;
    if (g->stage==TUG && g->tug_lesson>=TUG_DEPART && g->tug_lesson<=TUG_DOCK_APPROACH)
        input_scale*=.55f;
    float x=in.x*input_scale, y=in.y*input_scale*(g->invert_y?1:-1);
    if (in.aim_mode) {
        g->aim_only=!g->aim_only;
        if (!g->aim_only) g->aim_x=g->aim_y=0;
    }
    if (g->aim_only) {
        g->aim_x=clamp(g->aim_x+x*dt*2.15f,-1,1);
        g->aim_y=clamp(g->aim_y+y*dt*2.15f,-1,1);
    } else {
        float response=fminf(1,dt*14);
        g->aim_x+=(x-g->aim_x)*response;
        g->aim_y+=(y-g->aim_y)*response;
    }
    float lateral_rate=0;
    if (guide) {
        if (length(*guide)>.5f) lateral_rate=ship_turn(&g->attitude,unit(*guide),&cutter_spec,dt);
    } else if (!g->aim_only) {
        lateral_rate=ship_turn(&g->attitude,aim_direction(g),&cutter_spec,dt);
    }
    if (magnitude>.01f || hypotf(in.strafe,in.strafe_up)>.01f) g->idle_steering=0;
    else g->idle_steering=fminf(1,g->idle_steering+dt);
    if (!g->aim_only && g->idle_steering>=.40f) level_horizon(&g->attitude,dt);

    float bank=(-lateral_rate*13-in.strafe*12)*RADIANS_PER_DEGREE;
    g->bank+=(bank-g->bank)*fminf(1,dt*7);

    if (!g->aim_only || guide) {
        Vec nose=g->attitude.forward;
        Vec lagged=add(g->chase_forward,scale(sub(nose,g->chase_forward),fminf(1,dt*10)));
        g->chase_forward=dot(lagged,lagged)>.001f ? unit(lagged) : nose;
    }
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
}

static bool cruise_requested(const Game *g) { return g->cruising || g->cruise_charge>0; }

SelectAction select_gesture(SelectGesture *gesture,bool enabled,bool pressed,bool held,float dt) {
    if (!enabled) {
        *gesture=(SelectGesture){0};
        return SELECT_IDLE;
    }
    if (pressed) *gesture=(SelectGesture){.armed=true};
    if (!gesture->armed) return SELECT_IDLE;
    if (!held) {
        gesture->armed=false;
        return SELECT_TAP;
    }
    gesture->seconds+=dt;
    if (gesture->seconds<.5f) return SELECT_IDLE;
    gesture->armed=false;
    return SELECT_HOLD;
}

static void cancel_cruise(Game *g) {
    g->cruising=false;
    g->cruise_charge=0;
}

void vector_cancel(Game *g) {
    if (!g->vector_assist) return;
    g->vector_assist=false;
    cancel_cruise(g);
}

static bool vector_mode(Game *g,Input in,const VectorContact *contact,bool available,float dt) {
    bool manual=in.brake || in.reverse || in.faster ||
                (in.aim_mode && !g->aim_only) || hypotf(in.x,in.y)>.12f ||
                hypotf(in.strafe,in.strafe_up)>.12f;
    if (!available || manual) vector_cancel(g);
    if (in.brake || in.reverse || in.faster) {
        cancel_cruise(g);
    } else if (in.assist && available && !manual) {
        bool engage=!g->vector_assist;
        if (!g->cruising) cancel_cruise(g);
        g->vector_assist=engage;
    } else if (in.cruise && (!available || !manual)) {
        bool engage=!cruise_requested(g) || (available && !g->vector_assist);
        g->vector_assist=available;
        cancel_cruise(g);
        if (engage) g->cruise_charge=CRUISE_SPOOL_SECONDS;
    }
    if (g->vector_assist && length(sub(contact->point,g->position))<fmaxf(950,contact->radius+450))
        cancel_cruise(g);
    if (g->cruise_charge>0) {
        g->cruise_charge=fmaxf(0,g->cruise_charge-dt);
        if (g->cruise_charge==0) g->cruising=true;
    }
    return g->vector_assist;
}

static Vec vector_velocity(Vec position,const VectorContact *contact,float limit) {
    Vec delta=sub(contact->point,position);
    float distance=length(delta);
    float closing;
    if (contact->speed_limit>0) {
        float entry=contact->speed_limit*.8f;
        closing=sqrtf(entry*entry+130*fmaxf(0,distance-contact->radius));
        closing=fminf(closing,distance*1.35f);
    } else {
        closing=fminf(sqrtf(100*distance), distance*1.35f);
    }
    Vec requested=add(contact->velocity,scale(unit(delta),closing));
    float speed=length(requested);
    return speed>limit ? scale(requested,limit/speed) : requested;
}

void flight_maneuver(Game *g, Input in, float dt) {
    bool docking=g->handoff==SCENE_DOCK;
    if (docking) {
        in.brake=true;
        in.up=in.down=in.hold_up=in.hold_down=false;
    }
    VectorContact contact={0};
    bool available=vector_contact(g,&contact);
    bool guided=vector_mode(g,in,&contact,available,dt);
    bool towing=g->stage==TUG && g->tug_lesson>=TUG_DEPART && g->tug_lesson<=TUG_DOCK_APPROACH;
    bool freight_cruise=chapter_freight_tow(g) && g->tug_lesson==TUG_GATE_ENTRY;
    const float assist_acceleration=towing ? (freight_cruise && (g->cruising || g->speed>62) ? 75 : 22) : 115;
    if (guided && clear_plover_approach(g,&contact,assist_acceleration)) cancel_cruise(g);
    const float maximum=towing ? 61.5f : g->mining.ship!=COURIER_SHIP ?
                        mining_hulls[g->mining.ship].speed : items[g->loadout[DRIVE]].power;
    const float cruise_speed=(1000.0f/1.5f)*(freight_cruise ? 1 : maximum/items[STOCK_DRIVE].power);
    const float assist_limit=g->cruising ? cruise_speed : maximum*.85f;
    Vec automatic=guided ? vector_velocity(g->position,&contact,assist_limit) : vec(0,0,0);
    steering(g,in,guided ? &automatic : NULL,dt);
    throttle(g,in,dt);

    bool boost=ship_boost(&g->energy,in.faster,!in.brake && !in.reverse,dt);
    g->boosting=boost && !guided;

    float demand=maximum*g->throttle;
    if (g->cruising) demand=cruise_speed;
    if (boost) demand=ship_boost_speed(maximum);
    if (in.reverse) demand=-maximum*.32f;
    if (in.brake) {
        g->velocity=ship_velocity_toward(g->velocity,vec(0,0,0),docking ? 520 : towing ? 38 : 185,dt);
    } else if (guided) {
        g->velocity=ship_velocity_toward(g->velocity,automatic,assist_acceleration,dt);
    } else {
        Vec requested=scale(g->attitude.forward,demand);
        if (!g->cruising) {
            Vec strafe=add(scale(g->attitude.right,in.strafe),scale(g->attitude.up,in.strafe_up));
            requested=add(requested,scale(strafe,(towing ? 20 : 48)/fmaxf(1,length(strafe))));
        }
        g->velocity=ship_velocity_toward(g->velocity,requested,towing && !boost ? 22 : ship_thrust(&cutter_spec,boost),dt);
    }
    g->speed=length(g->velocity);
    g->position=add(g->position,scale(g->velocity,dt));
}
