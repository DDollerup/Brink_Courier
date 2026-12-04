#include "game.h"

#include <math.h>
#include <stddef.h>

#define PI 3.14159265359f

const Item items[ITEM_COUNT] = {
    [PULSE]         = {"PULSE REPEATER", WEAPON, 0, 9, .21f, 760, 600, 6, 1, 0, 0},
    [NEEDLE]        = {"NEEDLE REPEATER", WEAPON, 140, 22, .26f, 910, 720, 13, 3, 0, 0},
    [STOCK_SHIELD]  = {.name="DOCK SHIELD", .slot=SHIELD, .power=75,
                       .shield_recovery=11, .shield_rebuild=5},
    [FIELD_SHIELD]  = {.name="FIELD SHIELD", .slot=SHIELD, .price=130, .power=110,
                       .shield_recovery=15, .shield_rebuild=4},
    [STOCK_DRIVE]   = {.name="YARD DRIVE", .slot=DRIVE, .power=123},
    [COURIER_DRIVE] = {.name="COURIER DRIVE", .slot=DRIVE, .price=120, .power=165},
    [KITE]          = {"KITE LAUNCHER", WEAPON, 64, 32, 1.15f, 340, 850, 0, 2, 0, 0},
};

static const Slot gun_slots[GUN_COUNT]={WEAPON,STARBOARD,CENTER};

ItemId mounted_gun(const Game *g,int mount) { return g->loadout[gun_slots[mount]]; }
unsigned hardpoint_class(int mount) { return mount==2 ? 3 : 2; }

int spare_guns(const Game *g,ItemId item) {
    int total=item==PULSE ? 2 : (g->owned&(1u<<item))!=0;
    for (int i=0;i<GUN_COUNT;i++) total-=mounted_gun(g,i)==item;
    return total;
}

bool has_upgrade(const Game *g) {
    for (int i=0;i<GUN_COUNT;i++)
        if (mounted_gun(g,i)==NEEDLE || mounted_gun(g,i)==KITE) return true;
    return g->loadout[SHIELD]==FIELD_SHIELD || g->loadout[DRIVE]==COURIER_DRIVE;
}

Vec vec(float x, float y, float z) { return (Vec){x, y, z}; }
Vec add(Vec a, Vec b) { return vec(a.x+b.x,a.y+b.y,a.z+b.z); }
Vec sub(Vec a, Vec b) { return vec(a.x-b.x,a.y-b.y,a.z-b.z); }
Vec scale(Vec a, float amount) { return vec(a.x*amount,a.y*amount,a.z*amount); }
float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec cross(Vec a, Vec b) { return vec(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x); }
float length(Vec a) { return sqrtf(dot(a,a)); }
Vec unit(Vec v) { float size=length(v); return size>0 ? scale(v,1/size) : v; }
float clamp(float value, float min, float max) { return fminf(max,fmaxf(min,value)); }
Vec forward(float yaw, float pitch) { return vec(sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)); }
Vec right_axis(float yaw) { return vec(cosf(yaw),0,-sinf(yaw)); }
Vec up_axis(float yaw, float pitch) { return vec(-sinf(yaw)*sinf(pitch),cosf(pitch),-cosf(yaw)*sinf(pitch)); }

Attitude attitude_at(float yaw,float pitch) {
    return (Attitude){forward(yaw,pitch),right_axis(yaw),up_axis(yaw,pitch)};
}

Attitude bank_attitude(Attitude axes,float roll) {
    float cs=cosf(roll), sn=sinf(roll);
    return (Attitude){axes.forward,
        add(scale(axes.right,cs),scale(axes.up,sn)),
        add(scale(axes.up,cs),scale(axes.right,-sn))};
}

const char *objective(Stage stage) {
    const char *text[] = {
        "Launch from Breakwater", "Steer, raise throttle and boost", "Follow the outbound survey route",
        "Aim and disable the training drone", "Keep the hauler alive and clear both raiders",
        "Brake near the recorder and recover it", "Return to Breakwater and request docking",
        "Sell the seal, fit an upgrade and file the report", "Chapter 1 complete",
    };
    return text[stage];
}

static const Waypoint outbound[]={
    {{4800,300,28500},"RANGE RELAY",950,0},
    {{-6800,450,53500},"EDGE RELAY",950,0},
    {{8200,150,80500},"TRAINING RANGE",850,65}
};
static const Waypoint inbound[]={
    {{9000,-300,49000},"RETURN RELAY",950,0},
    {{-280,90,4200},"PORT APPROACH",1250,95}
};
enum { OUTBOUND_FINAL=sizeof(outbound)/sizeof(*outbound) };
_Static_assert(sizeof(inbound)/sizeof(*inbound)==CHAPTER_DOCK_LEG,"Keep the berth after the inbound relays.");

Waypoint chapter_waypoint(const Game *g) {
    if (g->stage==RETURN)
        return g->route_leg<CHAPTER_DOCK_LEG ? inbound[g->route_leg] :
               (Waypoint){g->station,"BERTH",155,54};
    if (g->stage==BEACON && g->route_leg>0) return outbound[g->route_leg-1];
    if (g->stage==DEFEND) return (Waypoint){g->barge,"PLOVER",0,0};
    if (g->stage==RECOVER) return (Waypoint){g->cargo,"RECORDER",100,48};
    return (Waypoint){g->beacon,"PIER BUOY",230,0};
}

static void notice(Game *g, const char *text) {
    g->notice = text;
    g->notice_time = 3.5f;
}

void game_new(Game *g) {
    *g = (Game){.screen=BERTH, .stage=LAUNCH, .credits=90, .hull=100, .shield=75,
                .energy=100, .weapon_charge=100, .cells=1, .batteries=1, .target=-1, .escort_health=100,
                .owned=(1u<<PULSE)|(1u<<STOCK_SHIELD)|(1u<<STOCK_DRIVE),
                .loadout={PULSE,STOCK_SHIELD,STOCK_DRIVE,PULSE,EMPTY}, .guns_enabled=3, .gun_focus=2,
                .shop_panel=SHOP_TRANSACTION, .shop_source=SHOP_TRANSACTION, .inventory_row=INV_CENTER,
                .station_service=STATION_OPS,
                .attitude={{0,0,1},{1,0,0},{0,1,0}}, .chase_forward={0,0,1},
                .station={0,0,-170}, .beacon={120,45,3300}, .barge={8320,170,81000}};
}

static void launch(Game *g) {
    g->screen = FLIGHT;
    g->stage = CONTROLS;
    g->throttle = .30f;
    g->launch_cells = g->cells;
    g->launch_batteries = g->batteries;
    g->launch_rounds = g->rounds;
    g->weapon_panel=false;
    notice(g,"TAMSIN  /  Take the Kestrel out to the pier buoy.");
}

static void spawn(Game *g, int index, Vec pos, float yaw, float hull) {
    g->enemies[index] = (Enemy){.alive=true,.position=pos,.yaw=yaw,.hull=hull,.shot=1.5f};
}

static void dock(Game *g) {
    g->screen = BERTH;
    g->stage = OUTFIT;
    g->credits += 125;
    g->hull = 100;
    g->shield = items[g->loadout[SHIELD]].power;
    g->shield_offline=0;
    g->weapon_charge=100;
    g->shop_panel=SHOP_TRANSACTION;
    g->shop_source=SHOP_TRANSACTION;
    g->inventory_row=g->gun_focus;
    g->dealer_row=SALE_NEEDLE;
    g->shop_sell=false;
    g->station_page=STATION_HUB;
    g->station_service=STATION_EXCHANGE;
    radio_begin(&g->radio,RADIO_NONE);
    cutscene_begin(&g->cinematic,SCENE_DOCK);
    notice(g,"TAMSIN  /  Dock fees waived. File that recorder.");
}

Vec breakwater_core(Vec berth) { return add(berth,vec(610,120,-1880)); }
Vec breakwater_collar(Vec berth) { return add(berth,vec(0,0,-94)); }

Attitude freighter_attitude(const Game *g) {
    float yaw=atan2f(g->barge_course.x,g->barge_course.z);
    return attitude_at(yaw,0);
}

static const ItemId dealer_parts[]={NEEDLE,KITE,FIELD_SHIELD,COURIER_DRIVE};

const char *dealer_label(int row) {
    const char *supplies[]={"Repair cell","Shield battery","Kite round"};
    return row<SALE_CELL ? items[dealer_parts[row]].name : supplies[row-SALE_CELL];
}

int dealer_price(int row) {
    const int supplies[]={20,25,12};
    return row<SALE_CELL ? items[dealer_parts[row]].price : supplies[row-SALE_CELL];
}

static ShopQuote gun_quote(const Game *g,ItemId item,bool for_sale) {
    if (item!=PULSE && g->shop_sell && spare_guns(g,item)>0)
        return (ShopQuote){SHOP_SELL,item,items[item].name,items[item].price/2};
    if (for_sale && !(g->owned&(1u<<item)))
        return (ShopQuote){SHOP_PURCHASE,item,items[item].name,-items[item].price};
    if (spare_guns(g,item)>0)
        return (ShopQuote){SHOP_FIT,item,items[item].name,0};
    return (ShopQuote){SHOP_INSPECT,item,items[item].name,0};
}

ShopQuote shop_quote(const Game *g) {
    if (g->shop_source==SHOP_TRANSACTION)
        return g->stage==LAUNCH ? (ShopQuote){SHOP_LAUNCH,EMPTY,"Launch",0}
                               : (ShopQuote){SHOP_FILE,EMPTY,"File recorder report",0};
    if (g->shop_source==SHOP_DEALER) {
        int row=g->dealer_row;
        if (row==SALE_NEEDLE || row==SALE_KITE) return gun_quote(g,dealer_parts[row],true);
        if (row>=SALE_CELL) {
            const ShopAction actions[]={SHOP_CELL,SHOP_BATTERY,SHOP_ROUND};
            return (ShopQuote){actions[row-SALE_CELL],EMPTY,dealer_label(row),-dealer_price(row)};
        }
        ItemId item=dealer_parts[row];
        int cost=(g->owned&(1u<<item)) ? 0 : items[item].price;
        ShopAction action=g->loadout[items[item].slot]==item ? SHOP_INSPECT : SHOP_OUTFIT;
        return (ShopQuote){action,item,items[item].name,-cost};
    }
    int row=g->inventory_row;
    if (row<=INV_CENTER) {
        ItemId item=mounted_gun(g,row);
        if (item==EMPTY) return (ShopQuote){SHOP_INSPECT,EMPTY,"Empty hardpoint",0};
        ShopAction action=(g->guns_enabled&(1u<<row)) ? SHOP_STOW : SHOP_ARM;
        return (ShopQuote){action,item,items[item].name,0};
    }
    if (row==INV_SHIELD || row==INV_DRIVE) {
        Slot slot=row==INV_SHIELD ? SHIELD : DRIVE;
        ItemId upgrade=slot==SHIELD ? FIELD_SHIELD : COURIER_DRIVE;
        ItemId item=g->loadout[slot];
        if (item==upgrade)
            return (ShopQuote){SHOP_STOCK,item,items[item].name,0};
        if (g->owned&(1u<<upgrade))
            return (ShopQuote){SHOP_OUTFIT,upgrade,items[upgrade].name,0};
        return (ShopQuote){SHOP_INSPECT,item,items[item].name,0};
    }
    if (row<=INV_KITE) {
        const ItemId spares[]={PULSE,NEEDLE,KITE};
        return gun_quote(g,spares[row-INV_PULSE],false);
    }
    const char *supplies[]={"Cargo seal","Repair cell","Shield battery","Kite round"};
    if (row==INV_SEAL && g->salvage) return (ShopQuote){SHOP_SELL_SEAL,EMPTY,supplies[0],110};
    return (ShopQuote){SHOP_INSPECT,EMPTY,supplies[row-INV_SEAL],0};
}

bool shop_can_sell(const Game *g) {
    ShopQuote quote=shop_quote(g);
    if (g->shop_source==SHOP_INVENTORY && g->inventory_row<=INV_DRIVE) return false;
    return (quote.item==NEEDLE || quote.item==KITE) && spare_guns(g,quote.item)>0;
}

const char *shop_blocker(const Game *g,ShopQuote quote) {
    if (g->credits+quote.credits<0) return "Insufficient credits.";
    if (quote.action==SHOP_FIT && items[quote.item].grade>hardpoint_class(g->gun_focus))
        return "Weapon class exceeds mount rating.";
    if (quote.action==SHOP_FILE && (!g->sold || !g->equipped))
        return "Sell the cargo seal and fit an upgrade first.";
    if (quote.action==SHOP_LAUNCH) {
        for (int mount=0;mount<GUN_COUNT;mount++) {
            ItemId id=mounted_gun(g,mount);
            if ((g->guns_enabled&(1u<<mount)) && (id==PULSE || id==NEEDLE)) return NULL;
        }
        return "Fit and enable an energy gun before launch.";
    }
    if (quote.action==SHOP_CELL && g->cells+(g->stage==LAUNCH ? 1 : g->salvage)>=HOLD_LIMIT)
        return g->stage==LAUNCH ? "One hold slot is reserved for recovery." : "Hold is full.";
    if (quote.action==SHOP_BATTERY && g->batteries>=BATTERY_LIMIT) return "Battery rack is full.";
    if (quote.action==SHOP_ROUND && g->rounds>=ROUND_LIMIT) return "Missile rack is full.";
    return NULL;
}

static void outfit(Game *g, ItemId item, bool switch_to_stock) {
    const Item *spec = &items[item];
    if (switch_to_stock) {
        const ItemId stock[] = {PULSE,STOCK_SHIELD,STOCK_DRIVE};
        g->loadout[spec->slot] = stock[spec->slot];
        g->shield = items[g->loadout[SHIELD]].power;
        notice(g,"Stock part fitted.");
        return;
    }
    const unsigned bit = 1u << item;
    if (!(g->owned & bit)) {
        if (g->credits < spec->price) {
            notice(g,"Insufficient credits.");
            return;
        }
        g->credits -= spec->price;
        g->owned |= bit;
    }
    g->loadout[spec->slot] = item;
    g->shield = items[g->loadout[SHIELD]].power;
    notice(g,"Equipment fitted.");
}

static void fit_gun(Game *g,ItemId item) {
    int mount=g->gun_focus;
    if (item!=EMPTY) {
        if (mounted_gun(g,mount)==item) {
            g->guns_enabled|=1u<<mount;
            notice(g,"Weapon armed.");
            return;
        }
        if (items[item].grade>hardpoint_class(mount)) { notice(g,"Weapon class exceeds mount rating."); return; }
        if (spare_guns(g,item)<=0) { notice(g,"No spare of this gun in the hold."); return; }
    } else if (mounted_gun(g,mount)==EMPTY) {
        return;
    }
    g->loadout[gun_slots[mount]]=item;
    if (item==EMPTY) g->guns_enabled&=~(1u<<mount);
    else g->guns_enabled|=1u<<mount;
    notice(g,item==EMPTY ? "Weapon stowed in hold." : "Weapon fitted to hardpoint.");
}

static void shop_execute(Game *g,ShopQuote quote) {
    const char *block=shop_blocker(g,quote);
    if (block) { notice(g,block); return; }
    switch (quote.action) {
        case SHOP_INSPECT: break;
        case SHOP_LAUNCH:
            launch(g);
            cutscene_begin(&g->cinematic,SCENE_LAUNCH);
            break;
        case SHOP_FILE:
            g->screen=DEBRIEF;
            g->stage=FILED;
            cutscene_begin(&g->cinematic,SCENE_REPORT);
            break;
        case SHOP_SELL_SEAL:
            g->salvage--;
            g->credits+=quote.credits;
            g->sold=true;
            notice(g,"Bonded vault logged the seal. Paid 110 cr.");
            break;
        case SHOP_PURCHASE:
            g->credits+=quote.credits;
            g->owned|=1u<<quote.item;
            notice(g,"Weapon in hold. Cross again to fit it.");
            break;
        case SHOP_FIT:
        case SHOP_ARM: fit_gun(g,quote.item); break;
        case SHOP_STOW: fit_gun(g,EMPTY); break;
        case SHOP_SELL:
            g->owned&=~(1u<<quote.item);
            g->credits+=quote.credits;
            g->shop_sell=false;
            notice(g,"Spare weapon sold.");
            break;
        case SHOP_OUTFIT: outfit(g,quote.item,false); break;
        case SHOP_STOCK: outfit(g,quote.item,true); break;
        case SHOP_CELL:
            g->credits+=quote.credits;
            g->cells++;
            notice(g,"Repair cell transferred.");
            break;
        case SHOP_BATTERY:
            g->credits+=quote.credits;
            g->batteries++;
            notice(g,"Shield battery transferred.");
            break;
        case SHOP_ROUND:
            g->credits+=quote.credits;
            g->rounds++;
            notice(g,"Kite round transferred.");
            break;
    }
    g->equipped=has_upgrade(g);
}

static void shop_open_transaction(Game *g) {
    if (g->shop_source==SHOP_INVENTORY && g->inventory_row<=INV_CENTER)
        g->gun_focus=g->inventory_row;
    g->shop_panel=SHOP_TRANSACTION;
}

StationStock station_stock(StationPage page) {
    if (page==STATION_EXCHANGE)
        return (StationStock){INV_SEAL,INVENTORY_ROWS-INV_SEAL,SALE_CELL,DEALER_ROWS-SALE_CELL};
    return (StationStock){INV_PORT,INV_SEAL,SALE_NEEDLE,SALE_CELL};
}

static void station_open(Game *g,StationPage page) {
    g->station_page=page;
    g->shop_sell=false;
    if (page==STATION_HUB) return;
    if (page==STATION_OPS) {
        g->shop_panel=g->shop_source=SHOP_TRANSACTION;
        return;
    }
    StationStock stock=station_stock(page);
    g->inventory_row=page==STATION_OUTFITTER ? g->gun_focus : stock.inventory_first;
    g->dealer_row=stock.dealer_first;
    g->shop_panel=g->shop_source=page==STATION_OUTFITTER ? SHOP_DEALER : SHOP_INVENTORY;
}

static int next_row(int row,int first,int count,int direction) {
    return first+(row-first+direction+count)%count;
}

static void berth_step(Game *g,Input in) {
    if (in.pause) { station_open(g,STATION_OPS); return; }
    int direction=(int)in.down-(int)in.up;
    if (g->station_page==STATION_HUB) {
        g->station_service=(StationPage)next_row(g->station_service,STATION_OUTFITTER,STATION_PAGES-1,direction);
        if (in.accept) station_open(g,g->station_service);
        return;
    }
    if (g->station_page==STATION_OPS) {
        if (in.back) station_open(g,STATION_HUB);
        else if (in.accept) shop_execute(g,shop_quote(g));
        return;
    }
    int horizontal=(int)in.aim_mode-(int)in.drift;
    if (horizontal) {
        int panel=(int)g->shop_panel+horizontal;
        if (panel<SHOP_INVENTORY || panel>SHOP_DEALER) return;
        if (panel==SHOP_TRANSACTION) shop_open_transaction(g);
        else {
            g->shop_panel=(ShopPanel)panel;
            g->shop_source=(ShopPanel)panel;
            g->shop_sell=false;
        }
        return;
    }
    if (g->shop_panel==SHOP_TRANSACTION) {
        if (in.back) {
            g->shop_panel=g->shop_source;
            g->shop_sell=false;
        } else if (in.alternate && shop_can_sell(g)) {
            g->shop_sell=!g->shop_sell;
        } else if (in.accept) {
            shop_execute(g,shop_quote(g));
        }
        return;
    }
    if (in.back) {
        station_open(g,STATION_HUB);
        return;
    }
    StationStock stock=station_stock(g->station_page);
    if (g->shop_panel==SHOP_INVENTORY)
        g->inventory_row=next_row(g->inventory_row,stock.inventory_first,stock.inventory_count,direction);
    else
        g->dealer_row=next_row(g->dealer_row,stock.dealer_first,stock.dealer_count,direction);
    if (in.accept) shop_open_transaction(g);
}

static void turn_toward(Enemy *enemy, Vec delta, float dt) {
    float yaw = atan2f(delta.x,delta.z);
    float pitch = atan2f(delta.y,hypotf(delta.x,delta.z));
    float diff = remainderf(yaw-enemy->yaw,2*PI);
    enemy->yaw += clamp(diff,-1.7f*dt,1.7f*dt);
    enemy->pitch += clamp(pitch-enemy->pitch,-1.2f*dt,1.2f*dt);
}

static void damage_player(Game *g, float damage) {
    float absorbed = fminf(g->shield,damage);
    g->shield -= absorbed;
    if (absorbed>0 && g->shield<=0)
        g->shield_offline=items[g->loadout[SHIELD]].shield_rebuild;
    g->hull = fmaxf(0,g->hull - (damage-absorbed));
    g->hit_timer = 3;
}

static void enemy_step(Game *g, int index, float dt) {
    Enemy *e = &g->enemies[index];
    if (!e->alive || index == 0) return;
    bool attack_player = index == 2 && length(sub(e->position,g->position)) < 470;
    Vec approach=scale(freighter_attitude(g).right,index==1 ? -96 : 96);
    Vec goal = attack_player ? g->position : add(g->barge,approach);
    Vec delta = sub(goal,e->position);
    float range = length(delta);
    e->timer += dt;
    e->shot -= dt;
    switch (e->state) {
        case ACQUIRE:
            if (range < 245) { e->state = STRAFE; e->timer = 0; }
            break;
        case STRAFE:
            if (e->shot <= 0 && range < 290 &&
                dot(forward(e->yaw,e->pitch),delta) > range*.82f) {
                if (attack_player) damage_player(g,10);
                else g->escort_health = fmaxf(0,g->escort_health-7);
                e->shot = 1.65f;
            }
            if (range < 105 || e->timer > 3.5f) { e->state = BREAK; e->timer = 0; }
            break;
        case BREAK:
            goal = add(goal,vec(index == 1 ? -260 : 260,95,-75));
            if (e->timer > 2.4f) { e->state = REJOIN; e->timer = 0; }
            break;
        case REJOIN:
            goal = add(goal,vec(index == 1 ? -180 : 180,50,165));
            if (e->timer > 2) { e->state=ACQUIRE; e->timer=0; }
            break;
    }
    turn_toward(e, sub(goal,e->position),dt);
    e->speed = e->state == BREAK ? 94 : 73;
    e->position = add(e->position,scale(forward(e->yaw,e->pitch),e->speed*dt));
}

static const float enemy_radius=17;

static Vec mount_pivot(const Game *g,Attitude axes,int mount,float size) {
    // Positions in Cutter model units, with the vertical axis already converted from CAD.
    const Vec sockets[GUN_COUNT]={{-30,8,-17},{30,8,-17},{0,16,-14}};
    Vec socket=sockets[mount];
    return add(g->position,scale(add(scale(axes.right,socket.x),
        add(scale(axes.up,socket.y),scale(axes.forward,socket.z))),size));
}

WeaponPose weapon_pose(const Game *g,int mount,float size,Vec aim) {
    Attitude body=bank_attitude(g->attitude,g->bank);
    Vec pivot=mount_pivot(g,body,mount,size);
    Vec heading=unit(sub(aim,pivot));
    Vec right=unit(cross(body.up,heading));
    return (WeaponPose){pivot,{heading,right,cross(heading,right)}};
}

static float muzzle_offset(ItemId id) {
    // Match the forward tips in the Solid Craft exports.
    return (id==NEEDLE ? 26 : 18)*CUTTER_SCALE;
}

static bool gun_lead(const Game *g,int id,ItemId item,Vec origin,Vec *point) {
    if (id<0 || id>=ENEMY_COUNT || !g->enemies[id].alive) return false;
    const Item *gun=&items[item];
    const Enemy *enemy=&g->enemies[id];
    Vec offset=sub(enemy->position,origin);
    Vec velocity=scale(forward(enemy->yaw,enemy->pitch),enemy->speed);
    float a=gun->projectile_speed*gun->projectile_speed-dot(velocity,velocity);
    if (a<=0) return false;
    float muzzle=muzzle_offset(item);
    float b=dot(offset,velocity)-muzzle*gun->projectile_speed;
    float c=dot(offset,offset)-muzzle*muzzle;
    float intercept=c>0 ? (b+sqrtf(b*b+a*c))/a : 0;
    if (intercept*gun->projectile_speed>gun->range) return false;
    *point=add(enemy->position,scale(velocity,intercept));
    return true;
}

bool weapons_lead(const Game *g,int id,Vec *point) {
    Attitude body=bank_attitude(g->attitude,g->bank);
    for (int mount=0;mount<GUN_COUNT;mount++) {
        ItemId item=mounted_gun(g,mount);
        if ((g->guns_enabled&(1u<<mount)) && item!=EMPTY && item!=KITE &&
            gun_lead(g,id,item,mount_pivot(g,body,mount,CUTTER_SCALE),point)) return true;
    }
    return false;
}

WeaponAim weapon_aim(const Game *g) {
    WeaponAim aim={0};
    aim.has_lead=weapons_lead(g,g->target,&aim.lead);
    float distance=aim.has_lead ? fmaxf(100,length(sub(aim.lead,g->position))) : 420;
    aim.point=add(g->position,scale(aim_direction(g),distance));
    return aim;
}

static int choose_target(const Game *g) {
    Vec aim=aim_direction(g);
    int under_sight=-1;
    float best=.969f;
    for (int id=0;id<ENEMY_COUNT;id++) if (g->enemies[id].alive) {
        Vec delta=sub(g->enemies[id].position,g->position);
        float extent=length(delta);
        if (extent<=0 || extent>1200) continue;
        float alignment=dot(aim,delta)/extent;
        if (alignment>best) {
            best=alignment;
            under_sight=id;
        }
    }
    if (under_sight>=0 && under_sight!=g->target) return under_sight;
    for (int step=1;step<=ENEMY_COUNT;step++) {
        int id=(g->target+step)%ENEMY_COUNT;
        if (g->enemies[id].alive) return id;
    }
    return -1;
}

static void fire_mount(Game *g,int mount,ItemId item,Vec aim) {
    const Item *weapon=&items[item];
    WeaponPose pose=weapon_pose(g,mount,CUTTER_SCALE,aim);
    Vec firing=pose.axes.forward;
    Vec origin=add(pose.pivot,scale(firing,muzzle_offset(item)));
    for (int i=0;i<BOLT_COUNT;i++) if (g->bolts[i].remaining<=0) {
        g->bolts[i]=(Bolt){origin,firing,weapon->range,weapon->power,
                           weapon->projectile_speed,weapon->range,0};
        g->weapon_charge-=weapon->charge;
        g->gun_cooldown[mount]=weapon->cadence;
        g->cooldown=weapon->cadence;
        break;
    }
}

static void fire(Game *g) {
    if (g->cruise_charge>0 || g->cruising) return;
    Vec aim=weapon_aim(g).point;
    for (int mount=0;mount<GUN_COUNT;mount++) {
        ItemId item=mounted_gun(g,mount);
        if (item!=EMPTY && item!=KITE && (g->guns_enabled&(1u<<mount)) && g->gun_cooldown[mount]<=0 &&
            g->weapon_charge>=items[item].charge)
            fire_mount(g,mount,item,aim);
    }
}

static void launch_missile(Game *g) {
    if (g->cruise_charge>0 || g->cruising) { notice(g,"Missiles are safed in cruise."); return; }
    int mount=0;
    while (mount<GUN_COUNT && (mounted_gun(g,mount)!=KITE || !(g->guns_enabled&(1u<<mount))))
        mount++;
    if (mount==GUN_COUNT) { notice(g,"Arm a fitted Kite launcher first."); return; }
    if (!g->rounds) { notice(g,"Kite launcher has no rounds."); return; }
    if (g->gun_cooldown[mount]>0) return;
    int target=g->target;
    if (target<0 || !g->enemies[target].alive) { notice(g,"Track a contact for missile lock."); return; }
    const Item *spec=&items[KITE];
    WeaponPose pose=weapon_pose(g,mount,CUTTER_SCALE,weapon_aim(g).point);
    Vec heading=pose.axes.forward;
    Vec origin=add(pose.pivot,scale(heading,muzzle_offset(KITE)));
    Vec offset=sub(g->enemies[target].position,origin);
    float distance=length(offset);
    if (distance>spec->range || dot(offset,heading)<distance*.985f) {
        notice(g,"Put the sight near the tracked target.");
        return;
    }
    for (int i=0;i<BOLT_COUNT;i++) if (g->bolts[i].remaining<=0) {
        g->bolts[i]=(Bolt){origin,heading,spec->range,spec->power,
                           spec->projectile_speed,spec->range,target+1};
        g->rounds--;
        g->gun_cooldown[mount]=spec->cadence;
        return;
    }
}

static void advance_bolts(Game *g,float dt) {
    for (int i=0;i<BOLT_COUNT;i++) {
        Bolt *bolt=&g->bolts[i];
        if (bolt->remaining<=0) continue;
        if (bolt->guidance && bolt->remaining<bolt->range-18 &&
            g->enemies[bolt->guidance-1].alive) {
            Vec sought=unit(sub(g->enemies[bolt->guidance-1].position,bolt->position));
            Vec turn=add(bolt->direction,scale(sub(sought,bolt->direction),fminf(1,3*dt)));
            bolt->direction=unit(turn);
        }
        float distance=fminf(bolt->remaining,bolt->speed*dt);
        float nearest=distance;
        int hit=-1;
        for (int id=0;id<ENEMY_COUNT;id++) if (g->enemies[id].alive) {
            Vec offset=sub(g->enemies[id].position,bolt->position);
            float entry=dot(offset,bolt->direction);
            float miss=dot(offset,offset)-entry*entry;
            float radius=enemy_radius*enemy_radius;
            if (miss>radius) continue;
            float reach=sqrtf(radius-miss);
            if (entry+reach<0 || entry-reach>nearest) continue;
            nearest=fmaxf(0,entry-reach);
            hit=id;
        }
        bolt->position=add(bolt->position,scale(bolt->direction,nearest));
        bolt->remaining-=nearest;
        if (hit<0) continue;
        bolt->remaining=0;
        g->trace=bolt->position;
        g->trace_time=.12f;
        Enemy *enemy=&g->enemies[hit];
        enemy->hull-=bolt->damage;
        if (enemy->hull>0) continue;
        enemy->alive=false;
        if (g->target==hit) g->target=-1;
        notice(g,hit==0 ? "Training drone disabled." : "Raider disabled. Find the next contact.");
    }
}

static bool reached(const Game *g,Waypoint waypoint) {
    return length(sub(g->position,waypoint.position))<waypoint.radius &&
           (waypoint.speed_limit==0 || g->speed<waypoint.speed_limit);
}

static void next_objective(Game *g, Input in) {
    switch (g->stage) {
        case CONTROLS:
            if (g->steering_learned && g->thrust_learned && g->boosted) {
                g->stage = BEACON;
                notice(g,"TAMSIN  /  Follow the amber diamond.");
            }
            break;
        case BEACON:
            if (!reached(g,chapter_waypoint(g))) break;
            if (g->route_leg<OUTBOUND_FINAL) {
                static const char *cues[]={
                    "TAMSIN  /  You're clear of the port. Select spools cruise.",
                    "TAMSIN  /  Range relay logged. Steer for the next relay.",
                    "TAMSIN  /  Training range ahead. Drop cruise and brake."
                };
                static const RadioId calls[]={RADIO_PIER,RADIO_RANGE,RADIO_EDGE};
                radio_begin(&g->radio,calls[g->route_leg]);
                notice(g,cues[g->route_leg++]);
            } else {
                g->stage = TRACK;
                radio_begin(&g->radio,RADIO_NONE);
                spawn(g,0,add(g->position,scale(g->attitude.forward,290)),PI,42);
                notice(g,"TAMSIN  /  Put the sight on the drone. R fires.");
            }
            break;
        case TRACK:
            if (!g->enemies[0].alive) {
                g->stage = DEFEND;
                Vec nose=g->attitude.forward;
                Vec horizontal=vec(nose.x,0,nose.z);
                g->barge_course=dot(horizontal,horizontal)>.0001f ? unit(horizontal) : vec(0,0,1);
                g->barge = add(g->position,scale(g->attitude.forward,340));
                Vec flank = g->attitude.right;
                spawn(g,1,add(add(g->barge,scale(flank,-110)),vec(0,35,90)),PI,54);
                spawn(g,2,add(add(g->barge,scale(flank,125)),vec(0,10,140)),PI,72);
                cutscene_begin(&g->cinematic,SCENE_AMBUSH);
                notice(g,"OREL  /  Real contacts. Keep them off my hauler!");
            }
            break;
        case DEFEND:
            if (!g->enemies[1].alive && !g->enemies[2].alive) {
                g->stage = RECOVER;
                g->cargo = add(g->position,scale(g->attitude.forward,145));
                cutscene_begin(&g->cinematic,SCENE_RECORDER);
                notice(g,"OREL  /  Recorder ejected. Slow down to recover it.");
            }
            break;
        case RECOVER:
            if (in.accept && reached(g,chapter_waypoint(g))) {
                g->stage = RETURN;
                g->route_leg = 0;
                g->salvage = 1;
                radio_begin(&g->radio,RADIO_RECOVERY);
                notice(g,"TAMSIN  /  Cargo logged. Cruise back via the return relay.");
            } else if (in.accept) notice(g,"Recovery requires 100 m and under 48 m/s.");
            break;
        case RETURN:
            if (g->route_leg<CHAPTER_DOCK_LEG) {
                if (reached(g,chapter_waypoint(g))) {
                    g->route_leg++;
                    if (g->route_leg==1) radio_begin(&g->radio,RADIO_RETURN);
                    notice(g,g->route_leg==CHAPTER_DOCK_LEG ? "TAMSIN  /  You're in port. Proceed to the collar." :
                           "TAMSIN  /  Return relay logged. Drop cruise at the port approach.");
                }
            } else if (in.accept) {
                if (reached(g,chapter_waypoint(g))) dock(g);
                else notice(g,"Docking requires 155 m and under 54 m/s.");
            }
            break;
        default: break;
    }
}

static void resolve_collision(Game *g,Vec center,Attitude axes,Vec half_size) {
    Vec delta=sub(g->position,center);
    float x=dot(delta,axes.right),y=dot(delta,axes.up),z=dot(delta,axes.forward);
    float dx=half_size.x-fabsf(x),dy=half_size.y-fabsf(y),dz=half_size.z-fabsf(z);
    if (dx<=0 || dy<=0 || dz<=0) return;
    Vec push;
    if (dx<=dy && dx<=dz) push=scale(axes.right,copysignf(dx+.5f,x));
    else if (dy<=dz) push=scale(axes.up,copysignf(dy+.5f,y));
    else push=scale(axes.forward,copysignf(dz+.5f,z));
    g->position=add(g->position,push);
    if (g->speed>34) {
        damage_player(g,fminf(32,g->speed*.19f));
        notice(g,"Contact with structure.");
    }
    g->speed=0;
    g->velocity=vec(0,0,0);
    g->cruising=false;
    g->cruise_charge=0;
}

static void resolve_structure_collisions(Game *g) {
    Attitude aligned={{0,0,1},{1,0,0},{0,1,0}};
    Vec core=breakwater_core(g->station);
    Vec collar=breakwater_collar(g->station);
    resolve_collision(g,core,aligned,vec(474,263,542));
    resolve_collision(g,add(core,vec(0,-64,-20)),aligned,vec(1882,94,172));
    resolve_collision(g,add(core,vec(-610,-120,1124)),aligned,vec(60,34,699));
    for (int side=-1;side<=1;side+=2) {
        resolve_collision(g,add(core,vec(side*1242,12,-55)),aligned,vec(695,245,350));
        resolve_collision(g,add(core,vec(side*1242,318,-125)),aligned,vec(643,77,264));
        resolve_collision(g,add(collar,vec(side*81,0,0)),aligned,vec(22,70,43));
    }
    resolve_collision(g,add(collar,vec(0,85,0)),aligned,vec(110,31,45));
    resolve_collision(g,add(collar,vec(0,-85,0)),aligned,vec(79,35,45));
    if (g->stage>=DEFEND) {
        Attitude hull=freighter_attitude(g);
        resolve_collision(g,add(g->barge,scale(hull.forward,-12)),hull,vec(89,43,246));
    }
}

static void control_flight(Game *g, Input in, float dt) {
    if (in.weapon_menu) g->weapon_panel=!g->weapon_panel;
    if (g->weapon_panel) {
        if (in.up || in.down)
            g->gun_focus=(g->gun_focus+(in.up ? GUN_COUNT-1 : 1))%GUN_COUNT;
        if (in.accept && mounted_gun(g,g->gun_focus)!=EMPTY)
            g->guns_enabled^=1u<<g->gun_focus;
        if (in.back) g->weapon_panel=false;
        in.up=in.down=in.hold_up=in.hold_down=in.accept=in.back=in.fire=in.missile=false;
    }
    if (in.back) g->map = !g->map;
    const Item *shield=&items[g->loadout[SHIELD]];
    if (in.battery) {
        if (g->batteries && g->shield<shield->power) {
            g->batteries--;
            g->shield=fminf(shield->power,g->shield+45);
            g->shield_offline=0;
            notice(g,"Shield battery discharged.");
        } else notice(g,g->batteries ? "Shield charge full." : "No shield batteries.");
    }
    if (in.alternate) {
        if (g->cells && g->hull < 100) {
            g->cells--;
            g->hull = fminf(100,g->hull+38);
            notice(g,"Repair cell used.");
        } else notice(g,g->cells ? "Hull integrity full." : "No repair cells.");
    }
    flight_maneuver(g,in,dt);
    if (in.accept && (g->stage==TRACK || g->stage==DEFEND)) {
        g->target=choose_target(g);
        if (g->target>=0) notice(g,"Target tracked. Use the lead marker.");
    }
    resolve_structure_collisions(g);
    g->shield_offline=fmaxf(0,g->shield_offline-dt);
    if (g->hit_timer<=0 && g->shield_offline==0)
        g->shield=fminf(shield->power,g->shield+shield->shield_recovery*dt);
    g->weapon_charge=fminf(100,g->weapon_charge+25*dt);
    for (int mount=0;mount<GUN_COUNT;mount++) g->gun_cooldown[mount]-=dt;
    if (in.fire) fire(g);
    if (in.missile) launch_missile(g);
}

void game_step(Game *g, Input in, float dt) {
    if (g->cinematic.id!=SCENE_NONE) {
        cutscene_step(&g->cinematic,dt,in.accept,in.back,in.pause);
        return;
    }
    g->notice_time -= dt;
    if (g->screen == BERTH) { berth_step(g,in); return; }
    if (g->screen == DEBRIEF || g->screen == LOST) {
        if (in.accept) {
            Game prior = *g;
            game_new(g);
            g->invert_y = prior.invert_y;
            if (prior.screen == LOST) {
                g->cells = prior.launch_cells;
                g->batteries = prior.launch_batteries;
                g->rounds = prior.launch_rounds;
                g->credits = prior.credits;
                g->owned = prior.owned;
                for (int slot=0;slot<SLOT_COUNT;slot++) g->loadout[slot] = prior.loadout[slot];
                g->guns_enabled=prior.guns_enabled;
                if (!g->guns_enabled)
                    for (int mount=0;mount<GUN_COUNT;mount++)
                        if (mounted_gun(g,mount)!=EMPTY) g->guns_enabled|=1u<<mount;
                g->shield = items[g->loadout[SHIELD]].power;
                launch(g);
            }
        }
        return;
    }
    if (in.pause) { g->screen = g->screen == PAUSE ? FLIGHT : PAUSE; return; }
    if (g->screen == PAUSE) {
        if (in.alternate) g->invert_y = !g->invert_y;
        if (in.accept || in.back) g->screen = FLIGHT;
        return;
    }
    if (g->notice_time<=0) radio_step(&g->radio,dt);
    g->cooldown -= dt;
    g->trace_time -= dt;
    g->hit_timer -= dt;
    if (g->stage==DEFEND) g->barge = add(g->barge,scale(g->barge_course,11*dt));
    control_flight(g,in,dt);
    for (int i=0; i<ENEMY_COUNT; i++) enemy_step(g,i,dt);
    advance_bolts(g,dt);
    if (g->hull <= 0 || g->escort_health <= 0) { g->screen=LOST; return; }
    next_objective(g,in);
}
