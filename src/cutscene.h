#ifndef BRINK_CUTSCENE_H
#define BRINK_CUTSCENE_H

#include <stdbool.h>

typedef enum {
    SCENE_NONE, SCENE_LAUNCH, SCENE_AMBUSH, SCENE_RECORDER, SCENE_DOCK, SCENE_REPORT,
    SCENE_COUNT
} SceneId;

typedef struct {
    const char *speaker;
    const char *line;
    unsigned shot;
    float seconds;
} SceneCue;

typedef struct {
    SceneId id;
    unsigned cue;
    float elapsed;
    bool paused;
} Cutscene;

typedef enum {
    RADIO_NONE, RADIO_PIER, RADIO_RANGE, RADIO_EDGE, RADIO_RECOVERY, RADIO_RETURN, RADIO_COUNT
} RadioId;
typedef struct { const char *speaker,*line; float seconds; } RadioCue;
typedef struct { RadioId id; unsigned cue; float elapsed; } Radio;

void cutscene_begin(Cutscene *scene, SceneId id);
void cutscene_step(Cutscene *scene, float dt, bool advance, bool skip, bool pause);
const SceneCue *cutscene_cue(const Cutscene *scene);
const char *cutscene_title(const Cutscene *scene);
float cutscene_shot_progress(const Cutscene *scene);
void radio_begin(Radio *radio,RadioId id);
void radio_step(Radio *radio,float dt);
const RadioCue *radio_cue(const Radio *radio);

#endif
