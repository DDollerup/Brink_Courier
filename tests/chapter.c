#include "checkpoint.h"
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Line %d: %s\n",__LINE__,#condition); exit(1); } } while (0)

static void tick(Game *g, Input in) { game_step(g,in,1.0f/60); }

static void exit_scene(Game *g, SceneId id, bool skip) {
    CHECK(g->cinematic.id==id);
    Stage stage=g->stage;
    Screen screen=g->screen;
    Vec position=g->position, barge=g->barge;
    float speed=g->speed, hull=g->hull, escort=g->escort_health;
    int credits=g->credits;
    if (skip) {
        tick(g,(Input){.back=true,.accept=true,.fire=true});
    } else {
        for (int i=0;i<60*20 && g->cinematic.id!=SCENE_NONE;i++) tick(g,(Input){0});
    }
    CHECK(g->cinematic.id==SCENE_NONE && g->stage==stage && g->screen==screen);
    CHECK(g->position.x==position.x && g->position.y==position.y && g->position.z==position.z);
    CHECK(g->barge.x==barge.x && g->barge.y==barge.y && g->barge.z==barge.z);
    CHECK(g->speed==speed && g->hull==hull && g->escort_health==escort && g->credits==credits);
}

static Input steer(const Game *g,Vec destination) {
    Vec d=sub(destination,g->position);
    float ahead=dot(d,g->attitude.forward);
    float right=dot(d,g->attitude.right),up=dot(d,g->attitude.up);
    float yaw=atan2f(right,ahead);
    float pitch=atan2f(up,hypotf(right,ahead));
    return (Input){.x=clamp(yaw*5,-1,1),.y=-clamp(pitch*5,-1,1)};
}

static void approach(Game *g, Vec pos, float range) {
    for (int frame=0;frame<60*90 && length(sub(pos,g->position))>range;frame++) {
        Input in=steer(g,pos);
        in.brake=fabsf(in.x)>.7f || fabsf(in.y)>.7f;
        in.up=g->throttle<.57f;
        tick(g,in);
    }
    CHECK(length(sub(pos,g->position))<=range);
}

int main(void) {
    Game loadout;
    game_new(&loadout);
    loadout.focus=7;
    tick(&loadout,(Input){.accept=true});
    CHECK(loadout.credits==26 && spare_guns(&loadout,KITE)==1 && mounted_gun(&loadout,2)==EMPTY);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==KITE && loadout.guns_enabled==7);
    tick(&loadout,(Input){.down=true,.accept=true});
    CHECK(loadout.rounds==1 && loadout.credits==14);
    tick(&loadout,(Input){.aim_mode=true,.alternate=true});
    CHECK(mounted_gun(&loadout,2)==EMPTY && spare_guns(&loadout,KITE)==1 && loadout.guns_enabled==3);
    tick(&loadout,(Input){.drift=true,.up=true,.alternate=true});
    CHECK(loadout.credits==46 && spare_guns(&loadout,KITE)==0 && loadout.rounds==1);
    loadout.credits=215;
    loadout.focus=3;
    tick(&loadout,(Input){.accept=true});
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE);
    loadout.focus=7;
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE && spare_guns(&loadout,KITE)==1);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==KITE && spare_guns(&loadout,NEEDLE)==1);
    loadout.focus=3;
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE && spare_guns(&loadout,KITE)==1 && loadout.credits==11);

    Game g;
    game_new(&g);
    tick(&g,(Input){.down=true});
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==90);
    tick(&g,(Input){.up=true});
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==FLIGHT && g.stage==CONTROLS && g.cinematic.id==SCENE_LAUNCH);
    tick(&g,(Input){.pause=true});
    float elapsed=g.cinematic.elapsed;
    tick(&g,(Input){.accept=true,.faster=true,.up=true});
    CHECK(g.cinematic.paused && g.cinematic.elapsed==elapsed && g.cinematic.cue==0);
    CHECK(g.throttle==.30f && !g.boosted);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true,.fire=true});
    CHECK(g.cinematic.cue==1 && g.trace_time==0);
    exit_scene(&g,SCENE_LAUNCH,false);
    tick(&g,(Input){.x=.5f,.faster=true,.up=true});
    CHECK(g.stage==BEACON);
    approach(&g,g.beacon,106);
    CHECK(g.stage==TRACK && g.enemies[0].alive);
    tick(&g,(Input){.accept=true,.fire=true});
    for (int n=0;n<100 && g.stage==TRACK;n++) tick(&g,(Input){.brake=true,.fire=true});
    CHECK(g.stage==DEFEND && g.enemies[1].alive && g.enemies[2].alive);
    exit_scene(&g,SCENE_AMBUSH,true);
    tick(&g,(Input){.pause=true});
    float speed=g.speed;
    tick(&g,(Input){.faster=true});
    CHECK(g.screen==PAUSE && g.speed==speed);
    tick(&g,(Input){.pause=true});
    for (int n=0;n<60*45 && g.stage==DEFEND && g.screen==FLIGHT;n++) {
        int id=g.target;
        if (id<0) {
            tick(&g,(Input){.accept=true,.brake=true});
            continue;
        }
        Input in=steer(&g,g.enemies[id].position);
        in.brake=length(sub(g.enemies[id].position,g.position))<300;
        in.fire=true;
        tick(&g,in);
    }
    CHECK(g.stage==RECOVER && g.escort_health>0);
    exit_scene(&g,SCENE_RECORDER,false);
    approach(&g,g.cargo,77);
    for (int n=0;n<60;n++) tick(&g,(Input){.brake=true});
    tick(&g,(Input){.accept=true,.brake=true});
    CHECK(g.stage==RETURN && g.salvage==1);
    approach(&g,g.station,124);
    for (int n=0;n<60;n++) tick(&g,(Input){.brake=true});
    tick(&g,(Input){.accept=true,.brake=true});
    CHECK(g.screen==BERTH && g.stage==OUTFIT && g.credits==215);
    exit_scene(&g,SCENE_DOCK,true);
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==OUTFIT);
    tick(&g,(Input){.down=true});
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==325 && g.salvage==0 && g.sold);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==325);
    g.focus=3;
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && spare_guns(&g,NEEDLE)==1 && !g.equipped);
    g.gun_focus=0;
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,0)==PULSE && spare_guns(&g,NEEDLE)==1);
    g.gun_focus=2;
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,2)==NEEDLE && g.equipped);
    tick(&g,(Input){.aim_mode=true});
    tick(&g,(Input){.alternate=true});
    CHECK(mounted_gun(&g,2)==EMPTY && !g.equipped);
    tick(&g,(Input){.drift=true,.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,2)==NEEDLE);

    const char *slot1="./brink-1.sav",*slot0="./brink-0.sav";
    CHECK(fopen(slot1,"rb")==NULL && fopen(slot0,"rb")==NULL);
    Checkpoint state;
    Game restored;
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    checkpoint_update(&state,&g,".");
    CHECK(state.generation==1);
    g.focus=0;
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==FILED && g.screen==DEBRIEF && g.cinematic.id==SCENE_REPORT);
    checkpoint_update(&state,&g,".");
    CHECK(state.generation==2);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==FILED && restored.credits==185 && mounted_gun(&restored,2)==NEEDLE);
    CHECK(mounted_gun(&restored,0)==PULSE && mounted_gun(&restored,1)==PULSE && restored.guns_enabled==7);
    CHECK(restored.cinematic.id==SCENE_NONE);
    exit_scene(&g,SCENE_REPORT,false);
    FILE *corrupt=fopen(slot0,"wb");
    CHECK(corrupt!=NULL);
    CHECK(fputs("interrupted write",corrupt)>=0 && fclose(corrupt)==0);
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==OUTFIT && restored.sold && restored.equipped);
    CHECK(remove(slot0)==0 && remove(slot1)==0);

    const uint32_t previous_version[]={0x42434b31,9,8,185,1,0,23,1,2,4,3,0x241698ba};
    FILE *old=fopen(slot1,"wb");
    CHECK(old && fwrite(previous_version,sizeof(previous_version),1,old)==1 && fclose(old)==0);
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==FILED && restored.credits==185 && restored.invert_y && restored.batteries==1);
    CHECK(mounted_gun(&restored,0)==PULSE && mounted_gun(&restored,1)==PULSE);
    CHECK(mounted_gun(&restored,2)==NEEDLE && restored.guns_enabled==7 && state.generation==9);
    CHECK(remove(slot1)==0);

    g.screen=FLIGHT;
    g.hull=0;
    tick(&g,(Input){0});
    CHECK(g.screen==LOST);
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==FLIGHT && g.stage==CONTROLS && g.hull==100 && g.cinematic.id==SCENE_NONE);
    puts("Chapter 1 walkthrough, cinematics, transactions, retry and checkpoint recovery passed.");
    return 0;
}
