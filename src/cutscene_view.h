#ifndef BRINK_CUTSCENE_VIEW_H
#define BRINK_CUTSCENE_VIEW_H

#include "mesh.h"

typedef struct { int x,y,size; } SceneFlash;
SceneFlash cutscene_world(MeshScene *scene,const Game *game);

#endif
