#include "dock_cursor.h"
#include "game.h"

#include <math.h>
#include <stddef.h>

const DockTarget *dock_hover(const DockCursor *cursor) {
    for (unsigned i=cursor->count;i>0;i--) {
        const DockTarget *target=&cursor->targets[i-1];
        if (cursor->x>=target->x && cursor->x<target->x+target->w &&
            cursor->y>=target->y && cursor->y<target->y+target->h)
            return target;
    }
    return NULL;
}

static void jump(DockCursor *cursor,int dx,int dy) {
    const DockTarget *current=dock_hover(cursor);
    float best=INFINITY;
    const DockTarget *next=NULL;
    for (unsigned i=0;i<cursor->count;i++) {
        const DockTarget *target=&cursor->targets[i];
        if (target==current) continue;
        float x=target->x+target->w*.5f-cursor->x;
        float y=target->y+target->h*.5f-cursor->y;
        float ahead=x*dx+y*dy, across=fabsf(y*dx-x*dy);
        float score=ahead+3*across+(across>ahead ? 1000 : 0);
        if (ahead>0 && score<best) {
            best=score;
            next=target;
        }
    }
    if (!next && !current && cursor->count) next=&cursor->targets[0];
    if (next) {
        cursor->x=next->x+next->w*.5f;
        cursor->y=next->y+next->h*.5f;
    }
}

DockTarget dock_cursor_step(DockCursor *cursor,float x,float y,int dx,int dy,
                            bool pressed,bool held,bool cancel) {
    cursor->flash=fmaxf(0,cursor->flash-1.0f/60);
    if (dx || dy) jump(cursor,dx,dy);
    float magnitude=hypotf(x,y);
    if (magnitude>0) {
        float effort=fminf(magnitude,1);
        float move=(2+9*effort*effort)*effort/magnitude;
        cursor->x=clamp(cursor->x+x*move,13,947);
        cursor->y=clamp(cursor->y+y*move,13,531);
    }
    const DockTarget *hover=dock_hover(cursor);
    if (!cancel && pressed && hover &&
        (hover->action==DOCK_SERVICE || hover->action==DOCK_BENCH_SELECT ||
         hover->action==DOCK_REFINE_RECIPE || hover->action==DOCK_REFINE_QUANTITY ||
         hover->action==DOCK_KILN_PAGE || hover->action==DOCK_KILN_ROUTE ||
         hover->action==DOCK_COMMODITY || hover->action==DOCK_SHOP_QUANTITY || hover->action==DOCK_DEALER_ITEM ||
         hover->action==DOCK_DEALER_SLOT || hover->action==DOCK_DEALER_CATEGORY ||
         hover->action==DOCK_SHIP || hover->action==DOCK_TAB || hover->action==DOCK_EXCHANGE || hover->action==DOCK_STORAGE_ITEM ||
         hover->action==DOCK_CARGO || hover->action==DOCK_CARGO_ACTION ||
         hover->action==DOCK_LAUNCH_PAGE || hover->action==DOCK_CONTRACT_MAP ||
         hover->action==DOCK_TRADER_SLOT || hover->action==DOCK_BOUNTY ||
         hover->action==DOCK_MINING_ROW || hover->action==DOCK_TOW_ROW || hover->action==DOCK_TOW_BOARD ||
         hover->action==DOCK_MISSION || hover->action==DOCK_MAP_SITE ||
         hover->action==DOCK_MAP_ZOOM || hover->action==DOCK_TRAVEL_REVIEW || hover->action==DOCK_MAP_PIN)) {
        cursor->armed=false;
        cursor->frames=0;
        return *hover;
    }
    if (cancel || !held || !hover) cursor->armed=false;
    else if (pressed) {
        cursor->armed=true;
        cursor->start=*hover;
    }
    const DockTarget *start=&cursor->start;
    if (cursor->armed && (hover->action!=start->action || hover->id!=start->id ||
                          hover->x!=start->x || hover->y!=start->y ||
                          hover->w!=start->w || hover->h!=start->h))
        cursor->armed=false;
    if (!cursor->armed) cursor->frames=0;
    else if (++cursor->frames>=DOCK_CONFIRM_FRAMES) {
        cursor->armed=false;
        cursor->frames=0;
        cursor->flash=.13f;
        return *hover;
    }
    return (DockTarget){0};
}
