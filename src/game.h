#ifndef BRINK_GAME_H
#define BRINK_GAME_H

#include "cutscene.h"

#include <stdbool.h>

enum { ENEMY_COUNT = 3, MENU_COUNT = 9, HOLD_LIMIT = 4, BOLT_COUNT = 24,
       GUN_COUNT = 3, BATTERY_LIMIT = 4, ROUND_LIMIT = 8 };
#define CUTTER_SCALE .69f
typedef struct { float x, y, z; } Vec;
typedef struct { Vec forward, right, up; } Attitude;
typedef struct { Vec pivot; Attitude axes; } WeaponPose;
typedef struct { Vec point, lead; bool has_lead; } WeaponAim;
typedef enum { BERTH, FLIGHT, PAUSE, LOST, DEBRIEF } Screen;
typedef enum { LAUNCH, CONTROLS, BEACON, TRACK, DEFEND, RECOVER, RETURN, OUTFIT, FILED } Stage;
typedef enum { ACQUIRE, STRAFE, BREAK, REJOIN } EnemyState;
typedef enum { PULSE, NEEDLE, STOCK_SHIELD, FIELD_SHIELD, STOCK_DRIVE, COURIER_DRIVE,
               KITE, ITEM_COUNT, EMPTY = ITEM_COUNT } ItemId;
typedef enum { WEAPON, SHIELD, DRIVE, STARBOARD, CENTER, SLOT_COUNT } Slot;
typedef struct {
    const char *name;
    Slot slot;
    int price;
    float power, cadence, projectile_speed, range, charge;
    unsigned grade;
    float shield_recovery, shield_rebuild;
} Item;
typedef struct {
    Vec position;
    float yaw, pitch, speed, hull, timer, shot;
    EnemyState state;
    bool alive;
} Enemy;
typedef struct { Vec position, direction; float remaining, damage, speed, range; int guidance; } Bolt;
typedef struct {
    Screen screen;
    Stage stage;
    Cutscene cinematic;
    Vec position, velocity, chase_forward, beacon, station, barge, barge_course, cargo, trace;
    Attitude attitude;
    float bank, speed, throttle, hull, shield, energy, cooldown, hit_timer;
    float escort_health, trace_time;
    float aim_x, aim_y, idle_steering;
    float cruise_charge, throttle_repeat;
    float weapon_charge, gun_cooldown[GUN_COUNT], shield_offline;
    Bolt bolts[BOLT_COUNT];
    Enemy enemies[ENEMY_COUNT];
    ItemId loadout[SLOT_COUNT];
    unsigned owned;
    unsigned guns_enabled;
    int credits, salvage, cells, launch_cells, batteries, launch_batteries, focus, target, gun_focus;
    int rounds, launch_rounds;
    bool thrust_learned, steering_learned, boosted, sold, equipped, map;
    bool invert_y, aim_only, drifting, cruising;
    bool hardpoint_panel, weapon_panel;
    const char *notice;
    float notice_time;
} Game;
typedef struct {
    float x, y, strafe;
    bool brake, faster, fire;
    bool accept, alternate, back, pause, up, down;
    bool reverse, drift, cruise, aim_mode, hold_up, hold_down;
    bool battery, weapon_menu, missile;
} Input;

extern const Item items[ITEM_COUNT];

Vec vec(float x, float y, float z);
Vec add(Vec a, Vec b);
Vec sub(Vec a, Vec b);
Vec scale(Vec a, float amount);
float dot(Vec a, Vec b);
Vec cross(Vec a, Vec b);
Vec unit(Vec v);
float length(Vec a);
Vec forward(float yaw, float pitch);
Vec right_axis(float yaw);
Vec up_axis(float yaw, float pitch);
Attitude attitude_at(float yaw, float pitch);
Attitude bank_attitude(Attitude axes, float roll);
float clamp(float value, float min, float max);
const char *objective(Stage stage);
Vec aim_direction(const Game *game);
WeaponPose weapon_pose(const Game *game, int mount, float size, Vec aim);
WeaponAim weapon_aim(const Game *game);
bool weapons_lead(const Game *game, int enemy, Vec *point);
ItemId mounted_gun(const Game *game, int mount);
unsigned hardpoint_class(int mount);
int spare_guns(const Game *game, ItemId item);
bool has_upgrade(const Game *game);
void flight_maneuver(Game *game, Input input, float dt);
void game_new(Game *game);
void game_step(Game *game, Input input, float dt);
const char *menu_label(const Game *game, int row);

#endif
