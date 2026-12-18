#ifndef BRINK_ENGINE_AUDIO_H
#define BRINK_ENGINE_AUDIO_H

#include <stdbool.h>

bool engine_audio_open(const char *path);
void engine_audio_update(bool enabled,float throttle,bool boosting,bool cruising);
void engine_audio_close(void);

#endif
