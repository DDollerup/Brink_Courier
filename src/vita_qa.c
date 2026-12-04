#include "vita_qa.h"
#include "mesh.h"

#include <math.h>

#include <stdio.h>

static FILE *status_log;

void vita_qa_open(void) {
    status_log=fopen("ux0:/data/BrinkCourier/horizon-test/hardware-trace.log","w");
}

void vita_qa_frame(const Game *g, float seconds, unsigned buttons, float x, float y) {
    if (!status_log) return;
    static float elapsed, worst;
    static unsigned samples, bits, serial;
    static int previous_stage=-1, previous_screen=-1;
    elapsed+=seconds;
    if (seconds>worst) worst=seconds;
    samples++;
    bits|=buttons;
    if (elapsed<.12f && (int)g->stage==previous_stage && (int)g->screen==previous_screen) return;
    previous_stage=g->stage;
    previous_screen=g->screen;
    Camera camera=flight_camera(g);
    Vec nose=g->attitude.forward;
    Vec up=g->attitude.up;
    float yaw=atan2f(nose.x,nose.z), pitch=atan2f(nose.y,hypotf(nose.x,nose.z));
    float neutral_wing=dot(camera.up,g->attitude.right);
    float banked_wing=neutral_wing*cosf(g->bank)+dot(camera.up,up)*sinf(g->bank);
    char data[768];
    int bytes=snprintf(data,sizeof(data),
        "%u %d %d %d %d %.3f %.3f %.3f %.4f %.4f %.2f %.2f %.1f %.1f %.1f %d %d %d %u %.2f %.2f %.2f %.3f "
        "%.3f %.3f %.3f %.3f %.3f %.3f %.1f %.3f %.3f %.3f %.1f %.3f %.3f %.3f %.1f %.3f %.3f %.3f %d %u %.2f %d %.3f %.3f %.3f %.3f %.3f %d %d %.3f %d %.4f %.5f %.5f %.3f %.4f %.4f %.4f %.4f %.4f %.4f",
        serial++,g->screen,g->stage,g->dealer_row,g->target,g->position.x,g->position.y,g->position.z,
        yaw,pitch,g->speed,g->throttle,g->hull,g->shield,g->escort_health,g->salvage,g->credits,g->cells,
        bits,x,y,elapsed>0 ? samples/elapsed : 0,worst*1000,
        g->cargo.x,g->cargo.y,g->cargo.z,g->barge.x,g->barge.y,g->barge.z,
        g->enemies[0].alive ? g->enemies[0].hull : 0,
        g->enemies[0].position.x,g->enemies[0].position.y,g->enemies[0].position.z,
        g->enemies[1].alive ? g->enemies[1].hull : 0,
        g->enemies[1].position.x,g->enemies[1].position.y,g->enemies[1].position.z,
        g->enemies[2].alive ? g->enemies[2].hull : 0,
        g->enemies[2].position.x,g->enemies[2].position.y,g->enemies[2].position.z,
        g->cinematic.id,g->cinematic.cue,g->cinematic.elapsed,g->cinematic.paused,
        g->velocity.x,g->velocity.y,g->velocity.z,g->aim_x,g->aim_y,g->aim_only,g->drifting,
        g->cruise_charge,g->cruising,g->bank,neutral_wing,banked_wing,
        dot(camera.forward,sub(g->position,camera.origin)),
        nose.x,nose.y,nose.z,up.x,up.y,up.z);
    if (bytes>0 && bytes<(int)sizeof(data)) {
        fprintf(status_log,"%s\n",data);
        fflush(status_log);
    }
    elapsed=0;
    worst=0;
    samples=0;
    bits=0;
}

void vita_qa_close(void) {
    if (status_log) fclose(status_log);
}
