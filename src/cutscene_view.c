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

static void launch_shot(MeshScene *scene,const Game *g,unsigned shot,float t) {
    Vec station=g->station;
    Vec ship=shot==0 ? add(station,vec(0,0,22+72*t))
                    : sweep(add(station,vec(0,0,94)),g->position,t);
    Vec eye,target;
    if (shot==0) {
        eye=add(station,sweep(vec(-236,92,209),vec(-182,65,215),t));
        target=add(station,vec(1,5,50));
    } else {
        eye=add(ship,sweep(vec(126,46,87),vec(106,62,47),t));
        target=add(ship,vec(0,0,13));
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
        eye=add(barge,add(scale(flank,410-72*t),vec(0,158-24*t,-375)));
        target=add(barge,vec(0,9,36));
    } else {
        eye=add(barge,add(scale(flank,-310+40*t),vec(0,122,-303+40*t)));
        target=sweep(add(barge,vec(0,10,57)),add(barge,vec(0,22,82)),t);
    }
    ShotView view=frame(scene,eye,target,shot==0?230:216);
    actor(view,BARGE_MESH,barge,yaw,0,0,1);
    for (int i=1;i<ENEMY_COUNT;i++) {
        const Enemy *raider=&g->enemies[i];
        float closing=shot==0 ? 1-.55f*t : .45f*(1-t);
        Vec approach=add(scale(heading,110),scale(flank,i==1?-50:60));
        Vec pos=add(raider->position,scale(approach,closing));
        Vec attack=sub(barge,pos);
        float attack_yaw=atan2f(attack.x,attack.z);
        actor(view,RAIDER_MESH,pos,attack_yaw,-.08f,(i==1?.24f:-.17f)*closing,RAIDER_SCALE);
    }
    courier(view,g,g->position,g->attitude,g->bank);
    // Hits are story effects. The hauler enters gameplay with its original hull.
    float pulse=fmodf(t*3.1f+.18f,1);
    if (pulse>.24f) return (SceneFlash){0};
    Vec hit=add(barge,add(scale(flank,83),vec(0,13,-28)));
    Vec offset=sub(hit,eye);
    float distance=dot(offset,view.camera.forward);
    if (distance<8) return (SceneFlash){0};
    float focal=2*view.lens.focal/distance;
    return (SceneFlash){
        .x=(int)(2*view.lens.x+dot(offset,view.camera.right)*focal),
        .y=(int)(2*view.lens.y-dot(offset,view.camera.up)*focal),
        .size=(int)(15+28*pulse/.24f),
    };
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
    Vec ship=add(station,vec(0,0,shot==0 ? 184-83*t : 101-77*t));
    Vec eye=shot==0 ? add(station,sweep(vec(213,84,255),vec(187,66,249),t))
                    : add(station,sweep(vec(99,28,133),vec(89,13,105),t));
    Vec target=shot==0 ? sweep(ship,station,.6f) : add(station,vec(0,0,34-20*t));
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

SceneFlash cutscene_world(MeshScene *scene,const Game *game) {
    const SceneCue *cue=cutscene_cue(&game->cinematic);
    if (!cue) return (SceneFlash){0};
    float t=clamp(cutscene_shot_progress(&game->cinematic),0,1);
    t=t*t*(3-2*t);
    mesh_scene_clear(scene);
    switch (game->cinematic.id) {
        case SCENE_LAUNCH: launch_shot(scene,game,cue->shot,t); break;
        case SCENE_AMBUSH: return ambush_shot(scene,game,cue->shot,t);
        case SCENE_RECORDER: recorder_shot(scene,game,cue->shot,t); break;
        case SCENE_DOCK: dock_shot(scene,game,cue->shot,t); break;
        case SCENE_REPORT: report_shot(scene,game,cue->shot,t); break;
        default: break;
    }
    return (SceneFlash){0};
}
