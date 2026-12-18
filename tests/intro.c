#include "intro.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Intro check failed at %d: %s (%s)\n",__LINE__,#x,SDL_GetError()); return 1; } } while (0)

int main(void) {
    CHECK(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO)==0);
    SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,960,544,32,SDL_PIXELFORMAT_ARGB8888);
    CHECK(surface);
    SDL_Renderer *renderer=SDL_CreateSoftwareRenderer(surface);
    CHECK(renderer);
    // Opening again exercises decoder cleanup and closed pipe ends on skip.
    for (int attempt=0;attempt<2;attempt++) {
        CHECK(intro_open(renderer,"",attempt ? 0.f : .75f));
        CHECK(intro_draw(renderer,false,false));
        CHECK(intro_draw(renderer,true,false) && intro_paused());
        SDL_Delay(80);
        CHECK(intro_draw(renderer,false,false) && intro_paused());
        CHECK(intro_draw(renderer,true,false) && !intro_paused());
        CHECK(!intro_draw(renderer,false,true));
        intro_close();
    }
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    SDL_Quit();
    return 0;
}
