#include "game.h"
#include "checkpoint.h"
#include "title.h"
#include "mesh.h"
#include "cutscene_view.h"
#ifdef BRINK_VITA_QA
#include "vita_qa.h"
#endif

#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef BRINK_VITA
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>
#endif

enum { WIDTH=960, HEIGHT=544, AIM_X=480, AIM_Y=248, FPS=60, MAX_TEXTURES=80 };
enum { WEAPON_HUD_X=651, WEAPON_HUD_Y=296 };
#ifdef BRINK_VITA
enum { FLIGHT_WIDTH=450, FLIGHT_HEIGHT=255 };
#else
enum { FLIGHT_WIDTH=SCENE_WIDTH, FLIGHT_HEIGHT=SCENE_HEIGHT };
#endif

typedef struct {
    char name[24];
    SDL_Texture *texture;
} Texture;
typedef struct {
    SDL_Renderer *renderer;
    SDL_Texture *mesh_layer;
    SDL_Texture *flight_layer;
    MeshScene *scene;
    Texture textures[MAX_TEXTURES];
    unsigned count;
} View;
typedef struct { int x,y; float depth; } Point;

static const Lens flight_lens={AIM_X/2.0f,AIM_Y/2.0f,235,0,0,SCENE_WIDTH,SCENE_HEIGHT};
static const SDL_Color paper={232,237,242,255}, muted={166,187,203,255},
                       ice={135,232,229,255}, amber={239,183,106,255}, red={250,143,131,255};

static unsigned read_le(const unsigned char *p, unsigned size) {
    unsigned result=0;
    for (unsigned i=0; i<size; i++) result |= (unsigned)p[i] << (8*i);
    return result;
}

static bool load_art(View *v, const char *path) {
    FILE *file = fopen(path,"rb");
    if (!file) return false;
    unsigned char header[8];
    bool good = fread(header,1,8,file)==8 && memcmp(header,"BCV1",4)==0;
    unsigned count = good ? read_le(header+4,4) : 0;
    for (unsigned i=0; good && i<count && i<MAX_TEXTURES; i++) {
        unsigned char record[28];
        if (fread(record,1,28,file)!=28 || !memchr(record,0,24)) break;
        unsigned w=read_le(record+24,2), h=read_le(record+26,2);
        if (!w || !h || w>1024 || h>1024) break;
        SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,w,h,32,SDL_PIXELFORMAT_RGBA32);
        if (!surface) break;
        bool complete=true;
        for (unsigned y=0; y<h; y++) {
            Uint8 *row=(Uint8 *)surface->pixels + y*surface->pitch;
            if (fread(row,4,w,file)!=w) { complete=false; break; }
        }
        SDL_Texture *texture=complete ? SDL_CreateTextureFromSurface(v->renderer,surface) : NULL;
        SDL_FreeSurface(surface);
        if (!texture) break;
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
        memcpy(v->textures[i].name,record,24);
        v->textures[i].texture=texture;
        v->count++;
    }
    fclose(file);
    return good && count>0 && v->count==count;
}

static SDL_Texture *asset(const View *v, const char *name) {
    for (unsigned i=0; i<v->count; i++)
        if (!strcmp(v->textures[i].name,name)) return v->textures[i].texture;
    return NULL;
}
static void blit(const View *v, const char *name, int x, int y, int w, int h) {
    SDL_Texture *texture=asset(v,name);
    if (texture) SDL_RenderCopy(v->renderer,texture,NULL,&(SDL_Rect){x,y,w,h});
}
static void rotated(const View *v, const char *name, int x, int y, int size, float angle) {
    SDL_Texture *texture=asset(v,name);
    if (texture) SDL_RenderCopyEx(v->renderer,texture,NULL,
        &(SDL_Rect){x-size/2,y-size/2,size,size},angle,NULL,SDL_FLIP_NONE);
}
static void text_at(const View *v, int x, int y, const char *text, int step, SDL_Color color) {
    SDL_Texture *font=asset(v,"font");
    SDL_SetTextureColorMod(font,color.r,color.g,color.b);
    for (; *text; text++, x+=step) {
        unsigned glyph=(unsigned char)*text;
        if (glyph<32 || glyph>126 || glyph==' ') continue;
        glyph-=32;
        SDL_Rect src={(glyph%16)*24,(glyph/16)*30,24,30};
        SDL_Rect dst={x,y,step*2,step*5/2};
        SDL_RenderCopy(v->renderer,font,&src,&dst);
    }
}
static void meter(const View *v, int x, int y, float amount, const char *color) {
    blit(v,"rail",x,y,132,5);
    int w=(int)roundf(clamp(amount,0,1)*132);
    if (w>0) blit(v,color,x,y,w,5);
}
static Point project(Camera c, Vec pos) {
    Vec delta=sub(pos,c.origin);
    float z=dot(delta,c.forward);
    float magnification=2*flight_lens.focal/fmaxf(z,15);
    return (Point){AIM_X+(int)clamp(dot(delta,c.right)*magnification,-8000,8000),
                   AIM_Y-(int)clamp(dot(delta,c.up)*magnification,-8000,8000),z};
}

static float projected_span(float width,float depth) {
    return width*2*flight_lens.focal/fmaxf(depth,15);
}

static void present_mesh_layer(const View *v,SDL_Texture *layer) {
    SDL_UpdateTexture(layer,NULL,mesh_pixels(v->scene),
                      SCENE_WIDTH*(int)sizeof(uint32_t));
    SDL_RenderCopy(v->renderer,layer,NULL,NULL);
}

static void fire_effects(const View *v,const Game *g,Camera camera) {
    SDL_Texture *streak=asset(v,"bolt");
    for (int i=0;i<BOLT_COUNT;i++) {
        const Bolt *bolt=&g->bolts[i];
        if (bolt->remaining<=0 || bolt->remaining>bolt->range-19) continue;
        Point tip=project(camera,bolt->position);
        Point tail=project(camera,sub(bolt->position,scale(bolt->direction,26)));
        if (tip.depth<16 || tail.depth<16 || tip.x<-40 || tip.x>WIDTH+40 ||
            tip.y<-40 || tip.y>HEIGHT+40) continue;
        int dx=tip.x-tail.x,dy=tip.y-tail.y;
        int span=(int)clamp(hypotf(dx,dy),6,46);
        float angle=atan2f(dy,dx)*57.29578f;
        int width=(int)clamp(projected_span(bolt->guidance ? 7 : 4,tip.depth),2,12);
        SDL_Rect rect={(tip.x+tail.x-span)/2,(tip.y+tail.y-width)/2,span,width};
        SDL_RenderCopyEx(v->renderer,streak,NULL,&rect,angle,NULL,SDL_FLIP_NONE);
    }
    if (g->trace_time>0) {
        Point p=project(camera,g->trace);
        if (p.depth>=8) {
            int size=(int)clamp(projected_span(17,p.depth),8,56);
            blit(v,"flash",p.x-size/2,p.y-size/2,size,size);
        }
    }
}

static MeshId enemy_model(int id) { return id==0 ? CUTTER_MESH : RAIDER_MESH; }
static float enemy_scale(int id) { return id==0 ? DRONE_SCALE : RAIDER_SCALE; }

static void world(const View *v, const Game *g, Camera c, Vec aim) {
    // Scale all lens coordinates together. The display and HUD keep their original projection.
    const float ratio=(float)FLIGHT_WIDTH/SCENE_WIDTH;
    const Lens lens={flight_lens.x*ratio,flight_lens.y*ratio,flight_lens.focal*ratio,
                     0,0,FLIGHT_WIDTH,FLIGHT_HEIGHT};
    mesh_begin_flight(v->scene,c,lens);
    mesh_draw_distant_sector(v->scene,c,lens);
    mesh_draw_breakwater(v->scene,c,lens,g->station);
    mesh_draw(v->scene,BEACON_MESH,c,lens,g->beacon,0,0,0,.8f);
    if ((g->stage==BEACON && g->route_leg>0) ||
        (g->stage==RETURN && g->route_leg<CHAPTER_DOCK_LEG))
        mesh_draw(v->scene,BEACON_MESH,c,lens,chapter_waypoint(g).position,.65f,.18f,0,6);
    if (g->stage>=DEFEND)
        mesh_draw_attitude(v->scene,BARGE_MESH,c,lens,g->barge,freighter_attitude(g),0,1);
    if (g->stage==RECOVER)
        mesh_draw(v->scene,CACHE_MESH,c,lens,g->cargo,.52f,.18f,.15f,1);
    for (int i=0;i<ENEMY_COUNT;i++) if (g->enemies[i].alive) {
        const Enemy *e=&g->enemies[i];
        mesh_draw(v->scene,enemy_model(i),c,lens,e->position,e->yaw,e->pitch,0,enemy_scale(i));
    }
    mesh_draw_cutter(v->scene,c,lens,g,CUTTER_SCALE,aim);
    present_mesh_layer(v,v->flight_layer);
    fire_effects(v,g,c);
}

static void ship_preview(const View *v,const Game *g,ItemId inspected) {
    const Camera viewer={.origin={0,93,-151},.forward=forward(0,-.54f),
                         .right={1,0,0},.up=up_axis(0,-.54f)};
    MeshId preview_mesh=weapon_mesh(inspected);
    bool show_part=preview_mesh!=MESH_COUNT;
    const Lens display={show_part ? 210 : 240,107,134,168,75,312,157};
    Game ship=*g;
    ship.position=vec(0,0,0);
    ship.attitude=attitude_at(.62f,-.08f);
    ship.bank=0;
    mesh_scene_clear(v->scene);
    mesh_draw_cutter(v->scene,viewer,display,&ship,1,scale(ship.attitude.forward,420));
    if (show_part) {
        const Lens part={275,106,199,244,77,312,148};
        mesh_draw(v->scene,preview_mesh,viewer,part,vec(0,0,0),2.25f,-.10f,0,1);
    }
    present_mesh_layer(v,v->mesh_layer);
}

static void indicate(const View *v,Camera c,Vec pilot,Vec location,Point p,
                     const char *symbol,const char *label,int size) {
    float range=length(sub(location,pilot));
    char distance[32];
    if (range>=1000) snprintf(distance,sizeof(distance),"%s %.1f km",label,range/1000);
    else snprintf(distance,sizeof(distance),"%s %dm",label,(int)range);
    if (p.depth>0 && p.x>=82 && p.x<=878 && p.y>=120 && p.y<=385) {
        blit(v,symbol,p.x-size/2,p.y-size/2,size,size);
        if (!strcmp(symbol,"lock"))
            text_at(v,p.x-size/2,p.y<143?p.y+size/2:p.y-size/2-23,distance,9,paper);
        else {
            int x=p.x+size/2+5,y=p.y-15;
            int width=(int)strlen(distance)*9;
            if (x+width>WIDTH-12 || (y+18>WEAPON_HUD_Y && x+width>WEAPON_HUD_X))
                x=p.x-size/2-5-width;
            text_at(v,x,y,distance,9,paper);
        }
        return;
    }
    Vec rel=sub(location,c.origin);
    float x=dot(rel,c.right), y=-dot(rel,c.up);
    if (fabsf(x)+fabsf(y)<2) x=1;
    float fit=fmaxf(fabsf(x)/356,fabsf(y)/119);
    int px=AIM_X+(int)(x/fit), py=AIM_Y+(int)(y/fit);
    float degrees=atan2f(x,-y)*57.29578f;
    rotated(v,"arrow",px,py,42,degrees);
    text_at(v,px-(int)strlen(distance)*4,py+18,distance,9,amber);
}

static void radar_pip(const View *v, Camera c, Vec pos, const char *icon) {
    Vec d=sub(pos,c.origin);
    float x=dot(d,c.right), y=-dot(d,c.forward);
    float factor=49/fmaxf(550,hypotf(x,y));
    blit(v,icon,866+(int)(x*factor)-4,159+(int)(y*factor)-4,9,9);
}

static const char *flight_hints(const Game *g,Waypoint waypoint) {
    Stage stage=g->stage;
    if (stage==CONTROLS) return "LEFT STICK  steer the sight    D-PAD UP  throttle    L  boost";
    if (stage==TRACK || stage==DEFEND) return "CROSS  track    R  fire at lead    RIGHT STICK  strafe";
    if (stage==RECOVER) return "D-PAD DOWN  lower throttle    TRIANGLE  brake    CROSS  recover";
    if (stage==RETURN && g->route_leg==CHAPTER_DOCK_LEG)
        return "D-PAD DOWN  lower throttle    TRIANGLE  brake    CROSS  dock";
    if (stage==BEACON && g->route_leg==0)
        return "D-PAD UP/DOWN  throttle    L  boost    TRIANGLE  brake";
    if (stage==BEACON || stage==RETURN) {
        float distance=length(sub(waypoint.position,g->position));
        if (waypoint.speed_limit>0 && distance<5500) {
            if (g->cruising || g->cruise_charge>0) return "SELECT  exit cruise    TRIANGLE  brake";
            if (stage==BEACON) return "D-PAD DOWN  throttle    TRIANGLE  brake    ENTER RANGE UNDER 65 M/S";
            return "D-PAD DOWN  throttle    TRIANGLE  brake    ENTER PORT UNDER 95 M/S";
        }
        return g->cruising || g->cruise_charge>0 ? "SELECT  exit cruise    FOLLOW AMBER WAYPOINTS" :
               "SELECT  cruise    L  boost    D-PAD UP/DOWN  throttle";
    }
    return "LEFT STICK  steer    D-PAD  throttle    TRIANGLE  brake";
}

static const char *mount_name(int mount) {
    static const char *names[]={"PORT","STARBOARD","CENTER"};
    return names[mount];
}

static void weapon_readout(const View *v,const Game *g) {
    blit(v,"status",WEAPON_HUD_X,WEAPON_HUD_Y,288,116);
    text_at(v,666,299,g->weapon_panel ? "CROSS  TOGGLE   CIRCLE  CLOSE" : "L+CIRCLE  WEAPONS",9,ice);
    for (int mount=0;mount<GUN_COUNT;mount++) {
        int y=321+mount*20;
        ItemId id=mounted_gun(g,mount);
        bool active=(g->guns_enabled&(1u<<mount))!=0;
        if (g->weapon_panel && g->gun_focus==mount) blit(v,"focus",660,y-1,269,20);
        const char *gun=id==EMPTY ? "EMPTY" : id==KITE ? "KITE" : id==NEEDLE ? "NEEDLE" : "PULSE";
        text_at(v,667,y,mount_name(mount),8,muted);
        text_at(v,754,y,gun,8,paper);
        char rounds[12];
        snprintf(rounds,sizeof(rounds),"%d RDS",g->rounds);
        const char *state=id==EMPTY ? "--" : !active ? "SAFE" : id==KITE ? rounds :
            g->weapon_charge<items[id].charge ? "LOW PWR" : "ARMED";
        text_at(v,858,y,state,8,active ? ice : muted);
    }
    char stores[36];
    snprintf(stores,sizeof(stores),"CELLS %d   BATT %d   L+SQUARE",g->cells,g->batteries);
    text_at(v,667,384,stores,8,muted);
}

static void flight(const View *v, const Game *g) {
    Camera c=flight_camera(g);
    WeaponAim aim=weapon_aim(g);
    Waypoint nav=chapter_waypoint(g);
    world(v,g,c,aim.point);
    Point cursor=project(c,aim.point);
    blit(v,"aim",cursor.x-22,cursor.y-22,45,45);
    if (aim.has_lead) {
        Point pip=project(c,aim.lead);
        if (pip.depth>0 && pip.x>50 && pip.x<910 && pip.y>105 && pip.y<409)
            blit(v,"lead",pip.x-11,pip.y-11,22,22);
    }
    if (g->stage!=TRACK && (g->stage!=DEFEND || g->target<0)) {
        indicate(v,c,g->position,nav.position,project(c,nav.position),"mark",nav.label,33);
    }
    for (int i=0;i<ENEMY_COUNT;i++) if (g->enemies[i].alive) {
        Point p=project(c,g->enemies[i].position);
        float radius=mesh_radius(v->scene,enemy_model(i))*enemy_scale(i);
        int size=(int)clamp(projected_span(2*radius,p.depth)+12,30,180);
        if (i==g->target || (g->target<0 && (i==0 || i==1 || !g->enemies[1].alive)))
            indicate(v,c,g->position,g->enemies[i].position,p,i==g->target ? "lock" : "contact",
                     i==0 ? "DRONE" : "RAIDER",size);
        else if (p.depth>0 && p.x>40 && p.x<920 && p.y>110 && p.y<410)
            blit(v,"contact",p.x-size/2,p.y-size/2,size,size);
    }

    char info[96];
    blit(v,"mission",18,16,656,82);
    text_at(v,35,23,"01   /   FIRST LIGHT AT BREAKWATER",10,amber);
    text_at(v,35,53,objective(g->stage),12,paper);
    text_at(v,743,21,g->aim_only ? "AIM ONLY" : "SIGHT STEERING",10,ice);
    if (g->cruise_charge>0) {
        snprintf(info,sizeof(info),"CRUISE SPOOL %.1fs",g->cruise_charge);
        text_at(v,743,46,info,10,amber);
    } else if (g->cruising || g->drifting) {
        text_at(v,743,46,g->cruising ? "CRUISE  /  GUNS SAFE" : "ENGINE CUT  /  DRIFT",9,amber);
    }
    weapon_readout(v,g);
    blit(v,"status",651,421,288,108);
    snprintf(info,sizeof(info),"%3.0f m/s    THR %3.0f%%",g->speed,g->throttle*100);
    text_at(v,666,429,info,10,paper);
    text_at(v,666,451,"HULL",8,muted);
    text_at(v,666,467,g->shield_offline>0 ? "OFFLINE" : "SHIELD",8,g->shield_offline>0 ? red : muted);
    text_at(v,666,483,"BOOST",8,muted);
    text_at(v,666,499,"GUN PWR",8,muted);
    meter(v,751,459,g->hull/100,"amber");
    meter(v,751,475,g->shield/items[g->loadout[SHIELD]].power,"ice");
    meter(v,751,491,g->energy/100,"ice");
    meter(v,751,507,g->weapon_charge/100,"amber");

    if (g->map) {
        Camera radar={.origin=g->position,.forward=g->attitude.forward,.right=g->attitude.right};
        blit(v,"radar",791,78,150,150);
        text_at(v,805,83,"LOCAL RADAR",9,ice);
        blit(v,"grid",809,102,114,114);
        radar_pip(v,radar,nav.position,"pip_nav");
        if (g->stage>=DEFEND) radar_pip(v,radar,g->barge,"pip_friend");
        for (int i=0;i<ENEMY_COUNT;i++)
            if (g->enemies[i].alive) radar_pip(v,radar,g->enemies[i].position,"pip_enemy");
    }
    if (g->stage==DEFEND) {
        snprintf(info,sizeof(info),"PLOVER HULL  %.0f%%",g->escort_health);
        text_at(v,37,106,info,10,g->escort_health>35 ? ice : red);
    }
    if (g->notice_time>0) {
        blit(v,"radio",18,416,595,57);
        text_at(v,35,425,g->notice,9,paper);
    } else {
        const RadioCue *cue=radio_cue(&g->radio);
        if (cue) {
            blit(v,"radio",18,416,595,57);
            text_at(v,35,419,cue->speaker,9,amber);
            text_at(v,35,443,cue->line,9,paper);
        }
    }
    text_at(v,35,498,flight_hints(g,nav),9,ice);
}

static const char *gun_short(ItemId id) {
    switch (id) {
        case PULSE: return "PULSE";
        case NEEDLE: return "NEEDLE";
        case KITE: return "KITE";
        default: return "EMPTY";
    }
}

static void inventory_rows(const View *v,const Game *g) {
    const char *labels[]={"Shield","Drive","Pulse spare","Needle spare","Kite spare",
                          "Cargo seal","Repair cell","Shield battery","Kite round"};
    StationStock stock=station_stock(g->station_page);
    for (int i=0;i<stock.inventory_count;i++) {
        int row=stock.inventory_first+i;
        int y=106+i*29;
        bool active=g->shop_source==SHOP_INVENTORY && g->inventory_row==row;
        bool destination=row<=INV_CENTER && row==g->gun_focus;
        blit(v,active && g->shop_panel==SHOP_INVENTORY ? "focus" : "row",29,y,264,24);
        char left[28],right[25];
        if (row<=INV_CENTER) {
            snprintf(left,sizeof(left),"%s C%u",mount_name(row),hardpoint_class(row));
            ItemId id=mounted_gun(g,row);
            bool disarmed=id!=EMPTY && !(g->guns_enabled&(1u<<row));
            snprintf(right,sizeof(right),"%s%s",gun_short(id),disarmed ? " / OFF" : "");
        } else {
            snprintf(left,sizeof(left),"%s",labels[row-INV_SHIELD]);
            const int counts[]={spare_guns(g,PULSE),spare_guns(g,NEEDLE),spare_guns(g,KITE),
                                g->salvage,g->cells,g->batteries,g->rounds};
            if (row==INV_SHIELD)
                snprintf(right,sizeof(right),"%s",g->loadout[SHIELD]==FIELD_SHIELD ? "FIELD" : "DOCK");
            else if (row==INV_DRIVE)
                snprintf(right,sizeof(right),"%s",g->loadout[DRIVE]==COURIER_DRIVE ? "COURIER" : "YARD");
            else snprintf(right,sizeof(right),"%d",counts[row-INV_PULSE]);
        }
        SDL_Color color=destination || active ? ice : paper;
        text_at(v,39,y+3,left,9,color);
        text_at(v,281-(int)strlen(right)*9,y+3,right,9,color);
    }
    if (g->station_page==STATION_OUTFITTER)
        text_at(v,39,438,"C2 / C3  hardpoint class",9,muted);
}

static void dealer_rows(const View *v,const Game *g) {
    StationStock range=station_stock(g->station_page);
    for (int i=0;i<range.dealer_count;i++) {
        int row=range.dealer_first+i;
        int y=106+i*39;
        bool active=g->shop_source==SHOP_DEALER && g->dealer_row==row;
        blit(v,active && g->shop_panel==SHOP_DEALER ? "focus" : "row",666,y,264,35);
        text_at(v,677,y+7,dealer_label(row),9,active ? ice : paper);
        char right[24];
        int price=dealer_price(row);
        const ItemId stock[]={NEEDLE,KITE,FIELD_SHIELD,COURIER_DRIVE};
        if (row<SALE_CELL && (g->owned&(1u<<stock[row]))) {
            ItemId id=stock[row];
            const char *state=row<=SALE_KITE ? (spare_guns(g,id)>0 ? "IN HOLD" : "MOUNTED") :
                g->loadout[items[id].slot]==id ? "FITTED" : "OWNED";
            snprintf(right,sizeof(right),"%s",state);
        } else snprintf(right,sizeof(right),"%d cr",price);
        text_at(v,919-(int)strlen(right)*8,y+8,right,8,amber);
    }
}

static const char *transaction_label(ShopAction action) {
    const char *labels[]={"Inspect","Launch","File report","Buy to hold","Fit to hardpoint",
        "Stow weapon","Sell spare","Sell cargo seal","Fit upgrade","Restore stock",
        "Buy repair cell","Buy shield battery","Buy Kite round","Arm weapon"};
    return labels[action];
}

static void shop_feedback(const View *v,const char *message,int y,SDL_Color color) {
    if (!message) return;
    size_t size=strlen(message),length=size<34 ? size : 34;
    if (length<size) while (length && message[length]!=' ') length--;
    if (!length && size) length=34;
    char line[35];
    snprintf(line,sizeof(line),"%.*s",(int)length,message);
    text_at(v,343,y,line,8,color);
    if (length<size) text_at(v,343,y+17,message+length+(message[length]==' '),8,color);
}

static void station_header(const View *v,const Game *g,const char *title) {
    char balance[32];
    text_at(v,26,17,title,13,paper);
    snprintf(balance,sizeof(balance),"CREDITS  %d cr",g->credits);
    text_at(v,759,22,balance,10,amber);
}

static void station_overview(const View *v,const Game *g) {
    Vec core=breakwater_core(g->station);
    Vec eye=vec(2410,1540,3060);
    float yaw=atan2f(-eye.x,-eye.z),pitch=atan2f(-eye.y,hypotf(eye.x,eye.z));
    const Camera viewer={.origin=add(core,eye),.forward=forward(yaw,pitch),
                         .right=right_axis(yaw),.up=up_axis(yaw,pitch)};
    const Lens display={345,116,188,238,55,455,195};
    Game ship=*g;
    ship.position=add(g->station,vec(43,-11,75));
    ship.attitude=attitude_at(3.14f,0);
    ship.bank=0;
    mesh_scene_clear(v->scene);
    mesh_draw_breakwater(v->scene,viewer,display,g->station);
    mesh_draw_cutter(v->scene,viewer,display,&ship,CUTTER_SCALE,add(ship.position,vec(0,0,-420)));
    present_mesh_layer(v,v->mesh_layer);
}

static void station_directory(const View *v,const Game *g) {
    static const char *names[]={"Outfitter","Cargo & Supplies","Flight Operations"};
    static const char *descriptions[]={"Weapons, hardpoints, shields and drives",
        "Sell salvage and replenish consumables","Mission briefing, launch and report"};
    station_header(v,g,"BREAKWATER  /  STATION SERVICES");
    blit(v,"tray",18,64,440,421);
    blit(v,"details",474,64,468,421);
    text_at(v,39,78,"SERVICE DIRECTORY",10,amber);
    for (int i=0;i<STATION_PAGES-1;i++) {
        bool selected=i+STATION_OUTFITTER==(int)g->station_service;
        int y=111+i*82;
        blit(v,selected ? "focus" : "row",34,y,408,68);
        text_at(v,47,y+7,names[i],11,selected ? ice : paper);
        text_at(v,47,y+36,descriptions[i],8,muted);
    }
    station_overview(v,g);
    text_at(v,496,396,g->stage==LAUNCH ? "FIRST LIGHT AT BREAKWATER" : "RECORDER RECOVERED",11,paper);
    text_at(v,496,430,g->stage==LAUNCH ? "Flight Operations has your briefing." :
            "Sell the seal, refit, then file the report.",8,muted);
    text_at(v,27,503,"UP/DOWN  service    CROSS  open    START  flight ops    SELECT  main menu",9,ice);
}

static void flight_operations(const View *v,const Game *g) {
    station_header(v,g,"BREAKWATER  /  FLIGHT OPERATIONS");
    blit(v,"details",18,64,526,421);
    blit(v,"tray",560,64,382,421);
    text_at(v,40,86,"CHAPTER 1  /  FIRST LIGHT AT BREAKWATER",10,amber);
    text_at(v,40,130,g->stage==LAUNCH ? "Departure briefing" : "Recorder report",14,paper);
    if (g->stage==LAUNCH) {
        text_at(v,40,173,"Berth hold ends at shift change.",10,paper);
        text_at(v,40,204,"Survey the relays and pass the live-fire check.",9,paper);
        text_at(v,40,234,"Certification payout 125 cr.",9,paper);
        text_at(v,40,261,"Qualify for courier work outside the yard.",9,paper);
        text_at(v,40,309,"L boosts. Select spools cruise. R fires.",9,muted);
    } else {
        text_at(v,40,180,g->sold ? "Cargo seal sold" : "Sell the seal in Cargo & Supplies",10,g->sold ? ice : paper);
        text_at(v,40,210,g->equipped ? "Upgrade fitted" : "Fit an upgrade at the Outfitter",10,g->equipped ? ice : paper);
    }
    const char *block=shop_blocker(g,shop_quote(g));
    if (g->screen==BERTH) {
        blit(v,block ? "row" : "focus",38,365,442,44);
        text_at(v,51,373,g->stage==LAUNCH ? "CROSS  Launch" : "CROSS  File recorder report",11,block ? muted : ice);
        if (block) text_at(v,40,431,block,8,amber);
        text_at(v,27,503,"CIRCLE  station directory    SELECT  main menu",9,ice);
    }
    text_at(v,581,92,"BREAKWATER BERTH",10,ice);
    text_at(v,581,128,"Kestrel Courier Cutter",10,paper);
    const Camera viewer={.origin={0,93,-151},.forward=forward(0,-.54f),
                         .right={1,0,0},.up=up_axis(0,-.54f)};
    const Lens display={375,151,134,283,88,465,225};
    Game ship=*g;
    ship.position=vec(0,0,0);
    ship.attitude=attitude_at(.62f,-.08f);
    ship.bank=0;
    mesh_scene_clear(v->scene);
    mesh_draw_cutter(v->scene,viewer,display,&ship,1,scale(ship.attitude.forward,420));
    present_mesh_layer(v,v->mesh_layer);
}

static void berth(const View *v,const Game *g) {
    bool outfitter=g->station_page==STATION_OUTFITTER;
    blit(v,"tray",18,64,286,421);
    blit(v,"details",322,64,316,421);
    blit(v,"tray",654,64,288,421);
    station_header(v,g,outfitter ? "BREAKWATER  /  OUTFITTER" : "BREAKWATER  /  CARGO & SUPPLIES");
    char info[64];

    text_at(v,30,76,outfitter ? "INVENTORY / HARDPOINTS" : "CARGO / RACKS",10,g->shop_panel==SHOP_INVENTORY ? ice : muted);
    text_at(v,342,76,"TRANSACTION",10,g->shop_panel==SHOP_TRANSACTION ? ice : muted);
    text_at(v,666,76,"DEALER STOCK",10,g->shop_panel==SHOP_DEALER ? ice : muted);

    inventory_rows(v,g);
    dealer_rows(v,g);

    ShopQuote quote=shop_quote(g);
    text_at(v,343,108,quote.label,11,paper);
    if (outfitter) ship_preview(v,g,quote.item);
    bool mount_row=g->shop_source==SHOP_INVENTORY && g->inventory_row<=INV_CENTER;
    int mount=mount_row ? g->inventory_row : g->gun_focus;
    if (quote.item!=EMPTY && items[quote.item].slot==WEAPON) {
        const Item *spec=&items[quote.item];
        snprintf(info,sizeof(info),"%s C%u  /  WEAPON CLASS %u",
                 mount_name(mount),hardpoint_class(mount),spec->grade);
        text_at(v,343,298,info,8,ice);
        if (quote.item==KITE)
            snprintf(info,sizeof(info),"GUIDED   %.0f m   USES KITE ROUNDS",spec->range);
        else
            snprintf(info,sizeof(info),"%.0f DMG    %.0f m    %.0f PWR",spec->power,spec->range,spec->charge);
        text_at(v,343,315,info,8,muted);
    } else if (quote.item!=EMPTY) {
        const Item *spec=&items[quote.item];
        snprintf(info,sizeof(info),spec->slot==SHIELD ? "CAPACITY  %.0f" : "TOP SPEED  %.0f m/s",spec->power);
        text_at(v,343,307,info,9,muted);
    } else if (mount_row) {
        snprintf(info,sizeof(info),"%s  /  CLASS %u HARDPOINT",mount_name(mount),hardpoint_class(mount));
        text_at(v,343,304,info,9,ice);
    } else if (outfitter) {
        text_at(v,343,304,"KESTREL COURIER CUTTER",9,muted);
    } else {
        snprintf(info,sizeof(info),"CARGO HOLD      %d / %d",g->salvage+g->cells,HOLD_LIMIT);
        text_at(v,343,190,info,9,ice);
        snprintf(info,sizeof(info),"SHIELD RACK     %d / %d",g->batteries,BATTERY_LIMIT);
        text_at(v,343,223,info,9,ice);
        snprintf(info,sizeof(info),"MISSILE RACK    %d / %d",g->rounds,ROUND_LIMIT);
        text_at(v,343,256,info,9,ice);
    }
    const char *block=shop_blocker(g,quote);
    if (quote.credits) {
        snprintf(info,sizeof(info),"%+d cr     AFTER %d cr",quote.credits,g->credits+quote.credits);
        text_at(v,343,335,info,10,block ? red : amber);
    }
    if (g->screen==BERTH) {
        bool transaction=g->shop_panel==SHOP_TRANSACTION;
        if (quote.action!=SHOP_INSPECT || !transaction) {
            blit(v,transaction && !block ? "focus" : "row",339,361,280,34);
            const char *action=transaction ? transaction_label(quote.action) :
                               mount_row ? "Select hardpoint" : "View transaction";
            snprintf(info,sizeof(info),"CROSS  %s",action);
            text_at(v,350,367,info,9,block ? muted : ice);
        }
        if (transaction && shop_can_sell(g))
            text_at(v,343,402,g->shop_sell ? "SQUARE  show fitting" : "SQUARE  show resale",9,muted);
        if (block) shop_feedback(v,block,432,red);
        else if (g->notice_time>0) shop_feedback(v,g->notice,432,paper);
    }

    text_at(v,27,503,"LEFT/RIGHT  panel   UP/DOWN  item",9,ice);
    text_at(v,381,503,"CIRCLE  back",9,ice);
    text_at(v,542,503,"START  flight ops    SELECT  main menu",9,ice);
}

static void modal(const View *v, const Game *g) {
    blit(v,"scrim",0,0,WIDTH,HEIGHT);
    blit(v,"modal",167,137,626,253);
    if (g->screen==PAUSE) {
        text_at(v,193,166,"FLIGHT PAUSED",16,ice);
        text_at(v,193,225,"CROSS / START   Resume flight",12,paper);
        text_at(v,193,258,g->invert_y ? "SQUARE          Pitch inverted" :
                "SQUARE          Pitch standard",12,paper);
        text_at(v,193,297,"D-PAD LEFT   engine cut    RIGHT   aim only",11,ice);
        text_at(v,193,322,"SELECT          Main menu",11,paper);
    } else if (g->screen==DEBRIEF) {
        text_at(v,193,166,"CHAPTER 01 COMPLETE",16,ice);
        text_at(v,193,220,"Oxbow was closed six years ago.",12,paper);
        text_at(v,193,246,"Its relay stamped Orel's freight yesterday.",11,paper);
        text_at(v,193,280,"Next chapter  /  The Second Stamp",12,amber);
        text_at(v,193,326,"CROSS  main menu",11,paper);
    } else {
        text_at(v,193,166,"SORTIE FAILED",16,red);
        text_at(v,193,225,g->hull<=0 ? "Cutter hull lost." : "The hauler was destroyed.",12,paper);
        text_at(v,193,293,"CROSS  retry from launch",11,ice);
        text_at(v,193,323,"SELECT  main menu",11,paper);
    }
}

static void scene_subtitle(const View *v,const char *line) {
    enum { LINE_WIDTH=71 };
    int y=444;
    while (*line) {
        size_t count=strlen(line);
        if (count>LINE_WIDTH) {
            count=LINE_WIDTH;
            while (count && line[count]!=' ') count--;
            if (!count) count=LINE_WIDTH;
        }
        char row[LINE_WIDTH+1];
        memcpy(row,line,count);
        row[count]=0;
        text_at(v,56,y,row,12,paper);
        y+=25;
        line+=count;
        if (*line==' ') line++;
    }
}

static void cinematic(const View *v,const Game *g) {
    const Cutscene *scene=&g->cinematic;
    const SceneCue *cue=cutscene_cue(scene);
    blit(v,"space",0,0,WIDTH,HEIGHT);
    SceneFlash flash=cutscene_world(v->scene,g);
    present_mesh_layer(v,v->mesh_layer);
    if (flash.size) blit(v,"scene_impact",flash.x-flash.size/2,flash.y-flash.size/2,
                         flash.size,flash.size);
    blit(v,"matte",0,0,WIDTH,48);
    blit(v,"matte",0,400,WIDTH,144);
    text_at(v,36,9,cutscene_title(scene),13,amber);
    if (cue->speaker[0]) {
        blit(v,"subtitle",38,411,884,91);
        text_at(v,56,417,cue->speaker,11,ice);
        scene_subtitle(v,cue->line);
    }
    text_at(v,38,508,scene->paused ? "START  resume    CIRCLE  skip scene" :
            "CROSS  next line    CIRCLE  skip scene    START  pause",10,muted);
}

static const char *save_stage(SaveInfo slot) {
    if (slot.status==SAVE_EMPTY) return "Empty";
    if (slot.status==SAVE_UNREADABLE) return "Unreadable";
    if (slot.stage==FILED) return "Chapter 1 complete";
    if (slot.stage==OUTFIT) return "Returned to Breakwater";
    return "Before departure";
}

static void title_row(const View *v,int y,const char *label,bool focused,SDL_Color color) {
    blit(v,focused ? "focus" : "row",42,y,385,40);
    text_at(v,57,y+7,label,11,color);
}

static void draw_title(const View *v,const Game *g,const TitleMenu *menu) {
    static const char *choices[]={"Start","Continue","Load saved game","Delete saved game","Options","Exit"};
    blit(v,"space",0,0,WIDTH,HEIGHT);
    text_at(v,28,21,"BRINK COURIER",23,paper);
    blit(v,"tray",22,83,424,405);
    blit(v,"details",470,83,467,405);
    if (menu->page==TITLE_HOME) {
        int resume=title_continue_slot(menu);
        for (unsigned i=0;i<TITLE_CHOICES;i++) {
            bool focused=i==menu->row;
            SDL_Color color=i==TITLE_CONTINUE && resume<0 ? muted : focused ? ice : paper;
            title_row(v,104+51*(int)i,choices[i],focused,color);
        }
        station_overview(v,g);
        if (resume>=0) {
            char summary[48];
            snprintf(summary,sizeof(summary),"SAVE %d   /   %s",resume+1,save_stage(menu->slots[resume]));
            text_at(v,493,415,summary,10,ice);
        } else text_at(v,493,415,"FIRST LIGHT AT BREAKWATER",10,ice);
        text_at(v,29,505,"D-PAD  move    CROSS  select",9,ice);
    } else if (menu->page==TITLE_PREFERENCES) {
        text_at(v,43,105,"OPTIONS",12,amber);
        title_row(v,151,title_pitch(menu) ? "Pitch   Inverted" : "Pitch   Standard",true,ice);
        text_at(v,44,217,"CROSS  toggle pitch direction",9,muted);
        text_at(v,493,105,"VITA FLIGHT CONTROLS",12,amber);
        text_at(v,493,151,"Left stick      Steer the sight",10,paper);
        text_at(v,493,184,"Right stick     Strafe / reverse",10,paper);
        text_at(v,493,217,"D-pad Up/Down   Throttle",10,paper);
        text_at(v,493,250,"L / R           Boost / fire",10,paper);
        text_at(v,493,283,"Triangle        Brake",10,paper);
        text_at(v,493,316,"Select          Cruise",10,paper);
        text_at(v,493,349,"Start           Pause",10,paper);
        text_at(v,29,505,"CIRCLE  main menu",9,ice);
    } else if (menu->page==TITLE_CONFIRM_DELETE || menu->page==TITLE_CONFIRM_RETURN) {
        bool deleting=menu->page==TITLE_CONFIRM_DELETE;
        char heading[40];
        if (deleting) snprintf(heading,sizeof(heading),"DELETE SAVE %u?",menu->slot+1);
        text_at(v,43,106,deleting ? heading : "RETURN TO MAIN MENU?",12,amber);
        title_row(v,153,"Cancel",!menu->confirm,!menu->confirm ? ice : paper);
        title_row(v,207,deleting ? "Delete saved game" : "Return to main menu",
                  menu->confirm,menu->confirm ? ice : paper);
        text_at(v,493,155,deleting ? "This permanently removes the campaign." :
                "Unfinished flight progress will be lost.",9,paper);
        text_at(v,29,505,"D-PAD  choose    CROSS  confirm    CIRCLE  cancel",9,ice);
    } else {
        const char *heading=menu->page==TITLE_NEW_SLOT ? "START A NEW GAME" :
                            menu->page==TITLE_LOAD_SLOT ? "LOAD SAVED GAME" : "DELETE SAVED GAME";
        text_at(v,43,106,heading,12,amber);
        for (unsigned i=0;i<SAVE_SLOTS;i++) {
            char row[48];
            snprintf(row,sizeof(row),"Save %u   %s",i+1,save_stage(menu->slots[i]));
            title_row(v,153+54*(int)i,row,i==menu->slot,i==menu->slot ? ice : paper);
        }
        SaveInfo selected=menu->slots[menu->slot];
        if (selected.status==SAVE_VALID) {
            char details[48];
            snprintf(details,sizeof(details),"CHAPTER 1   /   %d cr",selected.credits);
            text_at(v,493,143,details,11,ice);
            text_at(v,493,183,save_stage(selected),10,paper);
        }
        if (menu->page==TITLE_NEW_SLOT)
            text_at(v,493,247,"Select an empty slot for a new campaign.",9,muted);
        else text_at(v,493,247,"Campaigns autosave at the berth.",9,muted);
        text_at(v,29,505,"D-PAD  select slot    CROSS  open    CIRCLE  back",9,ice);
    }
    if (menu->notice) text_at(v,43,445,menu->notice,9,amber);
}

static void draw(const View *v, const Game *g) {
    if (g->cinematic.id!=SCENE_NONE) {
        cinematic(v,g);
        return;
    }
    if (g->screen==BERTH || g->screen==DEBRIEF) {
        blit(v,"space",0,0,WIDTH,HEIGHT);
        if (g->screen==DEBRIEF || g->station_page==STATION_OPS) flight_operations(v,g);
        else if (g->station_page==STATION_HUB) station_directory(v,g);
        else berth(v,g);
    } else {
        flight(v,g);
    }
    if (g->screen==PAUSE || g->screen==LOST || g->screen==DEBRIEF) modal(v,g);
}

enum Buttons {
    B_UP=1<<0, B_DOWN=1<<1, B_OK=1<<2, B_BACK=1<<3, B_ALT=1<<4,
    B_BOOST=1<<5, B_FIRE=1<<6, B_BRAKE=1<<7, B_PAUSE=1<<8,
    B_DRIFT=1<<9, B_AIM=1<<10, B_CRUISE=1<<11, B_BATTERY=1<<12, B_WEAPONS=1<<13, B_MISSILE=1<<14
};

static float axis(float value) {
    float magnitude=fabsf(value);
    return magnitude<=.14f ? 0 : copysignf(clamp((magnitude-.14f)/.86f,0,1),value);
}

#ifdef BRINK_VITA
static unsigned controls(Input *input) {
    SceCtrlData pad={0};
    if (sceCtrlPeekBufferPositive(0,&pad,1)<1) return 0;
    input->x=axis((pad.lx-128)/127.0f);
    input->y=axis((pad.ly-128)/127.0f);
    input->strafe=axis((pad.rx-128)/127.0f);
    input->reverse=axis((pad.ry-128)/127.0f)>.42f;
    unsigned b=0;
    if (pad.buttons&SCE_CTRL_UP) b|=B_UP;
    if (pad.buttons&SCE_CTRL_DOWN) b|=B_DOWN;
    if (pad.buttons&SCE_CTRL_CROSS) b|=B_OK;
    if (pad.buttons&SCE_CTRL_CIRCLE) b|=B_BACK;
    if (pad.buttons&SCE_CTRL_SQUARE) b|=B_ALT;
    if (pad.buttons&SCE_CTRL_TRIANGLE) b|=B_BRAKE;
    if (pad.buttons&SCE_CTRL_LTRIGGER) b|=B_BOOST;
    if (pad.buttons&SCE_CTRL_RTRIGGER) b|=B_FIRE;
    if (pad.buttons&SCE_CTRL_START) b|=B_PAUSE;
    if (pad.buttons&SCE_CTRL_LEFT) b|=B_DRIFT;
    if (pad.buttons&SCE_CTRL_RIGHT) b|=B_AIM;
    if (pad.buttons&SCE_CTRL_SELECT) b|=B_CRUISE;
    return b;
}
#else
static unsigned controls(SDL_GameController *pad, Input *input) {
    const Uint8 *key=SDL_GetKeyboardState(NULL);
    input->x=(float)key[SDL_SCANCODE_D]-key[SDL_SCANCODE_A];
    input->y=(float)key[SDL_SCANCODE_S]-key[SDL_SCANCODE_W];
    input->strafe=(float)key[SDL_SCANCODE_L]-key[SDL_SCANCODE_J];
    input->reverse=key[SDL_SCANCODE_X];
    unsigned b=0;
    if (key[SDL_SCANCODE_UP]) b|=B_UP;
    if (key[SDL_SCANCODE_DOWN]) b|=B_DOWN;
    if (key[SDL_SCANCODE_RETURN]) b|=B_OK;
    if (key[SDL_SCANCODE_TAB]) b|=B_BACK;
    if (key[SDL_SCANCODE_E]) b|=B_ALT;
    if (key[SDL_SCANCODE_LSHIFT]) b|=B_BOOST;
    if (key[SDL_SCANCODE_SPACE]) b|=B_FIRE;
    if (key[SDL_SCANCODE_LCTRL]) b|=B_BRAKE;
    if (key[SDL_SCANCODE_ESCAPE]) b|=B_PAUSE;
    if (key[SDL_SCANCODE_Z]) b|=B_DRIFT;
    if (key[SDL_SCANCODE_V]) b|=B_AIM;
    if (key[SDL_SCANCODE_C]) b|=B_CRUISE;
    if (key[SDL_SCANCODE_F]) b|=B_BATTERY;
    if (key[SDL_SCANCODE_G]) b|=B_WEAPONS;
    if (key[SDL_SCANCODE_Q]) b|=B_MISSILE;
    if (!pad) return b;
    if (input->x==0) input->x=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX)/32767.0f);
    if (input->y==0) input->y=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY)/32767.0f);
    if (input->strafe==0) input->strafe=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTX)/32767.0f);
    input->reverse|=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTY)/32767.0f)>.42f;
    const SDL_GameControllerButton buttons[]={SDL_CONTROLLER_BUTTON_DPAD_UP,
        SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,
        SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
        SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,SDL_CONTROLLER_BUTTON_BACK};
    for (unsigned i=0;i<sizeof(buttons)/sizeof(buttons[0]);i++)
        if (SDL_GameControllerGetButton(pad,buttons[i])) b|=1u<<i;
    return b;
}
#endif

#if !defined(BRINK_VITA) || defined(BRINK_VITA_QA)
static bool capture_frame(const View *v, const char *path) {
    SDL_Surface *shot=SDL_CreateRGBSurfaceWithFormat(0,WIDTH,HEIGHT,32,SDL_PIXELFORMAT_RGBA32);
    if (!shot) return false;
    bool ok=SDL_RenderReadPixels(v->renderer,NULL,SDL_PIXELFORMAT_RGBA32,shot->pixels,shot->pitch)==0
            && SDL_SaveBMP(shot,path)==0;
    SDL_FreeSurface(shot);
    return ok;
}
#endif

#ifndef BRINK_VITA
static bool capture_scenes(const View *view,const char *directory) {
    const char *names[]={"","launch","ambush","recorder","dock","report"};
    for (SceneId id=SCENE_LAUNCH;id<SCENE_COUNT;id++) {
        Game game;
        game_new(&game);
        if (id==SCENE_AMBUSH || id==SCENE_RECORDER) {
            game.position=vec(70,30,620);
            game.barge=vec(120,58,965);
            game.barge_course=forward(.14f,0);
            game.enemies[1]=(Enemy){.position={22,81,1060},.alive=true};
            game.enemies[2]=(Enemy){.position={225,67,1115},.alive=true};
            game.cargo=vec(104,40,785);
        }
        cutscene_begin(&game.cinematic,id);
        for (unsigned shot=0;shot<2;shot++) {
            const SceneCue *cue=cutscene_cue(&game.cinematic);
            while (cue && (cue->shot<shot || !cue->speaker[0])) {
                cutscene_step(&game.cinematic,0,true,false,false);
                cue=cutscene_cue(&game.cinematic);
            }
            if (!cue || cue->shot!=shot) return false;
            cutscene_step(&game.cinematic,cue->seconds*.52f,false,false,false);
            char path[512];
            snprintf(path,sizeof(path),"%s/%s-%u.bmp",directory,names[id],shot+1);
            draw(view,&game);
            if (!capture_frame(view,path)) return false;
        }
    }
    return true;
}
#endif

int main(int argc, char **argv) {
    int result=1;
#ifdef BRINK_VITA
    (void)argc;
    (void)argv;
    int arm_clock=scePowerGetArmClockFrequency();
    const char *art="app0:/visuals.bin";
    const char *geometry="app0:/meshes.bin";
    const char *sky="app0:/sky.bin";
#ifdef BRINK_VITA_QA
    const char *save_path="ux0:/data/BrinkCourier/horizon-test";
    sceIoMkdir("ux0:/data/BrinkCourier",0777);
#else
    const char *save_path="ux0:/data/BrinkCourier";
#endif
    Uint32 config=SDL_INIT_VIDEO;
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
#else
    const char *art=argc>1 ? argv[1] : "visuals.bin";
    char geometry_path[1024],sky_path[1024];
    const char *separator=strrchr(art,'/');
    int prefix=separator ? (int)(separator-art)+1 : 0;
    if (snprintf(geometry_path,sizeof(geometry_path),"%.*smeshes.bin",prefix,art)
        >=(int)sizeof(geometry_path)) return 1;
    if (snprintf(sky_path,sizeof(sky_path),"%.*ssky.bin",prefix,art)>=(int)sizeof(sky_path)) return 1;
    const char *geometry=geometry_path;
    const char *sky=sky_path;
    Uint32 config=SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER;
    SDL_GameController *pad=NULL;
    char *save_path=NULL;
#endif
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    if (SDL_Init(config)<0) { fprintf(stderr,"SDL startup: %s\n",SDL_GetError()); return 1; }
    SDL_Window *window=SDL_CreateWindow("Brink Courier",SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,WIDTH,HEIGHT,SDL_WINDOW_SHOWN);
    View view={0};
#ifndef BRINK_VITA
    for (int i=0;i<SDL_NumJoysticks() && !pad;i++)
        if (SDL_IsGameController(i)) pad=SDL_GameControllerOpen(i);
#endif
    if (window) view.renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
    if (window && !view.renderer) view.renderer=SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    if (!view.renderer || !load_art(&view,art)) {
        fprintf(stderr,"Unable to open renderer or visual pack %s: %s\n",art,SDL_GetError());
        goto cleanup;
    }
    SDL_RenderSetLogicalSize(view.renderer,WIDTH,HEIGHT);
    SDL_RendererInfo renderer_info={0};
    SDL_GetRendererInfo(view.renderer,&renderer_info);
#ifdef BRINK_VITA
    // Keep headroom for the software depth buffer while the game is active.
    if (arm_clock>0 && arm_clock<444) scePowerSetArmClockFrequency(444);
#endif
    view.mesh_layer=SDL_CreateTexture(view.renderer,SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING,SCENE_WIDTH,SCENE_HEIGHT);
    view.flight_layer=SDL_CreateTexture(view.renderer,SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING,FLIGHT_WIDTH,FLIGHT_HEIGHT);
    view.scene=mesh_scene_open(geometry);
    if (!view.mesh_layer || !view.flight_layer || !view.scene || !mesh_load_sky(view.scene,sky)) {
        fprintf(stderr,"Unable to open 3D scene packs %s and %s: %s\n",geometry,sky,SDL_GetError());
        goto cleanup;
    }
    SDL_SetTextureBlendMode(view.mesh_layer,SDL_BLENDMODE_BLEND);
    Game game;
    game_new(&game);
#ifndef BRINK_VITA
    if (argc==4 && !strcmp(argv[2],"--cutscene-screenshots")) {
        result=capture_scenes(&view,argv[3]) ? 0 : 1;
        goto cleanup;
    }
    if (argc==4 && !strcmp(argv[2],"--screenshots")) {
        char path[512];
        TitleMenu demo={.row=TITLE_CONTINUE,.last_slot=0,.pitch=0,
                        .slots={{.status=SAVE_VALID,.stage=OUTFIT,.credits=215}}};
        snprintf(path,sizeof(path),"%s/main-menu.bmp",argv[3]);
        draw_title(&view,&game,&demo);
        if (!capture_frame(&view,path)) goto cleanup;
        demo.page=TITLE_LOAD_SLOT;
        snprintf(path,sizeof(path),"%s/load-game.bmp",argv[3]);
        draw_title(&view,&game,&demo);
        if (!capture_frame(&view,path)) goto cleanup;
        snprintf(path,sizeof(path),"%s/berth.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;
        game_step(&game,(Input){.accept=true},1.0f/FPS);
        snprintf(path,sizeof(path),"%s/flight-operations.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;
        Game exchange;
        game_new(&exchange);
        exchange.stage=OUTFIT;
        exchange.station_service=STATION_EXCHANGE;
        exchange.credits=215;
        exchange.salvage=1;
        game_step(&exchange,(Input){.accept=true},1.0f/FPS);
        game_step(&exchange,(Input){.accept=true},1.0f/FPS);
        snprintf(path,sizeof(path),"%s/cargo-exchange.bmp",argv[3]);
        draw(&view,&exchange);
        if (!capture_frame(&view,path)) goto cleanup;
        const char *names[]={"berth-needle","berth-kite"};
        const int rows[]={SALE_NEEDLE,SALE_KITE};
        for (int i=0;i<2;i++) {
            Game outfitting;
            game_new(&outfitting);
            outfitting.stage=OUTFIT;
            outfitting.credits=215;
            outfitting.station_page=STATION_OUTFITTER;
            outfitting.shop_source=SHOP_DEALER;
            outfitting.dealer_row=rows[i];
            if (i==0) {
                snprintf(path,sizeof(path),"%s/berth-purchase.bmp",argv[3]);
                draw(&view,&outfitting);
                if (!capture_frame(&view,path)) goto cleanup;
            }
            game_step(&outfitting,(Input){.accept=true},1.0f/FPS);
            game_step(&outfitting,(Input){.accept=true},1.0f/FPS);
            snprintf(path,sizeof(path),"%s/%s.bmp",argv[3],names[i]);
            draw(&view,&outfitting);
            if (!capture_frame(&view,path)) goto cleanup;
        }
        game_step(&game,(Input){.accept=true},1.0f/FPS);
        game_step(&game,(Input){.back=true},1.0f/FPS);
        game.stage=DEFEND;
        game.speed=82;
        game.throttle=.6f;
        game.map=true;
        game.target=1;
        game.barge=vec(157,17,335);
        game.barge_course=forward(.37f,0);
        game.enemies[1]=(Enemy){.position={-70,16,315},.yaw=2,.speed=74,.alive=true};
        game.enemies[2]=(Enemy){.position={111,-42,390},.yaw=-2,.speed=66,.alive=true};
        game.aim_x=-.29f;
        game.aim_y=.08f;
        game.bolts[0]=(Bolt){.position={-30,7,203},.direction=aim_direction(&game),
                             .remaining=398,.speed=760,.range=600};
        game.notice="OREL  /  Real contacts. Keep them off my hauler!";
        game.notice_time=3;
        snprintf(path,sizeof(path),"%s/flight.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;
        game.map=false;
        snprintf(path,sizeof(path),"%s/space-depth.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;
        const char *scale_frames[]={"contact-near","contact-far"};
        const float ranges[]={180,550};
        for (int i=0;i<2;i++) {
            game.enemies[1].position=add(game.position,vec(-.23f*ranges[i],34,ranges[i]));
            snprintf(path,sizeof(path),"%s/%s.bmp",argv[3],scale_frames[i]);
            draw(&view,&game);
            if (!capture_frame(&view,path)) goto cleanup;
        }
        game.barge=vec(45,0,320);
        game.barge_course=vec(0,0,1);
        game.position=vec(-490,160,20);
        game.attitude=attitude_at(1.06f,-.21f);
        game.chase_forward=game.attitude.forward;
        game.enemies[1].position=vec(-70,24,490);
        game.enemies[2].alive=false;
        game.aim_x=game.aim_y=0;
        memset(game.bolts,0,sizeof(game.bolts));
        snprintf(path,sizeof(path),"%s/freighter-scale.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;

        game.stage=RETURN;
        game.route_leg=CHAPTER_DOCK_LEG;
        game.position=vec(-170,-42,205);
        game.attitude=attitude_at(2.716f,.101f);
        game.chase_forward=game.attitude.forward;
        game.target=-1;
        game.enemies[1].alive=false;
        game.barge=vec(600,150,1120);
        game.notice=NULL;
        game.notice_time=0;
        snprintf(path,sizeof(path),"%s/station-approach.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;
        result=0;
        goto cleanup;
    }
#endif
    Checkpoint checkpoint={0};
#ifdef BRINK_VITA
    sceIoMkdir(save_path,0777);
#else
    save_path=SDL_GetPrefPath("BrinkCourier","BrinkCourier");
#endif
    TitleMenu title;
    title_init(&title,save_path);
#ifdef BRINK_VITA_QA
    vita_qa_open();
    bool captured_combat=false,captured_debrief=false;
#endif
    unsigned previous=0;
    bool running=true;
    const double frequency=(double)SDL_GetPerformanceFrequency();
    Uint64 last=SDL_GetPerformanceCounter();
    double accumulator=0;
    unsigned pending=0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type==SDL_QUIT) running=false;
#ifndef BRINK_VITA
            if (event.type==SDL_CONTROLLERDEVICEADDED && !pad)
                pad=SDL_GameControllerOpen(event.cdevice.which);
            if (event.type==SDL_CONTROLLERDEVICEREMOVED && pad &&
                SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))==event.cdevice.which) {
                SDL_GameControllerClose(pad);
                pad=NULL;
            }
#endif
        }
        Uint64 now=SDL_GetPerformanceCounter();
        double frame_seconds=(now-last)/frequency;
        accumulator+=fmin(.1,frame_seconds);
        last=now;
        Input in={0};
#ifdef BRINK_VITA
        unsigned held=controls(&in);
#else
        unsigned held=controls(pad,&in);
#endif
        pending|=held&~previous;
        previous=held;
        while (accumulator>=1.0/FPS) {
            in.up=pending&B_UP; in.down=pending&B_DOWN;
            in.hold_up=held&B_UP; in.hold_down=held&B_DOWN;
            in.drift=pending&B_DRIFT; in.cruise=pending&B_CRUISE; in.aim_mode=pending&B_AIM;
            in.accept=pending&B_OK; in.alternate=pending&B_ALT;
            in.back=pending&B_BACK; in.pause=pending&B_PAUSE;
            in.fire=held&B_FIRE; in.faster=held&B_BOOST; in.brake=held&B_BRAKE;
            in.battery=pending&B_BATTERY;
            in.weapon_menu=pending&B_WEAPONS;
            in.missile=pending&B_MISSILE;
            if (game.screen==FLIGHT && game.cinematic.id==SCENE_NONE && in.faster) {
                if (held&B_ALT) {
                    in.battery|=(pending&(B_ALT|B_BOOST))!=0;
                    in.alternate=false;
                    in.faster=false;
                }
                if (held&B_BACK) {
                    in.weapon_menu|=(pending&(B_BACK|B_BOOST))!=0;
                    in.back=false;
                    in.faster=false;
                }
            }
            if (game.screen==FLIGHT && game.cinematic.id==SCENE_NONE &&
                (held&B_FIRE) && (held&B_ALT) && !(held&B_BOOST)) {
                in.missile|=(pending&(B_FIRE|B_ALT))!=0;
                in.fire=in.alternate=false;
            }
            if (title.active) {
                if (!title_step(&title,in,&game,&checkpoint)) running=false;
            } else if (game.cinematic.id==SCENE_NONE &&
                       ((in.cruise && game.screen!=FLIGHT) || (in.accept && game.screen==DEBRIEF))) {
                if (checkpoint_update(&checkpoint,&game,save_path)) title_open(&title,game.screen==PAUSE);
            } else {
                bool invert=game.invert_y;
                game_step(&game,in,1.0f/FPS);
                if (invert!=game.invert_y) title_set_pitch(&title,game.invert_y);
            }
            pending=0;
            accumulator-=1.0/FPS;
            if (!running) break;
        }
        if (!running) break;
        if (title.active) draw_title(&view,&game,&title);
        else {
            bool saved=checkpoint_update(&checkpoint,&game,save_path);
            draw(&view,&game);
            if (!saved) text_at(&view,29,486,"CHECKPOINT COULD NOT BE SAVED",9,red);
        }
#ifdef BRINK_VITA_QA
        if (!title.active && !captured_combat && game.stage==DEFEND && game.cinematic.id==SCENE_NONE &&
            game.target>=0 && game.cooldown>0) {
            captured_combat=true;
            capture_frame(&view,"ux0:/data/BrinkCourier/horizon-test/aim.bmp");
        }
        if (!title.active && !captured_debrief && game.screen==DEBRIEF && game.cinematic.id==SCENE_NONE) {
            captured_debrief=true;
            capture_frame(&view,"ux0:/data/BrinkCourier/horizon-test/debrief.bmp");
        }
#endif
        SDL_RenderPresent(view.renderer);
#ifdef BRINK_VITA_QA
        vita_qa_frame(&game,(float)frame_seconds,held,in.x,in.y);
#endif
        if (!(renderer_info.flags&SDL_RENDERER_PRESENTVSYNC) && accumulator<1.0/FPS) SDL_Delay(1);
    }
    result=0;
#ifdef BRINK_VITA_QA
    vita_qa_close();
#endif
cleanup:
#ifndef BRINK_VITA
    if (pad) SDL_GameControllerClose(pad);
    SDL_free(save_path);
#endif
    mesh_scene_close(view.scene);
    if (view.flight_layer) SDL_DestroyTexture(view.flight_layer);
    if (view.mesh_layer) SDL_DestroyTexture(view.mesh_layer);
    for (unsigned i=0;i<view.count;i++) SDL_DestroyTexture(view.textures[i].texture);
    if (view.renderer) SDL_DestroyRenderer(view.renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
#ifdef BRINK_VITA
    if (arm_clock>0 && arm_clock<444) scePowerSetArmClockFrequency(arm_clock);
#endif
    return result;
}
