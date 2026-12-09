#include "dock_cursor.h"
#include "game.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { fprintf(stderr,"Dock cursor test failed on line %d\n",__LINE__); exit(1); } \
} while (0)

static DockAction hold(DockCursor *cursor,bool first) {
    return dock_cursor_step(cursor,0,0,0,0,first,true,false).action;
}

int main(void) {
    DockCursor cursor={
        .x=100,.y=100,.count=2,
        .targets={{DOCK_ACCEPT,0,80,80,40,40},{DOCK_LAUNCH,0,130,80,40,40}}
    };
    CHECK(hold(&cursor,true)==DOCK_NONE);
    CHECK(cursor.frames==1);
    CHECK(dock_cursor_step(&cursor,0,0,0,0,false,false,false).action==DOCK_NONE);
    CHECK(cursor.frames==0);

    CHECK(hold(&cursor,true)==DOCK_NONE);
    CHECK(dock_cursor_step(&cursor,0,0,1,0,false,true,false).action==DOCK_NONE);
    CHECK(dock_hover(&cursor)->action==DOCK_LAUNCH);
    for (int i=0;i<DOCK_CONFIRM_FRAMES;i++) CHECK(hold(&cursor,false)==DOCK_NONE);
    CHECK(cursor.frames==0);

    for (int i=0;i<DOCK_CONFIRM_FRAMES-1;i++) CHECK(hold(&cursor,i==0)==DOCK_NONE);
    CHECK(hold(&cursor,false)==DOCK_LAUNCH);
    CHECK(cursor.flash>0);
    for (int i=0;i<DOCK_CONFIRM_FRAMES;i++) CHECK(hold(&cursor,false)==DOCK_NONE);
    CHECK(hold(&cursor,true)==DOCK_NONE);
    cursor.targets[1].id++;
    CHECK(hold(&cursor,false)==DOCK_NONE);
    CHECK(!cursor.armed);

    cursor.targets[1].action=DOCK_TAB;
    CHECK(hold(&cursor,true)==DOCK_TAB);
    CHECK(!cursor.armed && !cursor.frames);
    cursor.targets[1].action=DOCK_CARGO_MOVE;
    for (int i=0;i<DOCK_CONFIRM_FRAMES-1;i++) CHECK(hold(&cursor,i==0)==DOCK_NONE);
    CHECK(hold(&cursor,false)==DOCK_CARGO_MOVE);

    Game g;
    game_new(&g);
    g.stage=FREE_FLIGHT;
    g.station_page=STATION_CONTRACTS;
    g.world_seconds=BOARD_REFRESH_SECONDS-1;
    g.clock_fraction=.9f;
    unsigned previous=board_offer(&g,0).id;
    game_step(&g,(Input){.accept=true,.bounty_offer_id=previous},1.0f/60);
    CHECK(g.world_seconds==BOARD_REFRESH_SECONDS);
    CHECK(g.contract_status==CONTRACT_NONE);
    unsigned current=board_offer(&g,0).id;
    game_step(&g,(Input){.accept=true,.bounty_offer_id=current},1.0f/60);
    CHECK(g.contract_status==CONTRACT_ACTIVE);
    CHECK(g.contract_id==current);
    return 0;
}
