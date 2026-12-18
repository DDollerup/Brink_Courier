#include "cutscene_view.h"

#include <math.h>

typedef struct {
    MeshScene *scene;
    Camera camera;
    Lens lens;
} ShotView;

static Vec sweep(Vec from,Vec to,float progress) {
    return add(from,scale(sub(to,from),progress));
}

static ShotView frame(MeshScene *scene,Vec eye,Vec target,float focal) {
    Vec look=sub(target,eye);
    float yaw=atan2f(look.x,look.z);
    float pitch=atan2f(look.y,hypotf(look.x,look.z));
    ShotView shot={.scene=scene,
                   .camera={eye,forward(yaw,pitch),right_axis(yaw),up_axis(yaw,pitch)},
                   .lens={240,118,focal,0,24,SCENE_WIDTH,200}};
    mesh_draw_distant_sector(scene,shot.camera,shot.lens);
    return shot;
}

static void actor(ShotView shot,MeshId mesh,Vec pos,float yaw,float pitch,float roll,float size) {
    mesh_draw(shot.scene,mesh,shot.camera,shot.lens,pos,yaw,pitch,roll,size);
}

static void courier(ShotView shot,const Game *g,Vec position,Attitude axes,float bank) {
    Game ship=*g;
    ship.position=position;
    ship.attitude=axes;
    ship.bank=bank;
    Vec aim=add(position,scale(axes.forward,420));
    mesh_draw_cutter(shot.scene,shot.camera,shot.lens,&ship,CUTTER_SCALE,aim);
}

static SceneFlash scene_light(ShotView view,Vec position,int size) {
    Vec offset=sub(position,view.camera.origin);
    float depth=dot(offset,view.camera.forward);
    if (depth<8) return (SceneFlash){0};
    float focal=2*view.lens.focal/depth;
    return (SceneFlash){
        .x=(int)(2*view.lens.x+dot(offset,view.camera.right)*focal),
        .y=(int)(2*view.lens.y-dot(offset,view.camera.up)*focal),
        .size=size,
    };
}

static void tug_shot(MeshScene *scene,const Game *g,float t) {
    Vec tug=add(g->position,vec(5-10*t,0,45-45*t));
    Vec lighter=g->barge;
    Vec eye=sweep(vec(-283,112,685),vec(-224,72,626),t);
    Vec target=sweep(lighter,tug,.45f);
    ShotView view=frame(scene,eye,target,210);
    mesh_draw_breakwater(scene,view.camera,view.lens,tug_pickup);
    actor(view,LIGHTER_MESH,lighter,0,0,0,1);
    actor(view,TUG_MESH,tug,3.14159265f,0,0,1);
}

static void handoff_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    if (shot==1) {
        Vec ship=add(g->station,vec(0,0,66));
        Vec eye=add(ship,sweep(vec(-10,10,5),vec(-9,9,4),t));
        Vec repair=add(ship,vec(-.25f,.48f,-.5f));
        ShotView view=frame(scene,eye,repair,242);
        mesh_draw_breakwater(scene,view.camera,view.lens,g->station);
        courier(view,g,ship,attitude_at(0,0),0);
        return;
    }
    Vec lighter=add(g->station,sweep(vec(-51,28,318),vec(-45,28,272),t));
    Vec tug=add(lighter,vec(-47,0,9));
    Vec eye=add(lighter,sweep(vec(-163,59,157),vec(-137,49,139),t));
    ShotView view=frame(scene,eye,sweep(lighter,tug,.35f),205);
    mesh_draw_breakwater(scene,view.camera,view.lens,g->station);
    actor(view,LIGHTER_MESH,lighter,0,0,0,1);
    actor(view,TUG_MESH,tug,3.14159265f,0,0,1);
}

static SceneEffects powerup_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    Vec ship=add(g->station,vec(0,0,77));
    Vec eye=shot==0 ? sweep(vec(-14,8,12),vec(-12,7,11),t) :
                      sweep(vec(-2,5,-15),vec(-1,4,-13),t);
    ShotView view=frame(scene,add(ship,eye),ship,201);
    mesh_draw_breakwater(scene,view.camera,view.lens,g->station);
    courier(view,g,ship,attitude_at(0,0),0);
    SceneEffects effects={0};
    for (unsigned side=0;side<2;side++) {
        float s=side==0 ? -1 : 1;
        if (shot>0 || t>.16f+.33f*side)
            effects.lights[side]=scene_light(view,add(ship,vec(1.67f*s,.26f,-1.04f)),22);
        if (shot>0) {
            int flare=31+(int)(7*sinf(t*13));
            effects.lights[side+2]=scene_light(view,add(ship,vec(.86f*s,.05f,-1.75f)),flare);
        }
    }
    return effects;
}

static void launch_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    Vec station=g->station;
    Vec ship=shot==0 ? add(station,vec(0,0,22+72*t))
                    : sweep(add(station,vec(0,0,94)),g->position,t);
    Vec eye,target;
    if (shot==0) {
        eye=add(station,sweep(vec(-236,92,209),vec(-182,65,215),t));
        target=add(station,vec(1,5,50));
    } else {
        eye=add(ship,sweep(vec(17,7,13),vec(14,9,8),t));
        target=add(ship,vec(0,0,1.3f));
    }
    ShotView view=frame(scene,eye,target,234);
    mesh_draw_breakwater(scene,view.camera,view.lens,station);
    courier(view,g,ship,attitude_at(0,0),-.08f*(1-t));
    actor(view,BEACON_MESH,g->beacon,0,0,0,.8f);
}

static SceneFlash ambush_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    Vec barge=g->barge;
    Vec heading=g->barge_course;
    Vec flank=vec(heading.z,0,-heading.x);
    float yaw=atan2f(heading.x,heading.z);
    Vec eye,target;
    if (shot==0) {
        eye=add(barge,sweep(vec(130,660,-1570),vec(245,535,-1360),t));
        target=barge;
    } else {
        eye=add(barge,add(scale(flank,-310+40*t),vec(0,122,-303+40*t)));
        target=sweep(add(barge,vec(0,10,57)),add(barge,vec(0,22,82)),t);
    }
    ShotView view=frame(scene,eye,target,shot==0?230:216);
    actor(view,BARGE_MESH,barge,yaw,0,0,1);
    for (int i=1;i<ENEMY_COUNT;i++) {
        const Enemy *raider=&g->enemies[i];
        if (raider->alive)
            actor(view,RAIDER_MESH,raider->position,raider->yaw,raider->pitch,raider->bank,RAIDER_SCALE);
    }
    courier(view,g,g->position,g->attitude,g->bank);
    // Hits are story effects. The hauler enters gameplay with its original hull.
    float pulse=fmodf(t*3.1f+.18f,1);
    if (pulse>.24f) return (SceneFlash){0};
    Vec hit=add(barge,add(scale(flank,83),vec(0,13,-28)));
    return scene_light(view,hit,(int)(15+28*pulse/.24f));
}

static void recorder_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    Vec lock=add(g->barge,add(scale(freighter_attitude(g).right,72),vec(0,-32,-176)));
    Vec canister=sweep(lock,g->cargo,t);
    Vec eye,target;
    if (shot==0) {
        eye=add(g->barge,sweep(vec(241,86,-341),vec(205,61,-308),t));
        target=lock;
    } else {
        eye=add(canister,sweep(vec(-84,34,-65),vec(-67,28,-51),t));
        target=canister;
    }
    ShotView view=frame(scene,eye,target,shot==0?196:230);
    float yaw=atan2f(g->barge_course.x,g->barge_course.z);
    actor(view,BARGE_MESH,g->barge,yaw,0,0,1);
    if (shot==1) actor(view,CACHE_MESH,canister,.4f+1.4f*t,.16f,.3f*t,1);
}

static void dock_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    Vec station=g->station;
    Vec ship=add(station,vec(0,0,shot==0 ? 90-48*t : 42-45*t));
    Vec eye=shot==0 ? add(station,sweep(vec(105,54,170),vec(88,43,142),t))
                    : add(ship,sweep(vec(16,8,23),vec(11,5,16),t));
    Vec target=shot==0 ? sweep(ship,station,.6f) : add(ship,vec(0,0,-2));
    ShotView view=frame(scene,eye,target,shot==0?215:221);
    mesh_draw_breakwater(scene,view.camera,view.lens,station);
    courier(view,g,ship,attitude_at(3.14159265f,0),0);
}

static void report_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    Vec station=g->station;
    Vec recorder=add(station,vec(20,14,43));
    Vec eye=shot==0 ? add(recorder,sweep(vec(53,38,62),vec(43,31,57),t))
                    : add(station,sweep(vec(-178,100,129),vec(-216,114,154),t));
    Vec target=shot==0 ? recorder : add(station,vec(0,15,37));
    ShotView view=frame(scene,eye,target,shot==0?238:208);
    mesh_draw_breakwater(scene,view.camera,view.lens,station);
    if (shot==0) actor(view,CACHE_MESH,recorder,.32f+.68f*t,.15f,0,1);
    else courier(view,g,add(station,vec(-5,0,60)),attitude_at(0,0),0);
}

typedef struct {
    Vec model_origin, mouth, outward;
    PortModel model;
    float camera_side;
} PortShot;

static PortShot port_shot_geometry(const Game *g) {
    if (g->port_scene_site==MAP_MINING_STATION) {
        Vec port=system_sites[MAP_MINING_STATION].position;
        return (PortShot){port,station_port_mouth(g),vec(0,0,1),PORT_CINDER,-1};
    }
    if (g->port_scene_site==MAP_KILN)
        return (PortShot){station_port_mouth(g),station_port_mouth(g),vec(0,0,1),PORT_KILN,-1};
    return (PortShot){g->station,station_port_mouth(g),vec(0,0,1),PORT_BREAKWATER,1};
}

static Attitude point_camera(Vec eye,Vec target) {
    Vec look=sub(target,eye);
    return attitude_at(atan2f(look.x,look.z),atan2f(look.y,hypotf(look.x,look.z)));
}

static Camera departure_camera(const Game *g,PortShot port,float t) {
    Camera chase=flight_camera(g);
    Vec up=vec(0,1,0), side=cross(up,port.outward);
    float angle=2.62f*(1-t);
    float opening_depth=g->mining.ship==DRIFTER_SHIP ? 132 : 108;
    float distance=opening_depth+(136-opening_depth)*t;
    Vec around=sub(scale(side,port.camera_side*sinf(angle)),scale(port.outward,cosf(angle)));
    float framing=g->mining.ship==COURIER_SHIP ? .13f : 1;
    Vec eye=add(g->position,scale(add(scale(around,distance),vec(0,42-8*t,0)),framing));
    // Transfer to the current in-flight camera, including its chase lag.
    float settle=clamp((t-.72f)/.28f,0,1);
    eye=sweep(eye,chase.origin,settle);
    Vec target=sweep(add(g->position,vec(0,13*framing,0)),
                     add(chase.origin,scale(chase.forward,260*framing)),t);
    Attitude axes=point_camera(eye,target);
    return (Camera){.origin=eye,.forward=axes.forward,.right=axes.right,.up=axes.up};
}

static Camera arrival_camera(Game *ship,PortShot port,float t) {
    Vec outside=port.outward, side=cross(vec(0,1,0),outside);
    Vec end=sub(port.mouth,scale(outside,8));
    ship->position=sweep(ship->position,end,t);
    bool cutter=ship->mining.ship==COURIER_SHIP;
    float distance=cutter ? 15+8*(1-t) : 88+57*(1-t);
    Vec offset=add(scale(outside,distance),
                   add(scale(side,port.camera_side*(cutter ? 4+4*(1-t) : 35-22*t)),
                       vec(0,cutter ? 4+2*(1-t) : 28-13*t,0)));
    Vec eye=add(ship->position,offset);
    Vec target=add(ship->position,add(scale(outside,cutter ? -2.5f : -10),
                                     vec(0,cutter ? 1 : 4,0)));
    Attitude axes=point_camera(eye,target);
    return (Camera){.origin=eye,.forward=axes.forward,.right=axes.right,.up=axes.up};
}

static void port_shot(MeshScene *scene,const Game *g,float t,float progress,bool background_only) {
    PortShot port=port_shot_geometry(g);
    Game ship=*g;
    bool leaving=g->cinematic.id==SCENE_DEPARTURE;
    Camera camera=leaving ? departure_camera(g,port,t) : arrival_camera(&ship,port,t);
    Lens lens={FLIGHT_AIM_X*.5f,FLIGHT_AIM_Y*.5f,FLIGHT_FOCAL*.5f,0,0,SCENE_WIDTH,SCENE_HEIGHT};
    unsigned frame=PORT_FRAMES;
    if (!leaving && port.model!=PORT_KILN) {
        unsigned path=(port.model==PORT_CINDER ? 2 : 0)+(g->mining.ship!=COURIER_SHIP);
        frame=path*(ARRIVAL_STEPS+1)+(unsigned)(progress*ARRIVAL_STEPS+.5f);
    } else if (leaving && port.model==PORT_CINDER) {
        // The launch is scripted until the chase camera takes over. The
        // stationary fade shares one frame, then flight advances at 60 Hz.
        unsigned tick=(unsigned)(g->cinematic.elapsed*60+.5f);
        unsigned fade=(unsigned)(PORT_SCENE_FADE_SECONDS*60+.5f);
        unsigned sample=tick<fade ? 0 : tick-fade+1;
        unsigned path=g->mining.ship;
        if (path==COURIER_SHIP && g->loadout[DRIVE]==COURIER_DRIVE) path=MINING_SHIP_COUNT;
        if (sample<DEPARTURE_FRAMES) frame=ARRIVAL_FRAMES+path*DEPARTURE_FRAMES+sample;
    }
    if (background_only || !mesh_begin_port_frame(scene,frame)) {
        mesh_begin_flight(scene,camera,lens);
        mesh_draw_distant_sector(scene,camera,lens);
        if (port.model==PORT_CINDER)
            mesh_draw_mining_station(scene,camera,lens,port.model_origin);
        else if (port.model==PORT_KILN) mesh_draw(scene,KILN_DEPOT_MESH,camera,lens,port.model_origin,0,0,0,1);
        else mesh_draw_breakwater(scene,camera,lens,port.model_origin);
    }
    if (background_only) return;
    mesh_draw_player(scene,camera,lens,&ship,ship_model_scale(&ship),aim_reference(&ship));
}

void draw_port_background(MeshScene *scene,const Game *game,float progress) {
    port_shot(scene,game,progress*progress*(3-2*progress),progress,true);
}

SceneEffects cutscene_world(MeshScene *scene,const Game *game) {
    const SceneCue *cue=cutscene_cue(&game->cinematic);
    if (!cue) return (SceneEffects){0};
    float progress=clamp(cutscene_shot_progress(&game->cinematic),0,1);
    float t=progress*progress*(3-2*progress);
    if (game->cinematic.id==SCENE_DEPARTURE || game->cinematic.id==SCENE_ARRIVAL) {
        port_shot(scene,game,t,progress,false);
        return (SceneEffects){0};
    }
    mesh_scene_clear(scene);
    switch (game->cinematic.id) {
        case SCENE_TUG: tug_shot(scene,game,t); break;
        case SCENE_TUG_HANDOFF: handoff_shot(scene,game,cue->shot,t); break;
        case SCENE_LAUNCH: launch_shot(scene,game,cue->shot,t); break;
        case SCENE_POWERUP: return powerup_shot(scene,game,cue->shot,t);
        case SCENE_AMBUSH: return (SceneEffects){.impact=ambush_shot(scene,game,cue->shot,t)};
        case SCENE_RECORDER: recorder_shot(scene,game,cue->shot,t); break;
        case SCENE_DOCK: dock_shot(scene,game,cue->shot,t); break;
        case SCENE_REPORT: report_shot(scene,game,cue->shot,t); break;
        default: break;
    }
    return (SceneEffects){0};
}
