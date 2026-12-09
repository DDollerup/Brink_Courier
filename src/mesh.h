#ifndef BRINK_MESH_H
#define BRINK_MESH_H

#include "game.h"

#include <stdint.h>

enum { SCENE_WIDTH=480, SCENE_HEIGHT=272 };
// The Cutter-derived drone and raider each span the 34 m combat hit diameter.
#define DRONE_SCALE .37f
typedef enum { CUTTER_MESH, RAIDER_MESH, BARGE_MESH, STATION_MESH,
               CACHE_MESH, BEACON_MESH, PULSE_MESH, NEEDLE_MESH, KITE_MESH,
               PLANET_MESH, MOON_MESH, STATION_CORE_MESH, TUG_MESH, LIGHTER_MESH,
               CRUISE_GATE_MESH, JUMP_GATE_MESH, CINDER_WORKS_MESH, LARK_MESH, MULE_MESH,
               SURVEY_LASER_MESH, DEEP_CUT_LASER_MESH, SHIPYARD_BAY_MESH,
               LINE_FREIGHTER_MESH, ORE_SHUTTLE_MESH, DOCK_TENDER_MESH, BELLWETHER_MESH, KILN_DEPOT_MESH, MESH_COUNT } MeshId;
typedef struct { Vec origin, forward, right, up; } Camera;
typedef struct { float x, y, focal; int left, top, right, bottom; } Lens;
typedef struct MeshScene MeshScene;

Camera flight_camera(const Game *game);
MeshScene *mesh_scene_open(const char *path);
void mesh_scene_close(MeshScene *scene);
void mesh_scene_clear(MeshScene *scene);
bool mesh_load_sky(MeshScene *scene,const char *path);
void mesh_draw_sky(MeshScene *scene,Camera camera,Lens lens);
void mesh_begin_flight(MeshScene *scene,Camera camera,Lens lens);
void mesh_draw_distant_sector(MeshScene *scene,Camera camera,Lens lens);
void mesh_draw_breakwater(MeshScene *scene,Camera camera,Lens lens,Vec berth);
void mesh_draw(MeshScene *scene, MeshId id, Camera camera, Lens lens, Vec origin,
               float yaw, float pitch, float roll, float size);
void mesh_draw_attitude(MeshScene *scene, MeshId id, Camera camera, Lens lens, Vec origin,
                        Attitude axes, float roll, float size);
void mesh_draw_cutter(MeshScene *scene,Camera camera,Lens lens,const Game *g,float size,Vec aim);
void mesh_draw_player(MeshScene *scene,Camera camera,Lens lens,const Game *g,float size,Vec aim);
void mesh_draw_quarry(MeshScene *scene,Camera camera,Lens lens,const Game *g);
void mesh_draw_mining_station(MeshScene *scene,Camera camera,Lens lens,Vec dock);
void mesh_draw_streak(MeshScene *scene,Camera camera,Lens lens,Vec head,Vec tail,uint32_t color);
void mesh_draw_gate_guide(MeshScene *scene,Camera camera,Lens lens,Vec center,Vec axis);
MeshId weapon_mesh(ItemId item);
float mesh_radius(const MeshScene *scene,MeshId id);
const uint32_t *mesh_pixels(const MeshScene *scene);

#endif
