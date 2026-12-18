#include "game.h"
#include "mining.h"
#include "fleet.h"
#include "checkpoint.h"
#include "title.h"
#include "overlay.h"
#include "dock_cursor.h"
#include "mesh.h"
#include "speed_particles.h"
#include "traffic.h"
#include "cutscene_view.h"
#ifdef BRINK_VITA_QA
#include "vita_qa.h"
#endif

#include <SDL.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "engine_audio.h"
#include "intro.h"
#ifdef BRINK_VITA
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>
#endif

enum { WIDTH=960, HEIGHT=544, AIM_X=FLIGHT_AIM_X, AIM_Y=FLIGHT_AIM_Y, FPS=60, MAX_TEXTURES=80 };
enum { ROUTE_GLYPH_SIZE=33 };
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
    SpeedParticles speed_particles;
    DockCursor *dock;
    bool controller_connected;
    int station_offset;
    Texture textures[MAX_TEXTURES];
    unsigned count;
} View;
enum { STATION_BAR_HEIGHT=36 };
typedef struct { int x,y; float depth; } Point;

static const Lens flight_lens={AIM_X/2.0f,AIM_Y/2.0f,FLIGHT_FOCAL/2.0f,0,0,SCENE_WIDTH,SCENE_HEIGHT};
static const SDL_Color paper={232,237,242,255}, muted={166,187,203,255},
                       ice={135,232,229,255}, amber={239,183,106,255}, red={250,143,131,255};
static const SDL_Color route_highlight={104,244,197,255};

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

static void blit_menu_row(SDL_Renderer *renderer,SDL_Texture *texture,SDL_Rect dst,bool focused) {
    int w,h;
    if (SDL_QueryTexture(texture,NULL,NULL,&w,&h)<0) return;
    const int accent=focused ? 5 : 1;
    const int left=focused ? 3 : 1;
    if (dst.w<=left+1 || dst.h<=2) {
        SDL_RenderCopy(renderer,texture,NULL,&dst);
        return;
    }

    // Scale the interior while keeping the perimeter a full screen pixel.
    const int sx[]={0,accent,w-1,w},sy[]={0,1,h-1,h};
    const int dx[]={dst.x,dst.x+left,dst.x+dst.w-1,dst.x+dst.w};
    const int dy[]={dst.y,dst.y+1,dst.y+dst.h-1,dst.y+dst.h};
    for (unsigned row=0;row<3;row++) {
        for (unsigned col=0;col<3;col++) {
            SDL_Rect source={sx[col],sy[row],sx[col+1]-sx[col],sy[row+1]-sy[row]};
            SDL_Rect target={dx[col],dy[row],dx[col+1]-dx[col],dy[row+1]-dy[row]};
            SDL_RenderCopy(renderer,texture,&source,&target);
        }
    }
}

static void blit(const View *v, const char *name, int x, int y, int w, int h) {
    SDL_Texture *texture=asset(v,name);
    if (!texture) return;
    SDL_Rect dst={x,y,w,h};
    bool focused=!strcmp(name,"focus");
    if (focused || !strcmp(name,"row")) blit_menu_row(v->renderer,texture,dst,focused);
    else SDL_RenderCopy(v->renderer,texture,NULL,&dst);
}
static const struct { const char *tag; unsigned columns; } control_glyphs[] = {
    {"[CROSS]",2}, {"[CIRCLE]",2}, {"[SQUARE]",2}, {"[TRIANGLE]",2},
    {"[DPAD]",2}, {"[UP]",2}, {"[DOWN]",2}, {"[UP/DOWN]",2}, {"[LEFT/RIGHT]",2},
    {"[LEFT]",2}, {"[RIGHT]",2}, {"[LS]",2}, {"[RS]",2},
    {"[L]",3}, {"[R]",3}, {"[START]",5}, {"[SELECT]",5},
};

static int control_glyph(const char *text, size_t *length) {
    *length=1;
    if (*text!='[') return -1;
    for (unsigned i=0;i<sizeof(control_glyphs)/sizeof(*control_glyphs);i++) {
        const char *tag=control_glyphs[i].tag;
        size_t size=strlen(tag);
        if (!strncmp(text,tag,size)) {
            *length=size;
            return (int)i;
        }
    }
    return -1;
}

static size_t wrapped_length(const char *text, size_t columns) {
    size_t count=0, space=0, width=0;
    while (text[count]) {
        size_t length;
        int icon=control_glyph(text+count,&length);
        if (text[count]==' ') space=count;
        width+=icon>=0 ? control_glyphs[icon].columns : 1;
        if (width>columns) return space ? space : count ? count : length;
        count+=length;
    }
    return count;
}

static void text_run(const View *v, int x, int y, const char *text, size_t count, int step, SDL_Color color) {
    SDL_Texture *font=asset(v,"font");
    SDL_Texture *buttons=NULL;
    SDL_SetTextureColorMod(font,color.r,color.g,color.b);
    for (size_t i=0;i<count;) {
        size_t length;
        int icon=control_glyph(text+i,&length);
        if (icon>=0 && !buttons) buttons=asset(v,"controls");
        if (buttons && icon>=0 && length<=count-i) {
            int columns=(int)control_glyphs[icon].columns;
            SDL_Rect src={(icon%8)*80,(icon/8)*32,columns*16,32};
            SDL_Rect dst={x,y+step/3,columns*step,2*step};
            SDL_RenderCopy(v->renderer,buttons,&src,&dst);
            x+=columns*step;
            i+=length;
            continue;
        }
        unsigned glyph=(unsigned char)text[i++];
        int glyph_x=x;
        x+=step;
        if (glyph<32 || glyph>126 || glyph==' ') continue;
        glyph-=32;
        SDL_Rect src={(glyph%16)*24,(glyph/16)*30,24,30};
        SDL_Rect dst={glyph_x,y,step*2,step*5/2};
        SDL_RenderCopy(v->renderer,font,&src,&dst);
    }
}

static void text_at(const View *v, int x, int y, const char *text, int step, SDL_Color color) {
    text_run(v,x,y,text,strlen(text),step,color);
}

static void text_field(const View *v,int x,int y,int width,const char *label,int step,SDL_Color color) {
    unsigned columns=0;
    for (size_t i=0,length;label[i];i+=length) {
        int icon=control_glyph(label+i,&length);
        columns+=icon>=0 ? control_glyphs[icon].columns : 1;
    }
    // The font atlas can extend a quarter-cell past the last advance.
    int fit=4*width/(int)(4*columns+1);
    text_at(v,x,y,label,step<fit ? step : fit,color);
}
static void dialogue_panel(const View *v, const char *panel, SDL_Rect box, Speaker speaker,
                           const char *line, int portrait_size, int step) {
    static const char *const names[]={NULL,"VALE","TAMSIN","OREL"};
    static const char *const portraits[]={NULL,"portrait_vale","portrait_tamsin","portrait_orel"};
    static const SDL_Color vale_text={255,220,163,255};
    const SDL_Color name_color=speaker==SPEAKER_VALE ? amber : ice;
    const SDL_Color line_color=speaker==SPEAKER_VALE ? vale_text : paper;
    blit(v,panel,box.x,box.y,box.w,box.h);
    int x=box.x+13, y=box.y+6;
    if (speaker!=SPEAKER_NONE) {
        blit(v,portraits[speaker],x,box.y+(box.h-portrait_size)/2,portrait_size,portrait_size);
        x+=portrait_size+13;
        text_at(v,x,y,names[speaker],step-1,name_color);
        y+=step*2;
    }
    const size_t width=(size_t)((box.x+box.w-x-20)/step);
    while (*line) {
        size_t count=wrapped_length(line,width);
        text_run(v,x,y,line,count,step,line_color);
        y+=step*2;
        line+=count;
        if (*line==' ') line++;
    }
}

static void flight_info(const View *v,const Game *g) {
    if (g->info_time<=0 || !g->info) return;
    const int x=g->stage==TUG ? 22 : 76,y=135,padding=10,step=8;
    size_t first=wrapped_length(g->info,42);
    const char *second=g->info+first;
    if (*second==' ') second++;
    bool wraps=*second!='\0';
    int width=(wraps ? 42 : (int)first)*step+2*padding;
    blit(v,"row",x,y,width,wraps ? 40 : 24);
    text_run(v,x+padding,y+2,g->info,first,step,amber);
    if (wraps) text_at(v,x+padding,y+18,second,step,amber);
}

static void meter(const View *v, int x, int y, int width, float amount, const char *color) {
    blit(v,"rail",x,y,width,5);
    int w=(int)roundf(clamp(amount,0,1)*width);
    if (w>0) blit(v,color,x,y,w,5);
}
static Point project(Camera c, Vec pos) {
    Vec delta=sub(pos,c.origin);
    float z=dot(delta,c.forward);
    float magnification=FLIGHT_FOCAL/fmaxf(z,15);
    return (Point){AIM_X+(int)clamp(dot(delta,c.right)*magnification,-8000,8000),
                   (int)c.aim_y-(int)clamp(dot(delta,c.up)*magnification,-8000,8000),z};
}

static float projected_span(float width,float depth) {
    return width*2*flight_lens.focal/fmaxf(depth,15);
}

static void present_mesh_region(const View *v,SDL_Texture *layer,const SDL_Rect *region) {
    SDL_UpdateTexture(layer,region,mesh_pixels(v->scene),
                      SCENE_WIDTH*(int)sizeof(uint32_t));
    SDL_RenderCopy(v->renderer,layer,region,NULL);
}

static void present_mesh_layer(const View *v,SDL_Texture *layer) {
    present_mesh_region(v,layer,NULL);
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
        if (bolt->hostile) SDL_SetTextureColorMod(streak,255,140,75);
        SDL_RenderCopyEx(v->renderer,streak,NULL,&rect,angle,NULL,SDL_FLIP_NONE);
        if (bolt->hostile) SDL_SetTextureColorMod(streak,255,255,255);
    }
    for (unsigned i=0;i<IMPACT_FLASH_COUNT;i++) {
        const ImpactFlash *flash=&g->impact_flashes[i];
        if (flash->remaining<=0) continue;
        Point p=project(camera,flash->position);
        if (p.depth>=8) {
            int size=(int)clamp(projected_span(17,p.depth),8,56);
            blit(v,"flash",p.x-size/2,p.y-size/2,size,size);
        }
    }
}

static MeshId enemy_model(int id) { return id==0 ? CUTTER_MESH : RAIDER_MESH; }
static float enemy_scale(int id) { return id==0 ? DRONE_SCALE : RAIDER_SCALE; }

static const float lane_marker_spacing=4200;
enum { LANE_GATE_INTERVAL=11 }; // Ten blue markers before each physical gate.

static Vec lane_marker(unsigned gate,int index) {
    return add(cruise_gate_position(gate),scale(cruise_gate_direction(gate),lane_marker_spacing*index));
}

static void draw_gate_models(const View *v,const Game *g,Camera c,Lens lens) {
    unsigned lanes=g->stage==FREE_FLIGHT ? CRUISE_LANE_COUNT : BELLWETHER_LANE;
    for (unsigned lane=0;lane<lanes;lane++) {
        unsigned gate=2*lane;
        Vec direction=cruise_gate_direction(gate);
        float yaw=atan2f(direction.x,direction.z);
        float run=length(sub(cruise_gate_position(gate^1u),cruise_gate_position(gate)));
        mesh_draw(v->scene,CRUISE_GATE_MESH,c,lens,cruise_gate_position(gate),yaw,0,0,1);
        mesh_draw(v->scene,CRUISE_GATE_MESH,c,lens,cruise_gate_position(gate^1u),yaw,0,0,1);
        for (int i=LANE_GATE_INTERVAL;i*lane_marker_spacing<run;i+=LANE_GATE_INTERVAL)
            mesh_draw(v->scene,CRUISE_GATE_MESH,c,lens,lane_marker(gate,i),yaw,0,0,1);
    }
}

static void draw_gate_guides(const View *v,const Game *g,Camera c,Lens lens) {
    if (g->gate_transit.active || g->stage==TRACK || g->stage==DEFEND) return;
    unsigned first=0,count=2*(g->stage==FREE_FLIGHT ? CRUISE_LANE_COUNT : BELLWETHER_LANE);
    if (g->stage==TUG) {
        if (g->tug_lesson!=TUG_GATE_ENTRY) return;
        first=tug_gate(g);
        count=first+1;
    }
    for (unsigned gate=first;gate<count;gate++) {
        Vec center=cruise_gate_position(gate),axis=cruise_gate_direction(gate);
        Vec approach=sub(center,g->position);
        if (dot(approach,approach)>6500.0f*6500.0f || dot(approach,axis)<0 ||
            dot(sub(center,c.origin),c.forward)<8) continue;
        mesh_draw_gate_guide(v->scene,c,lens,center,axis);
    }
}

static void draw_vein_sparks(SDL_Renderer *renderer,Point contact,unsigned mount) {
    enum { SPARK_PERIOD_MS=140 };
    static const int offsets[][2]={{-15,-8},{-6,-16},{8,-14},{16,-4},{10,9},{-11,10}};
    SDL_Rect sparks[sizeof(offsets)/sizeof(offsets[0])];
    unsigned now=SDL_GetTicks()+mount*53;
    for (unsigned i=0;i<sizeof(offsets)/sizeof(offsets[0]);i++) {
        unsigned age=(now+i*23)%SPARK_PERIOD_MS;
        int size=age<SPARK_PERIOD_MS/2 ? 2 : 1;
        sparks[i]=(SDL_Rect){
            contact.x+offsets[i][0]*(int)age/SPARK_PERIOD_MS,
            contact.y+offsets[i][1]*(int)age/SPARK_PERIOD_MS,size,size
        };
    }
    SDL_SetRenderDrawColor(renderer,255,208,127,255);
    SDL_RenderFillRects(renderer,sparks,sizeof(sparks)/sizeof(sparks[0]));
}

static void world(const View *v, const Game *g, Camera c, Vec aim) {
    SDL_Rect surface={0,0,FLIGHT_WIDTH,FLIGHT_HEIGHT};
#ifdef BRINK_VITA
    // Close gates can fill most of the software-rendered layer. Keep the HUD at native resolution.
    for (unsigned lane=0;lane<CRUISE_LANE_COUNT;lane++) {
        unsigned gate=2*lane;
        Vec start=cruise_gate_position(gate),end=cruise_gate_position(gate^1u);
        Vec axis=cruise_gate_direction(gate);
        float run=dot(sub(end,start),axis);
        float interval=LANE_GATE_INTERVAL*lane_marker_spacing;
        float progress=dot(sub(c.origin,start),axis);
        float marker=roundf(progress/interval)*interval;
        Vec offset=sub(c.origin,add(start,scale(axis,marker)));
        Vec to_end=sub(c.origin,end);
        float near_pitch=1600.0f*1600.0f;
        if ((marker>=0 && marker<run && dot(offset,offset)<near_pitch) ||
            dot(to_end,to_end)<near_pitch) {
            surface.w=396;
            surface.h=225;
            break;
        }
    }
#endif
    // Scale all lens coordinates together. The display and HUD keep their original projection.
    float width_ratio=(float)surface.w/SCENE_WIDTH;
    float height_ratio=(float)surface.h/SCENE_HEIGHT;
    const Lens lens={flight_lens.x*width_ratio,c.aim_y*.5f*height_ratio,flight_lens.focal*width_ratio,
                     0,0,surface.w,surface.h};
    mesh_begin_flight(v->scene,c,lens);
    mesh_draw_distant_sector(v->scene,c,lens);
    mesh_draw_breakwater(v->scene,c,lens,g->station);
    draw_gate_models(v,g,c,lens);
    unsigned objects=mission_objects(g);
    if (objects&MISSION_TUG_LIGHTER) {
        if (objects&MISSION_TUG_PICKUP)
            mesh_draw_breakwater(v->scene,c,lens,tug_pickup);
        if (g->tow_contract) {
            const TowOffer *offer=&tow_offers[g->tow_contract-1];
            static const struct {
                MeshId mesh;
                float height;
                unsigned columns;
                uint32_t stencil[5];
            } pods[]={
                [POD_RIVET]={POD_RIVET_MESH,10.74f,19,{0x77573,0x21525,0x23523,0x21525,0x27275}},
                [POD_HALO]={POD_HALO_MESH,8.74f,15,{0x7125,0x5155,0x5177,0x5155,0x7755}},
                [POD_THREAD]={POD_THREAD_MESH,12.70f,23,{0x327357,0x551552,0x573372,0x551552,0x357552}},
            };
            mesh_draw_attitude(v->scene,FREIGHT_TRAILER_MESH,c,lens,g->barge,g->tow_attitude,0,1);
            for (int socket=0;socket<TRAILER_SOCKETS;socket++) {
                Vec mount=add(g->barge,add(scale(g->tow_attitude.up,1.5f),
                                           scale(g->tow_attitude.forward,(socket-1)*25)));
                FreightPod pod=offer->pods[socket];
                mesh_draw_attitude(v->scene,pods[pod].mesh,c,lens,mount,g->tow_attitude,0,1);
                Vec plate=add(mount,scale(g->tow_attitude.up,pods[pod].height));
                mesh_draw_stencil(v->scene,c,lens,plate,g->tow_attitude,19,4.6f,pods[pod].stencil,pods[pod].columns);
            }
            mesh_draw_mining_station(v->scene,c,lens,system_sites[MAP_MINING_STATION].position);
            if (g->tug_lesson>=TUG_DOCK_APPROACH) {
                Vec bay=tow_offer_destination(g->tow_contract-1);
                mesh_draw(v->scene,DOCK_TENDER_MESH,c,lens,add(bay,vec(135*offer->side,0,80)),0,0,0,1);
            }
        } else mesh_draw_attitude(v->scene,LIGHTER_MESH,c,lens,g->barge,g->tow_attitude,0,1);
        if (objects&MISSION_TUG_TRAFFIC)
            mesh_draw(v->scene,BARGE_MESH,c,lens,vec(990,140,-4380),-.4f,0,0,1);
        if (objects&MISSION_HANDOFF_BEACON)
            mesh_draw(v->scene,BEACON_MESH,c,lens,chapter_waypoint(g).position,0,0,0,3);
        mesh_draw_attitude(v->scene,g->tow_contract ? YARD_LORRY_MESH : TUG_MESH,c,lens,
                           g->position,g->attitude,g->bank,1);
        if (g->tow_contract) {
            static const uint32_t yard[5]={0x3325,0x5555,0x5372,0x5552,0x3552};
            Attitude body=bank_attitude(g->attitude,g->bank);
            Vec plate=add(g->position,add(scale(body.up,5.82f),scale(body.forward,7.5f)));
            mesh_draw_stencil(v->scene,c,lens,plate,body,8,2.4f,yard,15);
        }
        draw_gate_guides(v,g,c,lens);
        speed_particles_draw(&v->speed_particles,v->scene,c,lens,g);
        present_mesh_region(v,v->flight_layer,&surface);
        return;
    }
    mesh_draw_breakwater(v->scene,c,lens,cargo_dock_position);
    mesh_draw(v->scene,JUMP_GATE_MESH,c,lens,jump_gate_position,0,0,0,1);
    Vec courier;
    if (gate_courier_visible(g,&courier))
        // The distant story contact is dressed as the original courier silhouette.
        mesh_draw(v->scene,CUTTER_MESH,c,lens,courier,.132f,0,0,1.8f);
    if (objects&MISSION_PIER_BUOY)
        mesh_draw(v->scene,BEACON_MESH,c,lens,g->beacon,0,0,0,.8f);
    if (objects&MISSION_RELAY)
        mesh_draw(v->scene,BEACON_MESH,c,lens,chapter_waypoint(g).position,.65f,.18f,0,6);
    if (objects&MISSION_PLOVER)
        mesh_draw_attitude(v->scene,BARGE_MESH,c,lens,g->barge,freighter_attitude(g),0,1);
    if (objects&MISSION_RECORDER)
        mesh_draw(v->scene,CACHE_MESH,c,lens,g->cargo,.52f,.18f,.15f,1);
    for (int i=0;i<ENEMY_COUNT;i++) if (g->enemies[i].alive) {
        const Enemy *e=&g->enemies[i];
        mesh_draw_shielded(v->scene,enemy_model(i),c,lens,e->position,attitude_at(e->yaw,e->pitch),
                           e->bank,enemy_scale(i),e->shield_ripple);
    }
    if (g->stage==FREE_FLIGHT) {
        mesh_draw_mining_station(v->scene,c,lens,system_sites[MAP_MINING_STATION].position);
        mesh_draw(v->scene,BELLWETHER_MESH,c,lens,system_sites[MAP_BELLWETHER].position,0,0,0,1);
        mesh_draw(v->scene,KILN_DEPOT_MESH,c,lens,system_sites[MAP_KILN].position,0,0,0,1);
        mesh_draw_quarry(v->scene,c,lens,g);
        static const MeshId traffic_models[TRAFFIC_SCHEDULE_COUNT]={
            [TRAFFIC_FREIGHT]=LINE_FREIGHTER_MESH,[TRAFFIC_ORE]=ORE_SHUTTLE_MESH,[TRAFFIC_TENDER]=DOCK_TENDER_MESH,
        };
        for (unsigned id=0;id<traffic_count(g);id++) {
            if (!traffic_nearby(g,id,TRAFFIC_CONTACT_RANGE)) continue;
            const TrafficShip *ship=&g->traffic[id];
            mesh_draw_traffic(v->scene,traffic_models[id%TRAFFIC_SCHEDULE_COUNT],c,lens,ship);
        }
    }
    mesh_draw_player(v->scene,c,lens,g,ship_model_scale(g),aim);
    draw_gate_guides(v,g,c,lens);
    speed_particles_draw(&v->speed_particles,v->scene,c,lens,g);
    present_mesh_region(v,v->flight_layer,&surface);
    fire_effects(v,g,c);
    for (int mount=0;mount<GUN_COUNT;mount++) {
        const MiningBeam *beam=&g->mining_beams[mount];
        if (!beam->active) continue;
        Point start=project(c,beam->start),end=project(c,beam->end);
        if (start.depth<=0 || end.depth<=0) continue;
        SDL_SetRenderDrawColor(v->renderer,53,156,111,255);
        for (int i=-2;i<=2;i++)
            SDL_RenderDrawLineF(v->renderer,start.x+i,start.y,end.x+i,end.y);
        SDL_SetRenderDrawColor(v->renderer,220,255,194,255);
        SDL_RenderDrawLineF(v->renderer,start.x,start.y,end.x,end.y);
        if (beam->vein_contact && end.x>=-16 && end.x<WIDTH+16 &&
            end.y>=-16 && end.y<HEIGHT+16)
            draw_vein_sparks(v->renderer,end,(unsigned)mount);
    }
    if (mining_field(g)) for (unsigned rock=0;rock<MINING_ROCKS;rock++) {
        const QuarryState *state=&g->mining.quarry[rock];
        if (state->veins!=MINING_ALL_VEINS || state->blast>=.6f) continue;
        Point flare=project(c,mining_center(rock));
        if (flare.depth>0) {
            int size=(int)clamp(projected_span(300+1250*state->blast,flare.depth),32,550);
            SDL_Texture *texture=asset(v,"flash");
            SDL_SetTextureAlphaMod(texture,(Uint8)(230*(1-state->blast/.6f)));
            blit(v,"flash",flare.x-size/2,flare.y-size/2,size,size);
            SDL_SetTextureAlphaMod(texture,255);
        }
    }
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

typedef enum { MARK_OBJECTIVE, MARK_CRUISE, MARK_JUMP, MARK_DOCK, MARK_HOSTILE,
               MARK_FRIENDLY, MARK_ROUTE } Marker;

static Marker waypoint_marker(const Game *g,Waypoint nav) {
    if (g->gate_transit.active || g->route.plotted) return MARK_ROUTE;
    if (g->stage==TUG && g->tug_lesson==TUG_GATE_ENTRY) return MARK_CRUISE;
    if (nav.label && (!strncmp(nav.label,"DOCK",4) ||
        (g->stage==FREE_FLIGHT && g->mining.status==CONTRACT_REPORT))) return MARK_DOCK;
    return MARK_OBJECTIVE;
}

static SDL_Color marker_color(Marker marker) {
    static const SDL_Color cruise={120,156,183,255}, jump={194,155,234,255},
                           dock={208,231,242,255}, hostile={255,121,111,255};
    switch (marker) {
        case MARK_CRUISE: return cruise;
        case MARK_JUMP: return jump;
        case MARK_DOCK: return dock;
        case MARK_HOSTILE: return hostile;
        case MARK_FRIENDLY: return ice;
        case MARK_ROUTE: return route_highlight;
        default: return amber;
    }
}

typedef struct { const SDL_Point *points; unsigned count; } GlyphStroke;

static const GlyphStroke *marker_strokes(Marker marker,unsigned *count) {
    static const SDL_Point diamond[]={{0,-10},{10,0},{0,10},{-10,0},{0,-10}};
    static const SDL_Point inner_diamond[]={{0,-7},{7,0},{0,7},{-7,0},{0,-7}};
    static const SDL_Point chevron[]={{-3,1},{0,-2},{3,1}};
    static const SDL_Point left_arc[]={{-3,-9},{-7,-7},{-10,-3},{-10,3},{-7,7},{-3,9}};
    static const SDL_Point right_arc[]={{3,-9},{7,-7},{10,-3},{10,3},{7,7},{3,9}};
    static const SDL_Point hexagon[]={{-5,-9},{5,-9},{10,0},{5,9},{-5,9},{-10,0},{-5,-9}};
    static const SDL_Point inner_hexagon[]={{-4,-6},{4,-6},{7,0},{4,6},{-4,6},{-7,0},{-4,-6}};
    static const SDL_Point dock[]={{-8,-7},{-8,7},{8,7},{8,-7}};
    static const SDL_Point triangle[]={{0,-8},{6,5},{-6,5},{0,-8}};
    static const SDL_Point nw[]={{-10,-5},{-10,-10},{-5,-10}};
    static const SDL_Point ne[]={{5,-10},{10,-10},{10,-5}};
    static const SDL_Point se[]={{10,5},{10,10},{5,10}};
    static const SDL_Point sw[]={{-5,10},{-10,10},{-10,5}};
#define STROKE(line) {line, sizeof(line)/sizeof(*(line))}
    static const GlyphStroke shapes[][5]={
        [MARK_OBJECTIVE]={STROKE(diamond)}, [MARK_CRUISE]={STROKE(left_arc),STROKE(right_arc)},
        [MARK_JUMP]={STROKE(hexagon),STROKE(inner_hexagon)}, [MARK_DOCK]={STROKE(dock)},
        [MARK_HOSTILE]={STROKE(nw),STROKE(ne),STROKE(se),STROKE(sw),STROKE(triangle)},
        [MARK_FRIENDLY]={STROKE(nw),STROKE(ne),STROKE(se),STROKE(sw)},
        [MARK_ROUTE]={STROKE(diamond),STROKE(inner_diamond),STROKE(chevron)},
    };
#undef STROKE
    static const unsigned counts[]={1,2,2,1,5,4,3};
    *count=counts[marker];
    return shapes[marker];
}

static void draw_glyph_stroke(SDL_Renderer *renderer,SDL_Point points[],unsigned count,int weight) {
    SDL_RenderDrawLines(renderer,points,count);
    if (weight<2) return;
    for (unsigned p=0;p<count;p++) points[p].x++;
    SDL_RenderDrawLines(renderer,points,count);
    if (weight<3) return;
    for (unsigned p=0;p<count;p++) { points[p].x--; points[p].y++; }
    SDL_RenderDrawLines(renderer,points,count);
}

static void draw_marker(const View *v,int x,int y,int size,Marker marker,bool locked) {
    unsigned count;
    const GlyphStroke *strokes=marker_strokes(marker,&count);
    const SDL_Color color=marker_color(marker);
    SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,255);
    for (unsigned s=0;s<count;s++) {
        SDL_Point points[7];
        int span=marker==MARK_HOSTILE && s==4 && size>26 ? 19 : size;
        for (unsigned p=0;p<strokes[s].count;p++) {
            SDL_Point unit=strokes[s].points[p];
            points[p]=(SDL_Point){x+span*unit.x/20,y+span*unit.y/20};
            if (marker==MARK_HOSTILE && s==4 && size>26) points[p].y-=size/2+9;
        }
        bool detail=(marker==MARK_JUMP || marker==MARK_ROUTE) && s>0;
        int weight=detail && size<34 ? 1 : size>=20 ? 3 : size>=14 ? 2 : 1;
        if (marker==MARK_HOSTILE || marker==MARK_FRIENDLY) weight=size<14 ? 1 : locked ? 3 : 2;
        draw_glyph_stroke(v->renderer,points,strokes[s].count,weight);
    }
}

static bool marker_on_screen(Point p) {
    return p.depth>0 && p.x>=82 && p.x<=878 && p.y>=120 && p.y<=385;
}

static void marker_distance(char distance[58],const char *label,float range) {
    if (range>=1000) snprintf(distance,58,"%s %.1f km",label,range/1000);
    else snprintf(distance,58,"%s %dm",label,(int)range);
}

static SDL_Rect marker_inline_label(Point p,int extent,const char *distance) {
    int x=p.x+extent+5,y=p.y-15;
    int width=(int)strlen(distance)*9;
    if (x+width>WIDTH-12 || (y+18>FLIGHT_STATUS_Y && x+width>FLIGHT_STATUS_X))
        x=p.x-extent-5-width;
    return (SDL_Rect){x,y,width+5,23};
}

static void indicate(const View *v,Camera c,Vec pilot,Vec location,Point p,
                     Marker marker,const char *label,int size,bool locked) {
    SDL_Color color=marker_color(marker);
    char distance[58];
    if (label) marker_distance(distance,label,length(sub(location,pilot)));
    if (marker_on_screen(p)) {
        draw_marker(v,p.x,p.y,size,marker,locked);
        if (!label) return;
        int extent=size/2+6;
        if (marker==MARK_FRIENDLY)
            text_at(v,p.x-size/2,p.y<143?p.y+extent+3:p.y-extent-25,distance,9,paper);
        else {
            SDL_Rect box=marker_inline_label(p,extent,distance);
            text_at(v,box.x,box.y,distance,9,marker==MARK_ROUTE ? color : paper);
        }
        return;
    }
    Vec rel=sub(location,c.origin);
    float x=dot(rel,c.right), y=-dot(rel,c.up);
    if (fabsf(x)+fabsf(y)<2) x=1;
    float fit=fmaxf(fabsf(x)/356,fabsf(y)/119);
    int px=AIM_X+(int)(x/fit), py=AIM_Y+(int)(y/fit);
    bool hostile_lock=marker==MARK_HOSTILE && locked;
    if (hostile_lock) {
        if (px+16>=FLIGHT_STATUS_X && py+16>=FLIGHT_STATUS_Y) px=FLIGHT_STATUS_X-18;
        if (px+16>=FLIGHT_LOCAL_MAP_X && py-16<FLIGHT_LOCAL_MAP_Y+FLIGHT_LOCAL_MAP_SIZE)
            px=FLIGHT_LOCAL_MAP_X-18;
        draw_marker(v,px,py,22,MARK_HOSTILE,false);
    }
    float ux=x/hypotf(x,y),uy=y/hypotf(x,y);
    int offset=hostile_lock ? 15 : 0;
    SDL_Point head[]={{px+(int)(ux*(offset-6)+uy*7),py+(int)(uy*(offset-6)-ux*7)},
                      {px+(int)(ux*(offset+9)),py+(int)(uy*(offset+9))},
                      {px+(int)(ux*(offset-6)-uy*7),py+(int)(uy*(offset-6)+ux*7)}};
    SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,255);
    draw_glyph_stroke(v->renderer,head,3,2);
    if (!label) return;
    int width=((int)strlen(distance)+1)*9;
    text_at(v,(int)clamp(px-width/2,FLIGHT_WEAPON_STRIP_RIGHT,WIDTH-width-12),py+18,
            distance,9,color);
}

static void indicate_gate(const View *v,Camera c,Vec pilot,Vec gate,const char *label,Point dock,
                          const char *dock_label,float dock_range,bool selected) {
    Point p=project(c,gate);
    if (!label || !marker_on_screen(p) || !marker_on_screen(dock)) {
        if (marker_on_screen(p) || selected) indicate(v,c,pilot,gate,p,MARK_CRUISE,label,20,selected);
        return;
    }

    char distance[58];
    marker_distance(distance,label,length(sub(gate,pilot)));
    int extent=16,dock_extent=21;
    SDL_Rect box=marker_inline_label(p,extent,distance);
    SDL_Rect dock_glyph={dock.x-dock_extent-3,dock.y-dock_extent-3,2*dock_extent+6,2*dock_extent+6};
    SDL_Rect dock_text={0};
    if (dock_label) {
        char dock_distance[58];
        marker_distance(dock_distance,dock_label,dock_range);
        dock_text=marker_inline_label(dock,dock_extent,dock_distance);
    }
    if (SDL_HasIntersection(&box,&dock_glyph) || SDL_HasIntersection(&box,&dock_text)) {
        int bottom=(int)fmaxf(dock_glyph.y+dock_glyph.h,dock_text.y+dock_text.h);
        box.y=bottom+4;
        if (box.y+box.h>HEIGHT-12 ||
            (box.y+box.h>FLIGHT_STATUS_Y && box.x+box.w>FLIGHT_STATUS_X))
            box.y=(int)fminf(dock_glyph.y,dock_label ? dock_text.y : dock_glyph.y)-box.h-4;
    }

    indicate(v,c,pilot,gate,p,MARK_CRUISE,NULL,20,selected);
    if (!SDL_HasIntersection(&box,&dock_glyph) && !SDL_HasIntersection(&box,&dock_text) &&
        !(box.y+box.h>FLIGHT_STATUS_Y && box.x+box.w>FLIGHT_STATUS_X))
        text_at(v,box.x,box.y,distance,9,paper);
}

static void radar_pip(const View *v, Camera c, Vec pos, Marker marker) {
    Vec d=sub(pos,c.origin);
    float x=dot(d,c.right), y=-dot(d,c.forward);
    float factor=49/fmaxf(550,hypotf(x,y));
    draw_marker(v,866+(int)(x*factor),159+(int)(y*factor),10,marker,false);
}

static void draw_local_map(const View *v,const Game *g,Waypoint nav) {
    if (!g->local_map) return;
    Camera radar={.origin=g->position,.forward=g->attitude.forward,.right=g->attitude.right};
    blit(v,"radar",FLIGHT_LOCAL_MAP_X,FLIGHT_LOCAL_MAP_Y,FLIGHT_LOCAL_MAP_SIZE,FLIGHT_LOCAL_MAP_SIZE);
    text_at(v,805,83,"LOCAL MAP",9,ice);
    blit(v,"grid",809,102,114,114);
    if (docking_pending(g)) {
        radar_pip(v,radar,dock_waypoint(g).position,MARK_DOCK);
    } else if (g->handoff==SCENE_NONE && nav.label) {
        radar_pip(v,radar,nav.position,waypoint_marker(g,nav));
    }
    if (mission_objects(g)&(MISSION_PLOVER|MISSION_TUG_LIGHTER))
        radar_pip(v,radar,g->barge,MARK_FRIENDLY);
    for (int i=0;i<ENEMY_COUNT;i++)
        if (g->enemies[i].alive) radar_pip(v,radar,g->enemies[i].position,MARK_HOSTILE);
    for (unsigned id=0;id<traffic_count(g);id++)
        if (traffic_nearby(g,id,TRAFFIC_RADAR_RANGE))
            radar_pip(v,radar,g->traffic[id].position,MARK_FRIENDLY);
}

static int hostile_marker_size(const View *v,int id,float depth,bool selected) {
    float radius=mesh_radius(v->scene,enemy_model(id))*enemy_scale(id);
    return (int)clamp(projected_span(2*radius,depth)+12,selected ? 44 : 34,180);
}

static void draw_target_trail(const View *v,const Game *g,Camera camera,TargetCandidate target,bool locked,
                              const Vec *route_marker) {
    if (!target.selection || !flight_target_visible(g,target.position)) return;
    Point p=project(camera,target.position);
    Marker marker=target.selection==VECTOR_HOSTILE ? MARK_HOSTILE :
                  target.selection==VECTOR_FRIENDLY ? MARK_FRIENDLY :
                  target.selection==VECTOR_GATE ? MARK_CRUISE :
                  target.selection==VECTOR_STATION ? MARK_DOCK :
                  target.selection==VECTOR_WAYPOINT ? waypoint_marker(g,chapter_waypoint(g)) : MARK_FRIENDLY;
    bool brackets=marker==MARK_HOSTILE || marker==MARK_FRIENDLY;
    bool route=route_marker && !brackets && length(sub(target.position,*route_marker))<1;
    if (route) marker=MARK_ROUTE;
    int size=route ? ROUTE_GLYPH_SIZE : marker==MARK_HOSTILE ? hostile_marker_size(v,target.id,p.depth,locked) :
             marker==MARK_FRIENDLY ? 48 : marker==MARK_CRUISE ? 20 : 29;
    // Traffic has no other marker, and an unselected friendly needs a candidate outline.
    if (target.selection==VECTOR_TRAFFIC || (marker==MARK_FRIENDLY && !locked))
        draw_marker(v,p.x,p.y,size,marker,locked);
    unsigned count;
    const GlyphStroke *strokes=marker_strokes(marker,&count);
    if (marker==MARK_HOSTILE) count--;
    if (marker==MARK_ROUTE) count=1;
    unsigned segments=0;
    for (unsigned s=0;s<count;s++) segments+=strokes[s].count-1;
    float radius=size/2.f+5;
    float head=(SDL_GetTicks()%1050)/1050.f;
    SDL_BlendMode blend;
    SDL_GetRenderDrawBlendMode(v->renderer,&blend);
    SDL_SetRenderDrawBlendMode(v->renderer,SDL_BLENDMODE_BLEND);
    SDL_Color color=marker_color(marker);
    unsigned edge=0;
    for (unsigned s=0;s<count;s++) for (unsigned j=1;j<strokes[s].count;j++,edge++) {
        SDL_Point a=strokes[s].points[j-1],b=strokes[s].points[j];
        float dx=(b.x-a.x)/10.f,dy=(b.y-a.y)/10.f;
        for (unsigned part=0;part<6;part++) {
            float start=part/6.f,end=(part+1)/6.f;
            float age=head-(edge+(start+end)*.5f)/segments;
            age-=floorf(age);
            if (age>.24f) continue;
            Uint8 alpha=(Uint8)((locked ? 245 : 210)*(1-age/.24f));
            float x=p.x+(a.x/10.f+dx*start)*radius,y=p.y+(a.y/10.f+dy*start)*radius;
            float to_x=p.x+(a.x/10.f+dx*end)*radius,to_y=p.y+(a.y/10.f+dy*end)*radius;
            SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,alpha);
            SDL_RenderDrawLineF(v->renderer,x,y,to_x,to_y);
            if (size>=20) {
                bool vertical=fabsf(dy)>=fabsf(dx);
                SDL_RenderDrawLineF(v->renderer,x+vertical,y+!vertical,to_x+vertical,to_y+!vertical);
            }
        }
    }
    SDL_SetRenderDrawBlendMode(v->renderer,blend);
}

static void draw_target_trails(const View *v,const Game *g,Camera camera,const Vec *route_marker) {
    if (g->route.active || g->gate_transit.active || g->weapon_panel) return;
    TargetCandidate candidate=flight_target_candidate(g);
    TargetCandidate locked={.selection=g->vector_selection,.id=-1};
    switch (g->vector_selection) {
        case VECTOR_GATE:
            locked.id=(int)g->selected_gate;
            locked.position=cruise_gate_position(g->selected_gate);
            break;
        case VECTOR_HOSTILE:
            if (g->target<0 || g->target>=ENEMY_COUNT || !g->enemies[g->target].alive) {
                locked.selection=VECTOR_NONE;
                break;
            }
            locked.id=g->target;
            locked.position=g->enemies[g->target].position;
            break;
        case VECTOR_STATION: locked.position=dock_waypoint(g).position; break;
        case VECTOR_FRIENDLY: locked.position=g->barge; break;
        case VECTOR_TRAFFIC:
            locked.id=(int)g->selected_traffic;
            locked.position=g->traffic[g->selected_traffic].position;
            break;
        case VECTOR_WAYPOINT: {
            Waypoint waypoint=chapter_waypoint(g);
            if (waypoint.label) locked.position=waypoint.position;
            else locked.selection=VECTOR_NONE;
            break;
        }
        default: locked.selection=VECTOR_NONE; break;
    }
    if (candidate.selection!=locked.selection || candidate.id!=locked.id)
        draw_target_trail(v,g,camera,candidate,false,route_marker);
    draw_target_trail(v,g,camera,locked,true,route_marker);
}

static const char *flight_hints(const View *v,const Game *g,Waypoint waypoint,bool fire_at_lead,bool has_lead) {
    Stage stage=g->stage;
    if (g->gate_transit.active) {
        if (!g->route.active) return "The Cruise Gate lane is carrying the Cutter";
        return v->controller_connected ? "Cruise Gate transit    Hold [TRIANGLE] to take over after exit" :
            "Cruise Gate transit    Hold Ctrl to take over after exit";
    }
    if (docking_pending(g)) return "[CIRCLE]  Cancel docking";
    if (g->handoff!=SCENE_NONE && g->handoff!=SCENE_AMBUSH) return "";
    if (g->route.active) {
        return v->controller_connected ? "Hold [LS] or [TRIANGLE]  take over    [START]  ship menu" :
            "Hold W/A/S/D or Ctrl to take over    Esc: ship menu";
    }
    if (fire_at_lead) return g->vector_assist ?
        "[R]  Fire at lead    [LS] or [TRIANGLE]  take over" :
        "[R]  Fire at lead    TAP [SELECT]  Auto Approach    HOLD [SELECT]  cruise";
    if (g->vector_selection==VECTOR_HOSTILE && !has_lead && !g->cruising && g->cruise_charge<=0)
        for (int mount=0;mount<GUN_COUNT;mount++) {
            ItemId item=mounted_gun(g,mount);
            if ((g->guns_enabled&(1u<<mount)) && item!=KITE && items[item].projectile_speed>0)
                return g->vector_assist ? "Closing to firing range    [LS] or [TRIANGLE]  take over" :
                       "Close to firing range    TAP [SELECT]  Auto Approach";
        }
    if (auto_travel_resume_available(g)) {
        if (waypoint_action_ready(g)) return "[CROSS]  request docking    HOLD [SELECT]  Resume Auto Travel";
        if (g->vector_selection!=VECTOR_NONE) return "TAP [SELECT]  Auto Approach    HOLD [SELECT]  Resume Auto Travel";
        return "HOLD [SELECT]  Resume Auto Travel";
    }
    if (pier_cruise_lesson(g))
        return g->vector_selection==VECTOR_WAYPOINT ? "HOLD [SELECT]  engage cruise" : "[CROSS]  select the range relay";
    if (waypoint_action_ready(g))
        return stage==RECOVER ? "[CROSS]  recover recorder" : "[CROSS]  request docking";
    if (g->vector_selection==VECTOR_STATION) {
        Vec guide;
        if (!g->vector_assist && dock_approach_point(g,&guide))
            return "Approach from the front    TAP [SELECT]  Auto Dock";
        return g->vector_assist ? "AUTO DOCK    [LS] or [TRIANGLE]  take over" :
               "TAP [SELECT]  auto dock    HOLD [SELECT]  auto dock with cruise";
    }
    if (g->vector_selection==VECTOR_GATE)
        return g->vector_assist ? "AUTO APPROACH    [LS] or [TRIANGLE]  take over" :
               "Fly through the cyan ring    TAP [SELECT]  Auto Approach";
    if (g->vector_selection==VECTOR_TRAFFIC)
        return "HOLD [SELECT]  toggle cruise    [CIRCLE]  clear target";
    if (g->vector_assist)
        return "[LS] or [TRIANGLE]  take over    HOLD [SELECT]  toggle cruise";
    if (g->cruising && g->vector_selection!=VECTOR_NONE)
        return "TAP [SELECT]  Auto Approach at cruise speed";
    if (g->vector_selection!=VECTOR_NONE)
        return stage==BEACON && g->route_leg==0 ? "TAP [SELECT]  Auto Approach    [LS]  steer manually" :
              "TAP [SELECT]  Auto Approach    HOLD [SELECT]  approach with cruise";
    if (stage==FREE_FLIGHT) return flight_threats_remain(g) ?
        "[CROSS]  select contact" : g->route.plotted ?
        "[CROSS]  select waypoint    [START]  ship menu" : "[START]  ship menu";
    if (stage==TRACK || stage==DEFEND) return "[CROSS]  select contact";
    if (stage==RANGE_PASSED) return "[CROSS]  select distress waypoint    HOLD [SELECT]  cruise";
    if (stage==RETURN && g->route_leg>0)
        return "[CROSS]  select the dock    HOLD [SELECT]  cruise straight ahead";
    if (stage==RECOVER)
        return "[DOWN]  lower throttle    [TRIANGLE]  brake    [CROSS]  select marker";
    if (stage==BEACON && g->route_leg==0)
        return "[CROSS]  select pier buoy    [LS]  steer    [L]  boost";
    if (stage==BEACON || stage==RETURN) {
        float distance=length(sub(waypoint.position,g->position));
        if (waypoint.speed_limit>0 && distance<5500) {
            if (g->cruising || g->cruise_charge>0) return "[TRIANGLE]  brake and leave cruise";
            return "[TRIANGLE]  brake    SLOW BELOW 65 M/S";
        }
        return "[CROSS]  select waypoint    HOLD [SELECT]  cruise straight ahead";
    }
    return "[LS]  steer    [DPAD]  throttle    [TRIANGLE]  brake";
}

static const char *mount_name(int mount) {
    static const char *names[]={"PORT","STARBOARD","CENTER"};
    return names[mount];
}

static const char *gun_short(ItemId id);

enum { ICON_PULSE,ICON_NEEDLE,ICON_KITE,ICON_SURVEY,ICON_DEEP_CUT,ICON_CELL,ICON_BATTERY,ICON_EMPTY };

static int weapon_icon(ItemId id) {
    switch (id) {
        case PULSE: return ICON_PULSE;
        case NEEDLE: return ICON_NEEDLE;
        case KITE: return ICON_KITE;
        case SURVEY_WEAPON: return ICON_SURVEY;
        case DEEP_CUT_WEAPON: return ICON_DEEP_CUT;
        default: return ICON_EMPTY;
    }
}

static void weapon_tile(const View *v,int icon,int y,SDL_Color edge,Uint8 opacity,bool focus,
                        bool safe,bool low_power,int count) {
    SDL_Rect tile={18,y,40,38};
    SDL_SetRenderDrawColor(v->renderer,13,28,44,255);
    SDL_RenderFillRect(v->renderer,&tile);
    SDL_SetRenderDrawColor(v->renderer,edge.r,edge.g,edge.b,255);
    SDL_RenderDrawRect(v->renderer,&tile);
    if (focus)
        SDL_RenderDrawRect(v->renderer,&(SDL_Rect){tile.x-2,tile.y-2,tile.w+4,tile.h+4});
    SDL_Texture *atlas=asset(v,"weapon_icons");
    if (atlas) {
        SDL_Rect source={40*(icon%4),40*(icon/4),40,40};
        SDL_Rect dst={tile.x+(tile.w-28)/2,tile.y+(tile.h-28)/2,28,28};
        SDL_SetTextureAlphaMod(atlas,opacity);
        SDL_RenderCopy(v->renderer,atlas,&source,&dst);
        SDL_SetTextureAlphaMod(atlas,255);
    }
    if (safe)
        SDL_RenderDrawLine(v->renderer,tile.x+7,y+29,tile.x+32,y+7);
    if (low_power) {
        SDL_SetRenderDrawColor(v->renderer,amber.r,amber.g,amber.b,255);
        SDL_RenderFillRect(v->renderer,&(SDL_Rect){tile.x+6,y+32,9,3});
    }
    if (count>=0) {
        char digits[12];
        snprintf(digits,sizeof(digits),"%d",count);
        int width=8+7*(int)strlen(digits);
        SDL_Rect badge={tile.x+tile.w-4,tile.y+(tile.h-17)/2,width,17};
        SDL_SetRenderDrawColor(v->renderer,13,28,44,255);
        SDL_RenderFillRect(v->renderer,&badge);
        SDL_SetRenderDrawColor(v->renderer,edge.r,edge.g,edge.b,255);
        SDL_RenderDrawRect(v->renderer,&badge);
        text_at(v,badge.x+4,badge.y-1,digits,7,count ? paper : muted);
    }
}

static void weapon_readout(const View *v,const Game *g) {
    enum { TOP=142, ROW=42 };
    const int pages=(GUN_COUNT+WEAPON_MOUNTS_PER_PAGE-1)/WEAPON_MOUNTS_PER_PAGE;
    int page=g->gun_focus/WEAPON_MOUNTS_PER_PAGE;
    int first=page*WEAPON_MOUNTS_PER_PAGE;
    for (int mount=first;mount<first+WEAPON_MOUNTS_PER_PAGE && mount<GUN_COUNT;mount++) {
        int y=TOP+(mount-first)*ROW;
        ItemId id=mounted_gun(g,mount);
        bool active=(g->guns_enabled&(1u<<mount))!=0;
        bool focus=g->weapon_panel && g->gun_focus==mount;
        bool low_power=active && id!=EMPTY && id!=KITE &&
            g->weapon_charge<items[id].charge*(mining_weapon_type(id)==NO_MINING_LASER ? 1 : .05f);
        SDL_Color edge=focus ? paper : low_power ? amber : active ? ice : muted;
        weapon_tile(v,weapon_icon(id),y,edge,id==EMPTY ? 78 : active ? 255 : 140,focus,
                    id!=EMPTY && !active,low_power,id==KITE ? g->rounds : -1);
        if (focus) {
            char detail[72],hardpoint[24];
            if (mount<3) snprintf(hardpoint,sizeof(hardpoint),"%s",mount_name(mount));
            else snprintf(hardpoint,sizeof(hardpoint),"HARDPOINT %d",mount+1);
            snprintf(detail,sizeof(detail),"%s / %s%s",hardpoint,gun_short(id),
                     id==EMPTY ? "" : !active ? " / SAFE" : low_power ? " / LOW POWER" : " / ARMED");
            blit(v,"row",75,384,22+8*(int)strlen(detail),24);
            text_at(v,86,386,detail,8,paper);
        }
    }
    const int mounts=GUN_COUNT<WEAPON_MOUNTS_PER_PAGE ? GUN_COUNT : WEAPON_MOUNTS_PER_PAGE;
    int supplies=TOP+mounts*ROW;
    if (pages>1) {
        char number[24];
        snprintf(number,sizeof(number),"%d/%d",page+1,pages);
        text_at(v,26,supplies+2*ROW,number,7,muted);
    }
    weapon_tile(v,ICON_CELL,supplies,g->cells ? amber : muted,g->cells ? 255 : 115,false,false,false,g->cells);
    weapon_tile(v,ICON_BATTERY,supplies+ROW,g->batteries ? ice : muted,g->batteries ? 255 : 115,
                false,false,false,g->batteries);
}

static void lane_ring(const View *v,Camera camera,Vec center,Vec right,float radius,SDL_Color color) {
    enum { SIDES=12 };
    const float tau=6.2831853f;
    Vec delta=sub(center,camera.origin);
    if (dot(delta,camera.forward)<radius+25 || length(delta)>32000) return;
    for (int ring=0;ring<2;ring++) {
        float rim=radius*(ring ? 1.16f : 1);
        SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,ring ? 160 : color.a);
        for (int edge=0;edge<SIDES;edge++) {
            float start=tau*edge/SIDES, end=tau*(edge+1)/SIDES;
            Point a=project(camera,add(center,add(scale(right,cosf(start)*rim),vec(0,sinf(start)*rim,0))));
            Point b=project(camera,add(center,add(scale(right,cosf(end)*rim),vec(0,sinf(end)*rim,0))));
            SDL_RenderDrawLine(v->renderer,a.x,a.y,b.x,b.y);
            if (ring && edge%3==0) {
                Point lamp=project(camera,add(center,add(scale(right,cosf(start)*radius),vec(0,sinf(start)*radius,0))));
                SDL_RenderDrawLine(v->renderer,a.x,a.y,lamp.x,lamp.y);
            }
        }
    }
}

static void draw_lane_lines(const View *v,const Game *g,Camera camera) {
    unsigned gate=g->gate_transit.entrance;
    unsigned departure=gate & ~1u;
    Vec start=cruise_gate_position(departure),axis=cruise_gate_direction(departure);
    Vec right=vec(axis.z,0,-axis.x);
    float run=length(sub(cruise_gate_position(departure^1u),start));
    float position=dot(sub(g->position,start),axis);
    int direction=gate==departure ? 1 : -1;
    int first=direction>0 ? (int)floorf(position/lane_marker_spacing)+1 :
                            (int)ceilf(position/lane_marker_spacing)-1;
    for (int i=first;i>0 && i*lane_marker_spacing<run;i+=direction) {
        Vec marker=lane_marker(departure,i);
        if (length(sub(marker,g->position))>32000) break;
        if (i%LANE_GATE_INTERVAL!=0) lane_ring(v,camera,marker,right,710,ice);
    }
}

static void show_courier_jump(const View *v,const Game *g,Camera camera) {
    Point gate=project(camera,jump_gate_position);
    bool lesson=(mission_objects(g)&MISSION_JUMP_COURIER)!=0;
    Vec offset=sub(jump_gate_position,g->position);
    if (lesson || (marker_on_screen(gate) && length(offset)<18000))
        indicate(v,camera,g->position,jump_gate_position,gate,MARK_JUMP,
                 lesson || dot(aim_direction(g),unit(offset))>.99f ? "JUMP GATE" : NULL,23,false);
    if (!lesson) return;
    Vec courier;
    if (gate_courier_visible(g,&courier)) {
        Point ship=project(camera,courier);
        if (ship.depth>0 && ship.x>80 && ship.x<850 && ship.y>120 && ship.y<360) {
            blit(v,"flash",ship.x-4,ship.y-4,8,8);
            text_at(v,ship.x+15,ship.y+19,"COURIER",9,ice);
        }
    }
    float flash=1-fabsf(g->courier_time-10)/.52f;
    if (flash>0 && gate.depth>0) {
        int size=(int)(33+32*(1-flash));
        SDL_Texture *texture=asset(v,"flash");
        SDL_SetTextureAlphaMod(texture,(Uint8)(255*flash));
        blit(v,"flash",gate.x-size/2,gate.y-size/2,size,size);
        SDL_SetTextureAlphaMod(texture,255);
    }
}

static void draw_flight_objective(const View *v,const char *sector,const char *status,const char *route) {
    enum { WIDTH=286, LINE=26 };
    size_t count=strlen(status);
    int height=count<=LINE ? 53 : 73;
    blit(v,"mission",18,16,WIDTH,height+(route ? 20 : 0));
    text_field(v,30,22,WIDTH-24,sector,8,amber);
    if (route) text_field(v,30,height+8,WIDTH-24,route,8,route_highlight);
    if (count<=LINE) {
        text_field(v,30,41,WIDTH-24,status,10,paper);
        return;
    }
    size_t split=LINE;
    while (split>0 && status[split]!=' ') split--;
    if (split==0) split=LINE;
    const char *rest=status+split;
    while (*rest==' ') rest++;
    text_run(v,30,40,status,split,10,paper);
    text_field(v,30,60,WIDTH-24,rest,10,paper);
}

static void flight_location(const Game *g,char *label,size_t size) {
    if (g->gate_transit.active) {
        snprintf(label,size,"In transit to %s",cruise_gate_destination(g->gate_transit.entrance));
        return;
    }
    MapSite area=sector_local_area(g->position);
    const char *name=area==MAP_SITE_COUNT ? "Open space" : system_sites[area].name;
    snprintf(label,size,"%s / Breakwater Sector",name);
}

typedef struct {
    const char *name,*kind;
    Vec position;
    int enemy;
    const char *via;
    Marker marker;
} FlightHudTarget;

static const char *flight_enemy_name(const Game *g,int id) {
    if (g->stage==FREE_FLIGHT) {
        static const char *const ruffians[]={"Ruffian 1","Ruffian 2","Ruffian 3","Ruffian 4","Ruffian 5"};
        if (id==BOUNTY_TARGET) return contract_offer(g->contract_id).target;
        if (id>BOUNTY_TARGET) return ruffians[id-BOUNTY_TARGET-1];
    }
    if (id==0) return "Drone";
    return g->stage==DEFEND && id==1 ? "Plover attacker" : "Raider";
}

static const char *dock_target_status(const Game *g,const VectorContact *contact) {
    if (waypoint_action_ready(g)) return "Docking available";
    if (g->stage==FREE_FLIGHT && flight_threats_remain(g)) return "Hostiles nearby";
    if (!strcmp(contact->label,"DOCK APPROACH")) return "Front approach";
    Waypoint dock=dock_waypoint(g);
    if (dock.speed_limit>0 && g->speed>=dock.speed_limit && length(sub(dock.position,g->position))<dock.radius)
        return "Slow to dock";
    return "Station";
}

static FlightHudTarget flight_hud_target(const Game *g) {
    if (docking_pending(g))
        return (FlightHudTarget){.name=system_site(g,g->port_scene_site).name,
                                 .position=dock_waypoint(g).position,.enemy=-1,.marker=MARK_DOCK};
    // Auto Travel steers with synthetic vector selections, not player locks.
    if (g->gate_transit.active || g->route.active) return (FlightHudTarget){.enemy=-1};
    if (g->vector_selection==VECTOR_TRAFFIC &&
        traffic_nearby(g,g->selected_traffic,TRAFFIC_CONTACT_RANGE)) {
        unsigned id=g->selected_traffic;
        const TrafficShip *ship=&g->traffic[id];
        return (FlightHudTarget){traffic_callsign(id),traffic_role(id),ship->position,-1,
                                 system_sites[ship->destination].name,MARK_FRIENDLY};
    }
    VectorContact contact;
    if (vector_contact(g,&contact)) {
        switch (g->vector_selection) {
            case VECTOR_GATE:
                return (FlightHudTarget){contact.label,"Cruise Gate",cruise_gate_position(g->selected_gate),-1,NULL,MARK_CRUISE};
            case VECTOR_STATION:
                return (FlightHudTarget){g->stage==RETURN ? system_sites[MAP_BREAKWATER].name :
                                         system_site(g,g->dock_target).name,
                                         dock_target_status(g,&contact),
                                         contact.point,-1,NULL,MARK_DOCK};
            case VECTOR_HOSTILE:
                return (FlightHudTarget){flight_enemy_name(g,g->target),
                                         g->stage==FREE_FLIGHT && g->target==BOUNTY_TARGET ? "Bounty target" : "Hostile",
                                         g->enemies[g->target].position,
                                         g->target,NULL,MARK_HOSTILE};
            case VECTOR_FRIENDLY:
                return (FlightHudTarget){"Plover","Freighter",g->barge,-1,NULL,MARK_FRIENDLY};
            case VECTOR_WAYPOINT:
                return (FlightHudTarget){contact.label,g->stage==TUG ? "Cruise Gate" : "Waypoint",
                                         chapter_waypoint(g).position,-1,NULL,
                                         waypoint_marker(g,chapter_waypoint(g))};
            default: break;
        }
    }
    return (FlightHudTarget){.enemy=-1};
}

static bool hud_marks_target(FlightHudTarget target,Vec position) {
    return target.name && length(sub(target.position,position))<1;
}

enum { TARGET_CARD_X=322, TARGET_CARD_GLYPH_X=TARGET_CARD_X+20, TARGET_CARD_GLYPH_Y=50 };

static void draw_flight_target(const View *v,const Game *g,FlightHudTarget target) {
    if (!target.name) return;
    enum { X=TARGET_CARD_X, WIDTH=316 };
    bool hostile=target.enemy>=0;
    bool kite=hostile && g->kite_lock>0 && g->kite_lock_target==target.enemy;
    blit(v,"mission",X,16,WIDTH,kite ? 93 : hostile || target.via ? 75 : 53);
    char header[40],range_text[16];
    if (docking_pending(g))
        snprintf(header,sizeof(header),"%s",docking_waiting_for_clearance(g) ? "WAITING FOR CLEARANCE" : "DOCKING");
    else snprintf(header,sizeof(header),"TARGET%s%s",
                  target.kind ? " / " : "",target.kind ? target.kind : "");
    text_field(v,X+12,21,WIDTH-24,header,8,marker_color(target.marker));
    draw_marker(v,TARGET_CARD_GLYPH_X,TARGET_CARD_GLYPH_Y,16,target.marker,false);
    float range=length(sub(target.position,g->position));
    if (range>=1000) snprintf(range_text,sizeof(range_text),"%.1f km",range/1000);
    else snprintf(range_text,sizeof(range_text),"%d m",(int)range);
    if (hostile) {
        const Enemy *enemy=&g->enemies[target.enemy];
        float shield=enemy->behavior ? items[enemy->behavior->shield].power : 0;
        text_field(v,X+36,41,156,target.name,10,paper);
        meter(v,X+198,35,104,shield>0 ? enemy->shield/shield : 0,"ice");
        meter(v,X+198,50,104,enemy->max_hull>0 ? enemy->hull/enemy->max_hull : 0,"amber");
        text_at(v,X+(WIDTH-9*(int)strlen(range_text))/2,kite ? 81 : 61,range_text,9,paper);
        if (kite) {
            bool locked=g->kite_lock>=1;
            text_at(v,X+12,62,locked ? "KITE LOCKED  [R]+[SQUARE]" : "KITE LOCKING",7,locked ? ice : amber);
            if (!locked) meter(v,X+118,67,85,g->kite_lock,"amber");
        }
        return;
    }
    int range_x=X+WIDTH-12-9*(int)strlen(range_text);
    text_field(v,X+36,41,target.via ? WIDTH-48 : range_x-X-44,target.name,11,paper);
    if (target.via) {
        char via[48];
        snprintf(via,sizeof(via),"To %s",target.via);
        text_field(v,X+36,63,range_x-X-44,via,8,route_highlight);
    }
    text_at(v,range_x,target.via ? 63 : 43,range_text,9,paper);
}

static void flight_progress_ring(const View *v,SDL_Point center,int radius,float progress,SDL_Color fill);

static void tug_flight(const View *v,const Game *g,Camera camera,Waypoint tow) {
    float distance=length(sub(tow.position,g->position));
    float relative=tug_relative_speed(g);
    bool gate_selected=g->tug_lesson==TUG_GATE_ENTRY && g->vector_selection==VECTOR_WAYPOINT;
    if (g->gate_transit.active) draw_lane_lines(v,g,camera);
    FlightHudTarget target=flight_hud_target(g);
    Marker marker=waypoint_marker(g,tow);
    if (tow.label)
        indicate(v,camera,g->position,tow.position,project(camera,tow.position),marker,
                 hud_marks_target(target,tow.position) ? NULL : tow.label,marker==MARK_CRUISE ? 25 : 29,gate_selected);
    if (g->tug_lesson==TUG_GATE_ENTRY) draw_target_trails(v,g,camera,NULL);
    draw_local_map(v,g,tow);
    static const char *objectives[TUG_LESSON_COUNT]={
        [TUG_STEER]="Line up with the amber tow point", [TUG_THROTTLE]="Ease the tug forward",
        [TUG_BRAKE]="Brake alongside the barge", [TUG_LATCH]="Latch onto the barge",
        [TUG_SECURED]="Tow secure", [TUG_DEPART]="Get the tow moving",
        [TUG_SERVICE_LANE]="Take the service lane", [TUG_GATE_ENTRY]="Line up for the Cruise Gate",
        [TUG_IN_LANE]="Ride the Cruise Gate lane",
        [TUG_DOCK_APPROACH]="Deliver the barge",
        [TUG_DOCK_CLEAR]="Take the tug clear of the dock", [TUG_HANDOFF]="Shift complete",
    };
    char location[64];
    flight_location(g,location,sizeof(location));
    const char *objective=objectives[g->tug_lesson];
    if (g->tow_contract) {
        switch (g->tug_lesson) {
            case TUG_BRAKE: objective="Match the trailer"; break;
            case TUG_LATCH: objective="Latch onto the trailer"; break;
            case TUG_DOCK_APPROACH: objective=chapter_freight_tow(g) ? "Deliver the Breakwater freight" : "Deliver the trailer"; break;
            case TUG_DOCK_CLEAR: objective="Clear the transfer zone"; break;
            case TUG_HANDOFF: objective="Tow complete"; break;
            default: break;
        }
    }
    draw_flight_objective(v,location,objective,NULL);
    draw_flight_target(v,g,target);
    if (g->tug_lesson==TUG_SECURED) return;
    blit(v,"status",651,421,288,84);
    char speed[40];
    snprintf(speed,sizeof(speed),g->tug_lesson<=TUG_LATCH ? "RELATIVE SPEED  %.0f m/s" : "SPEED  %.0f m/s",relative);
    text_at(v,666,430,speed,10,relative<tow.speed_limit ? ice : paper);
    if (g->tug_lesson==TUG_IN_LANE) snprintf(speed,sizeof(speed),"TO EXIT  %.1f km",distance/1000);
    else snprintf(speed,sizeof(speed),"THROTTLE  %.0f%%",g->throttle*100);
    text_at(v,666,458,speed,10,paper);
    if (g->notice_time>0 && g->notice)
        dialogue_panel(v,"radio",(SDL_Rect){18,412,595,71},g->notice_speaker,g->notice,52,9);
    const RadioCue *cue=radio_cue(&g->radio);
    if (cue) dialogue_panel(v,"radio",(SDL_Rect){18,412,595,71},cue->speaker,cue->line,52,9);
    flight_info(v,g);
    const char *hint="[LS]  steer toward the amber marker";
    if (g->tug_lesson==TUG_THROTTLE) hint="[UP]  raise throttle one step";
    if (g->tug_lesson==TUG_BRAKE)
        hint=distance>=tow.radius ? "Follow the marker to the tow point, then brake" :
             "[TRIANGLE]  hold to brake below 16 m/s";
    if (g->tug_lesson==TUG_LATCH) hint=g->tow_contract ? "[CROSS]  latch onto trailer" : "[CROSS]  latch onto barge";
    if (g->tug_lesson>=TUG_THROTTLE && g->tug_lesson<=TUG_LATCH &&
        (g->tug_lesson!=TUG_BRAKE || distance<tow.radius))
        text_at(v,670,478,"WAITING FOR INPUT",9,amber);
    if (g->tug_lesson==TUG_DEPART) hint="[UP]  ease the tow forward, then follow the marker";
    if (g->tug_lesson==TUG_SERVICE_LANE) hint="Steer through the service marker";
    if (g->tug_lesson==TUG_GATE_ENTRY)
        hint=g->vector_assist ? "AUTO APPROACH   [LS] or [TRIANGLE]  take over" :
            gate_selected && chapter_freight_tow(g) ? "Hold [SELECT]  approach with cruise" :
            gate_selected ? "Tap [SELECT]  Auto Approach and activate gate" :
            "Fly through the cyan ring, or press [CROSS] to select the gate";
    if (g->tug_lesson==TUG_IN_LANE) hint=g->gate_transit.braking ? "The gate is easing the tow out of the lane" :
        g->gate_transit.elapsed<CRUISE_GATE_ACCEL_SECONDS ?
        "The gate is bringing the tow up to speed" : "The gate lane is carrying the tow";
    if (g->tug_lesson==TUG_DOCK_APPROACH)
        hint=distance>=tow.radius ? "Follow the handoff marker, then brake" : relative>tow.speed_limit ?
            "[TRIANGLE]  brake below 12 m/s" : g->tow_contract ? "[CROSS]  release trailer" : "[CROSS]  hand the barge over";
    if (g->tug_lesson==TUG_DOCK_CLEAR) hint="[UP]  move off toward the clear marker";
    if (g->tug_lesson==TUG_HANDOFF) hint="";
    if (g->cruise_charge>0)
        flight_progress_ring(v,(SDL_Point){WIDTH/2,HEIGHT/2},48,1-g->cruise_charge/CRUISE_SPOOL_SECONDS,ice);
    text_at(v,35,498,hint,9,ice);
}

static void flight_progress_ring(const View *v,SDL_Point center,int radius,float progress,SDL_Color fill) {
    enum { SEGMENTS=96 };
    int filled=(int)(progress*SEGMENTS);
    SDL_FPoint unit_circle[SEGMENTS+1];
    for (int i=0;i<SEGMENTS;i++) {
        float angle=6.2831853f*i/SEGMENTS;
        unit_circle[i]=(SDL_FPoint){sinf(angle),-cosf(angle)};
    }
    unit_circle[SEGMENTS]=unit_circle[0];
    for (int offset=-2;offset<=2;offset++) {
        SDL_FPoint ring[SEGMENTS+1];
        for (int i=0;i<=SEGMENTS;i++)
            ring[i]=(SDL_FPoint){center.x+(radius+offset)*unit_circle[i].x,
                                 center.y+(radius+offset)*unit_circle[i].y};
        bool edge=offset==-2 || offset==2;
        SDL_Color track=edge ? (SDL_Color){13,27,40,255} : (SDL_Color){69,94,111,255};
        SDL_SetRenderDrawColor(v->renderer,track.r,track.g,track.b,track.a);
        SDL_RenderDrawLinesF(v->renderer,ring,SEGMENTS+1);
        if (!edge && filled>0) {
            SDL_SetRenderDrawColor(v->renderer,fill.r,fill.g,fill.b,fill.a);
            SDL_RenderDrawLinesF(v->renderer,ring,filled+1);
        }
    }
}

static void flight(const View *v, const Game *g) {
    Camera c=flight_camera(g);
    WeaponAim aim=weapon_aim(g);
    bool quarry=mining_field(g);
    bool mining_sight=mining_laser_ready(g);
    MiningAim mining_target=mining_sight ? mining_aim(g) :
        mining_ray(g,g->position,aim_direction(g),quarry ? mining_tools[BEAM_LASER].range : 0);
    bool mining_done=g->mining.status==CONTRACT_REPORT;
    if (quarry && !mining_done && mining_target.rock==MINING_ROCKS)
        for (unsigned rock=0;rock<MINING_ROCKS;rock++)
            if (g->mining.quarry[rock].veins==MINING_ALL_VEINS &&
                length(sub(mining_center(rock),g->position))<2750) mining_done=true;
    bool mining_hint=quarry && g->mining.laser!=NO_MINING_LASER && !mining_done;
    bool mining_job=quarry && g->mining.status==CONTRACT_ACTIVE;
    Waypoint nav=chapter_waypoint(g);
    int next_gate=travel_next_gate(g);
    MissionEntry tracked;
    bool tracking=g->stage==FREE_FLIGHT && mission_entry(g,g->tracked,&tracked);
    if (tracking && !g->route.plotted && !(mining_job && tracked.site==MAP_QUARRY)) {
        SystemSite site=system_site(g,tracked.site);
        nav=(Waypoint){site.position,site.name,0,0};
    }
    if (g->stage==RANGE_PASSED && !g->plover_scene_seen) nav.position=g->barge;
    FlightHudTarget hud_target=flight_hud_target(g);
    bool docking=docking_pending(g);
    bool dock_navigation=nav.label && (!strncmp(nav.label,"DOCK",4) || waypoint_marker(g,nav)==MARK_DOCK ||
        (tracking && !g->route.plotted && system_site(g,tracked.site).kind==SITE_DOCK));
    Point dock_marker={0};
    const char *dock_label=NULL;
    float dock_range=0;
    if (dock_navigation) {
        dock_marker=project(c,nav.position);
        dock_label=hud_marks_target(hud_target,nav.position) ? NULL : nav.label;
        dock_range=length(sub(nav.position,g->position));
    }
    world(v,g,c,aim.point);
    if (g->stage==TUG) { tug_flight(v,g,c,nav); return; }
    if (g->gate_transit.active) {
        draw_lane_lines(v,g,c);
        unsigned gate=g->gate_transit.entrance;
        Vec exit=cruise_gate_exit_position(gate);
        indicate(v,c,g->position,exit,project(c,exit),MARK_ROUTE,"EXIT",ROUTE_GLYPH_SIZE,false);
    } else {
        show_courier_jump(v,g,c);
        if (g->stage!=TRACK && g->stage!=DEFEND)
            for (unsigned gate=0;gate<2*CRUISE_LANE_COUNT;gate++) {
                if ((int)gate==next_gate) continue;
                bool selected=g->vector_selection==VECTOR_GATE && g->selected_gate==gate;
                Vec position=cruise_gate_position(gate);
                if (selected || cruise_gate_contact_visible(g,gate)) {
                    char destination[48];
                    snprintf(destination,sizeof(destination),"To %s",cruise_gate_destination(gate));
                    bool aimed=dot(aim_direction(g),unit(sub(position,g->position)))>.997f;
                    indicate_gate(v,c,g->position,position,
                                  (selected || aimed) && !hud_marks_target(hud_target,position) ? destination : NULL,
                                  dock_marker,dock_label,dock_range,selected);
                }
            }
    }
    Vec sight=aim.point;
    if (!g->aim_only) {
        if (g->mining.beam) sight=g->mining.beam_tip;
        else if (mining_sight) sight=mining_target.point;
    }
    Point cursor=project(c,sight);
    blit(v,"aim",cursor.x-22,cursor.y-22,45,45);
    Point pip=aim.has_lead ? project(c,aim.lead) : (Point){0};
    bool lead_visible=!g->weapon_panel && !mining_sight &&
                      pip.depth>0 && pip.x>50 && pip.x<910 && pip.y>105 && pip.y<409;
    if (lead_visible) blit(v,"lead",pip.x-11,pip.y-11,22,22);
    bool fire_at_lead=lead_visible && flight_target_visible(g,aim.lead) &&
                     !g->cruising && g->cruise_charge<=0 && !g->weapon_release_pending;
    if (mining_job && !g->route.active) {
        Vec rock=mining_center(g->mining.rock);
        indicate(v,c,g->position,rock,project(c,rock),MARK_OBJECTIVE,quarry_rocks[g->mining.rock].name,24,false);
    }
    bool free_mining=quarry && !tracking && !g->route.plotted && g->vector_selection==VECTOR_NONE &&
                     g->mining.status!=CONTRACT_ACTIVE && g->mining.status!=CONTRACT_REPORT &&
                     g->contract_status!=CONTRACT_ACTIVE;
    const Vec *route_marker=NULL;
    bool bay_on_screen=false;
    if (docking) {
        Vec bay=dock_waypoint(g).position;
        Point marker=project(c,bay);
        indicate(v,c,g->position,bay,marker,MARK_DOCK,NULL,29,true);
        bay_on_screen=marker_on_screen(marker);
        if (bay_on_screen && !docking_waiting_for_clearance(g))
            flight_progress_ring(v,(SDL_Point){marker.x,marker.y},25,docking_progress(g),marker_color(MARK_DOCK));
    } else if (nav.label && !g->gate_transit.active && !free_mining &&
        (g->handoff==SCENE_NONE || g->handoff==SCENE_AMBUSH) && g->stage!=TRACK &&
        !(g->stage==FREE_FLIGHT && g->bounty_started && g->contract_status==CONTRACT_ACTIVE) &&
        ((g->stage!=DEFEND && g->stage!=RANGE_PASSED) || g->target<0)) {
        if (g->stage==FREE_FLIGHT && g->route.plotted) {
            char label[48];
            const char *next=next_gate>=0 ? cruise_gate_destination((unsigned)next_gate) :
                             !strcmp(nav.label,"DOCK") ? system_site(g,g->route.destination).name : nav.label;
            snprintf(label,sizeof(label),"NEXT: %s",next);
            indicate(v,c,g->position,nav.position,project(c,nav.position),MARK_ROUTE,
                     hud_marks_target(hud_target,nav.position) ? NULL : label,ROUTE_GLYPH_SIZE,false);
            route_marker=&nav.position;
        } else indicate(v,c,g->position,nav.position,project(c,nav.position),
                 dock_navigation ? MARK_DOCK : MARK_OBJECTIVE,
                 hud_marks_target(hud_target,nav.position) ? NULL : nav.label,29,
                 g->vector_selection==(dock_navigation ? VECTOR_STATION : VECTOR_WAYPOINT));
    }
    if (!docking && hud_target.marker==MARK_DOCK && (!nav.label || length(sub(hud_target.position,nav.position))>=1))
        indicate(v,c,g->position,hud_target.position,project(c,hud_target.position),MARK_DOCK,NULL,29,true);
    if (g->vector_selection==VECTOR_FRIENDLY && (g->stage!=DEFEND || g->target>=0))
        indicate(v,c,g->position,g->barge,project(c,g->barge),MARK_FRIENDLY,
                 hud_marks_target(hud_target,g->barge) ? NULL : "Plover",48,true);
    for (int i=0;i<ENEMY_COUNT;i++) if (g->enemies[i].alive) {
        Vec position=g->enemies[i].position;
        float range=length(sub(g->position,position));
        bool selected=i==g->target;
        if (range>HOSTILE_CONTACT_RANGE && !selected) continue;
        Point p=project(c,position);
        int size=hostile_marker_size(v,i,p.depth,selected);
        if (selected && !flight_target_visible(g,position)) p.depth=0;
        bool show_label=selected || (range<=6500 && (g->stage==FREE_FLIGHT ? i==BOUNTY_TARGET :
            (g->stage==RANGE_PASSED || (g->target<0 && (i==0 || i==1 || !g->enemies[1].alive)))));
        if (show_label)
            indicate(v,c,g->position,position,p,MARK_HOSTILE,
                     hud_target.enemy==i ? NULL : flight_enemy_name(g,i),size,selected);
        else if (marker_on_screen(p))
            draw_marker(v,p.x,p.y,size,MARK_HOSTILE,false);
    }

    draw_target_trails(v,g,c,route_marker);

    char info[96];
    const char *status=docking ? (g->stage==RETURN ? "File the recorder report" : NULL) : handoff_status(g);
    if (docking && g->stage==FREE_FLIGHT) {
        if (g->port_scene_site==MAP_MINING_STATION) {
            if (g->mining.status==CONTRACT_REPORT) status="Report the mining job";
            else if (g->chapter_jobs==CHAPTER_MINING && g->mining.status==CONTRACT_NONE)
                status="Accept a mining contract";
        } else if (g->port_scene_site==MAP_BREAKWATER && g->contract_status==CONTRACT_REPORT)
            status="Report the bounty";
    }
    if (!status && g->stage==RANGE_PASSED && g->plover_scene_seen)
        status="Close in and protect the Plover";
    char objective_line[96];
    if (g->stage==FREE_FLIGHT) {
        MapSite chapter_destination;
        if (!status && chapter_jobs_active(g)) status=chapter_job_hint(g,&chapter_destination);
        if (!status && g->contract_status==CONTRACT_REPORT && flight_threats_remain(g))
            status="Clear remaining ruffians";
        else if (!status && tracking) status=tracked.next;
        else if (!status && g->mining.status==CONTRACT_REPORT) status="Report mining job at Cinder Works";
        else if (!status && g->mining.status==CONTRACT_ACTIVE &&
                 (quarry || g->contract_status!=CONTRACT_ACTIVE)) {
            snprintf(objective_line,sizeof(objective_line),"Extract veins from %s",quarry_rocks[g->mining.rock].name);
            status=objective_line;
        }
        else if (!status && quarry && g->mining.laser!=NO_MINING_LASER) status="Free mining";
        else if (!status && g->contract_status==CONTRACT_REPORT) status="Report bounty at Breakwater";
        else if (!status && g->contract_status==CONTRACT_ACTIVE) {
            snprintf(objective_line,sizeof(objective_line),"%s %s",
                     g->bounty_started ? "Defeat" : "Find",contract_offer(g->contract_id).target);
            status=objective_line;
        } else if (!status) status="Free flight";
    }
    char location[64];
    flight_location(g,location,sizeof(location));
    if (docking && sector_local_area(g->position)==g->port_scene_site)
        snprintf(location,sizeof(location),"Breakwater Sector");
    char route_line[64];
    const char *route=NULL;
    if (g->route.plotted && !docking && (nav.label || g->gate_transit.active)) {
        const char *destination=system_site(g,g->route.destination).name;
        int gate=g->gate_transit.active ? (int)g->gate_transit.entrance : next_gate;
        const char *via=gate>=0 ? cruise_gate_destination((unsigned)gate) : NULL;
        if (via && strcmp(destination,via)) {
            snprintf(route_line,sizeof(route_line),"%s via %s",destination,via);
            route=route_line;
        } else if (!via && (!route_marker || (strcmp(nav.label,"DOCK") && strcmp(nav.label,destination)))) {
            snprintf(route_line,sizeof(route_line),"Route to %s",destination);
            route=route_line;
        }
    }
    draw_flight_objective(v,location,
                          status ? status : g->stage==BEACON && g->route_leg==0 ?
                          "Clear the pier buoy" : objective(g->stage),route);
    draw_flight_target(v,g,hud_target);
    if (docking && !bay_on_screen && !docking_waiting_for_clearance(g))
        flight_progress_ring(v,(SDL_Point){TARGET_CARD_GLYPH_X,TARGET_CARD_GLYPH_Y},12,
                             docking_progress(g),marker_color(MARK_DOCK));
    if (g->gate_transit.active) {
        text_at(v,686,21,g->gate_transit.braking ? "CRUISE GATE / SLOWING" :
                g->gate_transit.elapsed<CRUISE_GATE_ACCEL_SECONDS ? "CRUISE GATE / ACCELERATING" :
                "CRUISE GATE TRANSIT",9,ice);
    } else if (g->route.active) {
        if (next_gate>=0) {
            snprintf(info,sizeof(info),"AUTO TRAVEL / GATE %u OF %u",g->route.leg+1,g->route.count);
            text_at(v,686,21,info,9,ice);
        } else text_at(v,686,21,"AUTO TRAVEL",9,ice);
    } else if (g->route.interrupted && g->route.plotted) {
        text_at(v,686,21,"AUTO TRAVEL DISENGAGED",9,amber);
    } else if (g->vector_assist) {
        text_at(v,686,21,"AUTO APPROACH",9,ice);
    } else {
        text_at(v,743,21,g->aim_only ? "AIM ONLY" : "SIGHT STEERING",10,ice);
    }
    if (g->cruise_charge>0) {
        if (g->screen==FLIGHT && !docking)
            flight_progress_ring(v,(SDL_Point){WIDTH/2,HEIGHT/2},48,
                                 clamp(1-g->cruise_charge/CRUISE_SPOOL_SECONDS,0,1),amber);
        snprintf(info,sizeof(info),"CRUISE CHARGING %.1fs",g->cruise_charge);
        text_at(v,743,46,info,10,amber);
    } else if (g->cruising) {
        text_at(v,743,46,"CRUISE  /  GUNS SAFE",9,amber);
    }
    weapon_readout(v,g);
    if (mining_hint || mining_target.vein>=0) {
        blit(v,"row",76,191,278,62);
        if (mining_target.vein>=0) {
            float health=1-g->mining.quarry[mining_target.rock].progress[mining_target.vein];
            snprintf(info,sizeof(info),"%s vein   %u%%",quarry_rocks[mining_vein_ore(g,mining_target.rock,(unsigned)mining_target.vein)].material,
                     (unsigned)ceilf(100*clamp(health,0,1)));
            text_at(v,88,196,info,9,paper);
            meter(v,88,224,246,health,"amber");
        } else {
            text_at(v,88,196,"Aim a mining laser at a vein",8,ice);
            snprintf(info,sizeof(info),"Mining range %.2f km",mining_tools[g->mining.laser].range/1000);
            text_at(v,88,222,info,8,muted);
        }
        if (g->mining.hold_full) text_at(v,88,236,"Hold full",8,amber);
    }
    blit(v,"status",651,421,288,108);
    snprintf(info,sizeof(info),"%3.0f m/s    THR %3.0f%%",g->speed,g->throttle*100);
    text_at(v,666,429,info,10,paper);
    text_at(v,666,451,"HULL",8,muted);
    text_at(v,666,467,g->shield_offline>0 ? "OFFLINE" : "SHIELD",8,g->shield_offline>0 ? red : muted);
    text_at(v,666,483,"BOOST",8,muted);
    text_at(v,666,499,"GUN PWR",8,muted);
    meter(v,751,459,132,g->hull/100,"amber");
    meter(v,751,475,132,g->shield/items[g->loadout[SHIELD]].power,"ice");
    meter(v,751,491,132,g->energy/100,"ice");
    meter(v,751,507,132,g->weapon_charge/100,"amber");

    draw_local_map(v,g,nav);
    if (g->stage==DEFEND) {
        float hull_percent=plover_hull_percent(g);
        snprintf(info,sizeof(info),"PLOVER HULL  %.0f%%",hull_percent);
        text_at(v,37,106,info,10,hull_percent>35 ? ice : red);
    }
    const RadioCue *cue=radio_cue(&g->radio);
    if (g->notice_time>0 && !radio_has_priority(&g->radio)) {
        dialogue_panel(v,"radio",(SDL_Rect){18,412,595,71},g->notice_speaker,g->notice,52,9);
    } else if (cue) dialogue_panel(v,"radio",(SDL_Rect){18,412,595,71},cue->speaker,cue->line,52,9);
    flight_info(v,g);
    if (g->weapon_panel && !docking) {
        text_at(v,35,498,GUN_COUNT>WEAPON_MOUNTS_PER_PAGE ?
                "[UP/DOWN]  Mount    [LEFT/RIGHT]  Page    [CROSS]  Arm/safe    [CIRCLE]  Close" :
                "[UP/DOWN]  Mount    [CROSS]  Arm/safe    [CIRCLE]  Close",9,ice);
        text_at(v,35,523,"[SQUARE]  Repair    [L]+[SQUARE]  Shield battery",7,muted);
        return;
    }
    text_at(v,35,498,!docking && mining_hint && !g->route.active && !fire_at_lead && !auto_travel_resume_available(g) ?
            "[R]  mine vein    [LS]  move around the asteroid" :
            flight_hints(v,g,nav,fire_at_lead,aim.has_lead),9,ice);
    const char *utility="[LEFT] Local Map";
    if (!g->gate_transit.active && !pier_cruise_lesson(g)) {
        if (g->weapon_release_pending) utility="[LEFT] Local Map    Release [R] to fire";
        else if (!docking && !g->route.active && g->vector_selection!=VECTOR_NONE)
            utility="[LEFT] Local Map    [CIRCLE] Clear target    [L]+[CIRCLE] Weapons";
        else utility="[LEFT] Local Map    [L]+[CIRCLE] Weapons";
    }
    text_at(v,35,523,utility,7,muted);
}

static const char *gun_short(ItemId id) {
    switch (id) {
        case PULSE: return "PULSE";
        case NEEDLE: return "NEEDLE";
        case KITE: return "KITE";
        case SURVEY_WEAPON: return "SURVEY";
        case DEEP_CUT_WEAPON: return "DEEP-CUT";
        default: return "EMPTY";
    }
}

static bool dock_mode(const View *v) {
    return v->dock && v->dock->collecting;
}

static void dock_target(const View *v,int x,int y,int w,int h,DockAction action,int id) {
    if (!dock_mode(v) || v->dock->count>=DOCK_TARGET_LIMIT) return;
    v->dock->targets[v->dock->count++]=(DockTarget){action,id,x,y+v->station_offset,w,h};
}

static void dock_button(const View *v,int x,int y,int w,int h,const char *label,DockAction action,int id) {
    blit(v,"focus",x,y,w,h);
    text_field(v,x+9,y+(h-18)/2,w-18,label,8,ice);
    dock_target(v,x,y,w,h,action,id);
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
        dock_target(v,29,y,264,24,DOCK_HOLD,row);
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
        dock_target(v,666,y,264,35,DOCK_STOCK,row);
        text_at(v,677,y+7,dealer_label(row),9,active ? ice : paper);
        char right[24];
        int price=dealer_price(row);
        const ItemId stock[]={NEEDLE,KITE,FIELD_SHIELD,COURIER_DRIVE};
        if (row<SALE_CELL && (g->owned&(1u<<stock[row]))) {
            ItemId id=stock[row];
            const char *state=row<=SALE_KITE ? (spare_guns(g,id)>0 ? "IN HOLD" : "MOUNTED") :
                g->loadout[items[id].slot]==id ? "FITTED" : "OWNED";
            snprintf(right,sizeof(right),"%s",state);
        } else if (row==SALE_CELL && g->stage==COLLECT) snprintf(right,sizeof(right),"ISSUED");
        else snprintf(right,sizeof(right),"%d cr",price);
        text_at(v,919-(int)strlen(right)*8,y+8,right,8,amber);
    }
}

static const char *transaction_label(ShopAction action) {
    const char *labels[]={"Inspect","Launch","File report","Buy","Fit to hardpoint",
        "Stow weapon","Sell spare","Sell cargo seal","Fit upgrade","Restore stock",
        "Buy repair cell","Buy shield battery","Buy Kite round","Arm weapon","Collect repair cell","Fit cell and start Cutter"};
    return labels[action];
}

static void shop_feedback(const View *v,const char *message,int y,SDL_Color color) {
    if (!message) return;
    size_t first=wrapped_length(message,39);
    if (!message[first]) text_field(v,343,y,276,message,9,color);
    else {
        text_run(v,343,y,message,first,7,color);
        text_field(v,343,y+17,276,message+first+(message[first]==' '),8,color);
    }
}

static void station_header(const View *v,const Game *g,const char *title) {
    char balance[32];
    text_field(v,26,17,710,title,13,paper);
    snprintf(balance,sizeof(balance),"CREDITS  %d cr",g->credits);
    text_field(v,759,22,183,balance,10,amber);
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
    static const char *names[]={"Outfitter","Cargo & Supplies","Launch Pad","Contracts","Sector View","Shipyard","Fleet"};
    static const char *descriptions[]={"Weapons, hardpoints, shields and drives",
        "Sell salvage and restock supplies","Mission briefing, launch and report",
        "Accept and report local jobs","Plot routes through the Cruise Gates","Browse ships for sale",
        "Switch ships"};
    station_header(v,g,"BREAKWATER  /  STATION SERVICES");
    blit(v,"tray",18,64,440,421);
    blit(v,"details",474,64,468,421);
    text_at(v,39,78,dock_mode(v) ? "LAUNCH PAD" : "SERVICE DIRECTORY",10,amber);
    int rows=g->stage==FREE_FLIGHT ? STATION_PAGES-1 : STATION_OPS;
    if (dock_mode(v)) {
        text_at(v,39,122,mining_hulls[g->mining.ship].name,14,ice);
        text_at(v,39,156,"Docked at Breakwater",10,paper);
        if (g->stage==FREE_FLIGHT)
            dock_button(v,38,227,233,38,"Open Launch Pad",DOCK_SERVICE,STATION_VISIT_LAUNCH);
    }
    for (int i=0;!dock_mode(v) && i<rows;i++) {
        bool selected=i+STATION_OUTFITTER==(int)g->station_service;
        int y=111+i*(g->stage==FREE_FLIGHT ? 51 : 82);
        blit(v,selected ? "focus" : "row",34,y,408,g->stage==FREE_FLIGHT ? 47 : 68);
        dock_target(v,34,y,408,g->stage==FREE_FLIGHT ? 47 : 68,DOCK_STATION,i+STATION_OUTFITTER);
        text_at(v,47,y+7,names[i],11,selected ? ice : paper);
        text_at(v,47,y+(g->stage==FREE_FLIGHT ? 26 : 31),descriptions[i],8,muted);
    }
    station_overview(v,g);
    text_at(v,496,396,g->stage==FREE_FLIGHT ? "COURIER CERTIFIED" :
            g->stage==OUTFIT ? "RECORDER RECOVERED" : "FIRST LIGHT AT BREAKWATER",11,paper);
    text_at(v,496,430,g->stage==FREE_FLIGHT ? "Local bounties are available at Contracts." :
            g->stage==COLLECT ? "Collect your repair cell at Cargo & Supplies." :
            g->stage==POWERUP ? "Power up the Cutter at Launch Pad." :
            g->stage==LAUNCH ? "Launch Pad has your briefing." :
            !g->sold ? "Take the seal to Cargo & Supplies." :
            !g->equipped ? "Refit while Tamsin checks the recorder." :
            "Tamsin is ready in Launch Pad.",8,muted);
    if (!dock_mode(v)) text_at(v,27,503,"[UP/DOWN]  service    [CROSS]  open    [START]  ship menu",9,ice);
}

static void flight_operations(const View *v,const Game *g) {
    char heading[64];
    snprintf(heading,sizeof(heading),"%s  /  LAUNCH PAD",system_site(g,g->docked_at).name);
    station_header(v,g,heading);
    blit(v,"details",18,64,526,421);
    blit(v,"tray",560,64,382,421);
    text_at(v,40,86,g->stage==FREE_FLIGHT && !chapter_jobs_active(g) ? "LOCAL DEPARTURE" :
            "CHAPTER 1  /  FIRST LIGHT AT BREAKWATER",10,amber);
    ShopQuote quote=shop_quote(g);
    char departure[48];
    snprintf(departure,sizeof(departure),"Launch %s",mining_hulls[g->mining.ship].name);
    text_at(v,40,130,g->chapter_jobs==CHAPTER_TOWING && g->docked_at==MAP_MINING_STATION ? "Breakwater freight" :
            g->stage==FREE_FLIGHT ? departure : g->stage==POWERUP ? "Cutter startup" :
            g->stage==LAUNCH ? "Departure briefing" : g->stage==COLLECT ? "Collect the repair cell" : "Recorder report",14,paper);
    if (g->stage==FREE_FLIGHT) {
        MissionEntry mission;
        if ((chapter_jobs_active(g) && mission_entry(g,TRACK_CHAPTER,&mission)) ||
            mission_entry(g,g->tracked,&mission) || mission_entry(g,TRACK_BOUNTY,&mission) ||
            mission_entry(g,TRACK_MINING,&mission))
            text_field(v,40,181,483,mission.next,10,paper);
        if (g->route.plotted) text_field(v,40,214,483,system_site(g,g->route.destination).name,9,amber);
    } else if (g->stage==COLLECT) {
        text_at(v,40,180,"Pick up the cell in Cargo & Supplies.",10,paper);
    } else if (g->stage==POWERUP) {
        text_at(v,40,180,"Startup uses one repair cell.",10,paper);
        text_at(v,40,212,"The cell powers the starter until the drive catches.",9,paper);
    } else if (g->stage==LAUNCH) {
        text_at(v,40,173,"Dock reservation ends at shift change.",10,paper);
        text_at(v,40,204,"Log the relays and hit the training drone.",9,paper);
        text_at(v,40,234,"Check ride pay: 125 cr.",9,paper);
        text_at(v,40,261,"Pass to start taking paid courier jobs.",9,paper);
    } else {
        text_at(v,40,180,g->sold ? "Cargo seal sold" : "Sell the seal in Cargo & Supplies",10,g->sold ? ice : paper);
        text_at(v,40,210,g->equipped ? "Upgrade fitted" : "Fit an upgraded weapon, shield, or drive",10,g->equipped ? ice : paper);
        if (g->stage==OUTFIT && (!g->sold || !g->equipped))
            text_at(v,40,245,"Tamsin is checking Orel's recorder.",9,muted);
    }
    const RadioCue *cue=chapter_jobs_active(g) ? radio_cue(&g->radio) : NULL;
    if (cue) dialogue_panel(v,"radio",(SDL_Rect){39,239,445,97},cue->speaker,cue->line,50,8);
    StationVisit chapter_service=STATION_VISIT_LAUNCH;
    if (g->chapter_jobs==CHAPTER_BOUNTY && g->docked_at==MAP_BREAKWATER && g->contract_status!=CONTRACT_ACTIVE)
        chapter_service=STATION_VISIT_CONTRACTS;
    else if (g->chapter_jobs==CHAPTER_MINING && g->docked_at==MAP_MINING_STATION && g->mining.status!=CONTRACT_ACTIVE)
        chapter_service=STATION_VISIT_CONTRACTS;
    else if (g->chapter_jobs==CHAPTER_REFINING && g->docked_at==MAP_MINING_STATION)
        chapter_service=STATION_VISIT_REFINERY;
    else if (g->chapter_jobs==CHAPTER_TOWING && g->docked_at==MAP_MINING_STATION)
        chapter_service=STATION_VISIT_CONTRACTS;
    const char *block=g->stage==FREE_FLIGHT ? NULL : g->stage==COLLECT ?
                      "Collect the assigned repair cell first." : shop_blocker(g,quote);
    if (g->handoff==SCENE_REPORT) {
        text_at(v,51,373,handoff_status(g),11,ice);
    } else if (g->screen==BERTH) {
        blit(v,block ? "row" : "focus",38,365,442,44);
        if (!block && g->stage!=COLLECT)
            dock_target(v,38,365,442,44,chapter_service==STATION_VISIT_LAUNCH ? DOCK_PAD_PRIMARY : DOCK_SERVICE,
                        chapter_service);
        char action[52];
        snprintf(action,sizeof(action),dock_mode(v) ? "%s" : "[CROSS]  %s",g->stage==FREE_FLIGHT ?
                 (chapter_check_ride_ready(g) ? "Board Cutter and Launch" :
                  g->chapter_jobs==CHAPTER_TOWING && chapter_service==STATION_VISIT_CONTRACTS ? "Review Breakwater Freight" :
                  chapter_service==STATION_VISIT_CONTRACTS ? "Open Contracts" :
                  chapter_service==STATION_VISIT_REFINERY ? "Open Refinery" : "Launch") : g->stage==COLLECT ? "Start Cutter" : transaction_label(quote.action));
        text_at(v,51,373,action,11,block ? muted : ice);
        if (block) text_at(v,40,431,block,8,amber);
        else if (g->info_time>0 && g->info) text_field(v,40,431,482,g->info,8,amber);
        if (!dock_mode(v)) text_at(v,27,503,"[CIRCLE]  station directory    [START]  ship menu",9,ice);
    }
    text_at(v,581,92,system_site(g,g->docked_at).name,10,ice);
    text_at(v,581,128,mining_hulls[g->mining.ship].name,10,paper);
    const Camera viewer={.origin={0,55,-98},.forward=forward(0,-.49f),
                         .right={1,0,0},.up=up_axis(0,-.49f)};
    const Lens display={375,119,124,283,77,465,161};
    Game ship=*g;
    ship.position=vec(0,0,0);
    ship.attitude=attitude_at(.62f,-.08f);
    ship.bank=0;
    mesh_scene_clear(v->scene);
    mesh_draw_player(v->scene,viewer,display,&ship,1,scale(ship.attitude.forward,420));
    present_mesh_layer(v,v->mesh_layer);
    if (dock_mode(v) && g->screen==BERTH) {
        static const char *const pages[]={"Inventory","Missions","Sector View","Options"};
        for (int i=0;i<OVERLAY_TABS;i++)
            dock_button(v,578+176*(i%2),319+47*(i/2),164,38,pages[i],DOCK_LAUNCH_PAGE,i);
    }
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
            snprintf(info,sizeof(info),"LOCK %.0f m / FLIGHT %.1f s",spec->range,KITE_FLIGHT_SECONDS);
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
        snprintf(info,sizeof(info),"REPAIR CELLS    %d",g->cells);
        text_at(v,343,190,info,9,ice);
        snprintf(info,sizeof(info),"SALVAGE SEALS   %d",g->salvage);
        text_at(v,343,277,info,9,ice);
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
            snprintf(info,sizeof(info),dock_mode(v) ? "%s" : "[CROSS]  %s",action);
            if (!transaction || !block) dock_target(v,339,361,280,34,DOCK_ACCEPT,0);
            text_at(v,350,367,info,9,block ? muted : ice);
        }
        if (transaction && shop_can_sell(g)) {
            if (dock_mode(v)) dock_button(v,339,400,280,27,g->shop_sell ? "Show fitting" : "Show resale",DOCK_ALTERNATE,0);
            else text_at(v,343,402,g->shop_sell ? "[SQUARE]  show fitting" : "[SQUARE]  show resale",9,muted);
        }
        if (block) shop_feedback(v,block,432,red);
        else if (g->info_time>0) shop_feedback(v,g->info,432,paper);
    }

    if (!dock_mode(v))
        text_at(v,27,503,"[LEFT/RIGHT]  panel   [UP/DOWN]  item    [CIRCLE]  back    [START]  ship menu",9,ice);
}

static void system_clock(const View *v,const Game *g,int x,int y) {
    char time[40];
    unsigned minutes=g->world_seconds/60;
    snprintf(time,sizeof(time),"DAY %u   %02u:%02u",1+minutes/1440,(minutes/60)%24,minutes%60);
    text_at(v,x,y,time,9,amber);
}

static void mining_station(const View *v,const Game *g) {
    static const char *tabs[]={"SHIPYARD","OUTFITTER","CONTRACTS","CARGO","MAP","FLEET"};
    const MiningState *mine=&g->mining;
    station_header(v,g,"CINDER WORKS  /  MINING STATION");
    system_clock(v,g,34,70);
    blit(v,"tray",18,141,445,337);
    blit(v,"details",479,141,463,337);
    for (unsigned i=0;!dock_mode(v) && i<MINING_TABS;i++) {
        int x=18+155*(int)i;
        blit(v,i==(unsigned)mine->tab ? "focus" : "row",x,100,149,34);
        dock_target(v,x,100,149,34,DOCK_MINING_TAB,i);
        text_at(v,x+12,105,tabs[i],9,i==(unsigned)mine->tab ? ice : muted);
    }

    char line[80];
    bool working=mine->status==CONTRACT_ACTIVE || mine->status==CONTRACT_REPORT;
    const bool outfit=mine->tab==MINING_FITTINGS;
    for (unsigned row=0;row<(outfit ? 1u : mining_rows(g));row++) {
        int y=154+60*(int)row;
        const char *label="Open Sector View";
        const char *detail="Plot a course through the Cruise Gates";
        snprintf(line,sizeof(line),"%s",detail);
        if (mine->tab==MINING_VESSELS) {
            label="Open shipyard";
            snprintf(line,sizeof(line),"Browse mining ships for sale");
        } else if (outfit) {
            label="Open outfitter";
            snprintf(line,sizeof(line),"Buy and fit equipment");
        } else if (mine->tab==MINING_FLEET) {
            label="Open fleet";
            snprintf(line,sizeof(line),"Switch ships");
        } else if (mine->tab==MINING_CONTRACTS) {
            const QuarryRock *rock=&quarry_rocks[working ? mine->rock : mining_listing_rock(row)];
            label=rock->name;
            if (mine->status==CONTRACT_REPORT) snprintf(line,sizeof(line),"Ready to report  /  %d cr",rock->payout);
            else if (mine->status==CONTRACT_ACTIVE) snprintf(line,sizeof(line),"%u of %u veins mined",
                                                            mining_vein_count(g,mine->rock),MINING_VEINS);
            else if (mine->quarry[row].veins) snprintf(line,sizeof(line),"Veins growing back");
            else snprintf(line,sizeof(line),"%u %s   /   %d cr",CONTRACT_ORE,rock->material,rock->payout);
        } else if (mine->tab==MINING_CARGO) {
            label="Open cargo inventory";
            snprintf(line,sizeof(line),"%u / %u kg aboard",cargo_weight_kg(g,mine->ship),
                     cargo_capacity_kg(mine->ship));
        }
        bool selected=outfit || row==mine->row;
        blit(v,selected ? "focus" : "row",30,y,421,51);
        if (mine->tab==MINING_CONTRACTS && !working)
            dock_target(v,30,y,421,51,DOCK_MINING_ROW,row);
        text_at(v,43,y+3,label,10,selected ? ice : paper);
        text_at(v,43,y+27,line,8,paper);
    }

    const Lens display={350,137,137,241,78,458,193};
    mesh_scene_clear(v->scene);
    if (mine->tab==MINING_VESSELS || outfit || mine->tab==MINING_FLEET) {
        Game preview=*g;
        preview.position=vec(0,0,0);
        preview.attitude=attitude_at(.63f,-.08f);
        const Camera camera={.origin={0,53,-106},.forward=forward(0,-.47f),
            .right=right_axis(0),.up=up_axis(0,-.47f)};
        mesh_draw_player(v->scene,camera,display,&preview,1,vec(0,0,400));
    } else {
        Vec dock=system_sites[MAP_MINING_STATION].position;
        Vec eye=vec(1370,700,1740);
        float yaw=atan2f(-eye.x,-eye.z),pitch=atan2f(-eye.y,hypotf(eye.x,eye.z));
        const Camera camera={.origin=add(add(dock,vec(0,85,-860)),eye),.forward=forward(yaw,pitch),
            .right=right_axis(yaw),.up=up_axis(yaw,pitch)};
        mesh_draw_mining_station(v->scene,camera,display,dock);
    }
    present_mesh_layer(v,v->mesh_layer);
    const char *instruction="Browse ships for sale.";
    if (outfit) instruction="Buy and fit equipment.";
    if (mine->tab==MINING_FLEET) instruction="Switch ships for free while docked.";
    if (mine->tab==MINING_CONTRACTS) instruction=mine->status==CONTRACT_REPORT ? "Hand over the ore to collect your pay." :
        mine->status==CONTRACT_ACTIVE ? "Open your route to the marked asteroid." : "Mine every vein on the marked asteroid.";
    if (mine->tab==MINING_MAP) instruction="Plot a route or start Auto Travel.";
    if (mine->tab==MINING_CARGO)
        instruction="Sell cargo or transfer between ships.";
    if (mine->tab==MINING_CONTRACTS) {
        const char *block=mining_contract_block(g);
        text_at(v,499,352,block ? block : instruction,8,block ? amber : paper);
        const char *action=mine->status==CONTRACT_REPORT ? "Report contract" :
                           mine->status==CONTRACT_ACTIVE ? "Open route" : "Accept contract";
        if (!block) dock_button(v,499,399,270,39,action,DOCK_ACCEPT,0);
        else {
            blit(v,"row",499,399,270,39);
            text_at(v,507,407,action,9,muted);
        }
    } else text_at(v,499,409,instruction,9,paper);
    if (g->info_time>0 && g->info) text_at(v,499,448,g->info,8,amber);
    if (!dock_mode(v)) text_at(v,27,503,"[LEFT/RIGHT]  service    [CROSS]  confirm    [TRIANGLE]  launch    [START]  ship menu",9,ice);
}

typedef struct {
    SDL_Rect bounds;
    Vec center;
    float pixels_per_meter;
} SystemProjection;

static Vec map_landmark(const Game *g,MapSite site) {
    if (site==MAP_JUMP) return jump_gate_position;
    if (site==MAP_CARGO) return cargo_dock_position;
    if (site==MAP_BELLWETHER) return system_sites[site].position;
    if (site==MAP_QUARRY && g->mining.status==CONTRACT_ACTIVE) return mining_center(g->mining.rock);
    return system_site(g,site).position;
}

static SystemProjection system_projection(SDL_Rect bounds,bool local,Vec focus) {
    float span;
    Vec center=sector_map_center(local,focus,&span);
    return (SystemProjection){bounds,center,bounds.w/span};
}

static SDL_Point map_point(SystemProjection map,Vec point) {
    // Limit off-map coordinates before rounding, without moving any in-bounds marker.
    float x=(point.x-map.center.x)*map.pixels_per_meter;
    float z=(point.z-map.center.z)*map.pixels_per_meter;
    return (SDL_Point){map.bounds.x+map.bounds.w/2+(int)lroundf(clamp(x,-20000,20000)),
                       map.bounds.y+map.bounds.h/2-(int)lroundf(clamp(z,-20000,20000))};
}

static void map_line(const View *v,SDL_Point a,SDL_Point b,SDL_Color color) {
    SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,255);
    SDL_RenderDrawLine(v->renderer,a.x,a.y,b.x,b.y);
}

static void map_node(const View *v,SDL_Point p,int radius,SDL_Color color) {
    SDL_Rect rect={p.x-radius,p.y-radius,2*radius+1,2*radius+1};
    SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,255);
    SDL_RenderFillRect(v->renderer,&rect);
}

static void map_ring(const View *v,SDL_Point center,int radius,SDL_Color color) {
    SDL_Point ring[25];
    for (int i=0;i<25;i++) {
        float angle=(float)i*.26179939f;
        ring[i]=(SDL_Point){center.x+(int)lroundf(radius*cosf(angle)),center.y+(int)lroundf(radius*sinf(angle))};
    }
    SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,255);
    SDL_RenderDrawLines(v->renderer,ring,25);
}

static void map_lanes(const View *v,const Game *g,SystemProjection map,bool show_route) {
    const SDL_Color lane_color={47,94,117,255};
    Vec route[TRAVEL_ROUTE_POINTS];
    unsigned route_count=show_route ? travel_route_points(g,route) : 0;
    SDL_Point next=route_count>1 ? map_point(map,route[1]) : (SDL_Point){0};
    SDL_Point destination=route_count>1 ? map_point(map,route[route_count-1]) : (SDL_Point){0};
    for (unsigned lane=0;lane<(unsigned)(g->stage==FREE_FLIGHT ? CRUISE_LANE_COUNT : BELLWETHER_LANE);lane++) {
        SDL_Point a=map_point(map,cruise_lanes[lane].ends[0]);
        SDL_Point b=map_point(map,cruise_lanes[lane].ends[1]);
        map_line(v,a,b,lane_color);
        SDL_Point ends[]={a,b};
        for (unsigned end=0;end<2;end++) {
            SDL_Point p=ends[end];
            bool covered=route_count>1 &&
                ((abs(p.x-next.x)<12 && abs(p.y-next.y)<12) ||
                 (abs(p.x-destination.x)<13 && abs(p.y-destination.y)<13));
            if (!covered) draw_marker(v,p.x,p.y,10,MARK_CRUISE,false);
        }
    }
}

typedef struct {
    SDL_Point center;
    int radius;
    SDL_Rect badge;
} ShortRoute;

static ShortRoute short_route_badge(const SDL_Point points[],unsigned count,SDL_Rect bounds) {
    SDL_Point low=points[0],high=points[0];
    for (unsigned i=1;i<count;i++) {
        if (points[i].x<low.x) low.x=points[i].x;
        if (points[i].y<low.y) low.y=points[i].y;
        if (points[i].x>high.x) high.x=points[i].x;
        if (points[i].y>high.y) high.y=points[i].y;
    }
    float span=hypotf(high.x-low.x,high.y-low.y);
    // At this projected size the ship, next leg and destination glyphs overlap.
    if (span>20 || !SDL_PointInRect(&points[count-1],&bounds)) return (ShortRoute){0};
    SDL_Point center={(low.x+high.x)/2,(low.y+high.y)/2};
    int radius=13+(int)ceilf(span*.5f);
    SDL_Rect badge={center.x+radius+7,center.y-22,98,19};
    if (badge.x+badge.w>bounds.x+bounds.w-3) badge.x=center.x-radius-7-badge.w;
    badge.x=(int)clamp(badge.x,bounds.x+3,bounds.x+bounds.w-badge.w-3);
    badge.y=(int)clamp(badge.y,bounds.y+3,bounds.y+bounds.h-badge.h-3);
    return (ShortRoute){center,radius,badge};
}

static void draw_short_route(const View *v,ShortRoute route) {
    if (!route.radius) return;
    const SDL_Color shadow={7,16,24,255};
    map_ring(v,route.center,route.radius+1,shadow);
    map_ring(v,route.center,route.radius-1,shadow);
    map_ring(v,route.center,route.radius,route_highlight);
    int side=route.badge.x>route.center.x ? 1 : -1;
    SDL_Point line_start={route.center.x+side*route.radius,route.center.y};
    SDL_Point line_end={side>0 ? route.badge.x : route.badge.x+route.badge.w-1,
                        route.badge.y+route.badge.h/2};
    map_line(v,line_start,line_end,route_highlight);
    SDL_SetRenderDrawColor(v->renderer,shadow.r,shadow.g,shadow.b,255);
    SDL_RenderFillRect(v->renderer,&route.badge);
    SDL_SetRenderDrawColor(v->renderer,route_highlight.r,route_highlight.g,route_highlight.b,255);
    SDL_RenderDrawRect(v->renderer,&route.badge);
    text_at(v,route.badge.x+5,route.badge.y+1,"LOCAL ROUTE",8,route_highlight);
}

static ShortRoute map_route(const View *v,const Game *g,SystemProjection map,bool local) {
    Vec points[TRAVEL_ROUTE_POINTS];
    unsigned count=travel_route_points(g,points);
    if (count<2) return (ShortRoute){0};
    SDL_Point projected[TRAVEL_ROUTE_POINTS];
    for (unsigned i=0;i<count;i++) projected[i]=map_point(map,points[i]);
    ShortRoute short_route=local ? (ShortRoute){0} : short_route_badge(projected,count,map.bounds);
    const SDL_Color shadow={7,16,24,255};
    for (int border=1;border>=0;border--) {
        int radius=1+border;
        SDL_Color color=border ? shadow : route_highlight;
        for (unsigned i=1;i<count;i++) {
            SDL_Point a=projected[i-1],b=projected[i];
            bool mostly_horizontal=abs(b.x-a.x)>=abs(b.y-a.y);
            for (int line=-radius;line<=radius;line++) {
                int dx=mostly_horizontal ? 0 : line;
                int dy=mostly_horizontal ? line : 0;
                map_line(v,(SDL_Point){a.x+dx,a.y+dy},(SDL_Point){b.x+dx,b.y+dy},color);
            }
            map_node(v,a,radius,color);
        }
        map_node(v,projected[count-1],radius,color);
    }
    if (short_route.radius) return short_route;
    for (unsigned i=1;i<count;i++) {
        SDL_Point p=projected[i];
        bool destination=i==count-1;
        if (i==1 || destination) draw_marker(v,p.x,p.y,destination ? 18 : 14,MARK_ROUTE,false);
        else map_node(v,p,3,route_highlight);
    }
    return short_route;
}

static Vec chart_site_position(const Game *g,MapSite site) {
    return map_landmark(g,site);
}

static void map_ship(const View *v,const Game *g,SystemProjection map) {
    bool docked=g->screen==BERTH;
    SDL_Point origin=map_point(map,docked ? docked_position(g) : g->position);
    if (docked) {
        map_ring(v,origin,6,ice);
        return;
    }
    Vec heading=g->attitude.forward;
    float length=hypotf(heading.x,heading.z);
    if (length<.01f) { map_ring(v,origin,5,ice); return; }
    float scale=1/map.pixels_per_meter;
    heading=vec(heading.x/length,0,heading.z/length);
    Vec side=vec(heading.z,0,-heading.x);
    SDL_Point bow=map_point(map,add(g->position,vec(8*scale*heading.x,0,8*scale*heading.z)));
    Vec stern=add(g->position,vec(-5*scale*heading.x,0,-5*scale*heading.z));
    SDL_Point left=map_point(map,add(stern,vec(4*scale*side.x,0,4*scale*side.z)));
    SDL_Point right=map_point(map,add(stern,vec(-4*scale*side.x,0,-4*scale*side.z)));
    map_line(v,bow,left,ice);
    map_line(v,left,right,ice);
    map_line(v,right,bow,ice);
}

static const char *site_icon(const Game *g,MapSite site,SiteKind kind) {
    static const char *icons[]={"site_dock","site_cargo","site_jump","site_relay",
                                "site_salvage","site_mining","site_bounty","mark"};
    if (g->stage==FREE_FLIGHT && shipyard_stocks(site,PROSPECTOR_SHIP)) return "site_shipyard";
    return icons[kind];
}

static void draw_map_site_icon(const View *v,const Game *g,MapSite site,SiteKind kind,SDL_Rect bounds) {
    if (kind==SITE_DOCK || kind==SITE_JUMP || kind==SITE_BOUNTY || kind==SITE_PERSONAL) {
        Marker marker=kind==SITE_DOCK ? MARK_DOCK : kind==SITE_JUMP ? MARK_JUMP : MARK_OBJECTIVE;
        draw_marker(v,bounds.x+bounds.w/2,bounds.y+bounds.h/2,bounds.w-3,marker,false);
    } else blit(v,site_icon(g,site,kind),bounds.x,bounds.y,bounds.w,bounds.h);
}

static void map_site_details(const View *v,const Game *g) {
    static const char *types[]={"Dock services","Cargo terminal","Jump Gate","Cruise lane relay",
                                "Salvage Belt","Mining field","Bounty search","Personal waypoint"};
    static const char *details[]={"Outfitter, supplies and bounties","Freight and Salvage connections",
                                  "Jump travel locked.", "Connects local Cruise Gates",
                                  "Salvage lane and bounty searches","Mine ore here",
                                  "Search for the contract target","Stop in flight at your pin"};
    MapSite site=g->map_cursor;
    SystemSite entry=system_site(g,site);
    const char *title=types[entry.kind],*detail=details[entry.kind],*second=NULL;
    if (site==MAP_BREAKWATER && g->stage==FREE_FLIGHT) {
        title="Shipyard";
        detail="Outfitter, supplies and bounties";
        second="Lark for sale";
    } else if (site==MAP_MINING_STATION) {
        title=g->stage==FREE_FLIGHT ? "Shipyard" : "Mining station";
        detail="Mining fittings and contracts";
        second="Refinery / Lark and Mule for sale";
    } else if (site==MAP_KILN) {
        title="Maintenance depot";
        detail="Refined materials delivery";
    } else if (site==MAP_BELLWETHER) {
        title="Listening array";
        detail="Remote sector monitoring";
    }
    text_at(v,548,360,title,9,amber);
    text_at(v,548,382,detail,8,paper);
    if (second) text_at(v,548,401,second,8,paper);
}

static void system_map_body(const View *v,const Game *g,bool preview,bool local,const Overlay *overlay) {
    bool placing=overlay && overlay->page==OVERLAY_MAP_PIN;
    const SDL_Rect chart={121,90,394,394};
    const SDL_Rect plot={164,126,308,308};
    blit(v,"tray",chart.x,chart.y,chart.w,chart.h);
    blit(v,"details",529,90,307,394);
    text_at(v,139,101,local ? "LOCAL AREA" : "BREAKWATER SECTOR",9,amber);
    if (g->route.plotted) text_at(v,377,102,"Plotted route",8,route_highlight);
    text_at(v,548,101,"DESTINATIONS",9,amber);
    const SystemProjection map=system_projection(plot,local,placing ? overlay->pin_focus :
                                                   chart_site_position(g,g->map_cursor));
    SDL_Rect old_clip;
    SDL_RenderGetClipRect(v->renderer,&old_clip);
    const bool clipped=SDL_RenderIsClipEnabled(v->renderer);
    SDL_Rect chart_clip=plot;
    SDL_RenderSetClipRect(v->renderer,&chart_clip);
    blit(v,"breakwater_map",plot.x,plot.y,plot.w,plot.h);
    map_lanes(v,g,map,true);
    ShortRoute short_route=map_route(v,g,map,local);
    SDL_RenderSetClipRect(v->renderer,clipped ? &old_clip : NULL);
    MissionEntry tracked;
    bool tracking=mission_entry(g,g->tracked,&tracked);
    SDL_Point selected_point=map_point(map,chart_site_position(g,g->map_cursor));
    SDL_Rect occupied[MAP_SITE_COUNT+1]={{selected_point.x+8,selected_point.y-20,20,20}};
    unsigned icon_count=1;
    int y=128;
    int row_height=g->stage==FREE_FLIGHT ? 19 : 25;
    for (MapSite site=MAP_BREAKWATER;site<MAP_SITE_COUNT;site++) {
        if (!system_site_available(g,site)) continue;
        SystemSite entry=system_site(g,site);
        SDL_Point p=map_point(map,chart_site_position(g,site));
        bool selected=site==g->map_cursor;
        bool destination=g->route.plotted && site==g->route.destination;
        if (selected) blit(v,"focus",540,y,285,row_height);
        if (!preview && !placing) {
            dock_target(v,540,y,285,row_height,DOCK_MAP_SITE,site);
            if (SDL_PointInRect(&p,&chart_clip)) dock_target(v,p.x-7,p.y-7,14,14,DOCK_MAP_SITE,site);
        }
        draw_map_site_icon(v,g,site,entry.kind,(SDL_Rect){546,y+1,17,17});
        if (entry.kind==SITE_DOCK && g->stage==FREE_FLIGHT && shipyard_stocks(site,PROSPECTOR_SHIP))
            blit(v,"site_shipyard",805,y+2,14,14);
        text_at(v,573,y+(g->stage==FREE_FLIGHT ? -1 : 3),entry.name,9,destination ? route_highlight : selected ? ice : paper);
        SDL_RenderSetClipRect(v->renderer,&chart_clip);
        if (tracking && tracked.site==site && !destination) draw_marker(v,p.x,p.y,20,MARK_OBJECTIVE,false);
        if (destination) {
            SDL_RenderSetClipRect(v->renderer,clipped ? &old_clip : NULL);
            y+=row_height;
            continue;
        }
        if (site==MAP_PERSONAL) {
            draw_marker(v,p.x,p.y,14,MARK_OBJECTIVE,false);
        } else if (selected) {
            map_ring(v,p,7,ice);
            draw_map_site_icon(v,g,site,entry.kind,occupied[0]);
        } else {
            SDL_Rect marker={p.x+8,p.y-20,18,18};
            bool room=SDL_HasIntersection(&marker,&chart_clip);
            for (unsigned i=0;i<icon_count && room;i++)
                if (SDL_HasIntersection(&marker,&occupied[i])) room=false;
            if (room) {
                draw_map_site_icon(v,g,site,entry.kind,marker);
                occupied[icon_count++]=marker;
            }
        }
        map_node(v,p,selected ? 3 : 2,selected ? ice : paper);
        SDL_RenderSetClipRect(v->renderer,clipped ? &old_clip : NULL);
        y+=row_height;
    }
    SDL_RenderSetClipRect(v->renderer,&chart_clip);
    if (!system_site_available(g,MAP_JUMP)) {
        SDL_Point jump=map_point(map,jump_gate_position);
        if (SDL_PointInRect(&jump,&chart_clip)) {
            draw_marker(v,jump.x,jump.y,15,MARK_JUMP,false);
            text_at(v,jump.x+11,jump.y-9,"Jump Gate",7,marker_color(MARK_JUMP));
        }
    }
    if (tracking && g->tracked==TRACK_CHAPTER && g->screen==FLIGHT && !g->route.plotted) {
        SDL_Point quest=map_point(map,chapter_waypoint(g).position);
        draw_marker(v,quest.x,quest.y,14,MARK_OBJECTIVE,false);
    }
    map_ship(v,g,map);
    draw_short_route(v,short_route);
    if (placing) {
        SDL_Point pin=map_point(map,overlay->pin_position);
        map_ring(v,pin,9,amber);
        map_line(v,(SDL_Point){pin.x-14,pin.y},(SDL_Point){pin.x+14,pin.y},amber);
        map_line(v,(SDL_Point){pin.x,pin.y-14},(SDL_Point){pin.x,pin.y+14},amber);
    }
    SDL_RenderSetClipRect(v->renderer,clipped ? &old_clip : NULL);
    int km=local ? 10 : 200;
    int bar=(int)lroundf(1000*km*map.pixels_per_meter);
    map_line(v,(SDL_Point){140,443},(SDL_Point){140+bar,443},muted);
    char scale_label[20];
    snprintf(scale_label,sizeof(scale_label),"%d km",km);
    text_at(v,140,450,scale_label,7,paper);
    if (placing) {
        text_at(v,213,447,"[LS] Move pin   [CROSS] Place",7,ice);
        text_at(v,548,370,"PLACE PERSONAL WAYPOINT",9,amber);
        text_at(v,548,396,"Placing the pin replaces the route.",7,paper);
        text_at(v,548,421,"[CIRCLE] Cancel",8,ice);
        return;
    }
    bool planning=!preview && g->stage==FREE_FLIGHT && !g->gate_transit.active &&
        (g->handoff==SCENE_NONE || g->handoff==SCENE_ARRIVAL);
    if (planning) {
        if (dock_mode(v)) dock_button(v,207,438,110,34,"Place pin",DOCK_MAP_PIN,0);
        else text_at(v,202,447,"[LEFT] Place pin",7,ice);
        if (g->route.plotted) {
            if (dock_mode(v)) dock_button(v,704,94,119,25,"Clear route",DOCK_MAP_CLEAR,0);
            else text_at(v,695,102,"[TRIANGLE] Clear route",7,ice);
        }
    }
    if (dock_mode(v)) dock_button(v,324,438,174,34,local ? "Sector View" : "Zoom to destination",DOCK_MAP_ZOOM,0);
    else text_at(v,317,447,local ? "[RIGHT] Sector View" : "[RIGHT] Zoom to destination",7,ice);
    map_site_details(v,g);
    if (g->route.plotted) {
        unsigned gates=g->route.count-g->route.leg;
        char distance[80];
        snprintf(distance,sizeof(distance),"To %s",system_site(g,g->route.destination).name);
        text_at(v,548,417,distance,8,route_highlight);
        unsigned eta=(unsigned)ceilf(route_eta(g));
        snprintf(distance,sizeof(distance),"%.1f km / %u gate%s / ~%u:%02u",route_distance(g)/1000,
                 gates,gates==1 ? "" : "s",eta/60,eta%60);
        text_at(v,548,432,distance,7,muted);
    }
    bool match=g->route.plotted && g->route.destination==g->map_cursor;
    bool docked=g->screen==BERTH;
    bool already_here=docked && g->docked_at==g->map_cursor;
    if (preview) {
        text_at(v,548,456,"Accept the contract to plot a route.",7,muted);
    } else if (g->gate_transit.active && (!match || !g->route.active)) {
        text_field(v,548,456,274,"Plot a route after exiting the Cruise Gate.",7,muted);
    } else if (g->handoff==SCENE_ARRIVAL && match && !g->route.active) {
        text_at(v,548,456,"Route ready after docking.",7,muted);
    } else if (g->stage==FREE_FLIGHT && dock_mode(v)) {
        if (!match) dock_button(v,540,452,285,28,"Plot route",DOCK_ACCEPT,0);
        else if (g->route.active) dock_button(v,540,452,285,28,"Resume Auto Travel",DOCK_TRAVEL_REVIEW,0);
        else if (auto_travel_available(g)) {
            blit(v,"row",540,447,285,35);
            text_at(v,548,447,g->route.interrupted ? "Resume Auto Travel" :
                    docked ? "Review launch and Auto Travel" : "Review Auto Travel",8,ice);
            char arrival[64];
            snprintf(arrival,sizeof(arrival),"To %s",system_site(g,g->map_cursor).name);
            text_at(v,548,464,arrival,7,paper);
            dock_target(v,540,447,285,35,DOCK_TRAVEL_REVIEW,0);
        }
        else text_at(v,548,456,already_here ? "You are already docked here." : "Auto Travel unavailable.",7,muted);
    } else if (g->stage==FREE_FLIGHT) {
        char action[72];
        if (match && g->route.active) snprintf(action,sizeof(action),"[SQUARE] Resume Auto Travel");
        else if (auto_travel_available(g)) snprintf(action,sizeof(action),"[SQUARE] Review Auto Travel");
        else if (match) snprintf(action,sizeof(action),"Auto Travel unavailable");
        else snprintf(action,sizeof(action),"[CROSS] Plot route");
        text_field(v,548,452,275,action,8,ice);
    }
}

static void contract_location(const View *v,const Game *g,Vec position,MapSite site,bool area) {
    const SDL_Rect plot={690,176,194,194};
    bool matching=g->route.plotted && g->route.destination==site;
    bool local=matching && travel_route_nearby(g);
    Vec destination=matching ? system_site(g,site).position : position;
    Vec focus=local ? scale(add(docked_position(g),destination),.5f) : destination;
    const SystemProjection map=system_projection(plot,local,focus);
    SDL_Point marker=map_point(map,destination);
    SDL_Rect old_clip;
    SDL_RenderGetClipRect(v->renderer,&old_clip);
    const bool clipped=SDL_RenderIsClipEnabled(v->renderer);
    SDL_RenderSetClipRect(v->renderer,&plot);
    blit(v,"breakwater_map",plot.x,plot.y,plot.w,plot.h);
    map_lanes(v,g,map,matching);
    ShortRoute short_route=matching ? map_route(v,g,map,local) : (ShortRoute){0};
    for (MapSite landmark=MAP_BREAKWATER;landmark<MAP_SITE_COUNT;landmark++)
        if (landmark!=site && system_site_available(g,landmark))
            map_node(v,map_point(map,map_landmark(g,landmark)),2,muted);
    map_ship(v,g,map);
    draw_short_route(v,short_route);
    if (!matching) draw_marker(v,marker.x,marker.y,area ? 16 : 12,MARK_OBJECTIVE,false);
    SDL_RenderSetClipRect(v->renderer,clipped ? &old_clip : NULL);
}

static void station_tow_contracts(const View *v,const Game *g) {
    bool chapter=g->chapter_jobs==CHAPTER_TOWING;
    unsigned listing=tow_listing(g);
    const TowOffer *offer=&tow_offers[listing];
    station_header(v,g,chapter ? "CINDER WORKS  /  FREIGHT" : "CINDER WORKS  /  TOW CONTRACTS");
    system_clock(v,g,34,67);
    blit(v,"tray",18,109,270,375);
    blit(v,"details",299,109,322,375);
    blit(v,"tray",632,109,310,375);
    text_at(v,32,124,"LISTINGS",9,amber);
    text_at(v,313,124,"CONTRACT DETAILS",9,amber);
    text_at(v,649,124,"TRANSFER LOCATION",9,amber);
    char line[52];
    for (unsigned i=0;i<(chapter ? 1u : TOW_LISTINGS);i++) {
        int y=153+57*(int)i;
        const TowOffer *row=chapter ? offer : &tow_offers[i];
        bool selected=chapter || i==listing;
        blit(v,selected ? "focus" : "row",29,y,248,50);
        if (!chapter) dock_target(v,29,y,248,50,DOCK_TOW_ROW,i);
        text_field(v,39,y+5,226,row->name,10,selected ? ice : paper);
        snprintf(line,sizeof(line),"%d cr",row->payout);
        text_at(v,39,y+28,line,8,amber);
    }
    text_field(v,313,158,294,offer->name,13,ice);
    text_field(v,313,194,294,chapter ? "2 Ferrite Plates for the Cutter" : offer->manifest,8,paper);
    text_at(v,313,229,chapter ? "Pump housings and dock collars" : "Yard lorry loan included.",8,paper);
    text_at(v,313,251,chapter ? "The yard lorry is ready." : "Release at the transfer marker.",8,paper);
    snprintf(line,sizeof(line),"Payout  %d cr",offer->payout);
    text_at(v,313,283,line,10,amber);
    dock_button(v,312,382,296,37,chapter ? "Load trailer and launch" : "Accept contract and launch",DOCK_ACCEPT,0);
    text_field(v,649,153,279,offer->handoff,9,paper);
    if (g->info_time>0 && g->info) text_field(v,313,443,294,g->info,8,amber);
    if (chapter) {
        text_at(v,649,193,"Cinder Works",9,paper);
        text_at(v,649,225,"Salvage Belt Cruise Gate",9,ice);
        text_at(v,649,257,"Cargo Docks Cruise Gate",9,ice);
        text_at(v,649,289,"Breakwater Receiving",9,paper);
        const RadioCue *cue=radio_cue(&g->radio);
        if (cue) dialogue_panel(v,"radio",(SDL_Rect){29,316,248,133},cue->speaker,cue->line,27,8);
        return;
    }
    SDL_Rect plot={690,176,194,194};
    Vec start=docked_position(g),finish=tow_offer_destination(listing);
    SystemProjection map={plot,scale(add(start,finish),.5f),plot.w/5800.f};
    blit(v,"breakwater_map",plot.x,plot.y,plot.w,plot.h);
    SDL_Point dock=map_point(map,start),transfer=map_point(map,finish);
    draw_marker(v,dock.x,dock.y,14,MARK_DOCK,false);
    draw_marker(v,transfer.x,transfer.y,14,MARK_OBJECTIVE,false);
    text_at(v,dock.x+12,dock.y+8,"CINDER",7,paper);
    text_at(v,transfer.x-24,transfer.y-21,"TRANSFER",7,paper);
}

static void station_contracts(const View *v,const Game *g) {
    if (g->tow_board) { station_tow_contracts(v,g); return; }
    bool mining=g->docked_at==MAP_MINING_STATION;
    ContractStatus status=mining ? g->mining.status : g->contract_status;
    bool working=status==CONTRACT_ACTIVE || status==CONTRACT_REPORT,report=status==CONTRACT_REPORT;
    unsigned row=mining ? (working ? g->mining.rock : g->mining.row) : g->contract_cursor;
    ContractOffer offer=working ? contract_offer(g->contract_id) : board_offer(g,g->contract_cursor);
    const QuarryRock *rock=&quarry_rocks[mining ? (working ? row : mining_listing_rock(row)) : 0];
    const char *name=mining ? rock->name : offer.target;
    const char *region=report ? system_sites[g->docked_at].name :
                       mining ? system_sites[MAP_QUARRY].name : system_sites[offer.region].name;
    int payout=mining ? rock->payout : offer.payout;
    char line[80];
    station_header(v,g,mining ? "CINDER WORKS  /  CONTRACTS" : "BREAKWATER  /  CONTRACTS");
    system_clock(v,g,34,67);
    blit(v,"tray",18,109,270,375);
    blit(v,"details",299,109,322,375);
    blit(v,"tray",632,109,310,375);
    text_at(v,32,124,"LISTINGS",9,amber);
    text_at(v,313,124,"CONTRACT DETAILS",9,amber);
    text_at(v,649,124,"LOCATION",9,amber);

    unsigned count=working ? 1 : mining ? mining_rows(g) : bounty_board_rows(g);
    for (unsigned i=0;i<count;i++) {
        int y=153+57*(int)i;
        ContractOffer listing=working || mining ? offer : board_offer(g,i);
        const QuarryRock *material=&quarry_rocks[working && mining ? row : mining ? mining_listing_rock(i) : 0];
        bool selected=working || i==row;
        bool claimed=!mining && !working && (g->board_taken&(1u<<i));
        blit(v,selected ? "focus" : "row",29,y,248,50);
        if (!working) dock_target(v,29,y,248,50,mining ? DOCK_MINING_ROW : DOCK_BOUNTY,mining ? i : listing.id);
        text_field(v,39,y+5,226,mining ? material->name : listing.target,10,selected ? ice : paper);
        if (working) snprintf(line,sizeof(line),"%s",report ? "Ready to report" : "Active");
        else if (claimed) snprintf(line,sizeof(line),"Claimed");
        else snprintf(line,sizeof(line),"%d cr",mining ? material->payout : listing.payout);
        text_at(v,39,y+28,line,8,claimed ? muted : amber);
    }

    text_field(v,313,158,294,name,13,ice);
    text_field(v,313,194,294,region,9,paper);
    if (report) {
        text_at(v,313,229,mining ? "Deliver the contract ore." : "The raider has been driven off.",8,paper);
        if (mining && g->chapter_jobs==CHAPTER_MINING)
            text_at(v,313,251,"Keep 3 Ferrite for the refinery.",8,paper);
    } else if (mining) {
        if (working) snprintf(line,sizeof(line),"%u / %u veins mined",mining_vein_count(g,row),MINING_VEINS);
        else snprintf(line,sizeof(line),"Mine the marked asteroid.");
        text_at(v,313,229,line,8,paper);
        snprintf(line,sizeof(line),"Bring %u %s back to Cinder Works.",CONTRACT_ORE,rock->material);
        text_at(v,313,251,line,8,paper);
    } else {
        snprintf(line,sizeof(line),"Disable the target. %u escorts.",bounty_escort_count(offer.region));
        text_field(v,313,229,294,line,8,paper);
        text_at(v,313,251,"Report back at Breakwater.",8,paper);
    }
    snprintf(line,sizeof(line),"Payout  %d cr",payout);
    text_at(v,313,283,line,10,amber);
    const char *block=mining ? mining_contract_block(g) :
                      chapter_jobs_active(g) && g->chapter_jobs!=CHAPTER_BOUNTY ? "Finish the current Chapter 1 assignment." :
                      !working && (g->board_taken&(1u<<row)) ? "This bounty has been claimed." : NULL;
    if (working && !report) block=NULL;
    if (block) {
        size_t first=wrapped_length(block,36);
        text_run(v,313,322,block,first,8,amber);
        if (block[first]) text_field(v,313,341,294,block+first+(block[first]==' '),8,amber);
    }
    const char *action=report ? "Report contract" : working ? "Show on map" : "Accept contract";
    if (block) {
        blit(v,"row",312,382,296,37);
        text_at(v,321,389,action,9,muted);
    } else if (working && !report) dock_button(v,312,382,296,37,action,DOCK_CONTRACT_MAP,0);
    else if (mining || report) dock_button(v,312,382,296,37,action,DOCK_ACCEPT,0);
    else dock_button(v,312,382,296,37,action,DOCK_BOUNTY_ACCEPT,offer.id);
    if (!mining && !working && !chapter_jobs_active(g)) {
        unsigned minutes=(BOARD_REFRESH_SECONDS-g->world_seconds%BOARD_REFRESH_SECONDS+59)/60;
        snprintf(line,sizeof(line),"New listings in %u game min",minutes);
        text_at(v,32,279,line,8,muted);
        dock_button(v,29,312,248,34,"Advance to next listings",DOCK_ALTERNATE,0);
    }
    if (mining && !chapter_jobs_active(g)) {
        dock_button(v,29,350,248,35,"Tow contracts",DOCK_TOW_BOARD,0);
        dock_button(v,29,400,248,35,"Kiln Depot delivery",DOCK_KILN_PAGE,0);
    }
    if (g->info_time>0 && g->info) text_field(v,313,443,294,g->info,8,amber);

    MapSite site=report ? g->docked_at : mining ? MAP_QUARRY : MAP_BOUNTY;
    Vec position=report ? docked_position(g) : mining ? mining_center(row) : offer.position;
    text_field(v,649,153,279,region,9,paper);
    contract_location(v,g,position,site,!report && !mining);
    dock_button(v,648,382,278,37,"Expand map",DOCK_CONTRACT_MAP,0);
}

static void system_map(const View *v,const Game *g) {
    blit(v,"space",0,0,WIDTH,HEIGHT);
    station_header(v,g,"BREAKWATER SECTOR  /  MAP");
    system_map_body(v,g,false,false,NULL);
    if (!dock_mode(v)) text_at(v,27,503,"[UP/DOWN]  select    [CROSS]  plot route    [SQUARE]  Auto Travel    [CIRCLE]  back",9,ice);
}

static void modal(const View *v, const Game *g) {
    blit(v,"scrim",0,0,WIDTH,HEIGHT);
    blit(v,"modal",167,137,626,253);
    if (g->screen==PAUSE) {
        text_at(v,193,166,"FLIGHT PAUSED",16,ice);
        text_at(v,193,225,"[CROSS] / [START]   Resume flight",12,paper);
        text_at(v,193,258,g->invert_y ? "[SQUARE]  Pitch inverted" : "[SQUARE]  Pitch standard",12,paper);
        text_at(v,193,297,g->stage==FREE_FLIGHT ? "[TRIANGLE]  Sector View" :
                "[LEFT]  Local Map    [RIGHT]  aim only",11,ice);
        text_at(v,193,322,"[SELECT]  Main menu",11,paper);
    } else if (g->screen==DEBRIEF) {
        text_at(v,193,166,"CHAPTER 01 COMPLETE",16,ice);
        text_at(v,193,220,"Oxbow was closed six years ago.",12,paper);
        text_at(v,193,246,"Orel's recording shows an Oxbow scan from yesterday.",11,paper);
        text_at(v,193,280,"Next chapter  /  The Second Stamp",12,amber);
        text_at(v,193,326,"[CROSS]  continue at Breakwater    [SELECT]  main menu",10,paper);
    } else {
        text_at(v,193,166,"RUN FAILED",16,red);
        char loss[56],retry[58];
        snprintf(loss,sizeof(loss),"%s was destroyed.",mining_hulls[g->mining.ship].name);
        snprintf(retry,sizeof(retry),"[CROSS]  return to %s",system_site(g,g->docked_at).name);
        text_at(v,193,225,g->hull<=0 ? loss : "The Plover was destroyed.",12,paper);
        text_at(v,193,293,g->stage==FREE_FLIGHT ? retry :
                "[CROSS]  retry from launch",11,ice);
        text_at(v,193,323,"[SELECT]  main menu",11,paper);
    }
}

static void cinematic(const View *v,const Game *g) {
    const Cutscene *scene=&g->cinematic;
    const SceneCue *cue=cutscene_cue(scene);
    if (scene->id==SCENE_TUG && cue->shot==0) {
        const int step=18;
        SDL_SetRenderDrawColor(v->renderer,0,0,0,255);
        SDL_RenderClear(v->renderer);
        text_at(v,(WIDTH-(int)strlen(cue->line)*step)/2,(HEIGHT-step*5/2)/2,cue->line,step,paper);
        return;
    }
    blit(v,"space",0,0,WIDTH,HEIGHT);
    SceneEffects effects=cutscene_world(v->scene,g);
    present_mesh_layer(v,v->mesh_layer);
    SceneFlash flash=effects.impact;
    if (flash.size) blit(v,"scene_impact",flash.x-flash.size/2,flash.y-flash.size/2,
                         flash.size,flash.size);
    for (unsigned i=0;i<sizeof(effects.lights)/sizeof(*effects.lights);i++) {
        SceneFlash light=effects.lights[i];
        if (light.size) blit(v,"drive_glow",light.x-light.size/2,light.y-light.size/2,
                             light.size,light.size);
    }
    bool port=scene->id==SCENE_ARRIVAL || scene->id==SCENE_DEPARTURE;
    blit(v,"matte",0,0,WIDTH,48);
    blit(v,"matte",0,port ? 486 : 400,WIDTH,port ? 58 : 144);
    if (port) {
        char heading[72];
        snprintf(heading,sizeof(heading),"%s  /  %s",cutscene_title(scene),system_site(g,g->port_scene_site).name);
        text_at(v,36,9,heading,13,amber);
    } else text_at(v,36,9,cutscene_title(scene),13,amber);
    if (cue->speaker!=SPEAKER_NONE)
        dialogue_panel(v,"subtitle",(SDL_Rect){38,411,884,91},cue->speaker,cue->line,68,12);
    text_at(v,38,508,scene->paused ? "[START]  resume    [CIRCLE]  skip scene" :
            "[CROSS]  next    [CIRCLE]  skip scene    [START]  pause",10,muted);
    const float tug_fade_seconds=.8f;
    float fade_seconds=port ? PORT_SCENE_FADE_SECONDS :
        scene->id==SCENE_TUG && scene->cue==1 ? tug_fade_seconds : 0;
    if (scene->elapsed<fade_seconds) {
        SDL_SetRenderDrawBlendMode(v->renderer,SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(v->renderer,0,0,0,(Uint8)(255*(1-scene->elapsed/fade_seconds)));
        SDL_RenderFillRect(v->renderer,NULL);
        SDL_SetRenderDrawBlendMode(v->renderer,SDL_BLENDMODE_NONE);
    }
}

static const char *save_stage(SaveInfo slot) {
    if (slot.status==SAVE_EMPTY) return "Empty";
    if (slot.status==SAVE_UNREADABLE) return "Unreadable";
    if (slot.stage==TUG) return "Last shift";
    if (slot.stage==COLLECT) return "Collect repair cell";
    if (slot.stage==POWERUP) return "Cutter startup";
    if (slot.stage==FREE_FLIGHT && slot.chapter_jobs!=CHAPTER_JOBS_NONE) return "Chapter 1 in progress";
    if (slot.stage==FILED || slot.stage==FREE_FLIGHT) return "Chapter 1 complete";
    if (slot.stage==OUTFIT) return "Returned to Breakwater";
    return "Before departure";
}

static void title_row(const View *v,int y,const char *label,bool focused,SDL_Color color) {
    blit(v,focused ? "focus" : "row",42,y,385,40);
    text_at(v,57,y+7,label,11,color);
}

static void overlay_save_details(const View *v,SaveInfo slot,int y);

static void preference_label(char *line,size_t size,const TitleMenu *menu,unsigned row,bool invert) {
    static const char *names[]={"Master","Music","Engine","Effects","Computer voice"};
    if (!row) snprintf(line,size,"Pitch   %s",invert ? "Inverted" : "Standard");
    else snprintf(line,size,"%s   %u%%",names[row-1],menu->levels[row-1]);
}

static void draw_title(const View *v,const Game *g,const TitleMenu *menu) {
    static const char *choices[]={"New Game","Continue","Load Game","Delete Save","Options","Exit"};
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
            snprintf(summary,sizeof(summary),"SLOT %d   /   %s",resume+1,save_stage(menu->slots[resume]));
            text_at(v,493,415,summary,10,ice);
        } else text_at(v,493,415,"FIRST LIGHT AT BREAKWATER",10,ice);
        text_at(v,29,505,"[DPAD]  move    [CROSS]  select",9,ice);
    } else if (menu->page==TITLE_PREFERENCES) {
        text_at(v,43,105,"OPTIONS",12,amber);
        for (unsigned i=0;i<=LEVELS;i++) {
            char line[48];
            preference_label(line,sizeof(line),menu,i,title_pitch(menu));
            title_row(v,130+43*i,line,menu->preference==i,ice);
        }
        text_at(v,44,392,"[CROSS] change   Volume cycles 100% to 0%",8,muted);
        text_at(v,493,105,"VITA FLIGHT CONTROLS",12,amber);
        static const char *const buttons[]={"[LS]","[RS]","[RIGHT]","[UP/DOWN]","[L]/[R]","[TRIANGLE]","[TRIANGLE]+[DOWN]","[SELECT]",
            "[LEFT]","[CROSS]","[CIRCLE]","[L]+[CIRCLE]","[R]+[SQUARE]","[L]+[SQUARE]","[SQUARE]","[START]"};
        static const char *const actions[]={"Steer or move the sight","Strafe left, right, up or down","Toggle Aim mode","Throttle","Boost / fire",
            "Brake","Hold for reverse thrust","Tap Auto Approach / hold cruise","Local Map","Select target","Clear target","Weapons / arming","Fire missile",
            "Use shield battery","Use repair cell","Ship menu"};
        for (unsigned i=0;i<sizeof(buttons)/sizeof(*buttons);i++) {
            int y=138+(int)i*22;
            text_at(v,493,y,buttons[i],8,ice);
            text_at(v,583,y,actions[i],8,paper);
        }
        text_at(v,43,419,"DOCK CONTROLS",10,amber);
        text_at(v,43,440,"[LS] cursor / [DPAD] snap",8,paper);
        text_at(v,43,460,"Hold [CROSS] to confirm",8,paper);
        text_at(v,43,480,"[CIRCLE] back / [START] ship menu",8,paper);
        text_at(v,29,505,"[CIRCLE]  main menu",9,ice);
    } else if (menu->page==TITLE_CONFIRM_DELETE || menu->page==TITLE_CONFIRM_RETURN) {
        bool deleting=menu->page==TITLE_CONFIRM_DELETE;
        char heading[40];
        if (deleting) snprintf(heading,sizeof(heading),"DELETE SLOT %u?",menu->slot+1);
        text_at(v,43,106,deleting ? heading : "RETURN TO MAIN MENU?",12,amber);
        title_row(v,153,"Cancel",!menu->confirm,!menu->confirm ? ice : paper);
        title_row(v,207,deleting ? "Delete saved game" : "Return to main menu",
                  menu->confirm,menu->confirm ? ice : paper);
        text_at(v,493,155,deleting ? "This deletes the saved game in this slot." :
                "Unfinished flight progress will be lost.",9,paper);
        text_at(v,29,505,"[DPAD]  choose    [CROSS]  confirm    [CIRCLE]  cancel",9,ice);
    } else {
        const char *heading=menu->page==TITLE_NEW_SLOT ? "NEW GAME" :
                            menu->page==TITLE_LOAD_SLOT ? "LOAD GAME" : "DELETE SAVED GAME";
        text_at(v,43,106,heading,12,amber);
        for (unsigned i=0;i<SAVE_SLOTS;i++) {
            char row[48];
            snprintf(row,sizeof(row),"Slot %u   %s",i+1,save_stage(menu->slots[i]));
            title_row(v,153+54*(int)i,row,i==menu->slot,i==menu->slot ? ice : paper);
        }
        SaveInfo selected=menu->slots[menu->slot];
        overlay_save_details(v,selected,135);
        if (menu->page==TITLE_NEW_SLOT)
            text_at(v,493,274,"Select an empty slot for a new campaign.",9,muted);
        else text_at(v,493,274,"Campaigns autosave at the dock.",9,muted);
        text_at(v,29,505,"[DPAD]  select slot    [CROSS]  open    [CIRCLE]  back",9,ice);
    }
    if (menu->notice) text_at(v,43,445,menu->notice,9,amber);
}

static void draw(const View *v, const Game *g) {
    if (g->cinematic.id!=SCENE_NONE) {
        cinematic(v,g);
        return;
    }
    if (g->system_map) { system_map(v,g); return; }
    if (g->screen==BERTH || g->screen==DEBRIEF) {
        blit(v,"space",0,0,WIDTH,HEIGHT);
        if (g->screen==DEBRIEF || g->station_page==STATION_OPS) flight_operations(v,g);
        else if (g->station_page==STATION_HUB && dock_mode(v)) flight_operations(v,g);
        else if (g->station_page==STATION_HUB) station_directory(v,g);
        else if (g->station_page==STATION_CONTRACTS) station_contracts(v,g);
        else if (g->station_page==STATION_MINING && g->mining.tab==MINING_CONTRACTS && (dock_mode(v) || g->tow_board))
            station_contracts(v,g);
        else if (g->station_page==STATION_MINING) mining_station(v,g);
        else berth(v,g);
    } else {
        flight(v,g);
    }
    if (g->screen==PAUSE || g->screen==LOST || g->screen==DEBRIEF) modal(v,g);
}

static void overlay_row(const View *v,int x,int y,int width,const char *label,bool selected) {
    blit(v,selected ? "focus" : "row",x,y,width,34);
    text_at(v,x+12,y+4,label,9,selected ? ice : paper);
}

static const char *overlay_vessel(const Game *g) {
    return g->stage==TUG ? g->tow_contract ? "Yard Lorry" : "Port Tug" : mining_hulls[g->mining.ship].name;
}

static const char *const cargo_icons[]={"ore_ferrite","ore_cobalt","ore_silicate","ore_copper","ore_iridium"};

static const char *cargo_item_label(unsigned item) {
    const QuarryRock *material=cargo_material(item);
    return material ? material->material : items[item-MINING_ROCKS].name;
}

static void cargo_grid(const View *v,const Game *g,MiningShip ship,int x,int y,int size,int gap,
                       unsigned selected,DockAction action,bool empty_targets) {
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,ship,slots);
    static const char *const gear_labels[]={
        [PULSE]="PLS",[NEEDLE]="NDL",[FIELD_SHIELD]="SHD",[COURIER_DRIVE]="DRV",
        [KITE]="KTE",[SURVEY_WEAPON]="SRV",[DEEP_CUT_WEAPON]="CUT"
    };
    for (unsigned i=0;i<CARGO_SLOTS;i++) {
        int left=x+(size+gap)*(int)(i%CARGO_COLUMNS),top=y+(size+gap)*(int)(i/CARGO_COLUMNS);
        CargoStack stack=slots[i];
        blit(v,selected==i ? "focus" : "row",left,top,size,size);
        if (action!=DOCK_NONE && (stack.quantity || empty_targets))
            dock_target(v,left,top,size,size,action,(int)i);
        if (!stack.quantity) continue;
        if (stack.item<MINING_ROCKS) blit(v,cargo_icons[stack.item],left+2,top+2,size-7,size-7);
        else if (stack.item>=REFINED_FIRST) {
            static const char *labels[]={"PLT","WIR","GLS"};
            text_at(v,left+(size-24)/2,top+6,labels[stack.item-REFINED_FIRST],8,ice);
        } else text_at(v,left+(size-24)/2,top+6,gear_labels[stack.item-MINING_ROCKS],8,ice);
        char quantity[12];
        snprintf(quantity,sizeof(quantity),"%u",stack.quantity);
        text_at(v,left+size-4-7*(int)strlen(quantity),top+size-17,quantity,7,paper);
    }
}

static void overlay_cargo_details(const View *v,const Game *g,const Overlay *overlay,MiningShip source,int x,int top) {
    CargoStack stack=cargo_ship_stack(g,source,overlay->cargo_slot);
    if (!stack.quantity) return;
    bool ore=cargo_material(stack.item)!=NULL;
    char line[80];
    text_field(v,x,top,280,cargo_item_label(stack.item),11,ice);
    if (ore) snprintf(line,sizeof(line),"%u units   /   %u kg",stack.quantity,
                      stack.quantity*cargo_material(stack.item)->unit_kg);
    else snprintf(line,sizeof(line),"%u aboard   /   Spare equipment",stack.quantity);
    text_at(v,x,top+27,line,8,paper);
    bool discardable=cargo_can_discard(g,stack);
    if (!discardable)
        text_at(v,x,top+48,ore ? "Reserved for contract" : "Standard equipment",8,amber);
    int y=top+76;
    switch (overlay->page) {
        case OVERLAY_CARGO_ACTIONS:
            if (dock_mode(v)) {
                dock_button(v,x,y,90,31,"Move",DOCK_CARGO_ACTION,OVERLAY_CARGO_MOVE);
                dock_button(v,x+96,y,90,31,"Details",DOCK_CARGO_ACTION,OVERLAY_CARGO_DETAILS);
                if (g->screen==BERTH && discardable)
                    dock_button(v,x+192,y,90,31,"Discard",DOCK_CARGO_ACTION,OVERLAY_CARGO_DISCARD);
                if (g->screen==BERTH && (ore || stack.item!=MINING_ROCKS+PULSE)) {
                    for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++) {
                        if (ship==source || !mining_owns_ship(g,ship)) continue;
                        dock_button(v,x,y+41,181,31,"Move to another ship",DOCK_CARGO_ACTION,OVERLAY_CARGO_DESTINATION);
                        break;
                    }
                }
            } else text_at(v,x,y,"[CROSS] Move    [SQUARE] Details",8,ice);
            break;
        case OVERLAY_CARGO_DETAILS:
            if (ore) {
                const QuarryRock *item=cargo_material(stack.item);
                snprintf(line,sizeof(line),"%u kg each   /   %d cr each",item->unit_kg,item->ore_value);
                text_at(v,x,y,line,8,paper);
            } else {
                const Item *part=&items[stack.item-MINING_ROCKS];
                if (part->slot==WEAPON) snprintf(line,sizeof(line),"Class %u weapon hardpoint",part->grade);
                else snprintf(line,sizeof(line),"%s system",part->slot==SHIELD ? "Shield" : "Drive");
                text_at(v,x,y,line,8,paper);
                text_at(v,x,y+22,"Equip at the Outfitter.",8,muted);
            }
            break;
        case OVERLAY_CARGO_MOVE:
            text_at(v,x,y,dock_mode(v) ? "Hold [CROSS] on a slot to move." : "[DPAD] Slot   [CROSS] Move here",8,ice);
            break;
        case OVERLAY_CARGO_DISCARD:
            text_at(v,x,y,"Discard this entire stack?",8,amber);
            if (discardable) dock_button(v,x,y+25,195,31,"Discard stack",DOCK_ACCEPT,0);
            break;
        case OVERLAY_CARGO_DESTINATION:
        case OVERLAY_CARGO_TRANSFER: {
            unsigned limit=overlay_cargo_limit(overlay,g);
            MiningShip ship=overlay->cargo_destination;
            if (ore) snprintf(line,sizeof(line),"%s  /  %u kg free",mining_hulls[ship].name,cargo_free_kg(g,ship));
            else snprintf(line,sizeof(line),"%s",mining_hulls[ship].name);
            text_field(v,x,y,282,line,8,paper);
            if (overlay->page==OVERLAY_CARGO_TRANSFER)
                snprintf(line,sizeof(line),"Quantity %u  /  %u",overlay->cargo_quantity,limit);
            else if (ore) snprintf(line,sizeof(line),"Room for %u units",limit);
            else snprintf(line,sizeof(line),"%s",limit ? "Ready to transfer" : "Ship already owns this part");
            text_at(v,x,y+23,line,8,limit ? ice : amber);
            if (overlay->page==OVERLAY_CARGO_DESTINATION) {
                dock_button(v,x,y+45,81,28,"Previous",DOCK_CARGO_SHIP,-1);
                dock_button(v,x+87,y+45,66,28,"Next",DOCK_CARGO_SHIP,1);
                if (limit) dock_button(v,x+159,y+45,118,28,"Set quantity",DOCK_ACCEPT,0);
            } else {
                if (overlay->cargo_quantity>1) dock_button(v,x,y+45,55,28,"- 1",DOCK_LESS,0);
                if (overlay->cargo_quantity<limit) {
                    dock_button(v,x+61,y+45,55,28,"+ 1",DOCK_MORE,0);
                    dock_button(v,x+122,y+45,55,28,"Max",DOCK_ALTERNATE,0);
                }
                if (limit) dock_button(v,x+183,y+45,94,28,"Transfer",DOCK_ACCEPT,0);
            }
            break;
        }
        default: break;
    }
}

static void overlay_inventory(const View *v,const Game *g,const Overlay *overlay) {
    static const char *const supply_names[]={"Repair cells","Shield batteries","Kite ammunition"};
    int supplies[]={g->cells,g->batteries,g->rounds};
    char line[80];
    text_at(v,41,104,overlay_vessel(g),12,ice);
    if (g->stage==FREE_FLIGHT) {
        unsigned used=cargo_weight_kg(g,g->mining.ship),capacity=cargo_capacity_kg(g->mining.ship);
        snprintf(line,sizeof(line),"CARGO HOLD   %u / %u kg",used,capacity);
        text_at(v,41,134,line,9,amber);
        meter(v,41,154,390,(float)used/capacity,"amber");
    } else text_at(v,41,134,g->salvage ? "CARGO HOLD   /   Cargo seal aboard" : "CARGO HOLD",9,amber);
    unsigned selected=overlay->page==OVERLAY_LIST || (!dock_mode(v) && overlay->page==OVERLAY_CARGO_MOVE) ?
                      overlay->rows[OVERLAY_INVENTORY] : overlay->cargo_slot;
    bool moving=overlay->page==OVERLAY_CARGO_MOVE;
    DockAction action=moving ? DOCK_CARGO_MOVE : overlay->page==OVERLAY_LIST ? DOCK_CARGO : DOCK_NONE;
    cargo_grid(v,g,g->mining.ship,39,171,58,7,selected,action,moving);
    text_at(v,41,368,"SUPPLIES",9,amber);
    for (unsigned i=0;i<3;i++) {
        int x=39+133*(int)i;
        blit(v,"row",x,384,126,56);
        text_at(v,x+5,390,supply_names[i],7,paper);
        snprintf(line,sizeof(line),"%d",supplies[i]);
        text_at(v,x+5,410,line,11,ice);
    }
    if (overlay->page!=OVERLAY_LIST) overlay_cargo_details(v,g,overlay,g->mining.ship,492,108);
    else {
        CargoStack stack=cargo_stack_at(g,overlay->rows[OVERLAY_INVENTORY]);
        if (!dock_mode(v) && stack.quantity) text_at(v,492,118,cargo_item_label(stack.item),12,ice);
        text_at(v,492,152,cargo_stack_count(g) ? "Select a stack to manage it." : "Cargo hold empty",9,muted);
    }
}

static const char *ship_role(MiningShip ship) {
    static const char *roles[]={"Courier","Light miner","Heavy miner"};
    return roles[ship];
}

static void ship_preview_model(const View *v,MiningShip ship,const ShipFit *fit,Lens display) {
    const Camera camera={.origin={0,53,-113},.forward=forward(0,-.43f),
        .right=right_axis(0),.up=up_axis(0,-.43f)};
    Game preview={.mining={.ship=ship}};
    preview.attitude=attitude_at(2.25f,-.08f);
    fleet_apply_fit(&preview,fit);
    mesh_scene_clear(v->scene);
    mesh_draw(v->scene,SHIPYARD_BAY_MESH,camera,display,vec(0,0,0),0,0,0,1);
    preview.position.y=.9f*sinf((float)(SDL_GetTicks()%4200)*.001495997f);
    Vec aim=add(preview.position,scale(preview.attitude.forward,400));
    mesh_draw_player(v->scene,camera,display,&preview,1,aim);
    present_mesh_layer(v,v->mesh_layer);
}

static unsigned ship_speed(MiningShip ship,const ShipFit *fit) {
    return (unsigned)(ship==COURIER_SHIP ? items[fit->loadout[DRIVE]].power : mining_hulls[ship].speed);
}

static const char *ship_equipment(MiningShip ship,const ShipFit *fit) {
    if (ship==COURIER_SHIP) return "3 weapon mounts";
    return fit->laser==NO_MINING_LASER ? "No mining laser fitted" : mining_tools[fit->laser].name;
}

static const Lens dock_hangar={217,127,182,123,46,311,241};
static const Lens outfitter_hangar={240,96,96,163,72,317,127};

static void fit_line(const View *v,int x,int y,const char *label,const char *value) {
    text_field(v,x,y,107,label,8,muted);
    text_field(v,x+115,y,165,value,8,paper);
}

static void fitted_equipment(const View *v,MiningShip ship,const ShipFit *fit,int top) {
    const bool cutter=ship==COURIER_SHIP;
    static const char *names[]={"Port","Starboard","Center"};
    static const Slot mounts[]={WEAPON,STARBOARD,CENTER};
    for (int i=0;i<GUN_COUNT;i++) {
        ItemId id=fit->loadout[mounts[i]];
        fit_line(v,650,top,names[i],id==EMPTY ? "Empty" : items[id].name);
        top+=24;
    }
    fit_line(v,650,top,"Shield",items[fit->loadout[SHIELD]].name);
    fit_line(v,650,top+24,"Drive",cutter ? items[fit->loadout[DRIVE]].name : "Standard mining drive");
}

static void fleet_panel(const View *v,const Game *g,const Overlay *overlay) {
    char line[52];
    text_at(v,34,107,"OWNED SHIPS",9,amber);
    int y=141;
    for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++) {
        if (!mining_owns_ship(g,ship)) continue;
        const bool selected=ship==overlay->service_ship;
        blit(v,selected ? "focus" : "row",28,y,197,58);
        if (overlay->page==OVERLAY_LIST || overlay->page==OVERLAY_FLEET_CARGO)
            dock_target(v,28,y,197,58,DOCK_SHIP,ship);
        text_at(v,39,y+6,mining_hulls[ship].name,9,selected ? ice : paper);
        snprintf(line,sizeof(line),"%s  /  %s",ship_role(ship),g->mining.ship==ship ? "Aboard" : "Owned");
        text_at(v,39,y+32,line,7,muted);
        y+=66;
    }

    const DockTarget *hover=dock_mode(v) ? dock_hover(v->dock) : NULL;
    const MiningShip ship=hover && hover->action==DOCK_SHIP ? (MiningShip)hover->id : overlay->service_ship;
    const ShipFit fit=fleet_fit(g,ship);
    ship_preview_model(v,ship,&fit,dock_hangar);
    text_at(v,650,107,mining_hulls[ship].name,12,ice);
    snprintf(line,sizeof(line),"%s  /  Hull %.0f%%",ship_role(ship),fit.hull);
    text_at(v,650,138,line,8,muted);
    unsigned capacity=cargo_capacity_kg(ship),used=cargo_weight_kg(g,ship);
    snprintf(line,sizeof(line),"Cargo   %u / %u kg",used,capacity);
    text_at(v,650,171,line,9,paper);
    meter(v,650,196,274,(float)used/capacity,"amber");

    const bool cargo=overlay->page!=OVERLAY_LIST;
    if (overlay->page==OVERLAY_FLEET_CARGO || overlay->page==OVERLAY_CARGO_MOVE) {
        bool moving=overlay->page==OVERLAY_CARGO_MOVE;
        cargo_grid(v,g,ship,650,210,41,5,overlay->cargo_slot,moving ? DOCK_CARGO_MOVE : DOCK_CARGO,moving);
        if (moving) text_at(v,650,356,"Hold [CROSS] on a slot to move.",8,ice);
    } else if (cargo) {
        overlay_cargo_details(v,g,overlay,ship,650,211);
    } else {
        text_at(v,650,217,"FITTED EQUIPMENT",9,amber);
        fitted_equipment(v,ship,&fit,244);
    }

    if (overlay->page!=OVERLAY_LIST && overlay->page!=OVERLAY_FLEET_CARGO) return;
    if (ship!=overlay->service_ship) {
        text_at(v,650,423,"Tap [CROSS] to select this ship",8,ice);
    } else {
        dock_button(v,644,373,280,31,cargo ? "Show fittings" : "View cargo",DOCK_ALTERNATE,0);
        if (ship!=g->mining.ship) dock_button(v,644,414,280,42,"Board ship / free",DOCK_ACCEPT,ship);
        else text_at(v,650,425,"Aboard",9,ice);
    }
}

static void exchange_panels(const View *v,const Game *g,const char *service,const char *stock);
static void shop_stock_row(const View *v,int x,int y,const char *name,const char *detail,const char *icon,
                           bool selected,DockAction action,int id);

static void shipyard_spec(const View *v,int x,int y,const char *label,const char *value) {
    text_field(v,x,y,126,label,8,muted);
    text_field(v,x+134,y,149,value,9,paper);
}

static void shipyard_stock_list(const View *v,const Game *g,MiningShip selected) {
    int y=134;
    for (MiningShip ship=COURIER_SHIP;ship<MINING_SHIP_COUNT;ship++) {
        if (!shipyard_stocks(g->docked_at,ship)) continue;
        char line[52];
        if (mining_owns_ship(g,ship))
            snprintf(line,sizeof(line),ship==g->mining.ship ? "Aboard" : "Owned / Board in Fleet");
        else snprintf(line,sizeof(line),"%s  /  %d cr",ship_role(ship),mining_hulls[ship].price);
        shop_stock_row(v,662,y,mining_hulls[ship].name,line,"site_shipyard",selected==ship,DOCK_SHIP,ship);
        y+=55;
    }
}

static void exchange_row(const View *v,int x,int y,int width,unsigned id,
                         const char *label,const char *result,int result_width,bool available,bool moved) {
    blit(v,moved ? "focus" : "row",x,y,width,32);
    text_field(v,x+9,y+6,width-result_width-18,label,8,available ? paper : muted);
    text_field(v,x+width-result_width,y+6,result_width-6,result,8,moved ? ice : muted);
    if (available) dock_target(v,x,y,width,32,DOCK_EXCHANGE,id);
}

static void ship_exchange_panel(const View *v,const Game *g,const Overlay *overlay) {
    MiningShip ship=overlay->service_ship;
    FleetExchange quote;
    if (!fleet_exchange_preview(g,ship,overlay->exchange,&quote)) return;
    exchange_panels(v,g,"SHIPYARD","CARGO TRANSFER");
    char line[64],result[48];
    text_field(v,31,134,267,mining_hulls[g->mining.ship].name,12,ice);
    text_at(v,31,161,"TRADE-IN EQUIPMENT",8,muted);
    int y=184;
    for (ItemId item=PULSE;item<ITEM_COUNT;item++) {
        unsigned bit=1u<<item;
        if (!(g->owned&bit) || items[item].price<=0) continue;
        bool moved=(quote.gear_available&overlay->exchange.gear&bit)!=0;
        bool sold=(overlay->exchange.sell_gear&bit)!=0;
        exchange_row(v,31,y,267,item,items[item].name,moved ? "Hold" : sold ? "Sell" : "Store",59,true,moved);
        y+=35;
    }
    if (y==184) text_at(v,31,y,"No upgrades",8,muted);

    snprintf(line,sizeof(line),"%u / %u kg on new ship",quote.cargo_kg,cargo_capacity_kg(ship));
    text_field(v,662,136,267,line,9,paper);
    y=164;
    const CargoHold *hold=&g->mining.hold[g->mining.ship];
    for (unsigned ore=0;ore<MINING_ROCKS;ore++) {
        unsigned count=hold->ore[ore], kept=quote.destination_hold.ore[ore];
        if (!count) continue;
        const unsigned bit=1u<<ore;
        snprintf(line,sizeof(line),"%s  x%u",quarry_rocks[ore].material,count);
        if (cargo_reserved(g,ore))
            snprintf(result,sizeof(result),"%s",kept==count ? "Contract cargo" : "Needs more room");
        else if (kept==count) snprintf(result,sizeof(result),"Move %u",kept);
        else if (!kept) snprintf(result,sizeof(result),"Store %u",count);
        else snprintf(result,sizeof(result),"Move %u / Store %u",kept,count-kept);
        exchange_row(v,662,y,267,ITEM_COUNT+ore,line,result,145,(quote.cargo_available&bit)!=0,kept>0);
        y+=39;
    }
    if (y==164) text_at(v,662,y,"Cargo hold empty",9,muted);

    text_at(v,339,104,"EXCHANGE",10,amber);
    text_field(v,339,130,280,mining_hulls[ship].name,13,ice);
    const char *names[]={"Port","Starboard","Center","Shield","Drive"};
    const Slot slots[]={WEAPON,STARBOARD,CENTER,SHIELD,DRIVE};
    for (unsigned i=0;i<5;i++) {
        ItemId item=quote.destination.loadout[slots[i]];
        const char *part=i==4 && ship!=COURIER_SHIP ? "Mining drive" : item==EMPTY ? "Empty" : items[item].name;
        shipyard_spec(v,339,158+20*(int)i,names[i],part);
    }
    snprintf(line,sizeof(line),"%d cr",mining_hulls[ship].price);
    shipyard_spec(v,339,260,"Ship price",line);
    snprintf(line,sizeof(line),"%d cr",quote.hull_credit);
    shipyard_spec(v,339,280,"Trade-in credit",line);
    snprintf(line,sizeof(line),"%d cr",quote.gear_credit);
    shipyard_spec(v,339,300,"Gear sold",line);
    snprintf(line,sizeof(line),"%d cr",quote.balance);
    shipyard_spec(v,339,320,"Balance after",line);
    snprintf(line,sizeof(line),"%s  %d cr",quote.total>=0 ? "You pay" : "You receive",
             quote.total>=0 ? quote.total : -quote.total);
    text_field(v,339,342,280,line,10,amber);
    if (quote.affordable && !quote.reserved_blocked && !quote.storage_blocked)
        dock_button(v,339,375,271,34,"Complete exchange",DOCK_ACCEPT,ship);
    else text_field(v,339,382,280,quote.reserved_blocked ? "Contract cargo won't fit." :
                    quote.storage_blocked ? "Storage limit reached." : "Insufficient credits.",9,muted);
    text_at(v,31,441,"Select where each item goes. Gear in the hold keeps the factory fit. Overflow goes to Storage.",8,paper);
}

static void shipyard_panel(const View *v,const Game *g,const Overlay *overlay) {
    if (overlay->page==OVERLAY_SHIP_PURCHASE) {
        ship_exchange_panel(v,g,overlay);
        return;
    }
    exchange_panels(v,g,"SHIPYARD","DEALER");
    MiningShip ship=overlay->service_ship,aboard=g->mining.ship;
    shipyard_stock_list(v,g,ship);
    const ShipFit fit=fleet_factory(ship);
    ship_preview_model(v,ship,&fit,outfitter_hangar);

    char line[64];
    text_field(v,31,134,267,mining_hulls[aboard].name,12,ice);
    snprintf(line,sizeof(line),"%s  /  Aboard",ship_role(aboard));
    text_at(v,31,164,line,9,muted);
    snprintf(line,sizeof(line),"%u / %u kg in hold",cargo_weight_kg(g,aboard),cargo_capacity_kg(aboard));
    text_at(v,31,211,line,9,paper);
    cargo_grid(v,g,aboard,31,246,41,4,CARGO_SLOTS,DOCK_NONE,false);

    text_at(v,339,104,"SHIP PREVIEW",10,amber);
    text_field(v,339,238,280,mining_hulls[ship].name,13,ice);
    snprintf(line,sizeof(line),"%u kg",cargo_capacity_kg(ship));
    shipyard_spec(v,339,273,"Cargo capacity",line);
    snprintf(line,sizeof(line),"%u m/s",ship_speed(ship,&fit));
    shipyard_spec(v,339,291,"Top speed",line);
    snprintf(line,sizeof(line),"%.0f",items[fit.loadout[SHIELD]].power);
    shipyard_spec(v,339,309,"Shield capacity",line);
    shipyard_spec(v,339,327,"Factory fit",ship_equipment(ship,&fit));
    snprintf(line,sizeof(line),"Price  %d cr",mining_hulls[ship].price);
    text_at(v,339,348,line,10,amber);
    if (mining_owns_ship(g,ship))
        text_at(v,339,382,ship==aboard ? "Aboard" : "Owned / Board in Fleet",9,muted);
    else if (overlay->page==OVERLAY_SHIP_BUY) {
        int balance=g->credits-mining_hulls[ship].price;
        if (balance>=0) {
            snprintf(line,sizeof(line),"Balance after purchase  %d cr",balance);
            text_at(v,31,441,line,9,paper);
            dock_button(v,339,375,271,34,"Confirm purchase",DOCK_ACCEPT,ship);
        } else text_at(v,339,382,"Insufficient credits.",9,muted);
    } else {
        dock_button(v,339,375,133,34,"Buy for Fleet",DOCK_ALTERNATE,ship);
        dock_button(v,482,375,128,34,"Trade in",DOCK_ACCEPT,ship);
    }
    if (overlay->notice) text_field(v,31,461,890,overlay->notice,8,amber);
}

static void draw_ship_service(const View *v,const Game *g,const Overlay *overlay) {
    if (overlay->service==DOCK_SHIPYARD) {
        shipyard_panel(v,g,overlay);
        return;
    }
    blit(v,"space",0,0,WIDTH,HEIGHT);
    char heading[64];
    snprintf(heading,sizeof(heading),"%s  /  FLEET",system_site(g,g->docked_at).name);
    station_header(v,g,heading);
    blit(v,"tray",18,90,219,394);
    blit(v,"details",632,90,310,394);
    fleet_panel(v,g,overlay);
    if (overlay->notice) text_field(v,650,463,280,overlay->notice,8,amber);
}

static void exchange_panels(const View *v,const Game *g,const char *service,const char *stock) {
    char heading[64];
    snprintf(heading,sizeof(heading),"%s  /  %s",system_site(g,g->docked_at).name,service);
    blit(v,"space",0,0,WIDTH,HEIGHT);
    station_header(v,g,heading);
    blit(v,"tray",18,99,294,329);
    blit(v,"details",321,99,318,329);
    blit(v,"tray",650,99,292,329);
    blit(v,"details",18,433,924,50);
    text_at(v,31,104,"YOUR SHIP",10,amber);
    text_at(v,662,104,stock,10,amber);
}

static void draw_equipment_bench(const View *v,const Game *g,const OutfitBench *bench) {
    exchange_panels(v,g,"OUTFITTER","COMPATIBLE IN HOLD");
    const char *action=bench->category==BENCH_SUPPLIES ? "SUPPLY COUNTS" : "FITTING";
    text_at(v,339,104,action,10,amber);
    text_at(v,670,58,overlay_vessel(g),9,muted);
    const ShipFit fit=fleet_fit(g,g->mining.ship);
    ship_preview_model(v,g->mining.ship,&fit,outfitter_hangar);

    ItemId selected=outfitter_bench_part(bench,g);
    const Item *spec=selected==EMPTY ? NULL : &items[selected];
    char line[80];
    if (bench->category==BENCH_SUPPLIES) {
        text_at(v,339,248,dealer_label(bench->id),12,ice);
        unsigned carried=outfitter_supply_count(g,bench->id);
        snprintf(line,sizeof(line),"%u aboard",carried);
        text_at(v,339,274,line,9,paper);
    } else if (spec) {
        text_at(v,339,246,spec->name,12,ice);
        {
            if (spec->slot==WEAPON) {
                MiningLaser laser=mining_weapon_type(selected);
                if (laser!=NO_MINING_LASER) {
                    snprintf(line,sizeof(line),"Class %u   /   Mining %.0f m   /   Combat %.0f m, %.0f DPS",
                             spec->grade,mining_tools[laser].range,spec->range,spec->power);
                } else if (selected==KITE) {
                    snprintf(line,sizeof(line),"Class %u   /   Lock %.0f m   /   %.1f s flight   /   %.0f damage",
                             spec->grade,spec->range,KITE_FLIGHT_SECONDS,spec->power);
                } else snprintf(line,sizeof(line),"Class %u   /   %.0f m range   /   %.0f damage",
                                spec->grade,spec->range,spec->power);
            } else snprintf(line,sizeof(line),spec->slot==SHIELD ? "%.0f shield capacity" : "%.0f m/s top speed",spec->power);
            text_at(v,31,442,line,9,paper);
        }
    } else text_at(v,339,248,"Empty hardpoint",12,ice);

    if (bench->notice) text_at(v,31,462,bench->notice,8,amber);

    BenchControl controls[BENCH_MAX_CONTROLS];
    unsigned count=outfitter_bench_controls(bench,g,controls);
    if (bench->category!=BENCH_SUPPLIES) {
        bool compatible=false;
        for (unsigned i=0;i<count;i++) if (controls[i].kind==BENCH_SPARE) compatible=true;
        if (!compatible) text_at(v,664,139,"No spare parts aboard",8,muted);
    }
    int hover=dock_mode(v) ? -1 : outfitter_bench_hover(bench,controls,count);
    for (unsigned i=0;i<count;i++) {
        const BenchControl *c=&controls[i];
        bool browse=c->kind==BENCH_FITTED || c->kind==BENCH_SPARE ||
                    c->kind==BENCH_CATEGORY || c->kind==BENCH_STORES;
        dock_target(v,c->x,c->y,c->w,c->h,browse ? DOCK_BENCH_SELECT : DOCK_BENCH,c->kind*256+c->id);
        bool active=(c->kind==BENCH_FITTED && c->id==bench->mount) ||
                    (bench->selection==c->kind && bench->id==c->id) ||
                    (c->kind==BENCH_CATEGORY && c->id==(unsigned)bench->category);
        bool highlighted=(int)i==hover;
        bool fits=bench->category==BENCH_WEAPONS && bench->selection==BENCH_SPARE && spec &&
                  c->kind==BENCH_FITTED && spec->grade<=hardpoint_class(c->id);
        blit(v,highlighted || active || fits || !browse ? "focus" : "row",c->x,c->y,c->w,c->h);
        SDL_Color color=highlighted || active || fits ? ice : paper;
        if (c->kind==BENCH_FITTED) {
            ItemId part=c->id<GUN_COUNT ? mounted_gun(g,(int)c->id) : g->loadout[c->id==GUN_COUNT ? SHIELD : DRIVE];
            if (c->id<GUN_COUNT)
                snprintf(line,sizeof(line),"%s C%u  %s",c->label,hardpoint_class(c->id),gun_short(part));
            else if (c->id==GUN_COUNT+1 && g->mining.ship!=COURIER_SHIP)
                snprintf(line,sizeof(line),"Drive / Mining drive");
            else snprintf(line,sizeof(line),"%s / %s",c->label,items[part].name);
            text_at(v,c->x+9,c->y+4,line,9,color);
            if (fits) text_at(v,c->x+c->w-48,c->y+6,"Fits",8,route_highlight);
        } else if (c->kind==BENCH_STORES) {
            text_at(v,c->x+10,c->y+3,c->label,10,color);
            snprintf(line,sizeof(line),"%u aboard",outfitter_supply_count(g,c->id));
            text_at(v,c->x+10,c->y+25,line,9,muted);
        } else if (c->kind==BENCH_SPARE) {
            if (bench->category==BENCH_SYSTEMS) snprintf(line,sizeof(line),"%s",c->label);
            else snprintf(line,sizeof(line),"%s  x%d",c->label,spare_guns(g,(ItemId)c->id));
            text_at(v,c->x+9,c->y+3,line,9,color);
        } else text_field(v,c->x+10,c->y+5,c->w-20,c->label,10,color);
    }
    if (bench->category==BENCH_WEAPONS && bench->selection==BENCH_SPARE &&
        spec && spec->grade>hardpoint_class(bench->mount))
        text_at(v,339,365,"Select a highlighted hardpoint.",8,amber);
}

typedef struct {
    const char *heading,*name,*icon,*detail,*secondary,*total,*confirm,*block;
    unsigned quantity,limit;
} TradeQuote;

static void shop_stock_row(const View *v,int x,int y,const char *name,const char *detail,const char *icon,
                           bool selected,DockAction action,int id) {
    blit(v,selected ? "focus" : "row",x,y,267,49);
    int left=x+10;
    if (icon) {
        blit(v,icon,x+8,y+7,34,34);
        left=x+48;
    }
    text_field(v,left,y+1,x+256-left,name,10,selected ? ice : paper);
    text_field(v,left,y+24,x+256-left,detail,8,muted);
    if (action!=DOCK_NONE) dock_target(v,x,y,267,49,action,id);
}

static void shop_footer(const View *v,const char *notice) {
    text_at(v,31,441,"Select from the dealer to buy, or your ship to sell.",9,paper);
    if (notice) text_field(v,31,461,890,notice,8,amber);
}

static unsigned shop_quantity(unsigned quantity,unsigned limit) {
    return limit ? (unsigned)clamp((float)quantity,1,(float)limit) : 0;
}

static void draw_trade_quote(const View *v,const TradeQuote *quote) {
    text_at(v,339,104,quote->heading,10,amber);
    int x=quote->icon ? 410 : 339;
    if (quote->icon) blit(v,quote->icon,339,151,60,60);
    text_field(v,x,146,622-x,quote->name,14,ice);
    text_field(v,x,180,622-x,quote->detail,8,paper);
    if (quote->secondary) text_field(v,x,200,622-x,quote->secondary,8,muted);
    char line[48];
    snprintf(line,sizeof(line),"Quantity   %u / %u",quote->quantity,quote->limit);
    text_at(v,339,237,line,10,paper);
    meter(v,350,278,263,quote->limit ? (float)quote->quantity/quote->limit : 0,"ice");
    if (quote->limit>1) {
        for (int i=0;i<9;i++)
            dock_target(v,350+29*i,268,29,25,DOCK_SHOP_QUANTITY,i+2);
        if (quote->quantity>1) dock_button(v,339,301,71,28,"- 1",DOCK_SHOP_QUANTITY,-1);
        if (quote->quantity<quote->limit) dock_button(v,418,301,71,28,"+ 1",DOCK_SHOP_QUANTITY,1);
        dock_button(v,539,301,71,28,"Max",DOCK_SHOP_QUANTITY,0);
    }
    text_field(v,339,342,283,quote->total,10,amber);
    if (quote->quantity) dock_button(v,339,375,271,34,quote->confirm,DOCK_ACCEPT,0);
    else if (quote->block) text_field(v,339,382,282,quote->block,9,muted);
}

static const char *storage_label(unsigned item) {
    const char *supplies[]={"Repair cell","Shield battery","Kite round"};
    return item<STORAGE_REPAIR ? cargo_item_label(item) : supplies[item-STORAGE_REPAIR];
}

static void draw_station_storage(const View *v,const Game *g,const Overlay *overlay) {
    exchange_panels(v,g,"STATION STORAGE","SHARED STORAGE");
    const int stride=CARGO_SLOTS+3;
    unsigned selection=overlay->storage_selection;
    bool withdraw=overlay->storage_withdraw;
    cargo_grid(v,g,g->mining.ship,31,138,41,4,withdraw ? CARGO_SLOTS : selection,DOCK_STORAGE_ITEM,false);
    for (unsigned i=0;i<3;i++) {
        unsigned slot=CARGO_SLOTS+i;
        CargoStack supply=storage_source(g,false,slot);
        int y=285+(int)i*35;
        char count[20];
        snprintf(count,sizeof(count),"%u aboard",supply.quantity);
        blit(v,!withdraw && selection==slot ? "focus" : "row",31,y,267,30);
        text_field(v,40,y+5,150,storage_label(supply.item),8,paper);
        text_at(v,207,y+5,count,8,muted);
        if (supply.quantity) dock_target(v,31,y,267,30,DOCK_STORAGE_ITEM,(int)slot);
    }
    int y=133;
    for (unsigned item=0;item<STORAGE_ITEMS;item++) {
        unsigned count=g->station_storage[item];
        if (!count) continue;
        char amount[14];
        snprintf(amount,sizeof(amount),"%u",count);
        blit(v,withdraw && selection==item ? "focus" : "row",662,y,267,20);
        text_field(v,670,y,162,storage_label(item),8,paper);
        text_field(v,832,y,88,amount,8,ice);
        dock_target(v,662,y,267,20,DOCK_STORAGE_ITEM,stride+(int)item);
        y+=20;
    }
    if (y==133) text_at(v,669,138,"Storage is empty.",9,muted);
    CargoStack stack=storage_source(g,withdraw,selection);
    if (stack.quantity) {
        unsigned limit=storage_transfer_limit(g,withdraw,selection);
        const char *block=withdraw ? "No room for this item aboard." :
            stack.item<MINING_ROCKS && cargo_reserved(g,stack.item) ? "Reserved for a contract." :
            stack.item>=MINING_ROCKS && stack.item<REFINED_FIRST && items[stack.item-MINING_ROCKS].price<=0 ?
            "Standard equipment stays aboard." : "Storage limit reached.";
        TradeQuote quote={.heading=withdraw ? "WITHDRAW" : "DEPOSIT",.name=storage_label(stack.item),
                          .detail=withdraw ? "Move to your ship" : "Available at any station",
                          .total="",.confirm=withdraw ? "Withdraw" : "Store",.block=block,
                          .quantity=shop_quantity(overlay->storage_quantity,limit),.limit=limit};
        draw_trade_quote(v,&quote);
    }
    text_at(v,31,441,"Select an item aboard or in shared storage.",9,paper);
    if (overlay->notice) text_at(v,31,462,overlay->notice,8,amber);
}

static void draw_commodity_trader(const View *v,const Game *g,const Overlay *overlay) {
    const CommodityDesk *desk=&overlay->commodity;
    exchange_panels(v,g,"COMMODITY TRADER","DEALER");
    char line[80];
    snprintf(line,sizeof(line),"%s   /   %u kg free",overlay_vessel(g),cargo_free_kg(g,g->mining.ship));
    text_at(v,31,62,line,9,ice);

    cargo_grid(v,g,g->mining.ship,31,138,41,4,desk->buy ? CARGO_SLOTS : desk->slot,
               DOCK_TRADER_SLOT,false);
    bool kiln=g->docked_at==MAP_KILN;
    for (unsigned row=0;row<REFINED_COUNT;row++) {
        unsigned ore=kiln ? REFINED_FIRST+row : mining_listing_rock(row);
        const QuarryRock *item=cargo_material(ore);
        snprintf(line,sizeof(line),"%d cr each",item->ore_value);
        shop_stock_row(v,662,134+55*(int)row,item->material,line,kiln ? NULL : cargo_icons[ore],
                       desk->ore==ore && desk->buy!=kiln,DOCK_COMMODITY,ore);
    }
    text_field(v,667,315,258,kiln ? "Select refined cargo to sell." : "Select cargo aboard to sell.",8,muted);

    CargoStack selected=cargo_stack_at(g,desk->slot);
    if (!desk->buy && selected.quantity && !cargo_material(selected.item)) {
        const char *reason=selected.item==MINING_ROCKS+PULSE ? "Standard equipment stays aboard." :
                           "Sell equipment at Arms & Supply.";
        const TradeQuote quote={.heading="SELL",.name=cargo_item_label(selected.item),
                                .detail="Spare equipment",.total="Total  0 cr",.block=reason};
        draw_trade_quote(v,&quote);
        shop_footer(v,desk->notice);
        return;
    }
    const QuarryRock *item=cargo_material(desk->ore);
    unsigned limit=overlay_commodity_limit(overlay,g),quantity=shop_quantity(desk->quantity,limit);
    char detail[50],total[50];
    snprintf(detail,sizeof(detail),"%d cr each / %u kg each",item->ore_value,item->unit_kg);
    snprintf(total,sizeof(total),"Total  %u cr   /   %u kg",quantity*(unsigned)item->ore_value,quantity*item->unit_kg);
    const char *block=desk->buy ? (g->credits<item->ore_value ? "Insufficient credits" :
                     "Not enough cargo space") : cargo_reserved(g,desk->ore) ? "Reserved for your contract" :
                     kiln && desk->ore<REFINED_FIRST ? "Kiln buys refined materials" : "None aboard";
    const TradeQuote quote={desk->buy ? "BUY" : "SELL",item->material,desk->ore<MINING_ROCKS ? cargo_icons[desk->ore] : NULL,detail,NULL,
                            total,desk->buy ? "Buy cargo" : "Sell cargo",block,quantity,limit};
    draw_trade_quote(v,&quote);
    shop_footer(v,desk->notice);
}

static void draw_dealer_hold(const View *v,const Game *g,const OutfitBench *shop) {
    CargoStack slots[CARGO_SLOTS];
    cargo_layout(g,g->mining.ship,slots);
    unsigned selected=CARGO_SLOTS;
    for (unsigned slot=0;slot<CARGO_SLOTS;slot++) {
        if (!slots[slot].quantity) continue;
        if ((shop->selection==BENCH_SPARE && slots[slot].item==MINING_ROCKS+shop->id) ||
            (shop->selection==BENCH_CARGO && slots[slot].item==shop->id)) selected=slot;
    }
    cargo_grid(v,g,g->mining.ship,31,138,41,4,selected,DOCK_DEALER_SLOT,false);
}

static void shop_supply_row(const View *v,int y,const char *label,const char *value,bool selected,
                            bool available,int id) {
    blit(v,selected ? "focus" : "row",31,y,267,32);
    text_field(v,40,y+6,150,label,9,selected ? ice : paper);
    text_field(v,202,y+6,84,value,8,muted);
    if (available) dock_target(v,31,y,267,32,DOCK_DEALER_ITEM,id);
}

static void draw_dealer_supplies(const View *v,const Game *g,const OutfitBench *shop) {
    char line[40];
    int left_y=280;
    if (shop->mission_store && (g->salvage || shop->selection==BENCH_SEAL)) {
        snprintf(line,sizeof(line),"%d aboard",g->salvage);
        shop_supply_row(v,left_y,"Cargo seal",line,shop->selection==BENCH_SEAL,
                        g->salvage!=0,BENCH_SEAL*256);
        left_y+=35;
    }
    for (unsigned id=SALE_CELL;id<=SALE_ROUND;id++) {
        unsigned carried=outfitter_supply_count(g,id);
        int y=55*(int)(id-SALE_CELL);
        snprintf(line,sizeof(line),"%u aboard",carried);
        shop_supply_row(v,left_y+35*(int)(id-SALE_CELL),dealer_label(id),line,
                        shop->selection==BENCH_STORES && shop->id==id,carried!=0,BENCH_STORES*256+id);
        bool assigned=shop->mission_store && g->stage==COLLECT && id==SALE_CELL;
        if (assigned) snprintf(line,sizeof(line),"Issued");
        else snprintf(line,sizeof(line),"%d cr each",dealer_price(id));
        shop_stock_row(v,662,134+y,dealer_label(id),line,NULL,shop->selection==BENCH_STORE_STOCK && shop->id==id,
                       DOCK_DEALER_ITEM,BENCH_STORE_STOCK*256+id);
    }
}

static void draw_dealer_equipment(const View *v,const Game *g,const OutfitBench *shop) {
    ItemId stock[2];
    unsigned count=outfitter_dealer_stock(g,shop->category,stock);
    for (unsigned i=0;i<count;i++) {
        ItemId item=stock[i];
        char price[32];
        snprintf(price,sizeof(price),"%d cr",items[item].price);
        shop_stock_row(v,662,134+55*(int)i,items[item].name,(g->owned&(1u<<item)) ? "Owned" : price,
                       NULL,shop->selection==BENCH_STOCK && shop->id==(unsigned)item,
                       DOCK_DEALER_ITEM,BENCH_STOCK*256+item);
    }
    if (shop->category==BENCH_SYSTEMS && (g->hull<cutter_spec.hull || shop->selection==BENCH_REPAIR))
        shop_stock_row(v,662,375,"Hull repair","Free",NULL,shop->selection==BENCH_REPAIR,
                       DOCK_DEALER_ITEM,BENCH_REPAIR*256);
}

static void draw_refinery(const View *v,const Game *g,const Overlay *overlay) {
    exchange_panels(v,g,"REFINERY","RECIPES");
    cargo_grid(v,g,g->mining.ship,31,138,41,4,CARGO_SLOTS,DOCK_NONE,false);
    unsigned selected=overlay->refine_recipe, limit=refinery_limit(g,selected);
    unsigned quantity=shop_quantity(overlay->refine_quantity,limit);
    const RefiningRecipe *recipe=&refining_recipes[selected];
    const QuarryRock *ore=&quarry_rocks[recipe->ore];
    char line[64];
    snprintf(line,sizeof(line),"%u / %u kg aboard",cargo_weight_kg(g,g->mining.ship),cargo_capacity_kg(g->mining.ship));
    text_at(v,31,62,line,9,ice);
    for (unsigned row=0;row<REFINED_COUNT;row++) {
        unsigned input=refining_recipes[row].ore;
        snprintf(line,sizeof(line),"3 %s / 2 refined",quarry_rocks[input].material);
        shop_stock_row(v,662,134+55*(int)row,refining_recipes[row].output.material,line,cargo_icons[input],
                       selected==row,DOCK_REFINE_RECIPE,row);
    }
    text_at(v,323,96,"REFINE",10,amber);
    text_at(v,323,136,recipe->output.material,11,ice);
    snprintf(line,sizeof(line),"Use %u %s",REFINE_INPUT*quantity,ore->material);
    text_at(v,323,176,line,9,paper);
    snprintf(line,sizeof(line),"Receive %u refined units",REFINE_OUTPUT*quantity);
    text_at(v,323,203,line,9,paper);
    unsigned weight=cargo_weight_kg(g,g->mining.ship);
    if (limit) weight-=quantity*(REFINE_INPUT*ore->unit_kg-REFINE_OUTPUT*recipe->output.unit_kg);
    snprintf(line,sizeof(line),"Hold after refining  %u kg",weight);
    text_at(v,323,235,line,8,paper);
    bool prepared=g->chapter_jobs==CHAPTER_TOWING && selected==0;
    if (prepared) {
        dock_button(v,323,371,272,37,"Review Breakwater Freight",DOCK_SERVICE,STATION_VISIT_CONTRACTS);
    } else if (limit) {
        dock_button(v,323,279,44,32,"-",DOCK_REFINE_QUANTITY,-1);
        dock_button(v,551,279,44,32,"+",DOCK_REFINE_QUANTITY,1);
        snprintf(line,sizeof(line),"%u / %u batches",quantity,limit);
        text_at(v,382,284,line,8,ice);
        dock_button(v,323,371,272,37,"Refine batch",DOCK_REFINE,0);
    } else text_field(v,323,371,292,cargo_reserved(g,recipe->ore) ? "Ore reserved for a contract." :
        cargo_material_count(g,g->mining.ship,recipe->ore)<REFINE_INPUT ? "Load at least 3 units of ore." :
        "Make room in your hold for the output.",8,amber);
    text_at(v,31,441,prepared ? "Two plates are ready to load onto the trailer." :
            "Choose a recipe and hold [CROSS] to refine.",9,paper);
    if (overlay->notice) text_at(v,31,461,overlay->notice,8,amber);
}

static void draw_kiln_delivery(const View *v,const Game *g,const Overlay *overlay) {
    blit(v,"space",0,0,WIDTH,HEIGHT);
    char heading[64],line[64];
    snprintf(heading,sizeof(heading),"%s  /  CONTRACTS",system_site(g,g->docked_at).name);
    station_header(v,g,heading);
    blit(v,"details",18,109,593,374);
    blit(v,"tray",632,109,310,374);
    text_at(v,39,130,"Kiln Depot delivery",14,ice);
    text_at(v,39,171,"Kiln needs materials to repair its loader.",9,paper);
    if (g->kiln_delivery==CONTRACT_PAID) {
        snprintf(line,sizeof(line),"Delivered %u Ferrite Plate and %u Copper Wire.",KILN_UNITS,KILN_UNITS);
        text_at(v,39,213,line,9,paper);
    } else {
        snprintf(line,sizeof(line),"Ferrite Plate aboard  %u / %u",
                 cargo_material_count(g,g->mining.ship,REFINED_FIRST),KILN_UNITS);
        text_at(v,39,213,line,9,paper);
        snprintf(line,sizeof(line),"Copper Wire aboard    %u / %u",
                 cargo_material_count(g,g->mining.ship,REFINED_FIRST+1),KILN_UNITS);
        text_at(v,39,244,line,9,paper);
    }
    snprintf(line,sizeof(line),"Payout  %u cr",KILN_PAYOUT);
    text_at(v,39,283,line,10,amber);
    if (g->kiln_delivery==CONTRACT_NONE)
        dock_button(v,39,376,276,36,"Accept delivery",DOCK_KILN_CONFIRM,0);
    else if (g->kiln_delivery==CONTRACT_PAID) text_at(v,39,382,"Delivery paid.",10,ice);
    else if (g->docked_at!=MAP_KILN)
        dock_button(v,39,376,276,36,"Open route to Kiln Depot",DOCK_KILN_ROUTE,0);
    else if (kiln_delivery_ready(g))
        dock_button(v,39,376,276,36,"Deliver materials",DOCK_KILN_CONFIRM,0);
    else text_at(v,39,382,"Load both materials onto this ship.",9,amber);
    text_at(v,649,124,"DESTINATION  /  KILN DEPOT",9,amber);
    contract_location(v,g,system_sites[MAP_KILN].position,MAP_KILN,false);
    if (overlay->notice && g->kiln_delivery!=CONTRACT_PAID) text_at(v,39,432,overlay->notice,9,amber);
}

static void draw_station_dealer(const View *v,const Game *g,const OutfitBench *shop) {
    exchange_panels(v,g,shop->mission_store ? "CARGO & SUPPLIES" : "ARMS & SUPPLY","DEALER");
    if (!shop->mission_store) {
        static const char *const labels[]={"Weapons","Systems","Supplies"};
        for (int i=0;i<3;i++) {
            int x=18+139*i;
            bool selected=i==(int)shop->category;
            blit(v,selected ? "focus" : "row",x,55,132,34);
            dock_target(v,x,55,132,34,DOCK_DEALER_CATEGORY,i);
            text_at(v,x+9,60,labels[i],10,selected ? ice : paper);
        }
    }
    text_field(v,670,58,265,overlay_vessel(g),9,muted);
    draw_dealer_hold(v,g,shop);
    if (shop->category==BENCH_SUPPLIES) draw_dealer_supplies(v,g,shop);
    else draw_dealer_equipment(v,g,shop);

    bool buy=outfitter_dealer_buying(shop),issued=outfitter_issued_cell(shop,g);
    bool repair=shop->selection==BENCH_REPAIR,ore=shop->selection==BENCH_CARGO;
    bool supply=outfitter_dealer_supply(shop);
    unsigned limit=outfitter_dealer_limit(shop,g),quantity=shop_quantity(shop->quantity,limit);
    int price=outfitter_dealer_price(shop,g);
    char detail[54],extra[54],total[44];
    if (ore) snprintf(detail,sizeof(detail),"%u kg each",quarry_rocks[shop->id].unit_kg);
    else if (issued) snprintf(detail,sizeof(detail),"Assigned at Breakwater");
    else snprintf(detail,sizeof(detail),"%d cr each",price);
    const char *name=ore ? quarry_rocks[shop->id].material : repair ? "Hull repair" :
                     shop->selection==BENCH_SEAL ? "Cargo seal" : issued ? "Assigned repair cell" :
                     supply ? dealer_label(shop->id) : items[shop->id].name;
    const char *secondary=NULL;
    if (supply) {
        snprintf(extra,sizeof(extra),"%u aboard",outfitter_supply_count(g,shop->id));
        secondary=extra;
    } else if (repair) {
        snprintf(extra,sizeof(extra),"Hull integrity  %.0f%%",g->hull);
        secondary=extra;
    } else if (!ore && shop->selection!=BENCH_SEAL) {
        const Item *item=&items[shop->id];
        if (item->slot==WEAPON) snprintf(extra,sizeof(extra),"Class %u weapon   /   %.0f m range",item->grade,item->range);
        else snprintf(extra,sizeof(extra),item->slot==SHIELD ? "%.0f shield capacity" : "%.0f m/s top speed",item->power);
        secondary=extra;
    }
    snprintf(total,sizeof(total),"Total  %u cr",quantity*(unsigned)price);
    const TradeQuote quote={issued ? "COLLECT" : repair ? "REPAIR" : buy ? "BUY" : "SELL",
                            name,ore ? cargo_icons[shop->id] : NULL,detail,secondary,total,
                            issued ? "Collect repair cell" : repair ? "Repair hull" : buy ? "Buy" : "Sell",
                            outfitter_dealer_blocker(shop,g),quantity,limit};
    draw_trade_quote(v,&quote);
    shop_footer(v,shop->notice);
}

static void overlay_missions(const View *v,const Game *g,const Overlay *overlay) {
    text_at(v,41,104,"CURRENT MISSIONS",10,amber);
    MissionTrack selected=overlay_mission_at(g,overlay->rows[OVERLAY_MISSIONS]);
    MissionEntry mission;
    for (unsigned row=0;;row++) {
        MissionTrack track=overlay_mission_at(g,row);
        if (!mission_entry(g,track,&mission)) break;
        char line[64];
        snprintf(line,sizeof(line),"%s%s",mission.name,g->tracked==track ? "  *" : "");
        int y=151+54*(int)row;
        overlay_row(v,36,y,399,line,track==selected);
        dock_target(v,36,y,399,34,DOCK_MISSION,row);
    }
    if (!mission_entry(g,selected,&mission)) {
        text_at(v,41,150,"No active missions",10,paper);
        text_at(v,492,112,"Find jobs at station contract boards.",9,muted);
        return;
    }
    text_at(v,492,112,mission.name,12,ice);
    text_at(v,492,155,mission.report ? "READY TO REPORT" : "ACTIVE",9,amber);
    text_at(v,492,190,mission.next,8,paper);
    text_at(v,492,224,system_site(g,mission.site).name,9,paper);
    if (mission.payout) {
        char line[40];
        snprintf(line,sizeof(line),"Payout  %d cr",mission.payout);
        text_at(v,492,257,line,9,amber);
    }
    if (dock_mode(v)) {
        dock_button(v,484,311,185,34,g->tracked==selected ? "Stop tracking" : "Track on HUD",DOCK_ACCEPT,0);
        dock_button(v,484,352,185,34,"Show on map",DOCK_ALTERNATE,0);
    } else {
        text_at(v,492,319,g->tracked==selected ? "[CROSS]  stop tracking" : "[CROSS]  track on HUD",9,ice);
        text_at(v,492,352,"[SQUARE]  show on map",9,ice);
    }
}

static const char *save_location(SaveInfo slot) {
    if (slot.stage==FREE_FLIGHT) return system_sites[slot.docked_at].name;
    if (slot.stage==TUG) return "Breakwater tow";
    return "Breakwater";
}

static void overlay_save_details(const View *v,SaveInfo slot,int y) {
    if (slot.status!=SAVE_VALID) {
        text_at(v,492,y,slot.status==SAVE_EMPTY ? "Empty slot" : "Unreadable save",10,muted);
        return;
    }
    char line[56];
    text_at(v,492,y,save_location(slot),11,ice);
    text_at(v,492,y+32,save_stage(slot),9,paper);
    snprintf(line,sizeof(line),"%d cr",slot.credits);
    text_at(v,492,y+57,line,9,amber);
    time_t modified=(time_t)slot.modified;
    const struct tm *stamp=localtime(&modified);
    if (stamp && strftime(line,sizeof(line),"Saved %Y-%m-%d  %H:%M",stamp))
        text_at(v,492,y+84,line,9,muted);
}

static void overlay_options(const View *v,const Game *g,const Overlay *overlay,const Checkpoint *checkpoint,const TitleMenu *title) {
    if (overlay->page==OVERLAY_LIST) {
        static const char *names[]={"Save Game","Load Game","Settings","Exit to Main Menu"};
        text_at(v,41,104,"GAME OPTIONS",10,amber);
        for (unsigned i=0;i<4;i++) {
            int y=152+51*(int)i;
            bool disabled=i==0 && !checkpoint_can_save(g);
            if (disabled) {
                blit(v,"row",36,y,399,34);
                text_at(v,48,y+4,"Save Game / Dock required",9,muted);
            } else {
                overlay_row(v,36,y,399,names[i],overlay->rows[OVERLAY_OPTIONS]==i);
                dock_target(v,36,y,399,34,DOCK_OPTION,i);
            }
        }
        text_at(v,492,111,"ACTIVE CHECKPOINT",9,amber);
        overlay_save_details(v,overlay->slots[checkpoint->slot],153);
        text_at(v,492,325,checkpoint_can_save(g) ? "Manual save is available at this dock." :
                "Dock at a station to save manually.",9,muted);
    } else if (overlay->page==OVERLAY_SETTINGS) {
        text_at(v,41,104,"SETTINGS",10,amber);
        for (unsigned i=0;i<=LEVELS;i++) {
            char line[48];
            preference_label(line,sizeof(line),title,i,g->invert_y);
            int y=146+43*i;
            overlay_row(v,36,y,399,line,overlay->setting==i);
            dock_target(v,36,y,399,34,DOCK_OPTION,i);
        }
        text_at(v,492,113,"[CROSS]  Change setting",10,ice);
        text_at(v,492,155,"Volume cycles from 100% to 0%.",9,paper);
    } else if (overlay->page==OVERLAY_SAVE || overlay->page==OVERLAY_LOAD) {
        text_at(v,41,104,overlay->page==OVERLAY_SAVE ? "SAVE GAME" : "LOAD GAME",10,amber);
        for (unsigned slot=0;slot<SAVE_SLOTS;slot++) {
            char line[46];
            snprintf(line,sizeof(line),"Slot %u   %s",slot+1,slot==checkpoint->slot ? "Current" :
                     overlay->slots[slot].status==SAVE_EMPTY ? "Empty" :
                     overlay->slots[slot].status==SAVE_VALID ? save_location(overlay->slots[slot]) : "Unreadable");
            int y=152+51*(int)slot;
            overlay_row(v,36,y,399,line,slot==overlay->slot);
            if (overlay->page==OVERLAY_SAVE || overlay->slots[slot].status==SAVE_VALID)
                dock_target(v,36,y,399,34,DOCK_SAVE_SLOT,slot);
        }
        overlay_save_details(v,overlay->slots[overlay->slot],119);
    } else {
        bool exit=overlay->page==OVERLAY_EXIT;
        bool overwrite=overlay->page==OVERLAY_REPLACE;
        text_at(v,41,104,exit ? "EXIT TO MAIN MENU" : overwrite ? "REPLACE THIS SAVE?" : "LOAD THIS SAVE?",10,amber);
        overlay_row(v,36,152,399,"Cancel",overlay->confirm==0);
        overlay_row(v,36,203,399,exit ? "Exit to Main Menu" : overwrite ? "Replace save" : "Load selected checkpoint",
                    overlay->confirm==1);
        dock_target(v,36,152,399,34,DOCK_CONFIRM,0);
        dock_target(v,36,203,399,34,DOCK_CONFIRM,1);
        if (exit && checkpoint_can_save(g)) {
            overlay_row(v,36,254,399,"Save and Exit",overlay->confirm==2);
            dock_target(v,36,254,399,34,DOCK_CONFIRM,2);
        }
        overlay_save_details(v,overlay->slots[exit ? checkpoint->slot : overlay->slot],119);
        text_at(v,492,250,exit || !overwrite ? "You'll resume from your last save." :
                "This replaces the selected slot.",8,amber);
    }
}

static void draw_travel_confirm(const View *v,const Game *g,const Overlay *overlay) {
    bool docked=g->screen==BERTH;
    SystemSite destination=system_site(g,overlay->travel_destination);
    if (dock_mode(v)) v->dock->count=0;
    SDL_BlendMode blend;
    SDL_GetRenderDrawBlendMode(v->renderer,&blend);
    SDL_SetRenderDrawBlendMode(v->renderer,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(v->renderer,5,11,21,148);
    SDL_RenderFillRect(v->renderer,&(SDL_Rect){0,89,WIDTH,395});
    SDL_SetRenderDrawBlendMode(v->renderer,blend);
    blit(v,"details",298,174,365,202);
    text_at(v,318,190,docked ? "LAUNCH AND AUTO TRAVEL" : "START AUTO TRAVEL",11,route_highlight);
    text_field(v,318,222,320,destination.name,10,paper);
    char summary[90];
    unsigned gates=g->route.count-g->route.leg;
    snprintf(summary,sizeof(summary),"%.1f km  /  %u gate%s  /  %s",route_distance(g)/1000,
             gates,gates==1 ? "" : "s",destination.kind==SITE_DOCK ? "Dock on arrival" : "Stop in flight");
    text_field(v,318,251,326,summary,8,muted);
    const char *labels[]={"Cancel",docked ? "Launch" : "Start travel"};
    for (unsigned i=0;i<2;i++) {
        int x=318+161*(int)i;
        bool selected=i==overlay->confirm;
        blit(v,selected ? "focus" : "row",x,289,151,35);
        text_at(v,x+10,298,labels[i],8,selected ? ice : paper);
        dock_target(v,x,289,151,35,DOCK_CONFIRM,(int)i);
    }
    text_at(v,318,340,dock_mode(v) ? "Hold [CROSS] to confirm" : "[DPAD] Select   [CROSS] Confirm   [CIRCLE] Back",7,ice);
}

static void draw_overlay(const View *v,const Game *g,const Overlay *overlay,const Checkpoint *checkpoint,const TitleMenu *title) {
    static const char *tabs[]={"INVENTORY","MISSIONS","SECTOR VIEW","OPTIONS"};
    SDL_BlendMode blend;
    SDL_GetRenderDrawBlendMode(v->renderer,&blend);
    SDL_SetRenderDrawBlendMode(v->renderer,SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(v->renderer,5,11,21,222);
    SDL_RenderFillRect(v->renderer,NULL);
    const SDL_Rect bars[]={{0,0,WIDTH,88},{0,486,WIDTH,HEIGHT-486}};
    SDL_SetRenderDrawBlendMode(v->renderer,SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(v->renderer,5,11,21,255);
    SDL_RenderFillRects(v->renderer,bars,2);
    SDL_SetRenderDrawBlendMode(v->renderer,blend);
    bool direct=overlay->launch_page || overlay->contract_map;
    text_at(v,26,13,overlay->contract_map ? "CONTRACT MAP" : direct ? tabs[overlay->tab] : "SHIP MENU",13,ice);
    text_at(v,758,19,g->screen==FLIGHT ? "FLIGHT PAUSED" : "DOCKED",9,amber);
    if (overlay->contract_map && g->docked_at==MAP_BREAKWATER) {
        ContractOffer offer=overlay->contract_preview ? board_offer(g,g->contract_cursor) :
                                                       contract_offer(g->contract_id);
        char contract[80];
        snprintf(contract,sizeof(contract),"%s  /  Payout %d cr",offer.target,offer.payout);
        text_at(v,26,51,contract,10,paper);
    }
    for (unsigned i=0;!direct && i<OVERLAY_TABS;i++) {
        bool active=i==(unsigned)overlay->tab;
        int x=18+232*(int)i;
        blit(v,active ? "focus" : "row",x,49,223,32);
        text_at(v,x+10,53,tabs[i],8,active ? ice : paper);
        if (overlay->page==OVERLAY_LIST)
            dock_target(v,x,49,223,32,DOCK_TAB,i);
    }
    if (overlay->tab==OVERLAY_MAP) {
        if (overlay->contract_preview) {
            Game preview;
            overlay_contract_map_game(overlay,g,&preview);
            system_map_body(v,&preview,true,overlay->map_local,overlay);
        } else system_map_body(v,g,false,overlay->map_local,overlay);
    } else {
        blit(v,"tray",18,90,435,394);
        blit(v,"details",470,90,472,394);
        switch (overlay->tab) {
            case OVERLAY_INVENTORY: overlay_inventory(v,g,overlay); break;
            case OVERLAY_MISSIONS: overlay_missions(v,g,overlay); break;
            case OVERLAY_OPTIONS: overlay_options(v,g,overlay,checkpoint,title); break;
            default: break;
        }
    }
    if (overlay->page==OVERLAY_TRAVEL_CONFIRM) draw_travel_confirm(v,g,overlay);
    if (overlay->notice)
        text_at(v,overlay->tab==OVERLAY_MAP ? 36 : 492,overlay->tab==OVERLAY_MAP ? 468 : 439,overlay->notice,8,amber);
    const char *hint="[L]/[R]  tabs    [UP/DOWN]  select    [CROSS]  confirm    [CIRCLE]  back    [START]  close";
    if (overlay->tab==OVERLAY_INVENTORY)
        hint=overlay->page==OVERLAY_LIST ?
            "[L]/[R]  tabs    [DPAD]  slot    [CROSS]  actions    [CIRCLE]  back    [START]  close" :
            "[CIRCLE]  back    [START]  close";
    if (overlay->tab==OVERLAY_MAP && g->stage==FREE_FLIGHT)
        hint="[L]/[R]  tabs    [UP/DOWN]  select destination    [CIRCLE]  back    [START]  close";
    if (overlay->tab==OVERLAY_MAP && g->stage!=FREE_FLIGHT)
        hint="[L]/[R]  tabs    [UP/DOWN]  inspect    [CIRCLE]  back    [START]  close";
    if (!dock_mode(v)) text_at(v,26,502,hint,8,ice);
}

static bool menu_cursor_available(const Game *g,const Overlay *overlay,const TitleMenu *title) {
    if (title->active || g->cinematic.id!=SCENE_NONE) return false;
    return (g->screen==BERTH && g->handoff==SCENE_NONE) || (g->screen==FLIGHT && overlay->active);
}

static Input dock_action(DockTarget target,Game *g,Overlay *overlay,const TitleMenu *title) {
    const int id=target.id;
    Input input={0};
    switch (target.action) {
        case DOCK_ACCEPT: input.accept=true; break;
        case DOCK_TRAVEL_REVIEW:
        case DOCK_ALTERNATE: input.alternate=true; break;
        case DOCK_BACK: input.back=true; break;
        case DOCK_LAUNCH: input.launch=true; break;
        case DOCK_PAD_PRIMARY: station_open(g,STATION_OPS); input.accept=true; break;
        case DOCK_LAUNCH_PAGE: overlay_open_launch_page(overlay,(OverlayTab)id,g,title); break;
        case DOCK_CONTRACT_MAP: overlay_open_contract_map(overlay,g); break;
        case DOCK_TRADER_SLOT: overlay_sell_slot(overlay,g,(unsigned)id); break;
        case DOCK_CARGO_ACTION: overlay_cargo_action(overlay,g,(OverlayPage)id); break;
        case DOCK_SERVICE:
            overlay_visit_station(overlay,g,(StationVisit)id);
            break;
        case DOCK_EXCHANGE:
            overlay_toggle_exchange(overlay,g,(unsigned)id);
            break;
        case DOCK_COMMODITY:
            overlay_select_commodity(overlay,(unsigned)id,g->docked_at!=MAP_KILN);
            break;
        case DOCK_SHOP_QUANTITY:
            overlay_adjust_shop_quantity(overlay,g,id);
            break;
        case DOCK_DEALER_ITEM: {
            OutfitBench *shop=overlay->service==DOCK_MISSION_STORE ? &overlay->supplies : &overlay->dealer;
            outfitter_dealer_select(shop,(BenchControlKind)(id/256),(unsigned)(id%256));
            break;
        }
        case DOCK_DEALER_SLOT: {
            CargoStack stack=cargo_stack_at(g,(unsigned)id);
            OutfitBench *shop=overlay->service==DOCK_MISSION_STORE ? &overlay->supplies : &overlay->dealer;
            if (stack.quantity && stack.item<REFINED_FIRST) {
                bool ore=stack.item<MINING_ROCKS;
                outfitter_dealer_select(shop,ore ? BENCH_CARGO : BENCH_SPARE,ore ? stack.item : stack.item-MINING_ROCKS);
            }
            break;
        }
        case DOCK_DEALER_CATEGORY: {
            OutfitBench *shop=&overlay->dealer;
            shop->category=(BenchCategory)id;
            ItemId stock[2];
            if (outfitter_dealer_stock(g,shop->category,stock))
                outfitter_dealer_select(shop,BENCH_STOCK,stock[0]);
            else outfitter_dealer_select(shop,BENCH_STORE_STOCK,SALE_CELL);
            break;
        }
        case DOCK_STATION:
            g->station_service=(StationPage)id;
            input.accept=true;
            break;
        case DOCK_HOLD:
        case DOCK_STOCK:
            g->shop_panel=g->shop_source=target.action==DOCK_HOLD ? SHOP_INVENTORY : SHOP_DEALER;
            g->shop_sell=false;
            if (target.action==DOCK_HOLD) g->inventory_row=id;
            else g->dealer_row=id;
            break;
        case DOCK_BOUNTY: g->contract_cursor=(unsigned)(id-1)%BOARD_OFFER_COUNT; break;
        case DOCK_BOUNTY_ACCEPT:
            input.accept=true;
            input.bounty_offer_id=(unsigned)id;
            break;
        case DOCK_MINING_TAB:
            if (g->mining.tab!=(MiningTab)id) {
                g->mining.tab=(MiningTab)id;
                g->mining.row=0;
            }
            input.accept=id!=MINING_CONTRACTS;
            break;
        case DOCK_MINING_ROW:
            g->mining.row=(unsigned)id;
            break;
        case DOCK_MAP_SITE: g->map_cursor=(MapSite)id; break;
        case DOCK_MAP_ZOOM: overlay->map_local=!overlay->map_local; break;
        case DOCK_MAP_PIN: input.left=true; break;
        case DOCK_MAP_CLEAR: input.launch=true; break;
        case DOCK_STORAGE_ITEM: {
            int stride=CARGO_SLOTS+3;
            overlay_storage_select(overlay,id>=stride,(unsigned)(id%stride));
            break;
        }
        case DOCK_BENCH_SELECT:
        case DOCK_BENCH:
            {
                OutfitBench *bench=&overlay->bench;
                bench->x=target.x+target.w*.5f;
                bench->y=target.y-STATION_BAR_HEIGHT+target.h*.5f;
                input.accept=true;
                break;
            }
        case DOCK_SHIP:
            overlay->service_ship=(MiningShip)id;
            overlay->notice=NULL;
            break;
        case DOCK_TAB: overlay_select_tab(overlay,(OverlayTab)id,g,title); break;
        case DOCK_CARGO:
        case DOCK_CARGO_MOVE:
            overlay_cargo_select(overlay,g,(unsigned)id);
            break;
        case DOCK_CARGO_SHIP:
            input.up=id<0;
            input.down=id>0;
            break;
        case DOCK_LESS: input.left=true; break;
        case DOCK_MORE: input.aim_mode=true; break;
        case DOCK_MISSION: overlay->rows[OVERLAY_MISSIONS]=(unsigned)id; break;
        case DOCK_OPTION:
            if (overlay->page==OVERLAY_SETTINGS) overlay->setting=(unsigned)id;
            else overlay->rows[OVERLAY_OPTIONS]=(unsigned)id;
            input.accept=true;
            break;
        case DOCK_SAVE_SLOT:
            overlay->slot=(unsigned)id;
            input.accept=true;
            break;
        case DOCK_CONFIRM:
            overlay->confirm=(unsigned)id;
            input.accept=true;
            break;
        case DOCK_REFINE_RECIPE:
            overlay->refine_recipe=(unsigned)id;
            overlay->refine_quantity=1;
            overlay->notice=NULL;
            break;
        case DOCK_REFINE_QUANTITY:
            overlay->refine_quantity=(unsigned)clamp((int)overlay->refine_quantity+id,1,refinery_limit(g,overlay->refine_recipe));
            break;
        case DOCK_REFINE:
            if (refinery_process(g,overlay->refine_recipe,overlay->refine_quantity)) {
                overlay->refine_quantity=1;
                overlay->notice="Refined materials loaded.";
            }
            break;
        case DOCK_KILN_PAGE:
            overlay->service=DOCK_KILN_DELIVERY;
            overlay->notice=NULL;
            break;
        case DOCK_TOW_BOARD: game_open_tow_board(g); break;
        case DOCK_TOW_ROW: g->tow_cursor=(unsigned)id; break;
        case DOCK_KILN_CONFIRM:
            if (kiln_delivery_action(g)) overlay->notice=g->kiln_delivery==CONTRACT_PAID ?
                  "Delivery paid." : "Delivery accepted.";
            break;
        case DOCK_KILN_ROUTE:
            if (plot_travel_route(g,MAP_KILN)) {
                g->map_cursor=MAP_KILN;
                overlay_visit_station(overlay,g,STATION_VISIT_LAUNCH);
                overlay_open_map(overlay,g);
            }
            break;
        case DOCK_NONE: break;
    }
    return input;
}

static Input dock_input(DockCursor *cursor,Game *g,Overlay *overlay,const TitleMenu *title,
                        Input in,bool held) {
    if (overlay->active && overlay->page==OVERLAY_MAP_PIN) return in;
    if (!menu_cursor_available(g,overlay,title)) {
        cursor->count=0;
        cursor->armed=false;
        cursor->frames=0;
        cursor->flash=0;
        return in;
    }
    int dx=(int)in.aim_mode-(int)in.left;
    int dy=(int)in.down-(int)in.up;
    DockTarget target=dock_cursor_step(cursor,in.x,in.y,dx,dy,in.accept,held,in.back || in.pause);
    if (target.action!=DOCK_NONE || in.back || in.pause) cursor->count=0;
    if (in.back || in.pause) return (Input){.back=in.back,.pause=in.pause};
    return dock_action(target,g,overlay,title);
}

static void cursor_arc(const View *v,int x,int y,float radius,unsigned segments,SDL_Color color) {
    SDL_Point points[41];
    for (unsigned i=0;i<=segments;i++) {
        float angle=i*.157079633f;
        points[i]=(SDL_Point){x+(int)lroundf(sinf(angle)*radius),y-(int)lroundf(cosf(angle)*radius)};
    }
    SDL_SetRenderDrawColor(v->renderer,color.r,color.g,color.b,255);
    SDL_RenderDrawLines(v->renderer,points,(int)segments+1);
}

static void draw_dock_cursor(const View *v,const Game *g,const Overlay *overlay) {
    DockCursor *cursor=v->dock;
    if (overlay->active && overlay->page==OVERLAY_MAP_PIN) return;
    if (overlay->active) {
        text_at(v,26,503,"[LS] Cursor   [DPAD] Snap   Tap [CROSS] Select   Hold [CROSS] Confirm",7,ice);
        dock_button(v,785,492,156,35,"[CIRCLE] Back",DOCK_BACK,0);
    } else {
        const char *labels[]={"Launch Pad","Contracts",g->stage==FREE_FLIGHT ? "Commodity Trader" :
                              "Cargo & Supplies","Outfitter","Arms & Supply","Shipyard","Fleet","Storage","Refinery"};
        StationVisit selected=STATION_VISIT_LAUNCH;
        if (overlay->service==DOCK_COMMODITY_TRADER || overlay->service==DOCK_MISSION_STORE || g->station_page==STATION_EXCHANGE)
            selected=STATION_VISIT_TRADER;
        if (overlay->service==DOCK_EQUIPMENT_BENCH) selected=STATION_VISIT_OUTFITTER;
        if (overlay->service==DOCK_SHIPYARD) selected=STATION_VISIT_SHIPYARD;
        if (overlay->service==DOCK_FLEET) selected=STATION_VISIT_FLEET;
        if (overlay->service==DOCK_STORAGE) selected=STATION_VISIT_STORAGE;
        if (overlay->service==DOCK_SERVICE_NONE && (g->station_page==STATION_CONTRACTS ||
            (g->station_page==STATION_MINING && g->mining.tab==MINING_CONTRACTS)))
            selected=STATION_VISIT_CONTRACTS;
        if (overlay->service==DOCK_ARMS_SUPPLY) selected=STATION_VISIT_ARMS;
        if (overlay->service==DOCK_REFINERY) selected=STATION_VISIT_REFINERY;
        if (overlay->service==DOCK_KILN_DELIVERY) selected=STATION_VISIT_CONTRACTS;
        static const int widths[]={99,101,150,103,127,99,69,130,86};
        static const int cinder_widths[]={86,94,140,91,117,82,62,81,91};
        bool cinder=g->stage==FREE_FLIGHT && g->docked_at==MAP_MINING_STATION;
        bool kiln=g->docked_at==MAP_KILN;
        int x=12;
        for (StationVisit visit=STATION_VISIT_LAUNCH;visit<STATION_VISITS;visit++) {
            bool available=g->stage==FREE_FLIGHT || visit==STATION_VISIT_LAUNCH ||
                           visit==STATION_VISIT_TRADER || visit==STATION_VISIT_OUTFITTER || visit==STATION_VISIT_ARMS;
            if (visit==STATION_VISIT_REFINERY && !cinder) continue;
            if (visit==STATION_VISIT_SHIPYARD && chapter_jobs_active(g)) continue;
            if (kiln && visit!=STATION_VISIT_LAUNCH && visit!=STATION_VISIT_CONTRACTS &&
                visit!=STATION_VISIT_TRADER && visit!=STATION_VISIT_FLEET && visit!=STATION_VISIT_STORAGE) continue;
            int width=cinder ? cinder_widths[visit] : widths[visit];
            blit(v,selected==visit ? "focus" : "row",x,5,width,29);
            text_field(v,x+8,10,width-17,labels[visit],8,available ? ice : muted);
            if (available) dock_target(v,x,5,width,29,DOCK_SERVICE,visit);
            x+=width+8;
        }
        text_at(v,25,521,"[LS] Cursor  [DPAD] Snap  Tap [CROSS] Select  Hold [CROSS] Confirm",7,ice);
        text_at(v,701,521,"[CIRCLE] Back   [START] Launch Pad",7,muted);
    }

    const DockTarget *hover=dock_hover(cursor);
    if (hover) {
        const SDL_Rect outline={hover->x,hover->y,hover->w,hover->h};
        SDL_SetRenderDrawColor(v->renderer,ice.r,ice.g,ice.b,255);
        SDL_RenderDrawRect(v->renderer,&outline);
    }
    const int x=(int)cursor->x,y=(int)cursor->y;
    const SDL_Color shadow={7,19,29,255};
    cursor_arc(v,x,y,10,40,shadow);
    cursor_arc(v,x,y,12,40,shadow);
    cursor_arc(v,x,y,11,40,hover ? ice : paper);
    unsigned fill=cursor->flash>0 ? 40 : cursor->frames*40/DOCK_CONFIRM_FRAMES;
    if (fill) {
        cursor_arc(v,x,y,10,fill,amber);
        cursor_arc(v,x,y,11,fill,amber);
        cursor_arc(v,x,y,12,fill,amber);
    }
    SDL_SetRenderDrawColor(v->renderer,paper.r,paper.g,paper.b,255);
    SDL_RenderDrawPoint(v->renderer,x,y);
}

static void draw_game_ui(View *view,const Game *g,const Overlay *overlay,const Checkpoint *checkpoint,
                         const TitleMenu *title) {
    DockCursor *cursor=view->dock;
    bool available=menu_cursor_available(g,overlay,title);
    cursor->count=0;
    cursor->collecting=available && !overlay->active;
    if (available && !cursor->visible) {
        cursor->x=100;
        cursor->y=134;
    }
    cursor->visible=available;
    SDL_Rect original_viewport;
    if (available && !overlay->active) {
        SDL_RenderGetViewport(view->renderer,&original_viewport);
        SDL_Rect station_viewport={0,STATION_BAR_HEIGHT,WIDTH,HEIGHT-STATION_BAR_HEIGHT};
        SDL_RenderSetViewport(view->renderer,&station_viewport);
        view->station_offset=STATION_BAR_HEIGHT;
    }
    if (overlay->service==DOCK_EQUIPMENT_BENCH) draw_equipment_bench(view,g,&overlay->bench);
    else if (overlay->service==DOCK_ARMS_SUPPLY) draw_station_dealer(view,g,&overlay->dealer);
    else if (overlay->service==DOCK_MISSION_STORE) draw_station_dealer(view,g,&overlay->supplies);
    else if (overlay->service==DOCK_COMMODITY_TRADER) draw_commodity_trader(view,g,overlay);
    else if (overlay->service==DOCK_STORAGE) draw_station_storage(view,g,overlay);
    else if (overlay->service==DOCK_REFINERY) draw_refinery(view,g,overlay);
    else if (overlay->service==DOCK_KILN_DELIVERY) draw_kiln_delivery(view,g,overlay);
    else if (overlay->service!=DOCK_SERVICE_NONE) draw_ship_service(view,g,overlay);
    else {
        if (overlay->active && (overlay->launch_page || overlay->contract_map)) blit(view,"space",0,0,WIDTH,HEIGHT);
        else draw(view,g);
        if (overlay->active) {
            cursor->collecting=available;
            draw_overlay(view,g,overlay,checkpoint,title);
        }
    }
    if (view->station_offset) {
        SDL_RenderSetViewport(view->renderer,&original_viewport);
        view->station_offset=0;
        SDL_SetRenderDrawColor(view->renderer,5,11,21,255);
        SDL_RenderFillRect(view->renderer,&(SDL_Rect){0,0,WIDTH,STATION_BAR_HEIGHT});
    }
    if (available) draw_dock_cursor(view,g,overlay);
    cursor->collecting=false;
}

enum Buttons {
    B_UP=1<<0, B_DOWN=1<<1, B_OK=1<<2, B_BACK=1<<3, B_ALT=1<<4,
    B_BOOST=1<<5, B_FIRE=1<<6, B_BRAKE=1<<7, B_PAUSE=1<<8,
    B_LEFT=1<<9, B_AIM=1<<10, B_SELECT=1<<11, B_BATTERY=1<<12, B_WEAPONS=1<<13, B_MISSILE=1<<14
};

static void flight_shortcuts(Input *in,unsigned held,unsigned pending,unsigned *consumed,
                             bool *back_pending,const Game *g) {
    // Resolve Circle on release so either button can lead the weapons chord.
    if (docking_pending(g)) {
        in->back=(pending&B_BACK) && !(held&B_BOOST);
        *back_pending=false;
    } else {
        if (in->back) *back_pending=true;
        in->back=*back_pending && !(held&B_BACK);
        if (!(held&B_BACK)) *back_pending=false;
    }
    if (held&B_BOOST) {
        if (held&B_ALT) {
            in->battery|=(pending&(B_ALT|B_BOOST))!=0;
            in->alternate=false;
            *consumed|=B_BOOST;
        }
        if (held&B_BACK) {
            in->weapon_menu|=(pending&(B_BACK|B_BOOST))!=0;
            *back_pending=false;
            *consumed|=B_BOOST;
        }
    }
    if ((held&B_FIRE) && (held&B_ALT) && !(held&B_BOOST)) {
        in->missile|=(pending&(B_FIRE|B_ALT))!=0;
        in->alternate=false;
        *consumed|=B_FIRE;
    }
    // Keep L available as a modifier throughout assisted flight.
    if ((*consumed&B_BOOST) || g->weapon_panel || g->cruising || g->cruise_charge>0 ||
        g->vector_assist || g->route.active) in->faster=false;
    if (*consumed&B_FIRE) in->fire=false;
    if (!g->weapon_panel && !in->weapon_menu && (held&(B_BRAKE|B_DOWN))==(B_BRAKE|B_DOWN)) {
        in->reverse=true;
        in->brake=in->down=in->hold_down=false;
    }
}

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
    input->strafe_up=axis((128-pad.ry)/127.0f);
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
    if (pad.buttons&SCE_CTRL_LEFT) b|=B_LEFT;
    if (pad.buttons&SCE_CTRL_RIGHT) b|=B_AIM;
    if (pad.buttons&SCE_CTRL_SELECT) b|=B_SELECT;
    return b;
}
#else
static unsigned controls(SDL_GameController *pad, Input *input) {
    const Uint8 *key=SDL_GetKeyboardState(NULL);
    input->x=(float)key[SDL_SCANCODE_D]-key[SDL_SCANCODE_A];
    input->y=(float)key[SDL_SCANCODE_S]-key[SDL_SCANCODE_W];
    input->strafe=(float)key[SDL_SCANCODE_L]-key[SDL_SCANCODE_J];
    input->strafe_up=(float)key[SDL_SCANCODE_I]-key[SDL_SCANCODE_K];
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
    if (key[SDL_SCANCODE_Z]) b|=B_LEFT;
    if (key[SDL_SCANCODE_V]) b|=B_AIM;
    if (key[SDL_SCANCODE_C]) b|=B_SELECT;
    if (key[SDL_SCANCODE_F]) b|=B_BATTERY;
    if (key[SDL_SCANCODE_G]) b|=B_WEAPONS;
    if (key[SDL_SCANCODE_Q]) b|=B_MISSILE;
    if (!pad) return b;
    if (input->x==0) input->x=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX)/32767.0f);
    if (input->y==0) input->y=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY)/32767.0f);
    if (input->strafe==0) input->strafe=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTX)/32767.0f);
    if (input->strafe_up==0) input->strafe_up=-axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTY)/32767.0f);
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
    const char *names[]={"","launch","ambush","recorder","dock","report","tug","tug-handoff","powerup","departure","arrival"};
    for (SceneId id=SCENE_LAUNCH;id<SCENE_COUNT;id++) {
        Game game;
        game_new(&game);
        if (id==SCENE_TUG) game_begin_tug(&game);
        if (id==SCENE_AMBUSH || id==SCENE_RECORDER) {
            game.position=vec(70,30,620);
            game.barge=vec(120,58,965);
            game.barge_course=forward(.14f,0);
            game.enemies[1]=(Enemy){.position={-610,153,1440},.alive=true};
            game.enemies[2]=(Enemy){.position={780,98,440},.alive=true};
            game.cargo=vec(104,40,785);
        }
        cutscene_begin(&game.cinematic,id);
        bool port=id==SCENE_DEPARTURE || id==SCENE_ARRIVAL;
        if (port) {
            game.position=id==SCENE_DEPARTURE ? station_departure_position(&game) :
                station_arrival_scene_position(&game);
            game.attitude=attitude_at(id==SCENE_DEPARTURE ? 0 : 3.14159265f,0);
            game.chase_forward=game.attitude.forward;
        }
        for (unsigned shot=0;shot<(port ? 1u : 2u);shot++) {
            const SceneCue *cue=cutscene_cue(&game.cinematic);
            while (cue && (cue->shot<shot || (!port && id!=SCENE_POWERUP && cue->speaker==SPEAKER_NONE))) {
                cutscene_step(&game.cinematic,0,true,false,false);
                cue=cutscene_cue(&game.cinematic);
            }
            if (!cue || cue->shot!=shot) return false;
            cutscene_step(&game.cinematic,cutscene_cue_seconds(cue)*.52f,false,false,false);
            char path[512];
            snprintf(path,sizeof(path),"%s/%s-%u.bmp",directory,names[id],shot+1);
            draw(view,&game);
            if (!capture_frame(view,path)) return false;
        }
    }
    return true;
}
#endif

#ifdef BRINK_TRAFFIC_STRESS
typedef struct {
    double traffic_ms,draw_ms,frame_ms;
    unsigned contacts,radar;
} TrafficStressSample;

static int run_traffic_stress(View *view,const char *path,int arm_mhz,FILE *capture) {
    static const unsigned densities[]={0,16,32,TRAFFIC_STRESS_MAX};
    static const char *const names[]={"breakwater","cinder_works","vein_field"};
    const Vec sites[]={cargo_dock_position,system_sites[MAP_MINING_STATION].position,
                       system_sites[MAP_QUARRY].position};
    enum { WARMUP=60, MEASURED=360,
           PASSES=sizeof(sites)/sizeof(*sites)*sizeof(densities)/sizeof(*densities) };
    TrafficStressSample *samples=calloc(PASSES*MEASURED,sizeof(*samples));
    const size_t frame_bytes=WIDTH*HEIGHT*3;
    unsigned char *pixels=capture ? malloc(frame_bytes) : NULL;
    if (!samples || (capture && !pixels)) {
        free(samples);
        free(pixels);
        return 1;
    }
    const double ms_per_tick=1000.0/SDL_GetPerformanceFrequency();
    const float dt=1.f/FPS;
    unsigned recorded=0;
    for (unsigned site=0;site<sizeof(sites)/sizeof(*sites);site++) {
        for (unsigned tier=0;tier<sizeof(densities)/sizeof(*densities);tier++) {
            Game g;
            game_new(&g);
            g.stage=FREE_FLIGHT;
            g.screen=FLIGHT;
            g.docked_at=site==0 ? MAP_BREAKWATER : MAP_MINING_STATION;
            g.route.destination=g.docked_at;
            view->speed_particles=(SpeedParticles){0};
            Uint64 previous_present=0;
            for (int frame=-WARMUP;frame<MEASURED;frame++) {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
                    if (event.type==SDL_QUIT) {
                        free(samples);
                        free(pixels);
                        return 1;
                    }
                }
                float t=frame*dt;
                unsigned clock_steps=(frame+WARMUP)*WORLD_TIME_RATE;
                g.world_seconds=60*WORLD_TIME_RATE+clock_steps/FPS;
                g.clock_fraction=(float)(clock_steps%FPS)/FPS;
                g.position=add(sites[site],vec(-230+80*t,280,1850-250*t));
                g.velocity=vec(80,0,-250);
                g.speed=length(g.velocity);
                g.attitude=attitude_at(3.1415927f+.46f*sinf(t*1.05f),-.035f);
                g.chase_forward=g.attitude.forward;
                Uint64 traffic_start=SDL_GetPerformanceCounter();
                traffic_step(&g,dt);
                traffic_stress_step(&g,sites[site],densities[tier],t,dt);
                Uint64 traffic_end=SDL_GetPerformanceCounter();
                speed_particles_step(&view->speed_particles,&g,dt);
                Uint64 draw_start=SDL_GetPerformanceCounter();
                draw(view,&g);
                Uint64 draw_end=SDL_GetPerformanceCounter();
                if (capture && frame>=0 &&
                    (SDL_RenderReadPixels(view->renderer,NULL,SDL_PIXELFORMAT_RGB24,pixels,WIDTH*3)<0 ||
                     fwrite(pixels,1,frame_bytes,capture)!=frame_bytes)) {
                    fprintf(stderr,"Traffic frame capture failed: %s\n",SDL_GetError());
                    free(samples);
                    free(pixels);
                    return 1;
                }
                SDL_RenderPresent(view->renderer);
                Uint64 end=SDL_GetPerformanceCounter();
                double frame_ms=(end-previous_present)*ms_per_tick;
                previous_present=end;
                if (frame<0) continue;
                TrafficStressSample *sample=&samples[recorded++];
                *sample=(TrafficStressSample){
                    .traffic_ms=(traffic_end-traffic_start)*ms_per_tick,
                    .draw_ms=(draw_end-draw_start)*ms_per_tick,
                    .frame_ms=frame_ms
                };
                for (unsigned id=0;id<traffic_count(&g);id++) {
                    sample->contacts+=traffic_nearby(&g,id,TRAFFIC_CONTACT_RANGE);
                    sample->radar+=traffic_nearby(&g,id,TRAFFIC_RADAR_RANGE);
                }
            }
        }
    }

    free(pixels);
    if (capture) {
        free(samples);
        return 0;
    }
    FILE *csv=fopen(path,"w");
    if (!csv) {
        perror(path);
        free(samples);
        return 1;
    }
    fprintf(csv,"site,added_ships,frame,arm_mhz,contacts,radar_contacts,traffic_ms,draw_ms,frame_ms\n");
    unsigned index=0;
    for (unsigned site=0;site<sizeof(sites)/sizeof(*sites);site++) {
        for (unsigned tier=0;tier<sizeof(densities)/sizeof(*densities);tier++) {
            for (unsigned frame=0;frame<MEASURED;frame++) {
                const TrafficStressSample *s=&samples[index++];
                fprintf(csv,"%s,%u,%u,%d,%u,%u,%.4f,%.4f,%.4f\n",names[site],densities[tier],
                        frame,arm_mhz,s->contacts,s->radar,s->traffic_ms,s->draw_ms,s->frame_ms);
            }
        }
    }
    bool write_error=ferror(csv);
    int close_result=fclose(csv);
    free(samples);
    return write_error || close_result!=0;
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
    DockCursor cursor={0};
    View view={.dock=&cursor};
#ifdef BRINK_VITA
    view.controller_connected=true;
#else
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
#ifdef BRINK_VITA
    mesh_load_port_frames(view.scene,"app0:/arrivals.bin");
#endif
    SDL_SetTextureBlendMode(view.mesh_layer,SDL_BLENDMODE_BLEND);
#ifdef BRINK_TRAFFIC_STRESS
#ifdef BRINK_VITA
    result=run_traffic_stress(&view,"ux0:/data/BrinkCourierTraffic.csv",scePowerGetArmClockFrequency(),NULL);
#else
    if (argc==4 && !strcmp(argv[2],"--traffic-video-raw")) {
        FILE *capture=fopen(argv[3],"wb");
        if (!capture) {
            perror(argv[3]);
            goto cleanup;
        }
        result=run_traffic_stress(&view,NULL,0,capture);
        if (fclose(capture)!=0) result=1;
    } else {
        result=run_traffic_stress(&view,"BrinkCourierTraffic.csv",0,NULL);
    }
#endif
    goto cleanup;
#endif
    Game game;
    game_new(&game);
#ifndef BRINK_VITA
    if (argc==4 && !strcmp(argv[2],"--cutscene-screenshots")) {
        result=capture_scenes(&view,argv[3]) ? 0 : 1;
        goto cleanup;
    }
    if (argc==4 && !strcmp(argv[2],"--screenshots")) {
        char path[512];
        Game tug;
        game_new(&tug);
        game_begin_tug(&tug);
        game_step(&tug,(Input){.back=true},1.0f/FPS);
        game_step(&tug,(Input){.accept=true},1.0f/FPS);
        snprintf(path,sizeof(path),"%s/tug-flight.bmp",argv[3]);
        draw(&view,&tug);
        if (!capture_frame(&view,path)) goto cleanup;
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
        Game outfitting;
        game_new(&outfitting);
        outfitting.stage=OUTFIT;
        outfitting.credits=215;
        OutfitBench bench=outfitter_bench_begin();
        bench.selection=BENCH_STOCK;
        bench.id=NEEDLE;
        snprintf(path,sizeof(path),"%s/berth-purchase.bmp",argv[3]);
        draw_equipment_bench(&view,&outfitting,&bench);
        if (!capture_frame(&view,path)) goto cleanup;
        bench.x=789;
        bench.y=428;
        outfitter_bench_input(&bench,&outfitting,(Input){.accept=true});
        snprintf(path,sizeof(path),"%s/berth-needle.bmp",argv[3]);
        draw_equipment_bench(&view,&outfitting,&bench);
        if (!capture_frame(&view,path)) goto cleanup;
        bench=(OutfitBench){.x=794,.y=214,.selection=BENCH_STOCK,.id=KITE};
        snprintf(path,sizeof(path),"%s/berth-kite.bmp",argv[3]);
        draw_equipment_bench(&view,&outfitting,&bench);
        if (!capture_frame(&view,path)) goto cleanup;
        game_step(&game,(Input){.accept=true},1.0f/FPS);
        game_step(&game,(Input){.back=true},1.0f/FPS);
        game.stage=DEFEND;
        game.speed=82;
        game.throttle=.6f;
        game.local_map=true;
        game.target=1;
        game.vector_selection=VECTOR_HOSTILE;
        game.barge=vec(157,17,335);
        game.barge_course=forward(.37f,0);
        const EnemyBehavior preview_raider={.ship=&raider_spec,.shield=STOCK_SHIELD};
        game.enemies[1]=(Enemy){.position={-70,16,315},.yaw=2,.speed=74,.alive=true,
                                .hull=41,.max_hull=raider_spec.hull,.shield=17,.behavior=&preview_raider};
        game.enemies[2]=(Enemy){.position={111,-42,390},.yaw=-2,.speed=66,.alive=true};
        game.aim_x=-.29f;
        game.aim_y=.08f;
        game.bolts[0]=(Bolt){.position={-30,7,203},.direction=aim_direction(&game),
                             .remaining=398,.speed=760,.range=600};
        game.notice="Real contacts. Keep them off my hauler!";
        game.notice_speaker=SPEAKER_OREL;
        game.notice_time=3;
        game.info="Target used a shield battery.";
        game.info_time=3;
        snprintf(path,sizeof(path),"%s/flight.bmp",argv[3]);
        draw(&view,&game);
        if (!capture_frame(&view,path)) goto cleanup;
        game.local_map=false;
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
        game.info_time=0;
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
    Overlay overlay={0};
    title_init(&title,save_path);
#ifdef BRINK_VITA
    const char *folder="app0:/";
#else
    char audio_folder[1024];
    snprintf(audio_folder,sizeof(audio_folder),"%.*s",prefix,art);
    const char *folder=audio_folder;
#endif
    char bank[1100];
    snprintf(bank,sizeof(bank),"%sengine-cues.bin",folder);
    if (!soundtrack_open(folder)) fprintf(stderr,"Unable to start music and effects\n");
    if (!engine_audio_open(bank)) fprintf(stderr,"Unable to start audio: %s\n",SDL_GetError());
#ifdef BRINK_VITA_QA
    vita_qa_open();
    bool captured_combat=false,captured_debrief=false;
#endif
    bool playing_intro=false;
    SelectGesture select={0};
    unsigned previous=0;
    bool running=true;
    const double frequency=(double)SDL_GetPerformanceFrequency();
    Uint64 last=SDL_GetPerformanceCounter();
    double accumulator=0;
    unsigned pending=0,shortcut_buttons=0;
    bool flight_back_pending=false;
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
        Input axes={0};
#ifdef BRINK_VITA
        unsigned held=controls(&axes);
#else
        view.controller_connected=pad!=NULL;
        unsigned held=controls(pad,&axes);
#endif
        pending|=held&~previous;
        previous=held;
        if (playing_intro) {
            playing_intro=running && intro_draw(view.renderer,pending&B_PAUSE,pending&B_BACK);
            pending=0;
            accumulator=0;
            if (playing_intro) {
                if (intro_paused()) text_at(&view,38,508,"[START]  resume    [CIRCLE]  skip intro",10,muted);
                SDL_RenderPresent(view.renderer);
                if (!(renderer_info.flags&SDL_RENDERER_PRESENTVSYNC)) SDL_Delay(4);
            } else {
                intro_close();
                if (running) {
                    soundtrack_open(folder);
                    engine_audio_open(bank);
                }
                last=SDL_GetPerformanceCounter();
            }
            continue;
        }
        shortcut_buttons&=held;
        while (accumulator>=1.0/FPS) {
            Input in=axes;
            in.up=pending&B_UP; in.down=pending&B_DOWN;
            in.hold_up=held&B_UP; in.hold_down=held&B_DOWN;
            in.left=pending&B_LEFT; in.aim_mode=pending&B_AIM;
            in.hold_left=held&B_LEFT; in.hold_right=held&B_AIM;
            bool select_pressed=(pending&B_SELECT)!=0;
            bool assist_controls=!title.active && !overlay.active && game.screen==FLIGHT && game.cinematic.id==SCENE_NONE &&
                                 (game.stage!=TUG || game.tug_lesson==TUG_GATE_ENTRY);
            SelectAction gesture=select_gesture(&select,assist_controls,select_pressed,(held&B_SELECT)!=0,1.0f/FPS);
            in.assist=gesture==SELECT_TAP;
            in.cruise=gesture==SELECT_HOLD;
            in.accept=pending&B_OK; in.alternate=pending&B_ALT;
            in.back=pending&B_BACK; in.pause=pending&B_PAUSE;
            in.fire=in.fire_held=held&B_FIRE; in.faster=held&B_BOOST; in.brake=held&B_BRAKE;
            in.battery=pending&B_BATTERY;
            in.weapon_menu=pending&B_WEAPONS;
            in.missile=pending&B_MISSILE;
            in.tab_left=pending&B_BOOST; in.tab_right=pending&B_FIRE;
            in.launch=pending&B_BRAKE;
            if (!title.active && !overlay.active && game.screen==FLIGHT && game.cinematic.id==SCENE_NONE)
                flight_shortcuts(&in,held,pending,&shortcut_buttons,&flight_back_pending,&game);
            else flight_back_pending=false;
            const char *before_notice=overlay.notice;
            const char *before_trade=overlay.commodity.notice;
            in=dock_input(&cursor,&game,&overlay,&title,in,(held&B_OK)!=0);
            if (title.active) {
                if (!title_step(&title,in,&game,&checkpoint)) running=false;
                if (!title.active) overlay=(Overlay){0};
                if (!title.active && title.play_intro) {
                    title.play_intro=false;
                    engine_audio_close();
                    soundtrack_close();
                    playing_intro=intro_open(view.renderer,folder,MUSIC_GAIN*title.levels[MASTER]*title.levels[MUSIC]*.0001f);
                    if (playing_intro) {
                        pending=shortcut_buttons=0;
                        accumulator=0;
                        last=SDL_GetPerformanceCounter();
                        break;
                    }
                    fprintf(stderr,"Intro unavailable, continuing to opening scene\n");
                    soundtrack_open(folder);
                    engine_audio_open(bank);
                }
            } else if (overlay_game_input(&overlay,in,&game,&title,&checkpoint)) {
                select=(SelectGesture){0};
            } else if (game.cinematic.id==SCENE_NONE && game.handoff!=SCENE_REPORT &&
                       (select_pressed && (game.screen==DEBRIEF || game.screen==LOST))) {
                if (checkpoint_update(&checkpoint,&game,save_path)) title_open(&title,game.screen==PAUSE);
            } else {
                bool invert=game.invert_y;
                game_step(&game,in,1.0f/FPS);
                if (game.system_map) overlay_open_map(&overlay,&game);
                if (invert!=game.invert_y) title_set_pitch(&title,game.invert_y);
            }
            if (!title.active && ((overlay.notice && overlay.notice!=before_notice &&
                (strstr(overlay.notice,"unavailable") || strstr(overlay.notice,"cannot") ||
                 strstr(overlay.notice,"Dock at a station"))) ||
                (overlay.commodity.notice && overlay.commodity.notice!=before_trade &&
                 strstr(overlay.commodity.notice,"unavailable"))))
                soundtrack_notify(DENIED_SOUND);
            engine_audio_update(!title.active && !overlay.active && game.screen==FLIGHT,
                                in.brake ? 0 : game.throttle,game.boosting,
                                game.cruising || game.gate_transit.active);
            soundtrack_update(&game,title.active,overlay.active,title.levels,1.f/FPS);
            if (title.active) view.speed_particles.seed=0;
            else if (!overlay.active) speed_particles_step(&view.speed_particles,&game,1.0f/FPS);
            pending=0;
            accumulator-=1.0/FPS;
            if (!running) break;
        }
        if (!running) break;
        if (playing_intro) continue;
        if (title.active) {
            cursor.visible=false;
            draw_title(&view,&game,&title);
        }
        else {
            bool saved=checkpoint_update(&checkpoint,&game,save_path);
            draw_game_ui(&view,&game,&overlay,&checkpoint,&title);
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
        vita_qa_frame(&game,(float)frame_seconds,held,axes.x,axes.y);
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
    engine_audio_close();
    soundtrack_close();
    SDL_Quit();
#ifdef BRINK_VITA
    if (arm_clock>0 && arm_clock<444) scePowerSetArmClockFrequency(arm_clock);
#endif
    return result;
}
