#include "mesh.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Line %d: %s\n",__LINE__,#condition); return 1; } } while (0)

enum { PIXELS=SCENE_WIDTH*SCENE_HEIGHT };

static size_t occupied(const uint32_t *pixels) {
    size_t count=0;
    for (size_t i=0;i<PIXELS;i++) count+=(pixels[i]>>24)>0;
    return count;
}

static int silhouette_width(const uint32_t *pixels) {
    int left=SCENE_WIDTH,right=-1;
    for (int y=0;y<SCENE_HEIGHT;y++)
        for (int x=0;x<SCENE_WIDTH;x++) if (pixels[y*SCENE_WIDTH+x]>>24) {
            if (x<left) left=x;
            if (x>right) right=x;
        }
    return right>=left ? right-left+1 : 0;
}

static int chase_at_all_headings(MeshScene *scene,Lens lens) {
    const float headings[]={-3.13f,-1.57f,0,1.57f,3.13f};
    const float elevations[]={-1.57f,0,1.57f,3.14159265f};
    for (unsigned h=0;h<sizeof(headings)/sizeof(*headings);h++) {
        for (unsigned p=0;p<sizeof(elevations)/sizeof(*elevations);p++) {
            for (int direction=-1;direction<=1;direction+=2) {
                Game g;
                game_new(&g);
                g.attitude=attitude_at(headings[h],elevations[p]);
                g.chase_forward=g.attitude.forward;
                Camera previous=flight_camera(&g);
                for (int i=0;i<36;i++) {
                    flight_maneuver(&g,(Input){.x=direction},1.0f/60);
                    Camera camera=flight_camera(&g);
                    Vec body_right=g.attitude.right;
                    CHECK(dot(previous.forward,camera.forward)>.998f);
                    CHECK(dot(previous.right,camera.right)>.99f);
                    CHECK(fabsf(dot(camera.up,body_right))<.0001f);
                    CHECK(dot(camera.up,g.attitude.up)>.999f);
                    CHECK(dot(camera.forward,sub(g.position,camera.origin))>12.9f);
                    float wing_height=dot(camera.up,g.attitude.up)*sinf(g.bank);
                    CHECK(direction*wing_height<0);
                    previous=camera;
                }
                CHECK(fabsf(length(g.chase_forward)-1)<.0001f);
                CHECK(fabsf(g.bank)>.25f);
                mesh_scene_clear(scene);
                mesh_draw_attitude(scene,CUTTER_MESH,previous,lens,g.position,g.attitude,g.bank,CUTTER_SCALE);
                CHECK(occupied(mesh_pixels(scene))>800);
            }
        }
    }
    return 0;
}

int main(int argc,char **argv) {
    CHECK(argc==3);
    MeshScene *scene=mesh_scene_open(argv[1]);
    CHECK(scene!=NULL);
    const Camera camera={.origin={0,0,0},.right={1,0,0},.up={0,1,0},.forward={0,0,1}};
    const Lens lens={240,136,235,0,0,SCENE_WIDTH,SCENE_HEIGHT};
    uint32_t *reference=malloc(PIXELS*sizeof(*reference));
    uint32_t *early_ripple=malloc(PIXELS*sizeof(*early_ripple));
    CHECK(reference!=NULL && early_ripple!=NULL);

    for (int id=0;id<MESH_COUNT;id++) {
        mesh_scene_clear(scene);
        float distance=id==STATION_CORE_MESH ? 3850 : id==BARGE_MESH ? 590 : 155;
        if (id==CRUISE_GATE_MESH) distance=3600;
        if (id==JUMP_GATE_MESH) distance=8800;
        mesh_draw(scene,id,camera,lens,vec(0,-12,distance),.45f,.13f,.08f,1);
        CHECK(occupied(mesh_pixels(scene))>50);
    }
    CHECK(mesh_radius(scene,BARGE_MESH)>6*mesh_radius(scene,CUTTER_MESH)*CUTTER_SCALE);
    CHECK(mesh_radius(scene,STATION_CORE_MESH)>6*mesh_radius(scene,BARGE_MESH));
    CHECK(mesh_radius(scene,JUMP_GATE_MESH)>2.6f*mesh_radius(scene,CRUISE_GATE_MESH));

    mesh_scene_clear(scene);
    float guide_depth=235.0f*CRUISE_GATE_CAPTURE_RADIUS/70;
    mesh_draw_gate_guide(scene,camera,lens,vec(0,0,guide_depth),camera.forward);
    CHECK(silhouette_width(mesh_pixels(scene))==141);
    CHECK((mesh_pixels(scene)[136*SCENE_WIDTH+240]>>24)==0);

    mesh_scene_clear(scene);
    mesh_draw(scene,RAIDER_MESH,camera,lens,vec(0,0,200),0,0,0,RAIDER_SCALE);
    int near_width=silhouette_width(mesh_pixels(scene));
    mesh_scene_clear(scene);
    mesh_draw(scene,RAIDER_MESH,camera,lens,vec(0,0,400),0,0,0,RAIDER_SCALE);
    int far_width=silhouette_width(mesh_pixels(scene));
    CHECK(near_width>=38 && near_width<=45);
    CHECK(far_width>=18 && far_width<=22);
    CHECK(abs(near_width-2*far_width)<=4);

    const MeshId combat_hulls[]={CUTTER_MESH,LARK_MESH,MULE_MESH,RAIDER_MESH};
    for (unsigned i=0;i<sizeof(combat_hulls)/sizeof(combat_hulls[0]);i++) {
        MeshId id=combat_hulls[i];
        float radius=mesh_radius(scene,id);
        Vec origin=vec(0,0,3*radius);
        Attitude axes=attitude_at(0,0);
        mesh_scene_clear(scene);
        mesh_draw_attitude(scene,id,camera,lens,origin,axes,.2f,1);
        memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
        mesh_scene_clear(scene);
        mesh_draw_shielded(scene,id,camera,lens,origin,axes,.2f,1,
                          (ShieldRipple){.local_hit={0,0,-radius},.remaining=SHIELD_RIPPLE_SECONDS*.95f});
        const uint32_t *pixels=mesh_pixels(scene);
        size_t changed=0,painted=0;
        for (size_t p=0;p<PIXELS;p++) {
            CHECK((pixels[p]>>24)==(reference[p]>>24));
            changed+=pixels[p]!=reference[p];
            painted+=(pixels[p]>>24)>0;
        }
        CHECK(changed>0 && changed<painted);
        memcpy(early_ripple,pixels,PIXELS*sizeof(*early_ripple));
        mesh_scene_clear(scene);
        mesh_draw_shielded(scene,id,camera,lens,origin,axes,.2f,1,
                          (ShieldRipple){.local_hit={0,0,-radius},.remaining=SHIELD_RIPPLE_SECONDS*.65f});
        size_t outward=0;
        pixels=mesh_pixels(scene);
        for (size_t p=0;p<PIXELS;p++) {
            CHECK((pixels[p]>>24)==(reference[p]>>24));
            outward+=early_ripple[p]==reference[p] && pixels[p]!=reference[p];
        }
        CHECK(outward>0);
        mesh_scene_clear(scene);
        mesh_draw_shielded(scene,id,camera,lens,origin,axes,.2f,1,
                          (ShieldRipple){.local_hit={0,0,-radius},.remaining=0});
        CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))==0);
    }
    free(early_ripple);

    // At targeting range the ripple must still tint several pixels strongly
    // at the start of the hit even though the hull covers very few pixels.
    Vec distant_raider=vec(80,12,1320);
    Attitude raider_axes=attitude_at(.7f,.03f);
    Attitude raider_body=bank_attitude(raider_axes,.22f);
    Vec impact=vec(8,2,-15);
    ShieldRipple distant_hit={
        .local_hit=vec(dot(impact,raider_body.right),dot(impact,raider_body.up),
                       dot(impact,raider_body.forward)),
        .remaining=SHIELD_RIPPLE_SECONDS-1.f/60
    };
    mesh_scene_clear(scene);
    mesh_draw_attitude(scene,RAIDER_MESH,camera,lens,distant_raider,raider_axes,.22f,RAIDER_SCALE);
    memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
    mesh_scene_clear(scene);
    mesh_draw_shielded(scene,RAIDER_MESH,camera,lens,distant_raider,raider_axes,.22f,RAIDER_SCALE,distant_hit);
    const uint32_t *distant_pixels=mesh_pixels(scene);
    unsigned blue_gain=0;
    for (size_t p=0;p<PIXELS;p++) {
        CHECK((distant_pixels[p]>>24)==(reference[p]>>24));
        unsigned blue=(distant_pixels[p]>>16)&255u;
        unsigned original=(reference[p]>>16)&255u;
        blue_gain+=blue>=original+30;
    }
    CHECK(blue_gain>=4);

    Game loadout;
    game_new(&loadout);
    loadout.position=vec(0,-14,180);
    loadout.attitude=attitude_at(.55f,.08f);
    loadout.bank=.15f;
    Vec sight=add(loadout.position,scale(loadout.attitude.forward,420));
    mesh_scene_clear(scene);
    mesh_draw_cutter(scene,camera,lens,&loadout,1,sight);
    memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
    loadout.loadout[CENTER]=NEEDLE;
    mesh_scene_clear(scene);
    mesh_draw_cutter(scene,camera,lens,&loadout,1,sight);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))!=0);
    memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
    loadout.loadout[CENTER]=KITE;
    mesh_scene_clear(scene);
    mesh_draw_cutter(scene,camera,lens,&loadout,1,sight);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))!=0);
    memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
    mesh_scene_clear(scene);
    mesh_draw_cutter(scene,camera,lens,&loadout,1,add(sight,vec(145,90,0)));
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))!=0);
    loadout.loadout[CENTER]=EMPTY;
    mesh_scene_clear(scene);
    mesh_draw_cutter(scene,camera,lens,&loadout,1,sight);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))!=0);

    mesh_scene_clear(scene);
    mesh_draw(scene,CUTTER_MESH,camera,lens,vec(0,-12,145),.31f,-.2f,.17f,1);
    memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
    mesh_scene_clear(scene);
    mesh_draw(scene,CUTTER_MESH,camera,lens,vec(0,-12,145),1.2f,.2f,-.19f,1);
    CHECK(occupied(mesh_pixels(scene))>100);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))!=0);

    mesh_scene_clear(scene);
    mesh_draw(scene,STATION_MESH,camera,lens,vec(0,0,200),0,0,0,1);
    mesh_draw(scene,CUTTER_MESH,camera,lens,vec(0,0,120),1,0,0,.7f);
    memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
    mesh_scene_clear(scene);
    mesh_draw(scene,CUTTER_MESH,camera,lens,vec(0,0,120),1,0,0,.7f);
    mesh_draw(scene,STATION_MESH,camera,lens,vec(0,0,200),0,0,0,1);
    CHECK(occupied(mesh_pixels(scene))>100);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))==0);

    mesh_scene_clear(scene);
    mesh_draw(scene,BEACON_MESH,camera,lens,vec(0,0,12),.65f,.15f,0,.7f);
    CHECK(occupied(mesh_pixels(scene))>100);
    mesh_scene_clear(scene);
    mesh_draw(scene,BEACON_MESH,camera,lens,vec(0,0,-100),0,0,0,1);
    CHECK(occupied(mesh_pixels(scene))==0);

    CHECK(chase_at_all_headings(scene,lens)==0);
    CHECK(mesh_load_sky(scene,argv[2]));
    mesh_scene_clear(scene);
    mesh_draw_sky(scene,camera,lens);
    CHECK(occupied(mesh_pixels(scene))==PIXELS);
    memcpy(reference,mesh_pixels(scene),PIXELS*sizeof(*reference));
    mesh_draw(scene,STATION_MESH,camera,lens,vec(0,0,225),3.14159265f,0,0,1);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))!=0);
    Camera sky_translation=camera;
    sky_translation.origin=vec(290,-170,800);
    mesh_begin_flight(scene,sky_translation,lens);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))==0);
    const Lens vita_lens={225,127.5f,220.3125f,0,0,450,255};
    mesh_scene_clear(scene);
    mesh_begin_flight(scene,camera,vita_lens);
    const uint32_t *low_res=mesh_pixels(scene);
    CHECK((low_res[254*SCENE_WIDTH+449]>>24)>0);
    CHECK(low_res[254*SCENE_WIDTH+450]==0 && low_res[255*SCENE_WIDTH]==0);
    mesh_begin_flight(scene,camera,lens);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))==0);
    Camera upside_down={.forward={0,0,-1},.right={1,0,0},.up={0,-1,0}};
    mesh_draw_sky(scene,upside_down,lens);
    CHECK(occupied(mesh_pixels(scene))==PIXELS);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))!=0);

    mesh_scene_clear(scene);
    mesh_draw_distant_sector(scene,camera,lens);
    const uint32_t *background=mesh_pixels(scene);
    CHECK((background[93*SCENE_WIDTH+348]>>24)>0);
    CHECK((background[102*SCENE_WIDTH+117]>>24)>0);
    CHECK(occupied(background)<PIXELS/4);
    memcpy(reference,background,PIXELS*sizeof(*reference));
    Camera moved=camera;
    moved.origin=vec(800,-180,1600);
    mesh_scene_clear(scene);
    mesh_draw_distant_sector(scene,moved,lens);
    CHECK(memcmp(reference,mesh_pixels(scene),PIXELS*sizeof(*reference))==0);
    mesh_scene_clear(scene);
    mesh_draw_distant_sector(scene,upside_down,lens);
    CHECK(occupied(mesh_pixels(scene))==0);

    free(reference);
    mesh_scene_close(scene);
    puts("Mesh depth, clipping, chase stability across headings, and left/right banking passed.");
    return 0;
}
