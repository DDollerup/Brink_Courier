#ifndef BRINK_CUTSCENE_H
#define BRINK_CUTSCENE_H

#include <stdbool.h>

typedef enum {
    SCENE_NONE, SCENE_LAUNCH, SCENE_AMBUSH, SCENE_RECORDER, SCENE_DOCK, SCENE_REPORT,
    SCENE_TUG, SCENE_TUG_HANDOFF, SCENE_POWERUP, SCENE_DEPARTURE, SCENE_ARRIVAL, SCENE_COUNT
} SceneId;

#define PORT_SCENE_FADE_SECONDS .4f

typedef enum { SPEAKER_NONE, SPEAKER_VALE, SPEAKER_TAMSIN, SPEAKER_OREL } Speaker;

typedef struct {
    Speaker speaker;
    const char *line;
    unsigned shot;
    float silent_seconds;
} SceneCue;

typedef struct {
    SceneId id;
    unsigned cue;
    float elapsed;
    bool paused;
} Cutscene;

typedef enum {
    RADIO_NONE, RADIO_PIER, RADIO_RANGE, RADIO_EDGE, RADIO_RECOVERY, RADIO_RETURN, RADIO_AMBUSH,
    RADIO_DISTRESS, RADIO_TOW_DEPART, RADIO_TOW_SERVICE, RADIO_TOW_ENTRY, RADIO_TOW_CRUISE,
    RADIO_TOW_ARRIVAL, RADIO_JUMP_APPROACH, RADIO_TOW_CLEAR,
    RADIO_CHAPTER_BOUNTY, RADIO_CHAPTER_LARK, RADIO_CHAPTER_REFINE, RADIO_PLATES_DELIVERED,
    RADIO_CHAPTER_TOW, RADIO_FREIGHT_LAUNCH, RADIO_FREIGHT_LATCH, RADIO_FREIGHT_APPROACH, RADIO_FREIGHT_CLEAR,
    RADIO_PLATES_LAUNCH, RADIO_PLATES_LATCH, RADIO_PLATES_SECOND_GATE, RADIO_PLATES_ARRIVAL,
    RADIO_PLATES_CLEAR, RADIO_COUNT
} RadioId;
typedef struct { Speaker speaker; const char *line; } RadioCue;
typedef struct { RadioId id, next; unsigned cue; float elapsed; } Radio;

float subtitle_seconds(const char *line);
float cutscene_cue_seconds(const SceneCue *cue);
void cutscene_begin(Cutscene *scene, SceneId id);
void cutscene_step(Cutscene *scene, float dt, bool advance, bool skip, bool pause);
const SceneCue *cutscene_cue(const Cutscene *scene);
const char *cutscene_title(const Cutscene *scene);
float cutscene_shot_progress(const Cutscene *scene);
void radio_begin(Radio *radio,RadioId id);
void radio_queue(Radio *radio,RadioId id);
bool radio_has_priority(const Radio *radio);
void radio_step(Radio *radio,float dt);
const RadioCue *radio_cue(const Radio *radio);

#endif
