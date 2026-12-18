#ifndef BRINK_SCORE_H
#define BRINK_SCORE_H
#include "game.h"

// Ordered to match tools/pack_audio.py.
typedef enum {
    HORIZON, FIRST_LIGHT, CROSSING, HOMEBOUND, DRIFT, BLUE_DUST, QUIET_ORBIT, FAR_SIGNALS,
    BREAKAWAY, PURSUIT, LAST_RESERVE, HARD_BURN, LOOSE_CARGO, ODD_JOBS, MISPLACED, ON_HOUSE,
    COLD_SIGNAL, AFTERGLOW, PORTSIDE, MUSIC_COUNT, SILENT=MUSIC_COUNT
} Track;
typedef enum {
    LATCH_SOUND, GATE_IN, GATE_OUT, CAPTURE_SOUND, PURCHASE_SOUND, PAYOUT_SOUND, FIT_SOUND, DENIED_SOUND,
    CONTACT_SOUND, ORE_SOUND, FULL_SOUND, PULSE_SOUND, NEEDLE_SOUND, LOCK_SOUND, LAUNCH_SOUND,
    SHIELD_HIT, HULL_HIT, EXPLOSION, EXPLOSION_A, EXPLOSION_B, EXPLOSION_C,
    DEPLETED, DAMAGED, INCOMING, REQUEST_OK, REQUEST_CANCEL, ENTERING, TRANSIT_DONE, CUE_COUNT
} SoundCue;
typedef struct {
    int mood;
    Track track, recent[3];
    float remaining, combat, gap, fade, aftermath;
    unsigned rotation;
    float port_wait;
    bool initialized,critical,extracting;
} Score;
bool score_step(Score *s,const Game *g,bool title,float dt,float played,const float durations[MUSIC_COUNT]);
bool score_pause_step(Score *s,float played,const float durations[MUSIC_COUNT]);
unsigned sound_events(const Game *old,const Game *g);
#endif
