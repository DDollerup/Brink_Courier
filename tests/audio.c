#include "soundtrack.h"
#include "title.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Audio check failed at %d: %s\n",__LINE__,#x); exit(1); } } while(0)
#define HAS(cue) (sound_events(&old,&g)&(1u<<(cue)))

static int block_peak(void) {
    int16_t block[1024]={0};
    soundtrack_mix(block);
    int peak=0;
    for (int i=0;i<1024;i++) if (abs(block[i])>peak) peak=abs(block[i]);
    return peak;
}

static void combat_audio(void) {
    Game g;
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=FREE_FLIGHT;
    unsigned char levels[LEVELS]={100,0,0,100,0};
    CHECK(soundtrack_open(""));
    soundtrack_update(&g,false,false,levels,.016f);
    const SoundCue cues[]={PULSE_SOUND,NEEDLE_SOUND,SHIELD_HIT,HULL_HIT};
    for (unsigned i=0;i<4;i++) {
        soundtrack_notify(cues[i]);
        CHECK(block_peak()>100);
        for (int j=0;j<60;j++) block_peak();
        CHECK(block_peak()==0);
    }
    // A second Pulse must not rewind the first one's tail.
    soundtrack_notify(PULSE_SOUND);
    int first=block_peak();
    for (int j=1;j<19;j++) block_peak();
    soundtrack_notify(PULSE_SOUND);
    CHECK(block_peak()!=first);
    for (int j=0;j<60;j++) block_peak();
    EnemyBehavior fit={.gun=PULSE};
    Enemy *e=&g.enemies[1];
    *e=(Enemy){.alive=true,.behavior=&fit,.shot=1.5f};
    soundtrack_update(&g,false,false,levels,.016f);
    CHECK(block_peak()==0);
    int last=first;
    for (int distance=100;distance<=1300;distance+=600) {
        e->position=add(g.position,vec(0,0,distance));
        e->shot=0;
        soundtrack_update(&g,false,false,levels,.016f);
        e->shot=items[PULSE].cadence;
        soundtrack_update(&g,false,false,levels,.016f);
        int peak=block_peak();
        CHECK(peak<last && (distance<1200 ? peak>0 : peak==0));
        last=peak;
        for (int j=0;j<60;j++) block_peak();
    }
    soundtrack_close();
}

int main(void) {
    float durations[MUSIC_COUNT];
    for (int i=0;i<MUSIC_COUNT;i++) durations[i]=48;
    Game g;
    game_new(&g);
    Score s={0};
    CHECK(score_step(&s,&g,true,0,0,durations) && s.track==HORIZON);
    CHECK(score_step(&s,&g,true,47,47,durations) && s.track==DRIFT);
    game_begin_tug(&g);
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==SILENT);
    g.cinematic.cue=1;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track>=LOOSE_CARGO && s.track<=ON_HOUSE);
    g.cinematic=(Cutscene){0};
    Game old=g;
    g.gate_transit.active=true;
    CHECK(HAS(GATE_IN) && HAS(ENTERING));
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==CROSSING);
    game_new(&g);
    g.screen=FLIGHT;
    g.stage=FREE_FLIGHT;
    g.position=system_sites[MAP_QUARRY].position;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track!=BLUE_DUST);
    g.mining_beams[0]=(MiningBeam){.active=true,.vein_contact=true};
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==BLUE_DUST);
    g.mining_beams[0]=(MiningBeam){0};
    CHECK(!score_step(&s,&g,false,1,1,durations) && s.track==BLUE_DUST);
    CHECK(score_step(&s,&g,false,47,47,durations) && s.track==SILENT && s.gap>=10 && s.gap<=25);
    Score paused=s;
    CHECK(score_pause_step(&paused,0,durations) && paused.track!=SILENT && !paused.gap);
    Track playing=paused.track;
    CHECK(!score_pause_step(&paused,46,durations) && paused.track==playing);
    CHECK(score_pause_step(&paused,1,durations) && paused.track!=playing && paused.track!=SILENT);
    CHECK(score_step(&paused,&g,false,0,0,durations) && paused.track==BLUE_DUST);
    g.enemies[1].alive=true;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==PURSUIT);
    old=g;
    g.shield=0;
    g.hull--;
    g.hit_timer=.1f;
    CHECK(HAS(DEPLETED) && HAS(HULL_HIT));
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==LAST_RESERVE);
    g.enemies[1].alive=false;
    CHECK(!score_step(&s,&g,false,9,9,durations));
    CHECK(score_step(&s,&g,false,1,1,durations) && s.track==SILENT);
    CHECK(score_step(&s,&g,false,12,12,durations) && s.track==BLUE_DUST);
    g.screen=BERTH;
    CHECK(score_step(&s,&g,false,20,20,durations) && s.track==PORTSIDE);
    old=g;
    g.credits+=5;
    CHECK(HAS(PAYOUT_SOUND) && !HAS(PURCHASE_SOUND));
    g.screen=FLIGHT;
    g.stage=BEACON;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track!=COLD_SIGNAL);
    g.stage=RANGE_PASSED;
    g.radio.id=RADIO_DISTRESS;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==SILENT);
    g.radio.id=RADIO_NONE;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==COLD_SIGNAL);
    g.stage=DEFEND;
    g.shield=50;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==HARD_BURN);
    g.handoff=SCENE_RECORDER;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==AFTERGLOW);
    g.handoff=SCENE_NONE;
    g.stage=RETURN;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==HOMEBOUND && s.combat==0);
    // Track zero is a valid mood for the entire report.
    g.screen=DEBRIEF;
    g.cinematic.id=SCENE_REPORT;
    durations[HORIZON]=79.5f;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==HORIZON);
    for (int i=0;i<61;i++)
        CHECK(!score_step(&s,&g,false,1,1,durations) && s.track==HORIZON);
    game_new(&g);
    s=(Score){0};
    g.cinematic.id=SCENE_TUG_HANDOFF;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==HOMEBOUND);
    g.cinematic.id=SCENE_NONE;
    // Arrival music can run out before the next scene.
    CHECK(!score_step(&s,&g,false,9,48,durations) && s.track==HOMEBOUND);
    g.cinematic.id=SCENE_POWERUP;
    CHECK(score_step(&s,&g,false,0,0,durations) && s.track==FIRST_LIGHT);
    g.cinematic.id=SCENE_NONE;
    CHECK(!score_step(&s,&g,false,10,10,durations) && s.track==FIRST_LIGHT);
    CHECK(!score_step(&s,&g,false,9,9,durations) && s.track==FIRST_LIGHT);
    CHECK(score_step(&s,&g,false,1,1,durations) && s.track==PORTSIDE);
    g.screen=FLIGHT;
    g.stage=TUG;
    g.tug_lesson=TUG_GATE_ENTRY;
    g.position=add(cruise_gate_position(tug_gate(&g)),vec(0,0,550));
    g.velocity=vec(0,0,-100);
    s=(Score){0};
    CHECK(!score_step(&s,&g,false,0,0,durations) && s.track==SILENT);
    g.gate_transit.active=true;
    CHECK(score_step(&s,&g,false,.3f,.3f,durations) && s.track==CROSSING);
    g.gate_transit.active=false;
    g.velocity=vec(0,0,0);
    CHECK(score_step(&s,&g,false,1,1,durations) && s.track!=SILENT);
    CHECK(SDL_Init(SDL_INIT_TIMER)==0);
    char *temp=SDL_GetPrefPath("BrinkAudioTest","Settings");
    CHECK(temp);
    char path[1024];
    snprintf(path,sizeof(path),"%s/brink-options.cfg",temp);
    FILE *legacy=fopen(path,"w");
    CHECK(legacy);
    fprintf(legacy,"BRINK1 -1 1\n");
    fclose(legacy);
    TitleMenu menu;
    title_init(&menu,temp);
    CHECK(menu.pitch==1 && menu.levels[ENGINE]==100 && menu.levels[MUSIC]==100);
    title_adjust(&menu,MUSIC+1);
    title_init(&menu,temp);
    CHECK(menu.pitch==1 && menu.levels[MUSIC]==90 && menu.levels[ENGINE]==100);
    CHECK(remove(path)==0);
    SDL_free(temp);
    CHECK(!soundtrack_open("no-such-bank/"));
    CHECK(soundtrack_open(""));
    unsigned char levels[LEVELS]={100,100,100,100,100};
    soundtrack_update(&g,true,false,levels,.016f);
    int16_t block[1024];
    int audible=0;
    for (int i=0;i<100;i++) {
        memset(block,0,sizeof(block));
        soundtrack_mix(block);
        for (int j=0;j<1024;j++) if (block[j]) audible++;
        SDL_Delay(2);
    }
    CHECK(audible>1000);
    levels[MASTER]=0;
    soundtrack_update(&g,false,false,levels,.016f);
    soundtrack_mix(block);
    for (int j=0;j<1024;j++) CHECK(!block[j]);
    soundtrack_close();
    combat_audio();
    SDL_Quit();
    return 0;
}
