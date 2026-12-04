#include "cutscene.h"

#include <stddef.h>

typedef struct { const char *title; const SceneCue *cues; unsigned count; } SceneScript;

static const SceneCue launch[] = {
    {"", "", 0, 1.6f},
    {"TAMSIN", "Breakwater to Vale. You're clear of the collar. Follow the yard beacon.", 0, 4.8f},
    {"VALE", "One clean run gets me past the yard, right?", 1, 3.4f},
    {"TAMSIN", "One clean run. Keep an eye on your throttle.", 1, 3.9f},
};
static const SceneCue ambush[] = {
    {"", "", 0, 1.4f},
    {"OREL", "Breakwater, this is Orel Sen. Two ships off my stern. They're shooting.", 0, 5.2f},
    {"VALE", "I see them. Orel, keep your nose toward the yard.", 1, 4.2f},
    {"TAMSIN", "Vale, the range is live. Keep that hauler moving.", 1, 4.2f},
};
static const SceneCue recorder[] = {
    {"OREL", "Both contacts are down. My recorder caught their approach.", 0, 4.3f},
    {"OREL", "I'm putting it out the cargo lock. That seal goes with it.", 1, 4.1f},
    {"VALE", "I've got the beacon. I'll bring both back to Breakwater.", 1, 4.2f},
};
static const SceneCue dock[] = {
    {"TAMSIN", "Bring the Kestrel in slow. I'll handle the berth fee.", 0, 4.2f},
    {"VALE", "I've got a recorder from Orel and a stamped cargo seal.", 1, 4.0f},
    {"TAMSIN", "The recorder has the stamp on file. Sell the seal and get the ship ready.", 1, 5.1f},
};
static const SceneCue report[] = {
    {"TAMSIN", "That stamp is from the Oxbow lane. We shut it six years ago.", 0, 4.9f},
    {"VALE", "The recorder says this shipment cleared it yesterday.", 0, 4.0f},
    {"TAMSIN", "Take a copy to Morrow Yard. Get them to check the second stamp.", 1, 4.7f},
};

#define SCRIPT(title, cues) {title,cues,sizeof(cues)/sizeof(*(cues))}
static const SceneScript scripts[SCENE_COUNT] = {
    [SCENE_LAUNCH] = SCRIPT("CLEAR THE COLLAR",launch),
    [SCENE_AMBUSH] = SCRIPT("LIVE CONTACTS",ambush),
    [SCENE_RECORDER] = SCRIPT("THE RECORDER",recorder),
    [SCENE_DOCK] = SCRIPT("BACK AT BREAKWATER",dock),
    [SCENE_REPORT] = SCRIPT("THE CLOSED LANE",report),
};

void cutscene_begin(Cutscene *scene, SceneId id) {
    *scene=(Cutscene){.id=id};
}

const SceneCue *cutscene_cue(const Cutscene *scene) {
    if (scene->id==SCENE_NONE) return NULL;
    return &scripts[scene->id].cues[scene->cue];
}

const char *cutscene_title(const Cutscene *scene) {
    return scripts[scene->id].title;
}

float cutscene_shot_progress(const Cutscene *scene) {
    const SceneScript *script=&scripts[scene->id];
    unsigned shot=script->cues[scene->cue].shot;
    float total=0,passed=scene->elapsed;
    for (unsigned i=0;i<script->count;i++) {
        if (script->cues[i].shot!=shot) continue;
        total+=script->cues[i].seconds;
        if (i<scene->cue) passed+=script->cues[i].seconds;
    }
    return passed/total;
}

void cutscene_step(Cutscene *scene,float dt,bool advance,bool skip,bool pause) {
    if (scene->id==SCENE_NONE) return;
    if (skip) {
        cutscene_begin(scene,SCENE_NONE);
        return;
    }
    if (pause) {
        scene->paused=!scene->paused;
        return;
    }
    if (scene->paused) return;
    scene->elapsed+=dt;
    const SceneScript *script=&scripts[scene->id];
    if (advance) scene->elapsed=script->cues[scene->cue].seconds;
    while (scene->elapsed>=script->cues[scene->cue].seconds) {
        scene->elapsed-=script->cues[scene->cue].seconds;
        if (++scene->cue==script->count) {
            cutscene_begin(scene,SCENE_NONE);
            return;
        }
    }
}
