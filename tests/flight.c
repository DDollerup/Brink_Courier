#include "game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Line %d: %s\n",__LINE__,#condition); exit(1); } } while (0)

static void frames(Game *g, Input input, int count) {
    for (int i=0;i<count;i++) game_step(g,input,1.0f/60);
}

static Game airborne(void) {
    Game g;
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=BEACON;
    return g;
}

static int active_bolts(const Game *g) {
    int active=0;
    for (int i=0;i<BOLT_COUNT;i++) active+=g->bolts[i].remaining>0;
    return active;
}

static float turn_against_sight(float pitch) {
    Game g=airborne();
    g.attitude=attitude_at(0,pitch);
    g.chase_forward=g.attitude.forward;
    frames(&g,(Input){.x=.7f},75);
    Vec right=g.attitude.right;
    frames(&g,(Input){.x=.7f},1);
    return dot(right,g.attitude.forward);
}

static void vertical_loop(int direction) {
    Game g=airborne();
    bool vertical=false,inverted=false,completed=false;
    for (int i=0;i<350;i++) {
        Attitude prior=g.attitude;
        frames(&g,(Input){.y=(float)-direction,.brake=true},1);
        Attitude axes=g.attitude;
        CHECK(dot(prior.up,axes.up)>.999f && dot(prior.forward,axes.forward)>.999f);
        CHECK(fabsf(dot(axes.up,axes.forward))<.0001f);
        CHECK(fabsf(dot(axes.right,axes.forward))<.0001f);
        CHECK(fabsf(dot(axes.up,axes.right))<.0001f);
        if (axes.forward.y*direction>.999f) vertical=true;
        if (vertical && axes.forward.z<-.999f && axes.up.y<-.999f) {
            inverted=true;
            Game bank=g;
            Vec right=bank.attitude.right;
            frames(&bank,(Input){.x=.8f,.brake=true},14);
            CHECK(dot(right,bank.attitude.forward)>.10f && bank.bank<-.06f);
        }
        if (inverted && axes.forward.z>.999f && axes.up.y>.999f) completed=true;
    }
    CHECK(vertical && inverted && completed);
}

static void idle_horizon(void) {
    Game g=airborne();
    g.attitude=attitude_at(.63f,2.77f);
    g.chase_forward=g.attitude.forward;
    Vec nose=g.attitude.forward;
    CHECK(g.attitude.up.y<-.8f);
    frames(&g,(Input){0},18);
    CHECK(g.attitude.up.y<-.8f);
    frames(&g,(Input){0},270);
    CHECK(g.attitude.up.y>.90f && length(sub(nose,g.attitude.forward))<.00001f);

    g=airborne();
    g.attitude=attitude_at(.63f,1.569f);
    g.chase_forward=g.attitude.forward;
    Vec right=g.attitude.right;
    Vec up=g.attitude.up;
    frames(&g,(Input){0},270);
    CHECK(length(sub(right,g.attitude.right))<.00001f);
    CHECK(length(sub(up,g.attitude.up))<.00001f);
}

int main(void) {
    const float flat=turn_against_sight(0);
    CHECK(flat>0);
    CHECK(fabsf(turn_against_sight(1.7f)/flat-1)<.01f);
    CHECK(fabsf(turn_against_sight(-1.7f)/flat-1)<.01f);
    vertical_loop(1);
    vertical_loop(-1);
    idle_horizon();
    Game g=airborne();
    frames(&g,(Input){.up=true,.hold_up=true},1);
    frames(&g,(Input){.hold_up=true},45);
    CHECK(g.throttle>=.8f && g.speed>45);
    frames(&g,(Input){.drift=true},1);
    Vec drift=g.velocity;
    CHECK(g.drifting);
    frames(&g,(Input){.x=.8f},90);
    CHECK(g.attitude.forward.x>.5f && length(sub(g.velocity,drift))<.01f);
    CHECK(dot(g.chase_forward,g.attitude.forward)<.999f);
    CHECK(g.bank<-.05f);
    frames(&g,(Input){.aim_mode=true,.x=-.4f},1);
    Vec preserved_direction=g.attitude.forward;
    frames(&g,(Input){.x=-.7f},30);
    CHECK(g.aim_only && length(sub(g.attitude.forward,preserved_direction))==0);
    CHECK(dot(aim_direction(&g),g.attitude.right)<-.2f);

    g=airborne();
    frames(&g,(Input){.strafe=1},40);
    CHECK(g.position.x>10 && fabsf(g.position.z)<.01f);
    frames(&g,(Input){.brake=true},30);
    CHECK(g.speed<.01f);
    frames(&g,(Input){.reverse=true},45);
    CHECK(g.velocity.z<-25 && g.position.z<-12);

    g=airborne();
    frames(&g,(Input){.cruise=true,.fire=true},1);
    frames(&g,(Input){.fire=true},135);
    CHECK(g.cruising && g.speed>60 && active_bolts(&g)==0);
    frames(&g,(Input){.brake=true},1);
    CHECK(!g.cruising && g.cruise_charge==0);
    frames(&g,(Input){.fire=true},1);
    CHECK(active_bolts(&g)==2);

    g=airborne();
    g.stage=TRACK;
    g.enemies[0]=(Enemy){.position={0,0,320},.hull=42,.alive=true};
    Vec lead;
    CHECK(weapons_lead(&g,0,&lead) && lead.z==320);
    g.enemies[0].yaw=1.57079633f;
    g.enemies[0].speed=70;
    CHECK(weapons_lead(&g,0,&lead) && lead.x>25);
    g.enemies[0].speed=0;
    CHECK(g.target<0);
    frames(&g,(Input){.fire=true},1);
    CHECK(active_bolts(&g)==2 && g.enemies[0].hull==42);
    CHECK(g.bolts[0].position.x<0 && g.bolts[1].position.x>0);
    CHECK(g.weapon_charge<90 && g.energy==100);
    frames(&g,(Input){0},5);
    CHECK(g.enemies[0].hull==42);
    frames(&g,(Input){0},30);
    CHECK(g.enemies[0].hull==24 && g.target<0);
    g.enemies[0].position=vec(270,0,320);
    frames(&g,(Input){.fire=true},1);
    frames(&g,(Input){0},55);
    CHECK(g.enemies[0].hull==24);

    g=airborne();
    g.stage=TRACK;
    g.aim_only=true;
    g.target=0;
    g.enemies[0]=(Enemy){.position={0,0,320},.hull=42,.alive=true};
    frames(&g,(Input){.x=.43f,.y=-.12f},18);
    frames(&g,(Input){.x=.43f,.y=-.12f,.fire=true},1);
    WeaponAim sight=weapon_aim(&g);
    CHECK(sight.has_lead && sight.point.x>30);
    for (int mount=0;mount<2;mount++) {
        WeaponPose pose=weapon_pose(&g,mount,CUTTER_SCALE,sight.point);
        const Bolt *shot=&g.bolts[mount];
        CHECK(dot(pose.axes.forward,shot->direction)>.99999f);
        CHECK(dot(shot->direction,unit(sub(sight.point,shot->position)))>.99999f);
        CHECK(fabsf(length(sub(shot->position,pose.pivot))-(18*CUTTER_SCALE+760.0f/60))<.02f);
    }
    frames(&g,(Input){0},40);
    CHECK(g.enemies[0].hull==42);

    g=airborne();
    frames(&g,(Input){.weapon_menu=true},1);
    frames(&g,(Input){.down=true},1);
    frames(&g,(Input){.accept=true},1);
    CHECK(g.weapon_panel && g.gun_focus==0 && g.guns_enabled==2);
    frames(&g,(Input){.back=true},1);
    frames(&g,(Input){.fire=true},1);
    CHECK(!g.weapon_panel && active_bolts(&g)==1 && g.bolts[0].position.x>0);
    g.weapon_charge=0;
    g.guns_enabled=1;
    frames(&g,(Input){.fire=true},1);
    CHECK(active_bolts(&g)==1);
    g.shield=0;
    g.shield_offline=5;
    frames(&g,(Input){.battery=true},1);
    CHECK(g.batteries==0 && g.shield>=45 && g.shield_offline==0 && g.hull==100);

    g=airborne();
    g.stage=TRACK;
    g.loadout[CENTER]=KITE;
    g.guns_enabled=7;
    g.rounds=2;
    g.enemies[0]=(Enemy){.position={17,0,320},.hull=42,.alive=true};
    frames(&g,(Input){.missile=true},1);
    CHECK(g.rounds==2 && active_bolts(&g)==0);
    g.aim_only=true;
    frames(&g,(Input){.x=-1},24);
    frames(&g,(Input){.x=-1,.accept=true,.missile=true},1);
    CHECK(g.rounds==2 && active_bolts(&g)==0);
    frames(&g,(Input){0},30);
    frames(&g,(Input){.missile=true},1);
    CHECK(g.rounds==1 && active_bolts(&g)==1 && g.bolts[0].guidance==1);
    sight=weapon_aim(&g);
    CHECK(dot(g.bolts[0].direction,unit(sub(sight.point,g.bolts[0].position)))>.99999f);
    CHECK(g.weapon_charge==100);
    frames(&g,(Input){0},80);
    CHECK(g.enemies[0].hull==10);

    puts("Full vertical loops, idle horizon recovery, local steering, and combat passed.");
    return 0;
}
