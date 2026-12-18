#include "cutscene_view.h"
#include <stdio.h>

static bool write_frame(FILE *out,MeshScene *scene,uint32_t *count) {
    const uint32_t *pixels=mesh_pixels(scene);
    unsigned total=SCENE_WIDTH*SCENE_HEIGHT;
    for (unsigned i=0;i<total;) {
        unsigned n=1;
        while (n<256 && i+n<total && pixels[i+n]==pixels[i]) n++;
        uint32_t run=(pixels[i]&0xffffffu)|((n-1)<<24);
        if (fwrite(&run,sizeof(run),1,out)!=1) return false;
        (*count)++;
        i+=n;
    }
    return true;
}

int main(int argc,char **argv) {
    if (argc!=4) return 1;
    MeshScene *scene=mesh_scene_open(argv[1]);
    if (!scene || !mesh_load_sky(scene,argv[2])) return 1;
    FILE *out=fopen(argv[3],"wb");
    if (!out) return 1;
    uint32_t header[]={0x314b4344,PORT_FRAMES,0};
    if (fwrite(header,sizeof(header),1,out)!=1) return 1;
    Game g;
    game_new(&g);
    cutscene_begin(&g.cinematic,SCENE_ARRIVAL);
    for (unsigned path=0;path<4;path++) {
        g.port_scene_site=path>=2 ? MAP_MINING_STATION : MAP_BREAKWATER;
        g.mining.ship=path%2 ? PROSPECTOR_SHIP : COURIER_SHIP;
        g.position=station_arrival_scene_position(&g);
        // Accumulate the same float ticks as cutscene_step. Even a small
        // change in rounding can move a silhouette by one pixel.
        g.cinematic.elapsed=0;
        for (unsigned tick=0;tick<(unsigned)(PORT_SCENE_FADE_SECONDS*60+.5f);tick++)
            g.cinematic.elapsed+=1.f/60;
        for (unsigned frame=0;frame<=ARRIVAL_STEPS;frame++) {
            float progress=frame ? clamp(cutscene_shot_progress(&g.cinematic),0,1) : 0;
            draw_port_background(scene,&g,progress);
            g.cinematic.elapsed+=1.f/60;
            if (!write_frame(out,scene,&header[2])) return 1;
        }
    }
    for (unsigned path=0;path<DEPARTURE_PATHS;path++) {
        game_new(&g);
        g.stage=FREE_FLIGHT;
        g.docked_at=MAP_MINING_STATION;
        g.mining.ship=path==MINING_SHIP_COUNT ? COURIER_SHIP : path;
        if (path==MINING_SHIP_COUNT) g.loadout[DRIVE]=COURIER_DRIVE;
        game_step(&g,(Input){.launch=true},1.f/60);
        for (unsigned sample=0;sample<DEPARTURE_FRAMES;sample++) {
            // Use the real launch physics, including acceleration and chase lag.
            unsigned ticks=sample==0 ? 0 : sample==1 ? (unsigned)(PORT_SCENE_FADE_SECONDS*60+.5f) : 1;
            for (unsigned i=0;i<ticks;i++) game_step(&g,(Input){0},1.f/60);
            if (g.cinematic.id!=SCENE_DEPARTURE) return 1;
            draw_port_background(scene,&g,cutscene_shot_progress(&g.cinematic));
            if (!write_frame(out,scene,&header[2])) return 1;
        }
    }
    mesh_scene_close(scene);
    rewind(out);
    return fwrite(header,sizeof(header),1,out)!=1 || fclose(out)!=0;
}
