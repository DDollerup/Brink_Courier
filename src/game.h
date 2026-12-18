#ifndef BRINK_GAME_H
#define BRINK_GAME_H

#include "cutscene.h"

#include <stdbool.h>

enum { ENEMY_COUNT = 7, BOUNTY_TARGET = 1, HOLD_LIMIT = 4, BOLT_COUNT = 40,
       IMPACT_FLASH_COUNT = 8, GUN_COUNT = 3, BATTERY_LIMIT = 4, ROUND_LIMIT = 8 };
#define CUTTER_SCALE .048f
#define MINER_SCALE .69f
#define RAIDER_SCALE .44f
#define CRUISE_SPOOL_SECONDS 1.6f
#define KITE_FLIGHT_SECONDS 5.5f
typedef struct { float x, y, z; } Vec;
typedef struct { Vec position; const char *label; float radius,speed_limit; } Waypoint;
enum { CHAPTER_DOCK_LEG=2 };
enum { FLIGHT_AIM_X=480, FLIGHT_AIM_Y=248, FLIGHT_FOCAL=470 };
enum { FLIGHT_STATUS_X=650, FLIGHT_STATUS_Y=421, FLIGHT_WEAPON_STRIP_RIGHT=76 };
#define WEAPON_MOUNTS_PER_PAGE 4
enum { FLIGHT_LOCAL_MAP_X=791, FLIGHT_LOCAL_MAP_Y=78, FLIGHT_LOCAL_MAP_SIZE=150 };
typedef struct { Vec forward, right, up; } Attitude;
typedef struct { Vec pivot; Attitude axes; } WeaponPose;
typedef struct { Vec point, lead; bool has_lead; } WeaponAim;
typedef enum { BERTH, FLIGHT, PAUSE, LOST, DEBRIEF } Screen;
typedef enum { LAUNCH, RANGE_PASSED, BEACON=2, TRACK, DEFEND, RECOVER, RETURN, OUTFIT, FILED, TUG,
               COLLECT, POWERUP, FREE_FLIGHT } Stage;
enum {
    MISSION_TUG_LIGHTER=1u<<0, MISSION_TUG_PICKUP=1u<<1, MISSION_TUG_TRAFFIC=1u<<2,
    MISSION_HANDOFF_BEACON=1u<<3, MISSION_PIER_BUOY=1u<<4, MISSION_RELAY=1u<<5,
    MISSION_PLOVER=1u<<6, MISSION_RECORDER=1u<<7, MISSION_JUMP_COURIER=1u<<8
};
typedef enum {
    TUG_STEER, TUG_THROTTLE, TUG_BRAKE, TUG_LATCH, TUG_SECURED,
    TUG_DEPART, TUG_SERVICE_LANE, TUG_GATE_ENTRY, TUG_IN_LANE,
    TUG_DOCK_APPROACH, TUG_DOCK_CLEAR, TUG_HANDOFF, TUG_LESSON_COUNT
} TugLesson;
#define TUG_LANE_SPEED 10000.0f
#define HOSTILE_CONTACT_RANGE 15000.0f
#define CRUISE_GATE_ACCEL_SECONDS 3.0f
enum { CRUISE_GATE_CAPTURE_RADIUS=410, CRUISE_GATE_EXIT_CLEARANCE=3*CRUISE_GATE_CAPTURE_RADIUS };
typedef enum {
    MAP_BREAKWATER, MAP_CARGO, MAP_JUMP, MAP_SURVEY, MAP_FREIGHT, MAP_SALVAGE, MAP_BOUNTY,
    MAP_MINING_STATION, MAP_QUARRY, MAP_PERSONAL, MAP_BELLWETHER, MAP_KILN, MAP_SITE_COUNT
} MapSite;
typedef enum { CARGO_LANE, JUMP_LANE, SURVEY_LANE, FREIGHT_LANE, SALVAGE_LANE, BELLWETHER_LANE, KILN_LANE, CRUISE_LANE_COUNT } CruiseLaneId;
typedef struct { Vec ends[2]; MapSite sites[2]; } CruiseLane;
typedef struct { bool active,braking; unsigned entrance; float elapsed,entry_speed,exit_elapsed; } CruiseTransit;
typedef enum { SITE_DOCK, SITE_CARGO, SITE_JUMP, SITE_RELAY, SITE_SALVAGE, SITE_MINING, SITE_BOUNTY, SITE_PERSONAL } SiteKind;
typedef enum { PORT_NONE, PORT_BREAKWATER, PORT_CINDER, PORT_KILN } PortModel;
typedef struct { const char *name; Vec position; SiteKind kind; PortModel port_model; } SystemSite;
enum { ROUTE_GUIDES=32, ROUTE_GATES=2*CRUISE_LANE_COUNT, PERSONAL_PIN_HEIGHT=80 };
enum { ROUTE_GUIDE_RADIUS=240, ROUTE_ARRIVAL_RADIUS=260 };
typedef struct { Vec point; unsigned leg; } RouteGuide;
typedef struct {
    bool plotted,active,interrupted;
    MapSite destination;
    float brake_hold,steer_hold;
    unsigned gates[ROUTE_GATES],count,leg,dock_leg,guide_count,guide;
    RouteGuide guides[ROUTE_GUIDES];
} TravelRoute;
typedef enum { CONTRACT_NONE, CONTRACT_ACTIVE, CONTRACT_REPORT, CONTRACT_PAID } ContractStatus;
typedef enum { CHAPTER_JOBS_NONE, CHAPTER_BOUNTY, CHAPTER_MINING, CHAPTER_REFINING,
               CHAPTER_CUTTER_RETURN, CHAPTER_CHECK_RIDE, CHAPTER_TOWING, CHAPTER_PLATES_DELIVERED } ChapterJobs;
typedef enum { POD_RIVET, POD_HALO, POD_THREAD } FreightPod;
enum { TOW_LISTINGS=2, TOW_FREIGHT_RUN=TOW_LISTINGS, TOW_OFFER_COUNT, TRAILER_SOCKETS=3 };
typedef struct {
    const char *name, *manifest, *handoff;
    FreightPod pods[TRAILER_SOCKETS];
    int payout, side;
} TowOffer;
extern const TowOffer tow_offers[TOW_OFFER_COUNT];
typedef enum { TRACK_AUTO, TRACK_CHAPTER, TRACK_BOUNTY, TRACK_MINING, TRACK_KILN } MissionTrack;
typedef enum { CONTRACT_BOUNTY } ContractType;
typedef struct {
    unsigned id;
    ContractType type;
    const char *name,*target;
    MapSite issuer,region;
    Vec position;
    int payout;
} ContractOffer;
unsigned bounty_escort_count(MapSite region);
enum { CHAPTER_BOUNTY_ID=65535, BOARD_OFFER_COUNT=2, BOARD_REFRESH_SECONDS=1800, WORLD_TIME_RATE=10 };
enum { MINING_ROCKS=5, MINING_VEINS=6, MINING_ALL_VEINS=(1u<<MINING_VEINS)-1 };
enum { ORE_PER_VEIN=2, CONTRACT_ORE=MINING_VEINS*ORE_PER_VEIN };
typedef enum { CARGO_COMBAT, CARGO_COURIER, CARGO_MINER, CARGO_HAULER } CargoClass;
typedef enum { COURIER_SHIP, PROSPECTOR_SHIP, DRIFTER_SHIP, MINING_SHIP_COUNT } MiningShip;
typedef enum { NO_MINING_LASER, BEAM_LASER, FOCUS_LASER, MINING_LASER_COUNT } MiningLaser;
typedef enum { MINING_VESSELS, MINING_FITTINGS, MINING_CONTRACTS, MINING_CARGO, MINING_MAP, MINING_FLEET, MINING_TABS } MiningTab;
enum { REFINED_COUNT=3 };
enum { CARGO_COLUMNS=6, CARGO_ROWS=3, CARGO_SLOTS=CARGO_COLUMNS*CARGO_ROWS };

typedef struct { unsigned item,quantity; } CargoStack;
typedef struct {
    unsigned ore[MINING_ROCKS],refined[REFINED_COUNT];
    CargoStack slots[CARGO_SLOTS];
} CargoHold;
typedef struct {
    unsigned veins,refill_at;
    float progress[MINING_VEINS],blast;
} QuarryState;
typedef struct {
    MiningShip ship;
    MiningLaser laser;
    unsigned owned_ships,owned_lasers,rock,row;
    ContractStatus status;
    MiningTab tab;
    QuarryState quarry[MINING_ROCKS];
    CargoHold hold[MINING_SHIP_COUNT];
    bool beam,hold_full,cutter_traded;
    Vec beam_tip;
} MiningState;
typedef enum { VECTOR_NONE, VECTOR_WAYPOINT, VECTOR_HOSTILE, VECTOR_FRIENDLY, VECTOR_STATION,
               VECTOR_GATE, VECTOR_ROUTE, VECTOR_TRAFFIC } VectorSelection;
typedef enum { TRAFFIC_FREIGHT, TRAFFIC_ORE, TRAFFIC_TENDER, TRAFFIC_SCHEDULE_COUNT } TrafficId;
enum {
#ifdef BRINK_TRAFFIC_STRESS
    TRAFFIC_STRESS_MAX=64,
    TRAFFIC_COUNT=TRAFFIC_SCHEDULE_COUNT+TRAFFIC_STRESS_MAX
#else
    TRAFFIC_COUNT=TRAFFIC_SCHEDULE_COUNT
#endif
};
typedef struct {
    Vec position,velocity;
    MapSite destination;
    float yaw,pitch,yield_height;
    bool underway,radio_sent;
} TrafficShip;
typedef struct { VectorSelection selection; int id; Vec position; } TargetCandidate;
typedef struct { Vec start,end; bool active,vein_contact; } MiningBeam;
typedef struct { Vec point, velocity; const char *label; float radius, speed_limit; } VectorContact;
typedef enum { SELECT_IDLE, SELECT_TAP, SELECT_HOLD } SelectAction;
typedef struct { float seconds; bool armed; } SelectGesture;
typedef enum {
    ENEMY_HOLD, ENEMY_APPROACH, ENEMY_INTERCEPT, ENEMY_ATTACK,
    ENEMY_BREAK, ENEMY_REJOIN, ENEMY_FLEE, ENEMY_DRIVEN_OFF, ENEMY_EVASIVE
} EnemyState;
typedef enum { ENEMY_FREIGHTER, ENEMY_PLAYER } EnemyTarget;
typedef enum { PULSE, NEEDLE, STOCK_SHIELD, FIELD_SHIELD, STOCK_DRIVE, COURIER_DRIVE,
               KITE, EMPTY, SURVEY_WEAPON, DEEP_CUT_WEAPON, ITEM_COUNT } ItemId;
enum { REFINED_FIRST=MINING_ROCKS+ITEM_COUNT, CARGO_ITEMS=REFINED_FIRST+REFINED_COUNT, STORAGE_REPAIR=CARGO_ITEMS,
       STORAGE_BATTERY, STORAGE_AMMO, STORAGE_ITEMS };
typedef enum { WEAPON, SHIELD, DRIVE, STARBOARD, CENTER, SLOT_COUNT } Slot;
typedef struct {
    const char *name;
    float hull,turn_response,thrust;
} ShipSpec;
extern const ShipSpec cutter_spec,raider_spec;

typedef struct {
    const ShipSpec *ship;
    EnemyTarget target;
    Vec hold_offset;
    float patrol_span,commit_range,break_range,rejoin_range,retreat_fraction,escape_range;
    ItemId drive,shield,gun,launcher;
    unsigned guns,burst_shots,batteries,cells,rounds;
    bool reacts_to_missile_lock;
} EnemyBehavior;
typedef struct {
    ItemId loadout[SLOT_COUNT];
    unsigned owned,guns_enabled,owned_lasers;
    MiningLaser laser;
    int cells,batteries,rounds;
    float hull,shield;
} ShipFit;
typedef enum { SHOP_INVENTORY, SHOP_TRANSACTION, SHOP_DEALER } ShopPanel;
typedef enum {
    STATION_HUB, STATION_OUTFITTER, STATION_EXCHANGE, STATION_OPS, STATION_CONTRACTS, STATION_MAP, STATION_SHIPYARD, STATION_FLEET,
    STATION_PAGES, STATION_MINING=STATION_PAGES
} StationPage;
typedef struct { int inventory_first, inventory_count, dealer_first, dealer_count; } StationStock;
typedef enum {
    INV_PORT, INV_STARBOARD, INV_CENTER, INV_SHIELD, INV_DRIVE, INV_PULSE, INV_NEEDLE, INV_KITE,
    INV_SEAL, INV_CELL, INV_BATTERY, INV_ROUND, INVENTORY_ROWS
} InventoryRow;
typedef enum { SALE_NEEDLE, SALE_KITE, SALE_SHIELD, SALE_DRIVE, SALE_CELL, SALE_BATTERY,
               SALE_ROUND, DEALER_ROWS } DealerRow;
typedef enum {
    SHOP_INSPECT, SHOP_LAUNCH, SHOP_FILE, SHOP_PURCHASE, SHOP_FIT, SHOP_STOW, SHOP_SELL,
    SHOP_SELL_SEAL, SHOP_OUTFIT, SHOP_STOCK, SHOP_CELL, SHOP_BATTERY, SHOP_ROUND, SHOP_ARM, SHOP_COLLECT, SHOP_POWERUP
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
#define SHIELD_RIPPLE_SECONDS .36f
typedef struct { Vec local_hit; float remaining; } ShieldRipple;
typedef struct {
    Vec position,velocity,encounter_anchor,break_heading,escape_heading;
    ShieldRipple shield_ripple;
    const EnemyBehavior *behavior;
    float yaw,pitch,bank,speed,hull,timer,shot,missile_cooldown,boost_energy;
    float max_hull, shield, weapon_charge, shield_offline, hit_timer, supply_cooldown;
    float evasive_delay,evasive_cooldown,engage_delay;
    unsigned batteries,cells,rounds,passes,bursts;
    EnemyState state;
    bool alive,boosting;
} Enemy;
typedef struct {
    Vec position,direction;
    float remaining,damage,speed,range;
    int guidance;
    bool hostile;
} Bolt;
typedef struct { Vec position; float remaining; } ImpactFlash;
typedef struct {
    Screen screen;
    Stage stage;
    TugLesson tug_lesson;
    Attitude tow_attitude;
    float tug_time, courier_time, tow_camera_blend;
    unsigned tow_contract, tow_cursor, tow_gate_leg;
    bool tow_board;
    bool tug_gate_final;
    CruiseTransit gate_transit;
    TravelRoute route;
    Vec personal_pin;
    bool has_personal_pin;
    MapSite map_cursor,docked_at,dock_target,port_scene_site;
    MiningState mining;
    ShipFit stored_fits[MINING_SHIP_COUNT];
    unsigned contract_id, contract_cursor, board_taken, world_seconds;
    float clock_fraction;
    TrafficShip traffic[TRAFFIC_COUNT];
#ifdef BRINK_TRAFFIC_STRESS
    unsigned stress_traffic_count;
#endif
    unsigned selected_traffic;
    ContractStatus contract_status, kiln_delivery;
    ChapterJobs chapter_jobs;
    MissionTrack tracked;
    bool system_map,bounty_started;
    unsigned selected_gate;
    bool gate_on_final, courier_sighted;
    bool boosting;
    bool pier_cruise_taught;
    bool plover_scene_seen;
    VectorSelection vector_selection;
    bool vector_assist;
    int vector_side;
    Cutscene cinematic;
    SceneId handoff;
    float handoff_time;
    Radio radio;
    Vec position, velocity, chase_forward, beacon, station, barge, barge_course, cargo;
    Attitude attitude;
    float bank, speed, throttle, hull, shield, energy, cooldown, hit_timer;
    float escort_health;
    float aim_x, aim_y, idle_steering;
    float cruise_charge, throttle_repeat;
    float weapon_charge, gun_cooldown[GUN_COUNT], shield_offline;
    float kite_lock;
    int kite_lock_target;
    Bolt bolts[BOLT_COUNT];
    ImpactFlash impact_flashes[IMPACT_FLASH_COUNT];
    ShieldRipple shield_ripple;
    MiningBeam mining_beams[GUN_COUNT];
    Enemy enemies[ENEMY_COUNT];
    ItemId loadout[SLOT_COUNT];
    unsigned owned;
    unsigned guns_enabled;
    unsigned station_storage[STORAGE_ITEMS];
    int credits, salvage, cells, launch_cells, batteries, launch_batteries, target, gun_focus;
    int rounds, launch_rounds;
    unsigned route_leg;
    ShopPanel shop_panel, shop_source;
    StationPage station_page, station_service;
    int inventory_row, dealer_row;
    bool shop_sell;
    bool sold, equipped, local_map;
    bool invert_y, aim_only, cruising;
    bool weapon_panel, weapon_release_pending;
    const char *notice;
    const char *info;
    Speaker notice_speaker;
    float notice_time, info_time;
} Game;
typedef struct {
    float x, y, strafe, strafe_up;
    bool brake, faster, fire;
    bool accept, alternate, back, pause, up, down;
    bool reverse, left, cruise, assist, aim_mode, hold_up, hold_down, hold_left, hold_right;
    bool battery, weapon_menu, missile, fire_held;
    bool launch,tab_left,tab_right;
    unsigned bounty_offer_id;
} Input;

int weapon_menu_focus(int focus,int count,Input input);

extern const Item items[ITEM_COUNT];
extern const CruiseLane cruise_lanes[CRUISE_LANE_COUNT];
extern const SystemSite system_sites[MAP_SITE_COUNT];
ContractOffer contract_offer(unsigned id);
ContractOffer board_offer(const Game *g,unsigned row);
unsigned bounty_board_rows(const Game *g);
bool chapter_jobs_active(const Game *g);
bool chapter_check_ride_ready(const Game *g);
const char *chapter_job_hint(const Game *g,MapSite *destination);
SystemSite system_site(const Game *g,MapSite site);
Vec docked_position(const Game *g);
Vec station_departure_position(const Game *g);
Vec station_port_mouth(const Game *g);
Vec station_arrival_scene_position(const Game *g);
extern const Vec jump_gate_position;
extern const Vec jump_gate_half_size;
extern const Vec cargo_dock_position;
extern const Vec tug_pickup;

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
Waypoint dock_waypoint(const Game *game);
bool dock_approach_point(const Game *game,Vec *point);
float tug_relative_speed(const Game *game);
unsigned mission_objects(const Game *game);
bool tug_gate_aligned(const Game *game);
bool chapter_freight_tow(const Game *game);
unsigned tug_gate(const Game *game);
bool gate_courier_visible(const Game *game,Vec *position);
Vec cruise_gate_position(unsigned gate);
Vec cruise_gate_exit_position(unsigned entrance);
bool cruise_gate_contact_visible(const Game *game,unsigned gate);
bool flight_target_visible(const Game *game,Vec position);
TargetCandidate flight_target_candidate(const Game *game);
Vec cruise_gate_direction(unsigned gate);
const char *cruise_gate_destination(unsigned gate);
MapSite sector_local_area(Vec position);
bool system_site_available(const Game *game,MapSite site);
bool plot_travel_route(Game *game,MapSite destination);
bool place_personal_waypoint(Game *game,Vec position);
void clear_travel_route(Game *game);
Vec sector_map_center(bool local,Vec focus,float *span);
const RouteGuide *travel_current_guide(const Game *game);
int travel_next_gate(const Game *game);
unsigned breakwater_arrival_leg(Vec position);
bool industrial_approach_point(MapSite site,Vec position,Vec *point);
bool breakwater_approach_point(Vec position,Vec mouth,Vec *point);
extern const Vec breakwater_clearance[2];
enum { TRAVEL_ROUTE_POINTS=2*ROUTE_GATES+ROUTE_GUIDES+8 };
unsigned travel_route_points(const Game *game,Vec points[TRAVEL_ROUTE_POINTS]);
bool travel_route_nearby(const Game *game);
float route_distance(const Game *game);
float route_eta(const Game *game);
bool game_map_input(Game *game,Input input);
bool auto_travel_available(const Game *game);
bool auto_travel_resume_available(const Game *game);
bool flight_threats_remain(const Game *game);
void game_open_supplies(Game *game);
void station_open(Game *game,StationPage page);
bool vector_contact(const Game *game, VectorContact *contact);
bool clear_plover_approach(const Game *game,VectorContact *contact,float acceleration);
bool waypoint_action_ready(const Game *game);
bool pier_cruise_lesson(const Game *game);
const char *handoff_status(const Game *game);
bool docking_pending(const Game *game);
bool docking_waiting_for_clearance(const Game *game);
float docking_progress(const Game *game);
void vector_cancel(Game *game);
SelectAction select_gesture(SelectGesture *gesture, bool enabled, bool pressed, bool held, float dt);
Vec aim_direction(const Game *game);
Vec breakwater_core(Vec berth);
enum { STATION_DEPARTURE_CLEARANCE=1500 };
Attitude freighter_attitude(const Game *game);
float plover_hull_percent(const Game *game);
WeaponPose weapon_pose(const Game *game, int mount, float size, Vec aim);
float ship_model_scale(const Game *game);
WeaponAim weapon_aim(const Game *game);
Vec aim_reference(const Game *game);
Vec flight_camera_origin(const Game *game);
Attitude flight_camera_attitude(const Game *game);
float flight_camera_aim_y(const Game *game);
bool weapons_lead(const Game *game, int enemy, Vec *point);
ItemId mounted_gun(const Game *game, int mount);
unsigned hardpoint_class(int mount);
int spare_guns(const Game *game, ItemId item);
bool has_upgrade(const Game *game);
float ship_turn(Attitude *axes,Vec target,const ShipSpec *ship,float dt);
bool ship_boost(float *energy,bool request,bool can_boost,float dt);
Vec ship_velocity_toward(Vec velocity,Vec target,float acceleration,float dt);
float ship_thrust(const ShipSpec *ship,bool boost);
float ship_boost_speed(float speed);
void flight_maneuver(Game *game, Input input, float dt);
void game_new(Game *game);
void game_begin_tug(Game *game);
bool tow_board_available(const Game *game);
void game_open_tow_board(Game *game);
unsigned tow_listing(const Game *game);
Vec tow_offer_destination(unsigned listing);
void game_step(Game *game, Input input, float dt);
const char *dealer_label(int row);
StationStock station_stock(StationPage page);
int dealer_price(int row);
ShopQuote shop_quote(const Game *game);
void shop_execute(Game *game, ShopQuote quote);
bool shop_can_sell(const Game *game);
const char *shop_blocker(const Game *game, ShopQuote quote);

#endif
