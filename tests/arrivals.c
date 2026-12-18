#include "cutscene_view.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Arrival check failed at %d: %s\n",__LINE__,#x); return 1; } } while (0)

int main(int argc,char **argv) {
    CHECK(argc==4);
    MeshScene *live=mesh_scene_open(argv[1]),*cached=mesh_scene_open(argv[1]);
    CHECK(live && cached && mesh_load_sky(live,argv[2]) && mesh_load_sky(cached,argv[2]));
    CHECK(!mesh_load_port_frames(cached,argv[2]));
    CHECK(!mesh_begin_port_frame(cached,0));
    CHECK(mesh_load_port_frames(cached,argv[3]));
    CHECK(!mesh_begin_port_frame(cached,PORT_FRAMES));
    Game g;
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=FREE_FLIGHT;
    g.attitude=attitude_at(3.14159265f,0);
    g.chase_forward=g.attitude.forward;
    for (unsigned port=0;port<2;port++) {
        g.port_scene_site=port ? MAP_MINING_STATION : MAP_BREAKWATER;
        g.docked_at=g.port_scene_site;
        g.position=station_arrival_scene_position(&g);
        for (unsigned ship=0;ship<MINING_SHIP_COUNT;ship++) {
            g.mining.ship=ship;
            const ItemId fittings[]={NEEDLE,SURVEY_WEAPON,DEEP_CUT_WEAPON};
            g.loadout[CENTER]=fittings[ship];
            cutscene_begin(&g.cinematic,SCENE_ARRIVAL);
            for (unsigned i=0;i<=144;i++) {
                cutscene_world(live,&g);
                cutscene_world(cached,&g);
                unsigned diff=0;
                for (unsigned k=0;k<SCENE_WIDTH*SCENE_HEIGHT;k++)
                    diff+=mesh_pixels(live)[k]!=mesh_pixels(cached)[k];
                if (diff>0) fprintf(stderr,"port %u ship %u frame %u diff %u\n",port,ship,i,diff);
                CHECK(diff==0);
                g.cinematic.elapsed+=1.f/60;
            }
        }
    }
    for (unsigned mode=0;mode<2;mode++) for (unsigned path=0;path<DEPARTURE_PATHS;path++) {
        game_new(&g);
        g.stage=FREE_FLIGHT;
        g.docked_at=MAP_MINING_STATION;
        g.mining.ship=path==MINING_SHIP_COUNT ? COURIER_SHIP : path;
        if (path==MINING_SHIP_COUNT) g.loadout[DRIVE]=COURIER_DRIVE;
        if (g.mining.ship==DRIFTER_SHIP) g.loadout[CENTER]=DEEP_CUT_WEAPON;
        if (g.mining.ship==PROSPECTOR_SHIP) g.loadout[CENTER]=SURVEY_WEAPON;
        g.position=docked_position(&g);
        if (mode) {
            g.system_map=true;
            g.map_cursor=MAP_BREAKWATER;
            game_map_input(&g,(Input){.accept=true});
            CHECK(game_map_input(&g,(Input){.alternate=true}));
        } else game_step(&g,(Input){.launch=true},1.f/60);
        CHECK(g.cinematic.id==SCENE_DEPARTURE);
        unsigned ticks=0;
        while (g.cinematic.id==SCENE_DEPARTURE) {
            cutscene_world(live,&g);
            cutscene_world(cached,&g);
            if (memcmp(mesh_pixels(live),mesh_pixels(cached),SCENE_WIDTH*SCENE_HEIGHT*sizeof(uint32_t))) {
                fprintf(stderr,"Departure path %u differs at tick %u\n",path,ticks);
                return 1;
            }
            game_step(&g,(Input){0},1.f/60);
            CHECK(++ticks<=115);
        }
        CHECK(ticks>=114 && g.screen==FLIGHT && g.route.active==(mode!=0));
    }
    mesh_scene_close(live);
    mesh_scene_close(cached);
    return 0;
}
