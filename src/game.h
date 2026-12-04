#ifndef BRINK_GAME_H
#define BRINK_GAME_H

#include "cutscene.h"

#include <stdbool.h>

enum { ENEMY_COUNT = 3, HOLD_LIMIT = 4, BOLT_COUNT = 24,
       GUN_COUNT = 3, BATTERY_LIMIT = 4, ROUND_LIMIT = 8 };
#define CUTTER_SCALE .69f
typedef struct { float x, y, z; } Vec;
typedef struct { Vec position; const char *label; float radius,speed_limit; } Waypoint;
enum { CHAPTER_DOCK_LEG=2 };
typedef struct { Vec forward, right, up; } Attitude;
typedef struct { Vec pivot; Attitude axes; } WeaponPose;
typedef struct { Vec point, lead; bool has_lead; } WeaponAim;
typedef enum { BERTH, FLIGHT, PAUSE, LOST, DEBRIEF } Screen;
typedef enum { LAUNCH, CONTROLS, BEACON, TRACK, DEFEND, RECOVER, RETURN, OUTFIT, FILED } Stage;
typedef enum { ACQUIRE, STRAFE, BREAK, REJOIN } EnemyState;
typedef enum { PULSE, NEEDLE, STOCK_SHIELD, FIELD_SHIELD, STOCK_DRIVE, COURIER_DRIVE,
               KITE, ITEM_COUNT, EMPTY = ITEM_COUNT } ItemId;
typedef enum { WEAPON, SHIELD, DRIVE, STARBOARD, CENTER, SLOT_COUNT } Slot;
typedef enum { SHOP_INVENTORY, SHOP_TRANSACTION, SHOP_DEALER } ShopPanel;
typedef enum { STATION_HUB, STATION_OUTFITTER, STATION_EXCHANGE, STATION_OPS, STATION_PAGES } StationPage;
typedef struct { int inventory_first, inventory_count, dealer_first, dealer_count; } StationStock;
typedef enum {
    INV_PORT, INV_STARBOARD, INV_CENTER, INV_SHIELD, INV_DRIVE, INV_PULSE, INV_NEEDLE, INV_KITE,
    INV_SEAL, INV_CELL, INV_BATTERY, INV_ROUND, INVENTORY_ROWS
} InventoryRow;
typedef enum { SALE_NEEDLE, SALE_KITE, SALE_SHIELD, SALE_DRIVE, SALE_CELL, SALE_BATTERY,
               SALE_ROUND, DEALER_ROWS } DealerRow;
typedef enum {
    SHOP_INSPECT, SHOP_LAUNCH, SHOP_FILE, SHOP_PURCHASE, SHOP_FIT, SHOP_STOW, SHOP_SELL,
    SHOP_SELL_SEAL, SHOP_OUTFIT, SHOP_STOCK, SHOP_CELL, SHOP_BATTERY, SHOP_ROUND, SHOP_ARM
} ShopAction;
typedef struct { ShopAction action; ItemId item; const char *label; int credits; } ShopQuote;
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
    Radio radio;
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
    int credits, salvage, cells, launch_cells, batteries, launch_batteries, target, gun_focus;
    int rounds, launch_rounds;
    unsigned route_leg;
    ShopPanel shop_panel, shop_source;
    StationPage station_page, station_service;
    int inventory_row, dealer_row;
    bool shop_sell;
    bool thrust_learned, steering_learned, boosted, sold, equipped, map;
    bool invert_y, aim_only, drifting, cruising;
    bool weapon_panel;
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
Waypoint chapter_waypoint(const Game *game);
Vec aim_direction(const Game *game);
Vec breakwater_core(Vec berth);
Vec breakwater_collar(Vec berth);
Attitude freighter_attitude(const Game *game);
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
const char *dealer_label(int row);
StationStock station_stock(StationPage page);
int dealer_price(int row);
ShopQuote shop_quote(const Game *game);
bool shop_can_sell(const Game *game);
const char *shop_blocker(const Game *game, ShopQuote quote);

#endif
