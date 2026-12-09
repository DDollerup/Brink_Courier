#include "cutscene.h"

#include <ctype.h>
#include <stddef.h>

typedef struct { const char *title; const SceneCue *cues; unsigned count; } SceneScript;

static const SceneCue tug[] = {
    {SPEAKER_TAMSIN, "Vale... Vale... VALE!!", 0, 0},
    {SPEAKER_TAMSIN, "Daydreaming again?", 1, 0},
    {SPEAKER_VALE, "The Cutter. I was picturing my first run in her.", 1, 0},
    {SPEAKER_TAMSIN, "See that cargo barge? Its thrusters are out.", 1, 0},
    {SPEAKER_VALE, "She's still moving.", 1, 0},
    {SPEAKER_TAMSIN, "Bring us alongside. Match her speed, then latch on.", 1, 0},
};
static const SceneCue handoff[] = {
    {SPEAKER_TAMSIN, "That's your last tow signed off. Your Cutter's at Dock 3.", 0, 0},
    {SPEAKER_VALE, "My last tug cheque got her out of impound. My first job's going straight back into her.", 1, 0},
    {SPEAKER_TAMSIN, "Is that the panel you rebuilt between shifts?", 1, 0},
    {SPEAKER_VALE, "Had to sand it twice. Still looks like a patch.", 1, 0},
    {SPEAKER_TAMSIN, "Pick up your repair cell at Cargo & Supplies. I'll be at the Launch Pad.", 1, 0},
};
static const SceneCue powerup[] = {
    {SPEAKER_VALE, "Cell seated. Let's wake her up.", 0, 0},
    {SPEAKER_NONE, "", 1, 3.5f},
};
static const SceneCue launch[] = {
    {SPEAKER_TAMSIN, "Log the relays and hit the training drone. Pass, and you can take courier jobs.", 0, 0},
    {SPEAKER_TAMSIN, "See the buoy off the pier? Start there.", 1, 0},
};
static const SceneCue ambush[] = {
    {SPEAKER_NONE, "", 0, 1.4f},
    {SPEAKER_OREL, "They want pallet C-seventeen. They read me the seal number before I said a word.", 0, 0},
    {SPEAKER_OREL, "I asked for a customs code and they shot the drive. Two of my crew are down there. Neither one's answering.", 1, 0},
};
static const SceneCue recorder[] = {
    {SPEAKER_OREL, "I got them both out. My engineer's hurt, but she's talking. We've got enough thrust to get clear.", 0, 0},
    {SPEAKER_OREL, "I can talk to you, but I can't send the file. Vale, can you take it back?", 0, 0},
    {SPEAKER_VALE, "Put it in a pod. I'll get it to Tamsin.", 0, 0},
    {SPEAKER_OREL, "It's out. Easy coming in.", 1, 0},
};
static const SceneCue dock[] = {
    {SPEAKER_TAMSIN, "You passed, Vale. Your 125 credits are in, and this dock's on us.", 0, 0},
    {SPEAKER_VALE, "Did the Plover make it through?", 0, 0},
    {SPEAKER_TAMSIN, "Orel says they'll make Morrow.", 0, 0},
    {SPEAKER_TAMSIN, "Sell the seal at Cargo & Supplies. They'll file it as evidence. I'll take the recording.", 1, 0},
    {SPEAKER_TAMSIN, "Fit an upgrade at the Outfitter. I'll go through the recording while you're there.", 1, 0},
};
static const SceneCue report[] = {
    {SPEAKER_TAMSIN, "The seal matches the freight receipt in Orel's recording. That receipt shows an Oxbow scan from yesterday.", 0, 0},
    {SPEAKER_VALE, "I thought Oxbow was closed.", 0, 0},
    {SPEAKER_TAMSIN, "I was at the desk when Oxbow closed. Six years ago.", 0, 0},
    {SPEAKER_TAMSIN, "Hold on. There's a second stamp on the receipt.", 0, 0},
    {SPEAKER_VALE, "Did someone reopen the lane, or is the scan fake?", 0, 0},
    {SPEAKER_TAMSIN, "Morrow Yard keeps its own freight records. They can check who signed the shipment through.", 1, 0},
    {SPEAKER_TAMSIN, "Your permit's cleared. Check the contract board. I'll ask Morrow about that second stamp.", 1, 0},
    {SPEAKER_VALE, "I'll take something local. Let me know what they find.", 1, 0},
};

typedef struct { const RadioCue *cues; unsigned count; } RadioScript;

static const RadioCue tow_depart[]={
    {SPEAKER_TAMSIN,"Latch is holding. Ease her up to speed."},
    {SPEAKER_VALE,"She feels heavier than she looks."},
    {SPEAKER_TAMSIN,"You've got a loaded barge back there. Give yourself room to turn."},
};
static const RadioCue tow_service[]={
    {SPEAKER_TAMSIN,"Freighter crossing the main lane. Go around it through the service lane."},
};
static const RadioCue tow_entry[]={
    {SPEAKER_TAMSIN,"Straighten up for the Cruise Gate. It'll carry the whole tow to Breakwater."},
};
static const RadioCue tow_cruise[]={
    {SPEAKER_TAMSIN,"The lane's got you. You'll have control again at the exit."},
};
static const RadioCue tow_arrival[]={
    {SPEAKER_TAMSIN,"You're clear of the lane. Dock crew will meet us at the handoff buoy."},
};
static const RadioCue jump_approach[]={
    {SPEAKER_TAMSIN,"See the courier off your right?"},
    {SPEAKER_VALE,"I see her. Where's she headed?"},
    {SPEAKER_TAMSIN,"Another system. That's the Jump Gate. Get your courier permit and you can bid on those runs."},
    {SPEAKER_VALE,"That's the kind of run I bought the Cutter for."},
};
static const RadioCue tow_clear[]={
    {SPEAKER_TAMSIN,"Dock crew's got the barge. Take the tug clear and I'll sign off your shift."},
};

static const RadioCue pier[]={
    {SPEAKER_TAMSIN,"I've got the Cutter on the board."},
    {SPEAKER_VALE,"Anything else on my route?"},
    {SPEAKER_TAMSIN,"Freight coming through. Stay inside the markers."},
};
static const RadioCue range[]={
    {SPEAKER_OREL,"Breakwater, this is the Plover. Coming up on the range."},
    {SPEAKER_TAMSIN,"Copy, Plover. Vale's on a test flight. Stay in the freight lane."},
    {SPEAKER_VALE,"What's in the hold?"},
    {SPEAKER_OREL,"Water pumps. Morrow's last one failed."},
    {SPEAKER_OREL,"They start rationing water if I don't get there today."},
};
static const RadioCue edge[]={
    {SPEAKER_OREL,"Breakwater, did customs send anyone out today?"},
    {SPEAKER_TAMSIN,"No inspection booked for you, Orel. Why?"},
    {SPEAKER_OREL,"A ship asked about one of my pallets. They wouldn't tell me who they were."},
    {SPEAKER_TAMSIN,"Stay in your lane, Orel. Vale, slow down for the training drone."},
};
static const RadioCue recovery[]={
    {SPEAKER_TAMSIN,"Pod secured. Take the return relay home."},
    {SPEAKER_VALE,"What was on C-seventeen?"},
    {SPEAKER_OREL,"Pumps, if the list's right. It says local warehouse. The freight receipt doesn't."},
    {SPEAKER_OREL,"You've got the receipt from my recorder and the seal tag. C-seventeen on both."},
    {SPEAKER_OREL,"I'd only just picked it up. I hadn't even checked that seal when they called."},
    {SPEAKER_OREL,"She's up. My engineer. Says we can still make Morrow."},
    {SPEAKER_VALE,"Go. I'll handle Breakwater."},
    {SPEAKER_OREL,"Okay. Thanks, Vale. Plover out."},
};
static const RadioCue returning[]={
    {SPEAKER_TAMSIN,"Return relay logged. You're cleared to dock."},
    {SPEAKER_TAMSIN,"Select the dock and let Auto Approach bring you in."},
    {SPEAKER_TAMSIN,"I found Orel's cargo list. Someone added C-seventeen just before departure."},
    {SPEAKER_VALE,"Who added it?"},
    {SPEAKER_TAMSIN,"Routing Office. No name on the change. Bring me that recording."},
};
static const RadioCue ambush_radio[]={
    {SPEAKER_TAMSIN,"Vale, I've marked the Plover. Get over there. Slow down as you get close."},
    {SPEAKER_TAMSIN,"Patrol won't get there in time. Keep those ships off the Plover."},
};
static const RadioCue distress[]={
    {SPEAKER_OREL,"Breakwater! Plover here. Two ships off my bow. They've got guns out."},
};

static const RadioCue chapter_bounty[]={
    {SPEAKER_TAMSIN,"You hear how clean she idles? I used to know that sound from two docks away."},
    {SPEAKER_VALE,"I'd like to hear it with the doors open."},
    {SPEAKER_TAMSIN,"Then take Jackdaw off the board. He's been shooting at the yard tugs. Stay on this side of the gates."},
};
static const RadioCue chapter_lark[]={
    {SPEAKER_TAMSIN,"There's a Lark at the end of the row. Take it. I need Ferrite from Cinder."},
    {SPEAKER_VALE,"You're giving me a second ship before you've seen me land the first one twice?"},
    {SPEAKER_TAMSIN,"It's getting repossessed Friday. I'd rather have you in it. The laser's fitted."},
};
static const RadioCue chapter_refine[]={
    {SPEAKER_VALE,"The Ferrite's in. I kept enough back like you asked."},
    {SPEAKER_TAMSIN,"Run it through the refinery there. Ask for plate. Raw ore won't sit flat behind that panel."},
};
static const RadioCue chapter_cutter[]={
    {SPEAKER_TAMSIN,"Bring the plate back. I've got a bracket ready if the holes line up."},
    {SPEAKER_VALE,"And if the holes don't line up?"},
    {SPEAKER_TAMSIN,"Then we'll learn which one of us can't measure. You'll need the Cutter for the range check."},
};

#define RADIO_SCRIPT(cues) {cues,sizeof(cues)/sizeof(*(cues))}
static const RadioScript transmissions[RADIO_COUNT]={
    [RADIO_PIER]=RADIO_SCRIPT(pier), [RADIO_RANGE]=RADIO_SCRIPT(range),
    [RADIO_EDGE]=RADIO_SCRIPT(edge), [RADIO_RECOVERY]=RADIO_SCRIPT(recovery),
    [RADIO_RETURN]=RADIO_SCRIPT(returning), [RADIO_AMBUSH]=RADIO_SCRIPT(ambush_radio),
    [RADIO_DISTRESS]=RADIO_SCRIPT(distress),
    [RADIO_TOW_DEPART]=RADIO_SCRIPT(tow_depart), [RADIO_TOW_SERVICE]=RADIO_SCRIPT(tow_service),
    [RADIO_TOW_ENTRY]=RADIO_SCRIPT(tow_entry), [RADIO_TOW_CRUISE]=RADIO_SCRIPT(tow_cruise),
    [RADIO_TOW_ARRIVAL]=RADIO_SCRIPT(tow_arrival), [RADIO_JUMP_APPROACH]=RADIO_SCRIPT(jump_approach),
    [RADIO_TOW_CLEAR]=RADIO_SCRIPT(tow_clear),
    [RADIO_CHAPTER_BOUNTY]=RADIO_SCRIPT(chapter_bounty), [RADIO_CHAPTER_LARK]=RADIO_SCRIPT(chapter_lark),
    [RADIO_CHAPTER_REFINE]=RADIO_SCRIPT(chapter_refine), [RADIO_CHAPTER_CUTTER]=RADIO_SCRIPT(chapter_cutter),
};

float subtitle_seconds(const char *line) {
    const float words_per_minute=91.0f;
    unsigned words=0;
    bool in_word=false;
    for (; *line; line++) {
        bool non_space=!isspace((unsigned char)*line);
        if (non_space && !in_word) words++;
        in_word=non_space;
    }
    const float seconds=words*60.0f/words_per_minute;
    return seconds<4.0f ? 4.0f : seconds;
}

float cutscene_cue_seconds(const SceneCue *cue) {
    return cue->speaker==SPEAKER_NONE ? cue->silent_seconds : subtitle_seconds(cue->line);
}

void radio_begin(Radio *radio,RadioId id) {
    *radio=(Radio){.id=id};
}

void radio_queue(Radio *radio,RadioId id) {
    if (radio->id==RADIO_NONE) radio_begin(radio,id);
    else radio->next=id;
}

bool radio_has_priority(const Radio *radio) {
    return radio->id==RADIO_AMBUSH || radio->id==RADIO_RECOVERY;
}

const RadioCue *radio_cue(const Radio *radio) {
    if (radio->id==RADIO_NONE) return NULL;
    return &transmissions[radio->id].cues[radio->cue];
}

void radio_step(Radio *radio,float dt) {
    const RadioCue *cue=radio_cue(radio);
    if (!cue) return;
    radio->elapsed+=dt;
    float duration=subtitle_seconds(cue->line);
    if (radio->elapsed<duration) return;
    radio->elapsed-=duration;
    if (++radio->cue==transmissions[radio->id].count) {
        RadioId next=radio->next;
        float elapsed=radio->elapsed;
        radio_begin(radio,next);
        if (next!=RADIO_NONE) radio->elapsed=elapsed;
    }
}

static const SceneCue departure[]={ {SPEAKER_NONE,"",0,PORT_SCENE_FADE_SECONDS+1.5f} };
static const SceneCue arrival[]={ {SPEAKER_NONE,"",0,PORT_SCENE_FADE_SECONDS+2.0f} };

#define SCRIPT(title, cues) {title,cues,sizeof(cues)/sizeof(*(cues))}
static const SceneScript scripts[SCENE_COUNT] = {
    [SCENE_LAUNCH] = SCRIPT("FIRST FLIGHT",launch),
    [SCENE_AMBUSH] = SCRIPT("PLOVER DISTRESS",ambush),
    [SCENE_RECORDER] = SCRIPT("THE RECORDER",recorder),
    [SCENE_DOCK] = SCRIPT("BACK AT BREAKWATER",dock),
    [SCENE_REPORT] = SCRIPT("THE CLOSED LANE",report),
    [SCENE_TUG] = SCRIPT("LAST SHIFT",tug),
    [SCENE_TUG_HANDOFF] = SCRIPT("DOCK 3",handoff),
    [SCENE_POWERUP] = SCRIPT("FIRST START",powerup),
    [SCENE_DEPARTURE] = SCRIPT("DEPARTURE",departure),
    [SCENE_ARRIVAL] = SCRIPT("ARRIVAL",arrival),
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
        total+=cutscene_cue_seconds(&script->cues[i]);
        if (i<scene->cue) passed+=cutscene_cue_seconds(&script->cues[i]);
    }
    if (scene->id==SCENE_ARRIVAL || scene->id==SCENE_DEPARTURE) {
        if (passed<=PORT_SCENE_FADE_SECONDS) return 0;
        passed-=PORT_SCENE_FADE_SECONDS;
        total-=PORT_SCENE_FADE_SECONDS;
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
    float duration=cutscene_cue_seconds(&script->cues[scene->cue]);
    if (advance) scene->elapsed=duration;
    while (scene->elapsed>=duration) {
        scene->elapsed-=duration;
        if (++scene->cue==script->count) {
            cutscene_begin(scene,SCENE_NONE);
            return;
        }
        duration=cutscene_cue_seconds(&script->cues[scene->cue]);
    }
}
