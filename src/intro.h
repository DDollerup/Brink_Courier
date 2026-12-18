#ifndef BRINK_INTRO_H
#define BRINK_INTRO_H
#include <SDL.h>
#include <stdbool.h>

// Owns the output device while the game mixer is closed.
bool intro_open(SDL_Renderer *renderer,const char *folder,float gain);
bool intro_draw(SDL_Renderer *renderer,bool toggle_pause,bool skip);
bool intro_paused(void);
void intro_close(void);
#endif
