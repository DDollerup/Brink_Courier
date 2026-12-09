#ifndef BRINK_CUTSCENE_VIEW_H
#define BRINK_CUTSCENE_VIEW_H

#include "mesh.h"

typedef struct { int x,y,size; } SceneFlash;
typedef struct { SceneFlash impact, lights[4]; } SceneEffects;
SceneEffects cutscene_world(MeshScene *scene,const Game *game);

#endif
