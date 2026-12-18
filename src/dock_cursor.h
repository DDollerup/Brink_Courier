#ifndef BRINK_DOCK_CURSOR_H
#define BRINK_DOCK_CURSOR_H

#include <stdbool.h>

typedef enum {
    DOCK_NONE, DOCK_ACCEPT, DOCK_ALTERNATE, DOCK_BACK, DOCK_LAUNCH,
    DOCK_STATION, DOCK_STOCK, DOCK_HOLD, DOCK_BOUNTY, DOCK_BOUNTY_ACCEPT, DOCK_MINING_TAB, DOCK_MINING_ROW,
    DOCK_MAP_SITE, DOCK_MAP_ZOOM, DOCK_TRAVEL_REVIEW, DOCK_BENCH, DOCK_SHIP, DOCK_TAB,
    DOCK_CARGO, DOCK_CARGO_MOVE, DOCK_CARGO_ACTION, DOCK_CARGO_SHIP, DOCK_LESS, DOCK_MORE,
    DOCK_PAD_PRIMARY, DOCK_LAUNCH_PAGE, DOCK_CONTRACT_MAP, DOCK_TRADER_SLOT,
    DOCK_MISSION, DOCK_OPTION, DOCK_SAVE_SLOT, DOCK_CONFIRM,
    DOCK_SERVICE, DOCK_BENCH_SELECT, DOCK_COMMODITY, DOCK_SHOP_QUANTITY, DOCK_DEALER_SLOT, DOCK_DEALER_ITEM,
    DOCK_DEALER_CATEGORY, DOCK_EXCHANGE, DOCK_STORAGE_ITEM, DOCK_MAP_PIN, DOCK_MAP_CLEAR, DOCK_REFINE_RECIPE, DOCK_REFINE_QUANTITY, DOCK_REFINE,
    DOCK_KILN_PAGE, DOCK_KILN_CONFIRM, DOCK_KILN_ROUTE, DOCK_TOW_BOARD, DOCK_TOW_ROW
} DockAction;

typedef struct {
    DockAction action;
    int id, x, y, w, h;
} DockTarget;

enum { DOCK_TARGET_LIMIT=64, DOCK_CONFIRM_FRAMES=21 };

typedef struct {
    DockTarget targets[DOCK_TARGET_LIMIT], start;
    unsigned count, frames;
    float x,y, flash;
    bool visible, collecting, armed;
} DockCursor;

const DockTarget *dock_hover(const DockCursor *cursor);
DockTarget dock_cursor_step(DockCursor *cursor,float x,float y,int dx,int dy,
                            bool pressed,bool held,bool cancel);

#endif
