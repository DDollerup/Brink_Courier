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
               LINE_FREIGHTER_MESH, ORE_SHUTTLE_MESH, DOCK_TENDER_MESH, BELLWETHER_MESH, KILN_DEPOT_MESH,
               YARD_LORRY_MESH, FREIGHT_TRAILER_MESH, POD_RIVET_MESH, POD_HALO_MESH, POD_THREAD_MESH, MESH_COUNT } MeshId;
typedef struct { Vec origin, forward, right, up; float aim_y; } Camera;
typedef struct { float x, y, focal; int left, top, right, bottom; } Lens;
typedef struct MeshScene MeshScene;
typedef enum { TRAFFIC_MESH_CULLED, TRAFFIC_MESH_FULL, TRAFFIC_MESH_SIMPLIFIED } TrafficMeshDetail;

Camera flight_camera(const Game *game);
MeshScene *mesh_scene_open(const char *path);
void mesh_scene_close(MeshScene *scene);
// Two ports, each with a close Cutter camera and a wider miner camera.
// Cinder launches have separate paths for both Cutter drives, Lark and Mule.
// Store only the first half-second of camera motion after the fade.
enum { ARRIVAL_STEPS=120, ARRIVAL_FRAMES=4*(ARRIVAL_STEPS+1),
       DEPARTURE_PATHS=MINING_SHIP_COUNT+1, DEPARTURE_FRAMES=32,
       PORT_FRAMES=ARRIVAL_FRAMES+DEPARTURE_PATHS*DEPARTURE_FRAMES };
bool mesh_load_port_frames(MeshScene *scene,const char *path);
bool mesh_begin_port_frame(MeshScene *scene,unsigned frame);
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
void mesh_draw_shielded(MeshScene *scene,MeshId id,Camera camera,Lens lens,Vec origin,
                        Attitude axes,float roll,float size,ShieldRipple ripple);
// Reports which mesh was submitted after the camera bounds check.
TrafficMeshDetail mesh_draw_traffic(MeshScene *scene,MeshId id,Camera camera,Lens lens,
                                    const TrafficShip *ship);
void mesh_draw_stencil(MeshScene *scene,Camera camera,Lens lens,Vec center,Attitude axes,
                       float width,float height,const uint32_t rows[5],unsigned columns);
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
