#ifndef BRINK_MINING_H
#define BRINK_MINING_H

#include "game.h"

enum { MINING_PARENT_FACES=20, MINING_FACE_PARTS=4, MINING_FACES=MINING_PARENT_FACES*MINING_FACE_PARTS, MINING_PATTERNS=10, MINING_STROKES=5 };
enum { CARGO_STACK_LIMIT=20 };
#define MINING_BLAST_SECONDS 6.0f

typedef struct { const char *name; int price; float speed; CargoClass class; unsigned capacity_kg; } MiningHull;
typedef struct { const char *name; int price; float range,seconds; } MiningTool;
typedef struct { const char *name,*material; unsigned long color; int payout,ore_value; unsigned unit_kg; } QuarryRock;
typedef struct { Vec a,b; float width; } VeinStroke;
typedef struct { unsigned rock; int vein; Vec point; } MiningAim;

extern const MiningHull mining_hulls[MINING_SHIP_COUNT];
extern const MiningTool mining_tools[MINING_LASER_COUNT];
enum { MINING_LISTINGS=3, REFINE_INPUT=3, REFINE_OUTPUT=2, KILN_UNITS=2, KILN_PAYOUT=85 };
typedef struct { unsigned ore; QuarryRock output; } RefiningRecipe;
extern const RefiningRecipe refining_recipes[REFINED_COUNT];
const QuarryRock *cargo_material(unsigned item);
unsigned cargo_material_count(const Game *g,MiningShip ship,unsigned item);
unsigned mining_listing_rock(unsigned row);
unsigned mining_contract_ore(const Game *g);
bool chapter_take_plates(Game *g);
unsigned mining_vein_ore(const Game *g,unsigned rock,unsigned vein);
unsigned refinery_limit(const Game *g,unsigned recipe);
bool refinery_process(Game *g,unsigned recipe,unsigned batches);
bool kiln_delivery_ready(const Game *g);
bool kiln_delivery_action(Game *g);
extern const QuarryRock quarry_rocks[MINING_ROCKS];

Vec mining_center(unsigned rock);
Vec mining_approach(unsigned rock);
void mining_face(unsigned rock,unsigned face,Vec points[3]);
Vec mining_shard_tip(unsigned rock,unsigned face);
Vec mining_shard_offset(unsigned rock,unsigned face);
void mining_vein_surface(unsigned rock,unsigned vein,Vec points[3]);
unsigned mining_vein_pattern(unsigned rock,unsigned vein);
void mining_strokes(unsigned rock,unsigned vein,VeinStroke strokes[MINING_STROKES]);
unsigned mining_vein_facets(unsigned rock,unsigned vein);
void mining_vein_facet(unsigned rock,unsigned vein,unsigned facet,Vec points[3]);
MiningLaser mining_weapon_type(ItemId item);
ItemId mining_weapon(MiningLaser laser);
void mining_sync_loadout(Game *g);
bool mining_laser_ready(const Game *g);
MiningAim mining_aim(const Game *g);
MiningAim mining_sight(const Game *g,float range);
MiningAim mining_ray(const Game *g,Vec origin,Vec ray,float distance);
void mining_step(Game *g,float dt);
bool mining_damage_vein(Game *g,MiningAim aim,MiningLaser laser,float dt);
void mining_refill(Game *g);
bool mining_field(const Game *g);
bool mining_collision(const Game *g);
unsigned mining_vein_count(const Game *g,unsigned rock);
unsigned cargo_class_capacity_kg(CargoClass class);
unsigned cargo_capacity_kg(MiningShip ship);
unsigned cargo_weight_kg(const Game *g,MiningShip ship);
unsigned cargo_free_kg(const Game *g,MiningShip ship);
unsigned cargo_fit_units(const Game *g,MiningShip ship,unsigned ore);
unsigned cargo_stack_count(const Game *g);
CargoStack cargo_stack_at(const Game *g,unsigned slot);
void cargo_layout(const Game *g,MiningShip ship,CargoStack slots[CARGO_SLOTS]);
unsigned cargo_equipment_count(const ShipFit *fit,ItemId item);
unsigned cargo_move_limit(const Game *g,MiningShip destination,CargoStack stack);
bool cargo_can_discard(const Game *g,CargoStack stack);
CargoStack cargo_ship_stack(const Game *g,MiningShip ship,unsigned slot);
bool cargo_rearrange(Game *g,MiningShip ship,unsigned from,unsigned to);
bool cargo_move_stack(Game *g,MiningShip source,unsigned slot,MiningShip destination,unsigned quantity);
bool cargo_discard(Game *g,MiningShip ship,unsigned slot);
bool cargo_sell_stack(Game *g,unsigned slot,unsigned quantity);
bool cargo_can_trade(const Game *g);
bool cargo_reserved(const Game *g,unsigned ore);
bool cargo_transfer(Game *g,unsigned ore,MiningShip destination,unsigned quantity);
CargoStack storage_source(const Game *g,bool withdraw,unsigned selection);
unsigned storage_transfer_limit(const Game *g,bool withdraw,unsigned selection);
bool storage_transfer(Game *g,bool withdraw,unsigned selection,unsigned quantity);
bool cargo_sell(Game *g,unsigned ore,unsigned quantity);
unsigned commodity_limit(const Game *g,unsigned ore,bool buy);
bool commodity_trade(Game *g,unsigned ore,unsigned quantity,bool buy);
bool mining_owns_ship(const Game *g,MiningShip ship);
unsigned mining_rows(const Game *g);
bool mining_buy_laser(Game *g,MiningLaser laser);
bool mining_fit_laser(Game *game, MiningLaser laser);
const char *mining_contract_block(const Game *g);
const char *mining_action(Game *g,Input in);

#endif
