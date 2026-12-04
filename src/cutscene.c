#include "cutscene.h"

#include <stddef.h>

typedef struct { const char *title; const SceneCue *cues; unsigned count; } SceneScript;

static const SceneCue launch[] = {
    {"", "", 0, 1.6f},
    {"TAMSIN", "Vale, I kept your berth open until shift change. This certification pays enough to keep it.", 0, 5.2f},
    {"VALE", "I spent the last of my tug pay getting this Cutter out of impound. It had better earn its keep.", 0, 5.2f},
    {"TAMSIN", "Three relay readings and a pass on the drone. I'll sign you for work outside the yard.", 1, 5.0f},
    {"VALE", "I can move a barge through a collar in my sleep. I can do this.", 1, 4.2f},
    {"TAMSIN", "A tug has somebody on the other end of the line. Out here, call me if anything looks wrong.", 1, 5.0f},
    {"TAMSIN", "Start at the pier buoy. Use cruise once you're out of the traffic lane.", 1, 4.5f},
};
static const SceneCue ambush[] = {
    {"", "", 0, 1.4f},
    {"OREL", "Breakwater, Plover here. Those two want pallet C-seventeen. They knew the seal number.", 0, 5.0f},
    {"OREL", "I asked for a customs code. They shot the drive. I've got two people in that engine room.", 0, 5.0f},
    {"TAMSIN", "Patrol is on the other side of the sector. Vale, you're the only ship in range.", 1, 4.6f},
    {"VALE", "The drone never shot back.", 1, 2.6f},
    {"OREL", "I can keep her pointed down the lane. If they take the drive, we're sitting here.", 1, 4.5f},
    {"VALE", "Keep it running, Orel. I'll take the one on your stern.", 1, 3.8f},
};
static const SceneCue recorder[] = {
    {"OREL", "Both drives are holding. Engineering says we can still make Morrow.", 0, 4.1f},
    {"VALE", "What did they want with a pallet of water pumps?", 0, 3.3f},
    {"OREL", "Our manifest says warehouse transfer. The tender that handed it over sent a separate transit receipt.", 0, 5.4f},
    {"OREL", "My recorder copied the receipt and sealed it against the pallet tag. It's in a pod with the tag.", 0, 5.0f},
    {"OREL", "The long radio's gone, and the pumps are due before Morrow drains its reserve. Will you take the pod?", 1, 5.5f},
    {"VALE", "Send it. I'll get the record somewhere you'll still have a copy.", 1, 4.0f},
    {"OREL", "Pod's out. Come up slow. I'll tell the engineer who bought us the time.", 1, 4.0f},
};
static const SceneCue dock[] = {
    {"TAMSIN", "Ease through the lights. I've logged your certification payout and waived the docking fee.", 0, 4.9f},
    {"VALE", "Did the Plover make it through?", 0, 2.8f},
    {"TAMSIN", "Morrow has her arrival slot. We can check the seal here while she's still underway.", 0, 4.5f},
    {"VALE", "If I sell the tag, what happens to the evidence?", 1, 3.5f},
    {"TAMSIN", "Cargo and Supplies is bonded. They'll scan it, pay you, and lock the original in their vault.", 1, 5.0f},
    {"TAMSIN", "Use the money to refit. Bring the recorder to Flight Operations and we'll read the receipt together.", 1, 5.2f},
};
static const SceneCue report[] = {
    {"TAMSIN", "The tag and the recorder agree. Oxbow relay accepted that pallet yesterday.", 0, 4.7f},
    {"VALE", "Oxbow's been closed since before I got a tug ticket.", 0, 3.5f},
    {"TAMSIN", "Six years. I was on the dispatch desk when it closed. This receipt has a second stamp I don't recognize.", 0, 5.7f},
    {"VALE", "Someone can move freight through Oxbow while everyone else pays to go around.", 0, 4.5f},
    {"TAMSIN", "Or somebody wants the receipt to say they can. Morrow Yard keeps its own relay ledger. Let them compare it.", 1, 6.0f},
    {"TAMSIN", "Your endorsement cleared. You can take a paid run tomorrow and leave this with me.", 1, 4.8f},
    {"VALE", "Orel trusted me with his copy. Put my name on the Morrow delivery.", 1, 4.0f},
};

typedef struct { const RadioCue *cues; unsigned count; } RadioScript;

static const RadioCue pier[]={
    {"TAMSIN","Your relay readings put the Cutter on the traffic log.",4.0f},
    {"VALE","So the office can see I actually flew the route.",3.8f},
    {"TAMSIN","And the freight traffic can see you coming.",3.8f},
};
static const RadioCue range[]={
    {"OREL","Breakwater, freighter Plover crossing at the range.",4.0f},
    {"TAMSIN","Plover, Vale is on a check ride. Stay on the freight track.",4.1f},
    {"VALE","What are you carrying all the way out here?",3.5f},
    {"OREL","Water pumps for Morrow. Their last working pump failed.",4.1f},
    {"OREL","If I miss the delivery slot, they ration the reserve.",4.0f},
};
static const RadioCue edge[]={
    {"OREL","Breakwater, does customs have a cutter out today?",4.0f},
    {"TAMSIN","No inspection holds on your run, Orel. Why?",3.7f},
    {"OREL","Somebody just asked for a pallet number. No call sign.",4.2f},
    {"TAMSIN","Keep your lane. Vale, slow down for the training drone.",4.2f},
};
static const RadioCue recovery[]={
    {"OREL","Vale, my engineer wants to know what we owe you.",4.0f},
    {"VALE","Get the pumps there. We'll call it even.",3.5f},
    {"OREL","Then I'll hold our slot. Plover out.",3.5f},
};
static const RadioCue returning[]={
    {"TAMSIN","I found Plover's manifest. C-seventeen was added late.",4.0f},
    {"VALE","By who?",2.4f},
    {"TAMSIN","The amendment only says routing office. Keep the tag.",4.0f},
};

#define RADIO_SCRIPT(cues) {cues,sizeof(cues)/sizeof(*(cues))}
static const RadioScript transmissions[RADIO_COUNT]={
    [RADIO_PIER]=RADIO_SCRIPT(pier), [RADIO_RANGE]=RADIO_SCRIPT(range),
    [RADIO_EDGE]=RADIO_SCRIPT(edge), [RADIO_RECOVERY]=RADIO_SCRIPT(recovery),
    [RADIO_RETURN]=RADIO_SCRIPT(returning),
};

void radio_begin(Radio *radio,RadioId id) {
    *radio=(Radio){.id=id};
}

const RadioCue *radio_cue(const Radio *radio) {
    if (radio->id==RADIO_NONE) return NULL;
    return &transmissions[radio->id].cues[radio->cue];
}

void radio_step(Radio *radio,float dt) {
    const RadioCue *cue=radio_cue(radio);
    if (!cue) return;
    radio->elapsed+=dt;
    if (radio->elapsed<cue->seconds) return;
    radio->elapsed-=cue->seconds;
    if (++radio->cue==transmissions[radio->id].count) radio_begin(radio,RADIO_NONE);
}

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
