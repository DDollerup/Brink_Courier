#include "game.h"
#include "checkpoint.h"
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
#endif

enum { WIDTH=960, HEIGHT=544, AIM_X=480, AIM_Y=248, FPS=60, MAX_TEXTURES=80 };

typedef struct {
    char name[24];
    SDL_Texture *texture;
} Texture;
typedef struct {
    SDL_Renderer *renderer;
    SDL_Texture *mesh_layer;
    MeshScene *scene;
    Texture textures[MAX_TEXTURES];
    unsigned count;
} View;
typedef struct { int x,y; float depth; } Point;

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
    float d=fmaxf(z,15);
    return (Point){AIM_X+(int)clamp(dot(delta,c.right)*470/d,-8000,8000),
                   AIM_Y-(int)clamp(dot(delta,c.up)*470/d,-8000,8000),z};
}

static void present_mesh_layer(const View *v) {
    SDL_UpdateTexture(v->mesh_layer,NULL,mesh_pixels(v->scene),
                      SCENE_WIDTH*(int)sizeof(uint32_t));
    SDL_RenderCopy(v->renderer,v->mesh_layer,NULL,NULL);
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
        int width=bolt->guidance ? 9 : 5;
        SDL_Rect rect={(tip.x+tail.x-span)/2,(tip.y+tail.y-width)/2,span,width};
        SDL_RenderCopyEx(v->renderer,streak,NULL,&rect,angle,NULL,SDL_FLIP_NONE);
    }
    if (g->trace_time>0) {
        Point p=project(camera,g->trace);
        if (p.depth>0) blit(v,"flash",p.x-15,p.y-15,30,30);
    }
}

static void world(const View *v, const Game *g, Camera c, Vec aim) {
    const Lens lens={AIM_X/2.0f,AIM_Y/2.0f,235,0,0,SCENE_WIDTH,SCENE_HEIGHT};
    mesh_scene_clear(v->scene);
    mesh_draw_sky(v->scene,c,lens);
    mesh_draw_distant_sector(v->scene,c,lens);
    mesh_draw(v->scene,STATION_MESH,c,lens,g->station,0,0,0,1.05f);
    mesh_draw(v->scene,BEACON_MESH,c,lens,g->beacon,0,0,0,.8f);
    if (g->stage>=DEFEND) {
        float heading=atan2f(g->barge_course.x,g->barge_course.z);
        mesh_draw(v->scene,BARGE_MESH,c,lens,g->barge,heading,0,0,1.12f);
    }
    if (g->stage==RECOVER)
        mesh_draw(v->scene,CACHE_MESH,c,lens,g->cargo,.52f,.18f,.15f,1);
    for (int i=0;i<ENEMY_COUNT;i++) if (g->enemies[i].alive) {
        const Enemy *e=&g->enemies[i];
        mesh_draw(v->scene,i ? RAIDER_MESH : CUTTER_MESH,c,lens,e->position,
                  e->yaw,e->pitch,0,.83f);
    }
    mesh_draw_cutter(v->scene,c,lens,g,CUTTER_SCALE,aim);
    present_mesh_layer(v);
    fire_effects(v,g,c);
}

static void ship_preview(const View *v,const Game *g) {
    const Camera viewer={.origin={0,93,-151},.forward=forward(0,-.54f),
                         .right={1,0,0},.up=up_axis(0,-.54f)};
    ItemId inspected=EMPTY;
    if (g->screen==BERTH) {
        if (g->hardpoint_panel) inspected=mounted_gun(g,g->gun_focus);
        else if (g->focus==3) inspected=NEEDLE;
        else if (g->focus==7) inspected=KITE;
    }
    MeshId preview_mesh=weapon_mesh(inspected);
    bool show_part=preview_mesh!=MESH_COUNT;
    const Lens display={show_part ? 333 : 368,80,164,273,33,460,125};
    Game ship=*g;
    ship.position=vec(0,0,0);
    ship.attitude=attitude_at(.62f,-.08f);
    ship.bank=0;
    mesh_scene_clear(v->scene);
    mesh_draw_cutter(v->scene,viewer,display,&ship,1,scale(ship.attitude.forward,420));
    if (show_part) {
        const Lens part={419,79,265,388,37,464,112};
        mesh_draw(v->scene,preview_mesh,viewer,part,vec(0,0,0),2.25f,-.10f,0,1);
    }
    present_mesh_layer(v);
    if (show_part) {
        const char *label=inspected==PULSE ? "PULSE" : inspected==NEEDLE ? "NEEDLE" : "KITE";
        text_at(v,838-(int)strlen(label)*4,213,label,8,amber);
    }
}

static void indicate(const View *v, Camera c, Vec pilot, Vec location, const char *symbol, const char *label) {
    Point p=project(c,location);
    int range=(int) fminf(99999,length(sub(location,pilot)));
    char distance[32];
    snprintf(distance,sizeof(distance),"%s %dm",label,range);
    if (p.depth>0 && p.x>=82 && p.x<=878 && p.y>=120 && p.y<=385) {
        int size=!strcmp(symbol,"mark") ? 33 : 53;
        blit(v,symbol,p.x-size/2,p.y-size/2,size,size);
        if (!strcmp(symbol,"lock"))
            text_at(v,p.x-size/2,p.y<143?p.y+size/2:p.y-size/2-23,distance,9,paper);
        else
            text_at(v,p.x+size/2+5,p.y-15,distance,9,paper);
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

static Vec waypoint(const Game *g) {
    if (g->stage==DEFEND) return g->barge;
    if (g->stage==RECOVER) return g->cargo;
    if (g->stage==RETURN) return g->station;
    return g->beacon;
}

static void radar_pip(const View *v, Camera c, Vec pos, const char *icon) {
    Vec d=sub(pos,c.origin);
    float x=dot(d,c.right), y=-dot(d,c.forward);
    float factor=49/fmaxf(550,hypotf(x,y));
    blit(v,icon,866+(int)(x*factor)-4,159+(int)(y*factor)-4,9,9);
}

static const char *flight_hints(Stage stage) {
    if (stage==CONTROLS) return "LEFT STICK  steer the sight    D-PAD UP  throttle    L  boost";
    if (stage==TRACK || stage==DEFEND) return "CROSS  track    R  fire at lead    RIGHT STICK  strafe";
    if (stage==RECOVER) return "D-PAD DOWN  lower throttle    TRIANGLE  brake    CROSS  recover";
    if (stage==RETURN) return "D-PAD DOWN  lower throttle    TRIANGLE  brake    CROSS  dock";
    return "LEFT STICK  steer    D-PAD  throttle    TRIANGLE  brake";
}

static const char *mount_name(int mount) {
    static const char *names[]={"PORT","STARBOARD","CENTER"};
    return names[mount];
}

static void weapon_readout(const View *v,const Game *g) {
    blit(v,"status",651,296,288,116);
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
    world(v,g,c,aim.point);
    Point cursor=project(c,aim.point);
    blit(v,"aim",cursor.x-22,cursor.y-22,45,45);
    if (aim.has_lead) {
        Point pip=project(c,aim.lead);
        if (pip.depth>0 && pip.x>50 && pip.x<910 && pip.y>105 && pip.y<409)
            blit(v,"lead",pip.x-11,pip.y-11,22,22);
    }
    if (g->stage!=TRACK && (g->stage!=DEFEND || g->target<0)) {
        const char *label=g->stage==RETURN ? "BERTH" : g->stage==RECOVER ? "RECORDER" :
                          g->stage==DEFEND ? "HAULER" : "BEACON";
        indicate(v,c,g->position,waypoint(g),"mark",label);
    }
    for (int i=0;i<ENEMY_COUNT;i++) if (g->enemies[i].alive) {
        Point p=project(c,g->enemies[i].position);
        if (i==g->target || (g->target<0 && (i==0 || i==1 || !g->enemies[1].alive)))
            indicate(v,c,g->position,g->enemies[i].position,i==g->target ? "lock" : "contact",
                     i==0 ? "DRONE" : "RAIDER");
        else if (p.depth>0 && p.x>40 && p.x<920 && p.y>110 && p.y<410)
            blit(v,"contact",p.x-18,p.y-18,36,36);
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
        radar_pip(v,radar,waypoint(g),"pip_nav");
        if (g->stage>=DEFEND) radar_pip(v,radar,g->barge,"pip_friend");
        for (int i=0;i<ENEMY_COUNT;i++)
            if (g->enemies[i].alive) radar_pip(v,radar,g->enemies[i].position,"pip_enemy");
    }
    if (g->stage==DEFEND) {
        snprintf(info,sizeof(info),"HAULER HULL  %.0f%%",g->escort_health);
        text_at(v,37,106,info,10,g->escort_health>35 ? ice : red);
    }
    if (g->notice_time>0) {
        blit(v,"radio",18,416,595,57);
        text_at(v,35,425,g->notice,9,paper);
    }
    text_at(v,35,498,flight_hints(g->stage),9,ice);
}

static void berth(const View *v, const Game *g) {
    blit(v,"tray",18,19,486,478);
    blit(v,"details",529,19,410,478);
    blit(v,"title",38,29,380,50);
    text_at(v,39,85,g->hardpoint_panel ? "DEALER" : "DEALER  /  SELECTED",10,amber);
    char info[64];
    for (int row=0;row<MENU_COUNT;row++) {
        int y=112+row*31;
        blit(v,!g->hardpoint_panel && g->focus==row ? "focus" : "row",39,y,442,29);
        text_at(v,54,y+5,menu_label(g,row),10,paper);
        if ((row>=3 && row<=5) || row==7) {
            ItemId id=row==7 ? KITE : row==3 ? NEEDLE : row==4 ? FIELD_SHIELD : COURIER_DRIVE;
            if ((id==NEEDLE || id==KITE) && (g->owned&(1u<<id)))
                snprintf(info,sizeof(info),"%s",spare_guns(g,id) ? "IN HOLD" : "MOUNTED");
            else if (g->loadout[items[id].slot]==id) snprintf(info,sizeof(info),"FITTED");
            else if (g->owned&(1u<<id)) snprintf(info,sizeof(info),"OWNED");
            else snprintf(info,sizeof(info),"%d cr",items[id].price);
        } else if (row==8) snprintf(info,sizeof(info),"12 cr");
        else if (row==6) snprintf(info,sizeof(info),"25 cr");
        else if (row==2) snprintf(info,sizeof(info),"20 cr");
        else if (row==1) snprintf(info,sizeof(info),"+110 cr");
        else info[0]=0;
        text_at(v,465-(int)strlen(info)*10,y+5,info,10,amber);
    }
    ItemId selected=g->focus==7 ? KITE : NEEDLE;
    const char *dealer_action=g->focus==3 || g->focus==7 ?
        (g->owned&(1u<<selected) ? "CROSS  fit     SQUARE  sell spare" : "CROSS  buy for the hold") :
        g->focus==4 || g->focus==5 ? "CROSS  fit     SQUARE  fit stock" : "CROSS  select";
    text_at(v,39,401,dealer_action,9,ice);
    if (g->focus==3 || g->focus==7) {
        const Item *spec=&items[selected];
        if (selected==KITE)
            snprintf(info,sizeof(info),"CLASS %u  GUIDED  %.0f m  R+SQUARE",spec->grade,spec->range);
        else
            snprintf(info,sizeof(info),"CLASS %u  %.0f DMG  %.0f m  %.0f PWR",
                     spec->grade,spec->power,spec->range,spec->charge);
        text_at(v,39,425,info,9,amber);
    }
    if (g->notice_time>0) text_at(v,39,457,g->notice,8,paper);
    else if (g->stage==OUTFIT) text_at(v,39,457,"Sell the seal, fit an upgrade, then file.",9,muted);

    text_at(v,550,37,"KESTREL COURIER CUTTER",11,ice);
    ship_preview(v,g);
    snprintf(info,sizeof(info),"CREDITS   %d cr",g->credits);
    text_at(v,550,255,info,10,amber);
    snprintf(info,sizeof(info),"CELLS %d   BATT %d   KITE %d   SEAL %d",g->cells,g->batteries,g->rounds,g->salvage);
    text_at(v,550,278,info,9,paper);
    text_at(v,550,300,g->hardpoint_panel ? "HARDPOINTS  /  SELECTED" : "HARDPOINTS",9,ice);
    for (int mount=0;mount<GUN_COUNT;mount++) {
        int y=321+mount*26;
        ItemId id=mounted_gun(g,mount);
        if (mount==g->gun_focus) blit(v,g->hardpoint_panel ? "focus" : "row",546,y-2,378,22);
        snprintf(info,sizeof(info),"%s C%u   %s",mount_name(mount),hardpoint_class(mount),
                 id==EMPTY ? "EMPTY" : items[id].name);
        text_at(v,553,y,info,9,mount==g->gun_focus ? ice : paper);
    }
    snprintf(info,sizeof(info),"SPARES  PULSE %d   NEEDLE %d   KITE %d",
             spare_guns(g,PULSE),spare_guns(g,NEEDLE),spare_guns(g,KITE));
    text_at(v,550,402,info,9,muted);
    snprintf(info,sizeof(info),"%s   /   %s",items[g->loadout[SHIELD]].name,items[g->loadout[DRIVE]].name);
    text_at(v,550,425,info,9,muted);
    if (g->hardpoint_panel) text_at(v,550,453,"CROSS  fit Pulse   SQUARE  stow",9,ice);
    text_at(v,26,504,"D-PAD LEFT / RIGHT  dealer / hardpoints",9,ice);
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
        text_at(v,193,322,"RIGHT STICK   strafe / reverse    SELECT   cruise",11,paper);
    } else if (g->screen==DEBRIEF) {
        text_at(v,193,166,"CHAPTER 01 COMPLETE",16,ice);
        text_at(v,193,225,"The seal names a closed jump lane.",12,paper);
        text_at(v,193,258,"Next chapter  /  The Second Stamp",12,amber);
        text_at(v,193,326,"CROSS  replay the tutorial",11,paper);
    } else {
        text_at(v,193,166,"SORTIE FAILED",16,red);
        text_at(v,193,225,g->hull<=0 ? "Cutter hull lost." : "The hauler was destroyed.",12,paper);
        text_at(v,193,293,"CROSS  retry from launch",11,ice);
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
    present_mesh_layer(v);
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

static void draw(const View *v, const Game *g) {
    if (g->cinematic.id!=SCENE_NONE) {
        cinematic(v,g);
        return;
    }
    if (g->screen==BERTH || g->screen==DEBRIEF) {
        blit(v,"space",0,0,WIDTH,HEIGHT);
        berth(v,g);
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
    view.mesh_layer=SDL_CreateTexture(view.renderer,SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING,SCENE_WIDTH,SCENE_HEIGHT);
    view.scene=mesh_scene_open(geometry);
    if (!view.mesh_layer || !view.scene || !mesh_load_sky(view.scene,sky)) {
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
        snprintf(path,sizeof(path),"%s/berth.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;
        const char *names[]={"berth-needle","berth-kite"};
        const int rows[]={3,7};
        for (int i=0;i<2;i++) {
            Game outfitting;
            game_new(&outfitting);
            outfitting.stage=OUTFIT;
            outfitting.credits=215;
            outfitting.focus=rows[i];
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
        result=capture_frame(&view,path) ? 0 : 1;
        goto cleanup;
    }
#endif
    Checkpoint checkpoint;
#ifdef BRINK_VITA
    sceIoMkdir(save_path,0777);
#else
    save_path=SDL_GetPrefPath("BrinkCourier","BrinkCourier");
#endif
    checkpoint_load(&checkpoint,&game,save_path);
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
            game_step(&game,in,1.0f/FPS);
            pending=0;
            accumulator-=1.0/FPS;
        }
        checkpoint_update(&checkpoint,&game,save_path);
        draw(&view,&game);
#ifdef BRINK_VITA_QA
        if (!captured_combat && game.stage==DEFEND && game.cinematic.id==SCENE_NONE &&
            game.target>=0 && game.cooldown>0) {
            captured_combat=true;
            capture_frame(&view,"ux0:/data/BrinkCourier/horizon-test/aim.bmp");
        }
        if (!captured_debrief && game.screen==DEBRIEF && game.cinematic.id==SCENE_NONE) {
            captured_debrief=true;
            capture_frame(&view,"ux0:/data/BrinkCourier/horizon-test/debrief.bmp");
        }
#endif
        SDL_RenderPresent(view.renderer);
#ifdef BRINK_VITA_QA
        vita_qa_frame(&game,(float)frame_seconds,held,in.x,in.y);
#endif
        if (accumulator<1.0/FPS) SDL_Delay(1);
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
    if (view.mesh_layer) SDL_DestroyTexture(view.mesh_layer);
    for (unsigned i=0;i<view.count;i++) SDL_DestroyTexture(view.textures[i].texture);
    if (view.renderer) SDL_DestroyRenderer(view.renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
