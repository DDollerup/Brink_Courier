#include "checkpoint.h"
#include "game.h"
#include "title.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"Line %d: %s\n",__LINE__,#condition); exit(1); } } while (0)

static unsigned frames;

static void tick(Game *g, Input in) {
    game_step(g,in,1.0f/60);
    frames++;
}

static void exit_scene(Game *g, SceneId id, bool skip) {
    CHECK(g->cinematic.id==id);
    Stage stage=g->stage;
    Screen screen=g->screen;
    Vec position=g->position, barge=g->barge;
    float speed=g->speed, hull=g->hull, escort=g->escort_health;
    int credits=g->credits;
    if (skip) {
        tick(g,(Input){.back=true,.accept=true,.fire=true});
    } else {
        for (int i=0;i<60*45 && g->cinematic.id!=SCENE_NONE;i++) tick(g,(Input){0});
    }
    CHECK(g->cinematic.id==SCENE_NONE && g->stage==stage && g->screen==screen);
    CHECK(g->position.x==position.x && g->position.y==position.y && g->position.z==position.z);
    CHECK(g->barge.x==barge.x && g->barge.y==barge.y && g->barge.z==barge.z);
    CHECK(g->speed==speed && g->hull==hull && g->escort_health==escort && g->credits==credits);
}

static Input steer(const Game *g,Vec destination) {
    Vec d=sub(destination,g->position);
    float ahead=dot(d,g->attitude.forward);
    float right=dot(d,g->attitude.right),up=dot(d,g->attitude.up);
    float yaw=atan2f(right,ahead);
    float pitch=atan2f(up,hypotf(right,ahead));
    return (Input){.x=clamp(yaw*5,-1,1),.y=-clamp(pitch*5,-1,1)};
}

static void approach(Game *g, Vec pos, float range) {
    for (int frame=0;frame<60*90 && length(sub(pos,g->position))>range;frame++) {
        Input in=steer(g,pos);
        in.brake=fabsf(in.x)>.7f || fabsf(in.y)>.7f;
        in.up=g->throttle<.57f;
        tick(g,in);
    }
    CHECK(length(sub(pos,g->position))<=range);
}

static void fly_route_leg(Game *g) {
    Stage stage=g->stage;
    unsigned leg=g->route_leg;
    Waypoint waypoint=chapter_waypoint(g);
    bool pier=stage==BEACON && leg==0;
    if (waypoint.speed_limit>0) {
        Game too_fast=*g;
        too_fast.position=waypoint.position;
        too_fast.velocity=scale(g->attitude.forward,180);
        too_fast.speed=180;
        game_step(&too_fast,(Input){0},1.0f/60);
        CHECK(too_fast.stage==stage && too_fast.route_leg==leg);
        CHECK(too_fast.speed>waypoint.speed_limit);
    }
    for (int frame=0;frame<60*200 && g->stage==stage && g->route_leg==leg;frame++) {
        float distance=length(sub(waypoint.position,g->position));
        Input in=steer(g,waypoint.position);
        bool turning=fabsf(in.x)>.55f || fabsf(in.y)>.55f;
        bool slow=waypoint.speed_limit>0 && distance<waypoint.radius+750;
        float throttle=slow && waypoint.speed_limit<70 ? .4f : slow ? .6f : .8f;
        in.up=g->throttle<throttle-.05f;
        in.down=g->throttle>throttle+.05f;
        in.brake=turning || (slow && g->speed>waypoint.speed_limit);
        in.faster=pier && !turning && g->energy>25;
        in.cruise=!pier && !turning && !slow && distance>waypoint.radius+1000 &&
                  !g->cruising && g->cruise_charge==0;
        tick(g,in);
    }
    CHECK(g->stage!=stage || g->route_leg==leg+1);
}

static void inspect(Game *g,ShopPanel panel,int row) {
    tick(g,(Input){.pause=true});
    tick(g,(Input){.back=true});
    CHECK(g->station_page==STATION_HUB);
    bool supplies=panel==SHOP_INVENTORY ? row>=INV_SEAL : row>=SALE_CELL;
    StationPage page=supplies ? STATION_EXCHANGE : STATION_OUTFITTER;
    for (int attempt=0;attempt<STATION_PAGES && g->station_service!=page;attempt++)
        tick(g,(Input){.down=true});
    tick(g,(Input){.accept=true});
    CHECK(g->station_page==page);
    for (int attempt=0;attempt<2 && g->shop_panel!=panel;attempt++)
        tick(g,(Input){.drift=g->shop_panel>panel,.aim_mode=g->shop_panel<panel});
    CHECK(g->shop_panel==panel);
    for (int attempt=0;attempt<INVENTORY_ROWS &&
         (panel==SHOP_INVENTORY ? g->inventory_row : g->dealer_row)!=row;attempt++)
        tick(g,(Input){.down=true});
    CHECK((panel==SHOP_INVENTORY ? g->inventory_row : g->dealer_row)==row);
    int credits=g->credits;
    tick(g,(Input){.accept=true});
    CHECK(g->shop_panel==SHOP_TRANSACTION && g->shop_source==panel && g->credits==credits);
}

static void choose_title(TitleMenu *menu,Game *g,Checkpoint *state,TitleChoice choice) {
    CHECK(menu->active && menu->page==TITLE_HOME);
    for (unsigned i=0;i<TITLE_CHOICES && menu->row!=(unsigned)choice;i++)
        CHECK(title_step(menu,(Input){.down=true},g,state));
    CHECK(menu->row==(unsigned)choice);
}

static void test_title(void) {
    TitleMenu menu;
    Checkpoint state;
    Game g;
    game_new(&g);
    title_init(&menu,".");
    CHECK(menu.row==TITLE_CONTINUE && title_continue_slot(&menu)==0 && title_pitch(&menu));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && g.screen==DEBRIEF && g.credits==185 && g.invert_y && state.slot==0);

    title_open(&menu,false);
    choose_title(&menu,&g,&state,TITLE_START);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.page==TITLE_NEW_SLOT && menu.slot==1);
    CHECK(title_step(&menu,(Input){.up=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.active && menu.notice && checkpoint_info(".",0).stage==FILED);
    CHECK(title_step(&menu,(Input){.down=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && state.slot==1 && state.generation==1 && g.credits==90);

    g.credits=101;
    CHECK(checkpoint_update(&state,&g,"."));
    CHECK(checkpoint_info(".",1).credits==101 && checkpoint_info(".",0).credits==185);
    title_init(&menu,".");
    CHECK(title_continue_slot(&menu)==1);
    choose_title(&menu,&g,&state,TITLE_OPTIONS);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(title_pitch(&menu));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!title_pitch(&menu));
    title_init(&menu,".");
    CHECK(!title_pitch(&menu) && title_continue_slot(&menu)==1);

    choose_title(&menu,&g,&state,TITLE_LOAD);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.page==TITLE_LOAD_SLOT && menu.slot==1);
    CHECK(title_step(&menu,(Input){.up=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(!menu.active && state.slot==0 && g.credits==185 && !g.invert_y);

    title_open(&menu,true);
    CHECK(menu.page==TITLE_CONFIRM_RETURN && !menu.confirm);
    CHECK(title_step(&menu,(Input){.back=true},&g,&state));
    CHECK(!menu.active);
    title_open(&menu,false);
    choose_title(&menu,&g,&state,TITLE_DELETE);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(title_step(&menu,(Input){.down=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(menu.page==TITLE_CONFIRM_DELETE && !menu.confirm);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(checkpoint_info(".",1).credits==101);
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(title_step(&menu,(Input){.down=true},&g,&state));
    CHECK(title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(checkpoint_info(".",1).status==SAVE_EMPTY && checkpoint_info(".",0).status==SAVE_VALID);
    CHECK(fopen("./brink-2-0.sav","rb")==NULL && fopen("./brink-2-1.sav","rb")==NULL);

    FILE *invalid=fopen("./brink-3-1.sav","w");
    CHECK(invalid && fclose(invalid)==0);
    CHECK(checkpoint_info(".",2).status==SAVE_UNREADABLE);
    CHECK(!checkpoint_create(&state,&g,".",2));
    CHECK(checkpoint_delete(".",2));
    CHECK(checkpoint_info(".",2).status==SAVE_EMPTY);

    CHECK(title_step(&menu,(Input){.back=true},&g,&state));
    choose_title(&menu,&g,&state,TITLE_EXIT);
    CHECK(!title_step(&menu,(Input){.accept=true},&g,&state));
    CHECK(checkpoint_delete(".",0) && remove("./brink-options.cfg")==0);
}

int main(void) {
    Game loadout;
    game_new(&loadout);
    inspect(&loadout,SHOP_DEALER,SALE_KITE);
    CHECK(shop_quote(&loadout).credits==-64);
    tick(&loadout,(Input){.back=true});
    CHECK(loadout.shop_panel==SHOP_DEALER && loadout.credits==90);
    tick(&loadout,(Input){.accept=true});
    tick(&loadout,(Input){.accept=true});
    CHECK(loadout.credits==26 && spare_guns(&loadout,KITE)==1 && mounted_gun(&loadout,2)==EMPTY);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==KITE && loadout.guns_enabled==7);
    inspect(&loadout,SHOP_DEALER,SALE_ROUND);
    tick(&loadout,(Input){.accept=true});
    CHECK(loadout.rounds==1 && loadout.credits==14);
    inspect(&loadout,SHOP_INVENTORY,INV_CENTER);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==EMPTY && spare_guns(&loadout,KITE)==1 && loadout.guns_enabled==3);
    inspect(&loadout,SHOP_INVENTORY,INV_KITE);
    CHECK(shop_can_sell(&loadout));
    tick(&loadout,(Input){.alternate=true});
    CHECK(shop_quote(&loadout).action==SHOP_SELL && shop_quote(&loadout).credits==32);
    tick(&loadout,(Input){.accept=true});
    CHECK(loadout.credits==46 && spare_guns(&loadout,KITE)==0 && loadout.rounds==1);
    loadout.credits=215;
    inspect(&loadout,SHOP_DEALER,SALE_NEEDLE);
    tick(&loadout,(Input){.accept=true});
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE);
    inspect(&loadout,SHOP_DEALER,SALE_KITE);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE && spare_guns(&loadout,KITE)==1);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==KITE && spare_guns(&loadout,NEEDLE)==1);
    inspect(&loadout,SHOP_INVENTORY,INV_NEEDLE);
    tick(&loadout,(Input){.accept=true});
    CHECK(mounted_gun(&loadout,2)==NEEDLE && spare_guns(&loadout,KITE)==1 && loadout.credits==11);

    Game g;
    game_new(&g);
    CHECK(g.station_page==STATION_HUB && g.station_service==STATION_OPS);
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==BERTH && g.station_page==STATION_OPS);
    tick(&g,(Input){.back=true});
    CHECK(g.station_page==STATION_HUB);
    inspect(&g,SHOP_INVENTORY,INV_SEAL);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==90 && g.stage==LAUNCH);
    tick(&g,(Input){.pause=true});
    unsigned launch_frame=frames;
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==FLIGHT && g.stage==CONTROLS && g.cinematic.id==SCENE_LAUNCH);
    tick(&g,(Input){.pause=true});
    float elapsed=g.cinematic.elapsed;
    tick(&g,(Input){.accept=true,.faster=true,.up=true});
    CHECK(g.cinematic.paused && g.cinematic.elapsed==elapsed && g.cinematic.cue==0);
    CHECK(g.throttle==.30f && !g.boosted);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true,.fire=true});
    CHECK(g.cinematic.cue==1 && g.trace_time==0);
    exit_scene(&g,SCENE_LAUNCH,false);
    tick(&g,(Input){.x=.5f,.faster=true,.up=true});
    CHECK(g.stage==BEACON);
    const RadioId outbound_calls[]={RADIO_NONE,RADIO_PIER,RADIO_RANGE,RADIO_EDGE};
    while (g.stage==BEACON) {
        fly_route_leg(&g);
        if (g.stage==BEACON) CHECK(g.radio.id==outbound_calls[g.route_leg]);
    }
    CHECK(g.stage==TRACK && g.enemies[0].alive);
    CHECK(g.radio.id==RADIO_NONE);
    tick(&g,(Input){.accept=true,.fire=true});
    for (int n=0;n<100 && g.stage==TRACK;n++) tick(&g,(Input){.brake=true,.fire=true});
    CHECK(g.stage==DEFEND && g.enemies[1].alive && g.enemies[2].alive);
    Game skipped=g;
    exit_scene(&skipped,SCENE_AMBUSH,true);
    exit_scene(&g,SCENE_AMBUSH,false);
    tick(&g,(Input){.pause=true});
    float speed=g.speed;
    tick(&g,(Input){.faster=true});
    CHECK(g.screen==PAUSE && g.speed==speed);
    tick(&g,(Input){.pause=true});
    for (int n=0;n<60*45 && g.stage==DEFEND && g.screen==FLIGHT;n++) {
        int id=g.target;
        if (id<0) {
            tick(&g,(Input){.accept=true,.brake=true});
            continue;
        }
        Input in=steer(&g,g.enemies[id].position);
        in.brake=length(sub(g.enemies[id].position,g.position))<300;
        in.fire=true;
        tick(&g,in);
    }
    CHECK(g.stage==RECOVER && g.escort_health>0);
    exit_scene(&g,SCENE_RECORDER,false);
    approach(&g,g.cargo,77);
    for (int n=0;n<60;n++) tick(&g,(Input){.brake=true});
    tick(&g,(Input){.accept=true,.brake=true});
    CHECK(g.stage==RETURN && g.salvage==1 && g.radio.id==RADIO_RECOVERY);
    fly_route_leg(&g);
    CHECK(g.radio.id==RADIO_RETURN);
    while (g.route_leg<CHAPTER_DOCK_LEG) fly_route_leg(&g);
    approach(&g,g.station,124);
    for (int n=0;n<60;n++) tick(&g,(Input){.brake=true});
    tick(&g,(Input){.accept=true,.brake=true});
    CHECK(g.screen==BERTH && g.stage==OUTFIT && g.credits==215 && g.radio.id==RADIO_NONE);
    exit_scene(&g,SCENE_DOCK,false);
    CHECK(g.station_page==STATION_HUB && g.station_service==STATION_EXCHANGE);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==OUTFIT);
    inspect(&g,SHOP_INVENTORY,INV_SEAL);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==325 && g.salvage==0 && g.sold);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==325);
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && spare_guns(&g,NEEDLE)==1 && !g.equipped);
    inspect(&g,SHOP_INVENTORY,INV_PORT);
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    CHECK(shop_blocker(&g,shop_quote(&g))!=NULL);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,0)==PULSE && spare_guns(&g,NEEDLE)==1);
    inspect(&g,SHOP_INVENTORY,INV_CENTER);
    inspect(&g,SHOP_DEALER,SALE_NEEDLE);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,2)==NEEDLE && g.equipped);
    inspect(&g,SHOP_INVENTORY,INV_CENTER);
    tick(&g,(Input){.accept=true});
    CHECK(mounted_gun(&g,2)==EMPTY && !g.equipped);
    inspect(&g,SHOP_INVENTORY,INV_NEEDLE);
    tick(&g,(Input){.accept=true});
    CHECK(g.credits==185 && mounted_gun(&g,2)==NEEDLE);
    g.guns_enabled&=~(1u<<2);
    inspect(&g,SHOP_INVENTORY,INV_CENTER);
    CHECK(shop_quote(&g).action==SHOP_ARM);
    tick(&g,(Input){.accept=true});
    CHECK(g.guns_enabled&(1u<<2));

    const char *slot1="./brink-1.sav",*slot0="./brink-0.sav";
    CHECK(fopen(slot1,"rb")==NULL && fopen(slot0,"rb")==NULL);
    Checkpoint state;
    Game restored;
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    checkpoint_update(&state,&g,".");
    CHECK(state.generation==1);
    tick(&g,(Input){.pause=true});
    tick(&g,(Input){.accept=true});
    CHECK(g.stage==FILED && g.screen==DEBRIEF && g.cinematic.id==SCENE_REPORT);
    checkpoint_update(&state,&g,".");
    CHECK(state.generation==2);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==FILED && restored.credits==185 && mounted_gun(&restored,2)==NEEDLE);
    CHECK(mounted_gun(&restored,0)==PULSE && mounted_gun(&restored,1)==PULSE && restored.guns_enabled==7);
    CHECK(restored.cinematic.id==SCENE_NONE);
    exit_scene(&g,SCENE_REPORT,false);
    float duration=(frames-launch_frame)/60.0f;
    printf("Chapter 1 launch to debrief took %.1f seconds of gameplay.\n",duration);
    CHECK(duration>=600 && duration<=900);
    FILE *corrupt=fopen(slot0,"wb");
    CHECK(corrupt!=NULL);
    CHECK(fputs("interrupted write",corrupt)>=0 && fclose(corrupt)==0);
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==OUTFIT && restored.sold && restored.equipped);
    CHECK(remove(slot0)==0 && remove(slot1)==0);

    const uint32_t previous_version[]={0x42434b31,9,8,185,1,0,23,1,2,4,3,0x241698ba};
    FILE *old=fopen(slot1,"wb");
    CHECK(old && fwrite(previous_version,sizeof(previous_version),1,old)==1 && fclose(old)==0);
    game_new(&restored);
    checkpoint_load(&state,&restored,".");
    CHECK(restored.stage==FILED && restored.credits==185 && restored.invert_y && restored.batteries==1);
    CHECK(mounted_gun(&restored,0)==PULSE && mounted_gun(&restored,1)==PULSE);
    CHECK(mounted_gun(&restored,2)==NEEDLE && restored.guns_enabled==7 && state.generation==9);
    test_title();

    g.screen=FLIGHT;
    g.hull=0;
    tick(&g,(Input){0});
    CHECK(g.screen==LOST);
    tick(&g,(Input){.accept=true});
    CHECK(g.screen==FLIGHT && g.stage==CONTROLS && g.hull==100 && g.cinematic.id==SCENE_NONE);
    puts("Chapter 1 walkthrough, cinematics, transactions, retry and checkpoint recovery passed.");
    return 0;
}
