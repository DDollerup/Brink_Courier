#ifndef BRINK_SOUNDTRACK_H
#define BRINK_SOUNDTRACK_H
#include "score.h"
#include <stdint.h>
#define MUSIC_GAIN 0.5f
enum { MASTER, MUSIC, ENGINE, EFFECTS, VOICE, LEVELS };
bool soundtrack_open(const char *folder);
void soundtrack_notify(SoundCue cue);
void soundtrack_update(const Game *game,bool title,bool overlay,const unsigned char levels[LEVELS],float dt);
void soundtrack_mix(int16_t *out);
void soundtrack_close(void);
#endif
